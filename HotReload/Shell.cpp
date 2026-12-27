// ============================================================================
//  HotReload shell: the .vst3 that the DAW loads.
//
//  It contains no sound and no editor of its own. The real plug-in (a complete VST3 module, here called "core") is a
//  separate file with the version in its name. The shell loads the newest core and passes every call on to it, so
//  class IDs, parameters, automation and saved states are the ones of the core. HotReload_switch() exchanges the core
//  under all living instances: it starts the new one next to the old one, copies the state, and swaps between two
//  audio blocks. An open editor window is refilled with the new editor.
//
//  Cores are looked for in two places, the highest version wins:
//    - next to this file (put there by the installer)
//    - in the user's own folder, where no administrator rights are needed (put there by the updater):
//      %LOCALAPPDATA%\<HR_APP_NAME>\cores     (or the folder in the environment variable HOTRELOAD_CORES, for tests)
//  File name: core-<major>.<minor>.<patch>.dll  (.so on Linux)
//
//  Independent of the plug-in: compile with HR_APP_NAME defined. Needs only the VST3 "pluginterfaces" headers.
//  The shell itself can only be replaced by restarting the DAW, so change it as rarely as possible.
// ============================================================================
#include "HotReload.h"

#include <pluginterfaces/base/ftypes.h>
#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/gui/iplugviewcontentscalesupport.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstchannelcontextinfo.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstevents.h>
#include <pluginterfaces/vst/ivstmessage.h>
#include <pluginterfaces/vst/ivstmidicontrollers.h>
#include <pluginterfaces/vst/ivstplugview.h>
#include <pluginterfaces/vst/ivstunits.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

using namespace Steinberg;
namespace fs = std::filesystem;

namespace
{
// ---------------------------------------------------------------------------
template <class T> struct Ref                       // a COM pointer
{
    Ref() = default;
    Ref (const Ref& o) : p (o.p)     { if (p) p->addRef(); }
    Ref (Ref&& o) noexcept : p (o.p) { o.p = nullptr; }
    ~Ref()                           { if (p) p->release(); }
    Ref& operator= (Ref o) noexcept  { std::swap (p, o.p); return *this; }
    static Ref adopt (T* t)          { Ref r; r.p = t; return r; }
    static Ref share (T* t)          { if (t) t->addRef(); return adopt (t); }
    static Ref query (FUnknown* u, const TUID iid)
    {
        void* o = nullptr;
        return u != nullptr && u->queryInterface (iid, &o) == kResultOk ? adopt (static_cast<T*> (o)) : Ref();
    }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
    T* p = nullptr;
};

bool same (const TUID a, const TUID b) { return std::memcmp (a, b, sizeof (TUID)) == 0; }

#define HR_REFCOUNT                                                                          \
    std::atomic<uint32> refs { 1 };                                                          \
    uint32 PLUGIN_API addRef() override  { return ++refs; }                                  \
    uint32 PLUGIN_API release() override { const uint32 n = --refs; if (n == 0) delete this; return n; }

class MemoryStream final : public IBStream
{
public:
    HR_REFCOUNT
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, FUnknown_iid) || same (iid, IBStream_iid)) { addRef(); *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    tresult PLUGIN_API read (void* buffer, int32 n, int32* done) override
    {
        const auto count = (size_t) std::max<int64> (0, std::min<int64> (n, (int64) data.size() - pos));
        if (count > 0) std::memcpy (buffer, data.data() + pos, count);
        pos += (int64) count;
        if (done) *done = (int32) count;
        return kResultOk;
    }
    tresult PLUGIN_API write (void* buffer, int32 n, int32* done) override
    {
        if (n < 0) return kInvalidArgument;
        if (pos + n > (int64) data.size()) data.resize ((size_t) (pos + n));
        if (n > 0) std::memcpy (data.data() + pos, buffer, (size_t) n);
        pos += n;
        if (done) *done = n;
        return kResultOk;
    }
    tresult PLUGIN_API seek (int64 p, int32 mode, int64* result) override
    {
        pos = std::max<int64> (0, mode == kIBSeekSet ? p : mode == kIBSeekCur ? pos + p : (int64) data.size() + p);
        if (result) *result = pos;
        return kResultOk;
    }
    tresult PLUGIN_API tell (int64* p) override { if (p) *p = pos; return kResultOk; }

private:
    std::vector<char> data;
    int64 pos = 0;
};

// ---------------------------------------------------------------------------
//  Core files
// ---------------------------------------------------------------------------
using Version = std::array<int, 3>;
#ifdef _WIN32
 constexpr const char* coreSuffix = ".dll";
#else
 constexpr const char* coreSuffix = ".so";
#endif

bool parseVersion (const fs::path& file, Version& v)
{
    std::string name;
    try { name = file.filename().u8string(); } catch (...) { return false; }
    int used = 0;
    return std::sscanf (name.c_str(), "core-%d.%d.%d%n", &v[0], &v[1], &v[2], &used) == 3 && name.substr ((size_t) used) == coreSuffix;
}

fs::path ownFolder()
{
   #ifdef _WIN32
    HMODULE self = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) (void*) &ownFolder, &self);
    std::wstring path (32768, L'\0');
    path.resize (GetModuleFileNameW (self, path.data(), (DWORD) path.size()));
    return fs::path (path).parent_path();
   #else
    Dl_info info {};
    return dladdr ((void*) &ownFolder, &info) != 0 && info.dli_fname != nullptr ? fs::path (info.dli_fname).parent_path() : fs::path();
   #endif
}

fs::path userFolder()
{
   #ifdef _WIN32
    auto env = [] (const wchar_t* name)
    {
        std::wstring s (32768, L'\0');
        s.resize (GetEnvironmentVariableW (name, s.data(), (DWORD) s.size()));
        return fs::path (s);
    };
    if (auto p = env (L"HOTRELOAD_CORES"); ! p.empty()) return p;
    if (auto p = env (L"LOCALAPPDATA"); ! p.empty()) return p / HR_APP_NAME / "cores";
   #else
    if (auto* p = getenv ("HOTRELOAD_CORES")) return p;
    if (auto* p = getenv ("HOME")) return fs::path (p) / ".local/share" / HR_APP_NAME / "cores";
   #endif
    return {};
}

struct Core
{
    Ref<IPluginFactory> factory;
    Version version {};
};

void reloadRequest (const char* pathUtf8, int* swapped, int* failed);

// A loaded core stays loaded until the process ends: its code may still be on the call stack when it is replaced.
bool loadCore (const fs::path& file, Core& out)
{
    using GetFactory = IPluginFactory* (PLUGIN_API*)();
   #ifdef _WIN32
    HMODULE m = LoadLibraryExW (file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (m == nullptr) return false;
    auto symbol = [m] (const char* name) { return (void*) GetProcAddress (m, name); };
    if (auto init = (bool (*)()) symbol ("InitDll")) if (! init()) return false;
   #else
    void* m = dlopen (file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (m == nullptr) return false;
    auto symbol = [m] (const char* name) { return dlsym (m, name); };
    if (auto init = (bool (*) (void*)) symbol ("ModuleEntry")) if (! init (m)) return false;
   #endif
    auto get = (GetFactory) symbol ("GetPluginFactory");
    if (get == nullptr) return false;
    if (auto connect = (HotReloadConnect) symbol ("HotReload_connect"))
    {
        static const HotReloadShell shell { HOTRELOAD_ABI, &reloadRequest };
        connect (&shell);
    }
    out.factory = Ref<IPluginFactory>::adopt (get());
    parseVersion (file, out.version);
    return (bool) out.factory;
}

// A downloaded core that took the DAW down with it while it was loaded for the first time is not tried again.
struct FirstTry
{
    explicit FirstTry (const fs::path& core) : marker (core.string() + ".trying"), done (core.string() + ".ok")
    {
        std::error_code e;
        if (fs::exists (done, e)) return;
        active = true;
        crashedBefore = fs::exists (marker, e);
        if (! crashedBefore) if (auto* f = std::fopen (marker.string().c_str(), "w")) std::fclose (f);
    }
    void finished (bool worked)
    {
        if (! active) return;
        std::error_code e;
        if (worked) fs::rename (marker, done, e);       // otherwise the marker stays: this file is no use
    }
    fs::path marker, done;
    bool active = false, crashedBefore = false;
};

// ---------------------------------------------------------------------------
class ComponentProxy;
class ControllerProxy;

struct Shell
{
    std::recursive_mutex lock;                      // everything but the audio callback
    Core core;
    Ref<FUnknown> factoryContext;
    std::vector<ComponentProxy*> components;
    std::vector<ControllerProxy*> controllers;
    ControllerProxy* connecting = nullptr;

    bool ensureLoaded()
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        if (core.factory) return true;

        struct Candidate { Version v; fs::path file; bool downloaded; };
        std::vector<Candidate> found;
        const fs::path user = userFolder();
        for (const auto& [folder, downloaded] : { std::pair<fs::path, bool> { ownFolder(), false }, { user, true } })
        {
            std::error_code e;
            if (folder.empty()) continue;
            for (fs::directory_iterator it (folder, e), end; ! e && it != end; it.increment (e))
                if (Version v; parseVersion (it->path(), v)) found.push_back ({ v, it->path(), downloaded });
        }
        std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.v > b.v; });     // equal: the installed one

        for (auto& c : found)
        {
            if (! c.downloaded) { if (loadCore (c.file, core)) break; continue; }
            FirstTry t (c.file);
            if (t.crashedBefore) continue;
            const bool ok = loadCore (c.file, core);
            t.finished (ok);
            if (ok) break;
        }
        if (! core.factory) return false;

        for (auto& c : found)                       // tidy up; files in use by another DAW simply stay
            if (c.downloaded && c.v < core.version)
            {
                std::error_code e;
                if (fs::remove (c.file, e) && ! e) { fs::remove (c.file.string() + ".ok", e); fs::remove (c.file.string() + ".trying", e); }
            }
        return true;
    }
};

Shell& shell() { static auto* s = new Shell; return *s; }       // never destroyed: the DAW may release things very late
using Guard = std::lock_guard<std::recursive_mutex>;

// ---------------------------------------------------------------------------
//  Held notes: the new core gets them again, so that a long note or a held arpeggio does not end with the exchange
// ---------------------------------------------------------------------------
class HeldNotes final : public Vst::IEventList
{
public:
    uint32 PLUGIN_API addRef() override  { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        const bool known = same (iid, FUnknown_iid) || same (iid, Vst::IEventList_iid);
        *obj = known ? static_cast<Vst::IEventList*> (this) : nullptr;
        return known ? kResultOk : kNoInterface;
    }
    void follow (Vst::IEventList* list)                     // audio thread
    {
        if (list == nullptr) return;
        for (int32 i = 0, n = list->getEventCount(); i < n; ++i)
        {
            Vst::Event e {};
            if (list->getEvent (i, e) != kResultOk) continue;
            const bool on = e.type == Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f;
            const bool off = e.type == Vst::Event::kNoteOffEvent || (e.type == Vst::Event::kNoteOnEvent && ! on);
            if (! on && ! off) continue;
            const int16 channel = e.type == Vst::Event::kNoteOnEvent ? e.noteOn.channel : e.noteOff.channel, pitch = e.type == Vst::Event::kNoteOnEvent ? e.noteOn.pitch : e.noteOff.pitch;
            for (int k = 0; k < count; ++k)
                if (held[k].noteOn.channel == channel && held[k].noteOn.pitch == pitch) { std::move (held + k + 1, held + count, held + k); --count; break; }
            if (on && count < size) { held[count] = e; held[count].sampleOffset = 0; ++count; }
        }
    }
    void clear() { count = 0; }
    Vst::IEventList* before (Vst::IEventList* list) { rest = list; return count > 0 ? this : list; }

    // the held notes, then the events of the host
    int32 PLUGIN_API getEventCount() override { return count + (rest != nullptr ? rest->getEventCount() : 0); }
    tresult PLUGIN_API getEvent (int32 i, Vst::Event& e) override
    {
        if (i >= 0 && i < count) { e = held[i]; return kResultOk; }
        return rest != nullptr ? rest->getEvent (i - count, e) : kInvalidArgument;
    }
    tresult PLUGIN_API addEvent (Vst::Event&) override { return kNotImplemented; }

private:
    static constexpr int size = 128;
    Vst::Event held[size] {};
    int count = 0;
    Vst::IEventList* rest = nullptr;
};

// ---------------------------------------------------------------------------
//  Component (sound)
// ---------------------------------------------------------------------------
// asks "is this one of our proxies?" and gives the object behind it
const TUID proxyId = INLINE_UID (0x6B1E0C52, 0x3F3A4E1B, 0x9D0A7C11, 0x52E3A8F4);
struct ProxyBase : FUnknown
{
    virtual ComponentProxy* asComponent() { return nullptr; }
    virtual ControllerProxy* asController() { return nullptr; }
};

struct ComponentParts
{
    Ref<Vst::IComponent> main;
    Ref<Vst::IAudioProcessor> audio;
    Ref<Vst::IUnitInfo> units;
    Ref<Vst::IConnectionPoint> connection;
    Ref<Vst::IProcessContextRequirements> requirements;
    void set (Ref<Vst::IComponent> c)
    {
        main = c;
        audio = decltype (audio)::query (c.p, Vst::IAudioProcessor_iid);
        units = decltype (units)::query (c.p, Vst::IUnitInfo_iid);
        connection = decltype (connection)::query (c.p, Vst::IConnectionPoint_iid);
        requirements = decltype (requirements)::query (c.p, Vst::IProcessContextRequirements_iid);
    }
};

class ComponentProxy final : public Vst::IComponent, public Vst::IAudioProcessor, public Vst::IUnitInfo,
                             public Vst::IConnectionPoint, public Vst::IProcessContextRequirements, public ProxyBase
{
public:
    ComponentProxy (const TUID cid, Ref<Vst::IComponent> c) { std::memcpy (classId, cid, sizeof (TUID)); in.set (c); const Guard g (shell().lock); shell().components.push_back (this); }
    ~ComponentProxy();

    HR_REFCOUNT
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        *obj = nullptr;
        if (same (iid, FUnknown_iid) || same (iid, IPluginBase_iid) || same (iid, Vst::IComponent_iid)) *obj = static_cast<Vst::IComponent*> (this);
        else if (same (iid, Vst::IAudioProcessor_iid) && in.audio)                         *obj = static_cast<Vst::IAudioProcessor*> (this);
        else if (same (iid, Vst::IUnitInfo_iid) && in.units)                               *obj = static_cast<Vst::IUnitInfo*> (this);
        else if (same (iid, Vst::IConnectionPoint_iid) && in.connection)                   *obj = static_cast<Vst::IConnectionPoint*> (this);
        else if (same (iid, Vst::IProcessContextRequirements_iid) && in.requirements)      *obj = static_cast<Vst::IProcessContextRequirements*> (this);
        else if (same (iid, proxyId))                                                      *obj = static_cast<ProxyBase*> (this);
        if (*obj == nullptr) return kNoInterface;
        addRef();
        return kResultOk;
    }
    ComponentProxy* asComponent() override { return this; }

    // ---- IComponent ----
    tresult PLUGIN_API initialize (FUnknown* c) override  { context = Ref<FUnknown>::share (c); const auto r = in.main->initialize (c); initialised = r == kResultOk; return r; }
    tresult PLUGIN_API terminate() override               { initialised = false; const auto r = in.main->terminate(); context = {}; return r; }
    tresult PLUGIN_API getControllerClassId (TUID id) override { return in.main->getControllerClassId (id); }
    tresult PLUGIN_API setIoMode (Vst::IoMode m) override { ioMode = m; hasIoMode = true; return in.main->setIoMode (m); }
    int32 PLUGIN_API getBusCount (Vst::MediaType t, Vst::BusDirection d) override { return in.main->getBusCount (t, d); }
    tresult PLUGIN_API getBusInfo (Vst::MediaType t, Vst::BusDirection d, int32 i, Vst::BusInfo& b) override { return in.main->getBusInfo (t, d, i, b); }
    tresult PLUGIN_API getRoutingInfo (Vst::RoutingInfo& a, Vst::RoutingInfo& b) override { return in.main->getRoutingInfo (a, b); }
    tresult PLUGIN_API activateBus (Vst::MediaType t, Vst::BusDirection d, int32 i, TBool on) override
    {
        const auto r = in.main->activateBus (t, d, i, on);
        if (r == kResultOk)
        {
            for (auto& b : busses) if (b.t == t && b.d == d && b.i == i) { b.on = on; return r; }
            busses.push_back ({ t, d, i, on });
        }
        return r;
    }
    tresult PLUGIN_API setActive (TBool on) override      { active = on != 0; return in.main->setActive (on); }
    tresult PLUGIN_API setState (IBStream* s) override    { return in.main->setState (s); }
    tresult PLUGIN_API getState (IBStream* s) override    { return in.main->getState (s); }

    // ---- IAudioProcessor ----
    tresult PLUGIN_API setBusArrangements (Vst::SpeakerArrangement* i, int32 ni, Vst::SpeakerArrangement* o, int32 no) override { return in.audio->setBusArrangements (i, ni, o, no); }
    tresult PLUGIN_API getBusArrangement (Vst::BusDirection d, int32 i, Vst::SpeakerArrangement& a) override { return in.audio->getBusArrangement (d, i, a); }
    tresult PLUGIN_API canProcessSampleSize (int32 s) override { return in.audio->canProcessSampleSize (s); }
    uint32 PLUGIN_API getLatencySamples() override        { return in.audio->getLatencySamples(); }
    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup& s) override { setup = s; hasSetup = true; return in.audio->setupProcessing (s); }
    tresult PLUGIN_API setProcessing (TBool on) override
    {
        const std::lock_guard<std::mutex> g (audioLock);
        processing = on != 0;
        held.clear();
        return in.audio->setProcessing (on);
    }
    tresult PLUGIN_API process (Vst::ProcessData& data) override
    {
        const std::unique_lock<std::mutex> g (audioLock, std::try_to_lock);
        if (g.owns_lock())
        {
            auto* events = data.inputEvents;
            if (playHeld && data.numSamples > 0) { data.inputEvents = held.before (events); playHeld = false; }
            const auto r = in.audio->process (data);
            data.inputEvents = events;
            held.follow (events);
            return r;
        }

        const size_t size = (data.symbolicSampleSize == Vst::kSample64 ? 8u : 4u) * (size_t) std::max (0, data.numSamples);
        for (int32 b = 0; b < data.numOutputs; ++b)                 // just being exchanged: one silent block
            for (int32 c = 0; c < data.outputs[b].numChannels; ++c)
                if (auto* p = data.outputs[b].channelBuffers32 != nullptr ? (void*) data.outputs[b].channelBuffers32[c] : nullptr) std::memset (p, 0, size);
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override           { return in.audio->getTailSamples(); }
    uint32 PLUGIN_API getProcessContextRequirements() override { return in.requirements->getProcessContextRequirements(); }

    // ---- IConnectionPoint ----
    tresult PLUGIN_API connect (IConnectionPoint* other) override;
    tresult PLUGIN_API disconnect (IConnectionPoint* other) override;
    tresult PLUGIN_API notify (Vst::IMessage* m) override;

    // ---- IUnitInfo ----
   #define HR_UNITS                                                                                                                                       \
    int32 PLUGIN_API getUnitCount() override                                          { return in.units->getUnitCount(); }                                \
    tresult PLUGIN_API getUnitInfo (int32 i, Vst::UnitInfo& u) override               { return in.units->getUnitInfo (i, u); }                            \
    int32 PLUGIN_API getProgramListCount() override                                   { return in.units->getProgramListCount(); }                         \
    tresult PLUGIN_API getProgramListInfo (int32 i, Vst::ProgramListInfo& p) override { return in.units->getProgramListInfo (i, p); }                     \
    tresult PLUGIN_API getProgramName (Vst::ProgramListID l, int32 i, Vst::String128 n) override { return in.units->getProgramName (l, i, n); }           \
    tresult PLUGIN_API getProgramInfo (Vst::ProgramListID l, int32 i, Vst::CString a, Vst::String128 v) override { return in.units->getProgramInfo (l, i, a, v); } \
    tresult PLUGIN_API hasProgramPitchNames (Vst::ProgramListID l, int32 i) override  { return in.units->hasProgramPitchNames (l, i); }                   \
    tresult PLUGIN_API getProgramPitchName (Vst::ProgramListID l, int32 i, int16 p, Vst::String128 n) override { return in.units->getProgramPitchName (l, i, p, n); } \
    Vst::UnitID PLUGIN_API getSelectedUnit() override                                 { return in.units->getSelectedUnit(); }                             \
    tresult PLUGIN_API selectUnit (Vst::UnitID u) override                            { return in.units->selectUnit (u); }                                \
    tresult PLUGIN_API getUnitByBus (Vst::MediaType t, Vst::BusDirection d, int32 b, int32 c, Vst::UnitID& u) override { return in.units->getUnitByBus (t, d, b, c, u); } \
    tresult PLUGIN_API setUnitProgramData (int32 l, int32 i, IBStream* s) override    { return in.units->setUnitProgramData (l, i, s); }
    HR_UNITS

    // Brings 'next' to where the running one is. The caller has initialised and connected it.
    bool prepare (ComponentParts& next, IBStream* state)
    {
        if (hasIoMode) next.main->setIoMode (ioMode);
        if (in.audio && next.audio)
        {
            std::vector<Vst::SpeakerArrangement> arr[2];
            for (int d = 0; d < 2; ++d)
                for (int32 i = 0, n = in.main->getBusCount (Vst::kAudio, d); i < n; ++i) { Vst::SpeakerArrangement a = 0; in.audio->getBusArrangement (d, i, a); arr[d].push_back (a); }
            next.audio->setBusArrangements (arr[0].data(), (int32) arr[0].size(), arr[1].data(), (int32) arr[1].size());
        }
        for (auto& b : busses) next.main->activateBus (b.t, b.d, b.i, b.on);
        if (hasSetup && next.audio && next.audio->setupProcessing (setup) != kResultOk) return false;
        state->seek (0, IBStream::kIBSeekSet, nullptr);
        return next.main->setState (state) == kResultOk;
    }
    void start (ComponentParts& next)
    {
        if (active) next.main->setActive (true);
        if (processing && next.audio) next.audio->setProcessing (true);
    }

    TUID classId;
    ComponentParts in;
    std::mutex audioLock;                   // held while a block is rendered, and for the moment of the exchange
    HeldNotes held;                         // these two: under audioLock
    bool playHeld = false;
    ControllerProxy* partner = nullptr;
    Ref<FUnknown> context;
    bool initialised = false, active = false, processing = false;

private:
    struct Bus { Vst::MediaType t; Vst::BusDirection d; int32 i; TBool on; };
    std::vector<Bus> busses;
    Vst::ProcessSetup setup {};
    Vst::IoMode ioMode = 0;
    bool hasSetup = false, hasIoMode = false;
};

// ---------------------------------------------------------------------------
//  Editor window
// ---------------------------------------------------------------------------
class ViewProxy;

class FrameProxy final : public IPlugFrame                   // the editor names itself when it resizes: put the proxy there
{
public:
    FrameProxy (ViewProxy& v, IPlugFrame* f) : view (&v), frame (Ref<IPlugFrame>::share (f)) {}
    HR_REFCOUNT
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, FUnknown_iid) || same (iid, IPlugFrame_iid)) { addRef(); *obj = static_cast<IPlugFrame*> (this); return kResultOk; }
        return frame->queryInterface (iid, obj);              // e.g. the run loop on Linux
    }
    tresult PLUGIN_API resizeView (IPlugView*, ViewRect* r) override;
    ViewProxy* view;
    Ref<IPlugFrame> frame;
};

struct ViewParts
{
    Ref<IPlugView> main;
    Ref<IPlugViewContentScaleSupport> scale;
    Ref<Vst::IParameterFinder> finder;
    void set (Ref<IPlugView> v) { main = v; scale = decltype (scale)::query (v.p, IPlugViewContentScaleSupport_iid); finder = decltype (finder)::query (v.p, Vst::IParameterFinder_iid); }
};

class ViewProxy final : public IPlugView, public IPlugViewContentScaleSupport, public Vst::IParameterFinder
{
public:
    ViewProxy (ControllerProxy& c, const char* n, Ref<IPlugView> v);
    ~ViewProxy();
    HR_REFCOUNT
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        *obj = nullptr;
        if (same (iid, FUnknown_iid) || same (iid, IPlugView_iid))                *obj = static_cast<IPlugView*> (this);
        else if (same (iid, IPlugViewContentScaleSupport_iid) && in.scale)        *obj = static_cast<IPlugViewContentScaleSupport*> (this);
        else if (same (iid, Vst::IParameterFinder_iid) && in.finder)              *obj = static_cast<Vst::IParameterFinder*> (this);
        if (*obj == nullptr) return kNoInterface;
        addRef();
        return kResultOk;
    }
    tresult PLUGIN_API isPlatformTypeSupported (FIDString t) override { return in.main->isPlatformTypeSupported (t); }
    tresult PLUGIN_API attached (void* p, FIDString t) override
    {
        const auto r = in.main->attached (p, t);
        if (r == kResultOk) { parent = p; type = t; }
        return r;
    }
    tresult PLUGIN_API removed() override                 { parent = nullptr; return in.main->removed(); }
    tresult PLUGIN_API onWheel (float d) override         { return in.main->onWheel (d); }
    tresult PLUGIN_API onKeyDown (char16 k, int16 c, int16 m) override { return in.main->onKeyDown (k, c, m); }
    tresult PLUGIN_API onKeyUp (char16 k, int16 c, int16 m) override   { return in.main->onKeyUp (k, c, m); }
    tresult PLUGIN_API getSize (ViewRect* r) override     { return in.main->getSize (r); }
    tresult PLUGIN_API onSize (ViewRect* r) override      { return in.main->onSize (r); }
    tresult PLUGIN_API onFocus (TBool on) override        { return in.main->onFocus (on); }
    tresult PLUGIN_API setFrame (IPlugFrame* f) override
    {
        auto old = frame;
        frame = f != nullptr ? Ref<FrameProxy>::adopt (new FrameProxy (*this, f)) : Ref<FrameProxy>();
        const auto r = in.main->setFrame (frame.p);
        if (old) old->view = nullptr;
        return r;
    }
    tresult PLUGIN_API canResize() override               { return in.main->canResize(); }
    tresult PLUGIN_API checkSizeConstraint (ViewRect* r) override { return in.main->checkSizeConstraint (r); }
    tresult PLUGIN_API setContentScaleFactor (ScaleFactor f) override { scale = f; return in.scale->setContentScaleFactor (f); }
    tresult PLUGIN_API findParameter (int32 x, int32 y, Vst::ParamID& id) override { return in.finder->findParameter (x, y, id); }

    void close()                                          // the old editor goes before its controller does
    {
        wasOpen = in.main->getSize (&size) == kResultOk;
        if (parent != nullptr) in.main->removed();
        in.main->setFrame (nullptr);
        in = {};
    }
    void open (Vst::IEditController& c)
    {
        auto v = Ref<IPlugView>::adopt (c.createView (name.c_str()));
        if (! v) return;
        in.set (v);
        if (frame) v->setFrame (frame.p);
        if (in.scale && scale > 0.0f) in.scale->setContentScaleFactor (scale);
        if (parent == nullptr) return;
        v->attached (parent, type.c_str());
        if (! wasOpen) return;
        ViewRect want = size, now {};                     // same size as before, if the new editor agrees
        if (v->canResize() == kResultTrue) { v->checkSizeConstraint (&want); v->onSize (&want); }
        if (v->getSize (&now) == kResultOk && frame && (now.getWidth() != size.getWidth() || now.getHeight() != size.getHeight()))
            frame->frame->resizeView (this, &now);
    }

    ControllerProxy* owner;

private:
    std::string name, type;
    ViewParts in;
    Ref<FrameProxy> frame;
    void* parent = nullptr;
    float scale = 0.0f;
    ViewRect size {};
    bool wasOpen = false;
};

tresult PLUGIN_API FrameProxy::resizeView (IPlugView*, ViewRect* r) { return view != nullptr ? frame->resizeView (view, r) : kResultFalse; }

// ---------------------------------------------------------------------------
//  Controller (parameters)
// ---------------------------------------------------------------------------
struct ControllerParts
{
    Ref<Vst::IEditController> main;
    Ref<Vst::IEditController2> second;
    Ref<Vst::IConnectionPoint> connection;
    Ref<Vst::IMidiMapping> midi;
    Ref<Vst::IUnitInfo> units;
    Ref<Vst::ChannelContext::IInfoListener> channel;
    void set (Ref<Vst::IEditController> c)
    {
        main = c;
        second = decltype (second)::query (c.p, Vst::IEditController2_iid);
        connection = decltype (connection)::query (c.p, Vst::IConnectionPoint_iid);
        midi = decltype (midi)::query (c.p, Vst::IMidiMapping_iid);
        units = decltype (units)::query (c.p, Vst::IUnitInfo_iid);
        channel = decltype (channel)::query (c.p, Vst::ChannelContext::IInfoListener_iid);
    }
};

class ControllerProxy final : public Vst::IEditController, public Vst::IEditController2, public Vst::IConnectionPoint, public Vst::IMidiMapping,
                              public Vst::IUnitInfo, public Vst::ChannelContext::IInfoListener, public ProxyBase
{
public:
    ControllerProxy (const TUID cid, Ref<Vst::IEditController> c) { std::memcpy (classId, cid, sizeof (TUID)); in.set (c); const Guard g (shell().lock); shell().controllers.push_back (this); }
    ~ControllerProxy()
    {
        const Guard g (shell().lock);
        if (partner != nullptr) partner->partner = nullptr;
        for (auto* v : views) v->owner = nullptr;
        auto& all = shell().controllers; all.erase (std::remove (all.begin(), all.end(), this), all.end());
    }
    HR_REFCOUNT
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        *obj = nullptr;
        if (same (iid, FUnknown_iid) || same (iid, IPluginBase_iid) || same (iid, Vst::IEditController_iid)) *obj = static_cast<Vst::IEditController*> (this);
        else if (same (iid, Vst::IEditController2_iid) && in.second)                    *obj = static_cast<Vst::IEditController2*> (this);
        else if (same (iid, Vst::IConnectionPoint_iid) && in.connection)                *obj = static_cast<Vst::IConnectionPoint*> (this);
        else if (same (iid, Vst::IMidiMapping_iid) && in.midi)                          *obj = static_cast<Vst::IMidiMapping*> (this);
        else if (same (iid, Vst::IUnitInfo_iid) && in.units)                            *obj = static_cast<Vst::IUnitInfo*> (this);
        else if (same (iid, Vst::ChannelContext::IInfoListener_iid) && in.channel)      *obj = static_cast<Vst::ChannelContext::IInfoListener*> (this);
        else if (same (iid, proxyId))                                                   *obj = static_cast<ProxyBase*> (this);
        if (*obj == nullptr) return kNoInterface;
        addRef();
        return kResultOk;
    }
    ControllerProxy* asController() override { return this; }

    tresult PLUGIN_API initialize (FUnknown* c) override  { context = Ref<FUnknown>::share (c); const auto r = in.main->initialize (c); initialised = r == kResultOk; return r; }
    tresult PLUGIN_API terminate() override               { initialised = false; handler = {}; const auto r = in.main->terminate(); context = {}; return r; }
    tresult PLUGIN_API setComponentState (IBStream* s) override { return in.main->setComponentState (s); }
    tresult PLUGIN_API setState (IBStream* s) override    { return in.main->setState (s); }
    tresult PLUGIN_API getState (IBStream* s) override    { return in.main->getState (s); }
    int32 PLUGIN_API getParameterCount() override         { return in.main->getParameterCount(); }
    tresult PLUGIN_API getParameterInfo (int32 i, Vst::ParameterInfo& p) override { return in.main->getParameterInfo (i, p); }
    tresult PLUGIN_API getParamStringByValue (Vst::ParamID i, Vst::ParamValue v, Vst::String128 s) override { return in.main->getParamStringByValue (i, v, s); }
    tresult PLUGIN_API getParamValueByString (Vst::ParamID i, Vst::TChar* s, Vst::ParamValue& v) override { return in.main->getParamValueByString (i, s, v); }
    Vst::ParamValue PLUGIN_API normalizedParamToPlain (Vst::ParamID i, Vst::ParamValue v) override { return in.main->normalizedParamToPlain (i, v); }
    Vst::ParamValue PLUGIN_API plainParamToNormalized (Vst::ParamID i, Vst::ParamValue v) override { return in.main->plainParamToNormalized (i, v); }
    Vst::ParamValue PLUGIN_API getParamNormalized (Vst::ParamID i) override { return in.main->getParamNormalized (i); }
    tresult PLUGIN_API setParamNormalized (Vst::ParamID i, Vst::ParamValue v) override { return in.main->setParamNormalized (i, v); }
    tresult PLUGIN_API setComponentHandler (Vst::IComponentHandler* h) override { handler = Ref<Vst::IComponentHandler>::share (h); return in.main->setComponentHandler (h); }
    IPlugView* PLUGIN_API createView (FIDString name) override
    {
        auto v = Ref<IPlugView>::adopt (in.main->createView (name));
        return v ? new ViewProxy (*this, name != nullptr ? name : "", v) : nullptr;
    }

    tresult PLUGIN_API setKnobMode (Vst::KnobMode m) override { return in.second->setKnobMode (m); }
    tresult PLUGIN_API openHelp (TBool c) override        { return in.second->openHelp (c); }
    tresult PLUGIN_API openAboutBox (TBool c) override    { return in.second->openAboutBox (c); }
    tresult PLUGIN_API getMidiControllerAssignment (int32 b, int16 c, Vst::CtrlNumber n, Vst::ParamID& i) override { return in.midi->getMidiControllerAssignment (b, c, n, i); }
    tresult PLUGIN_API setChannelContextInfos (Vst::IAttributeList* l) override { return in.channel->setChannelContextInfos (l); }
    HR_UNITS

    tresult PLUGIN_API connect (IConnectionPoint* other) override;
    tresult PLUGIN_API disconnect (IConnectionPoint* other) override;
    tresult PLUGIN_API notify (Vst::IMessage* m) override { return in.connection->notify (m); }

    TUID classId;
    ControllerParts in;
    ComponentProxy* partner = nullptr;
    std::vector<ViewProxy*> views;
    Ref<FUnknown> context;
    Ref<Vst::IComponentHandler> handler;
    bool initialised = false;
};

ComponentProxy::~ComponentProxy()
{
    const Guard g (shell().lock);
    if (partner != nullptr) partner->partner = nullptr;
    auto& v = shell().components;
    v.erase (std::remove (v.begin(), v.end(), this), v.end());
}

ViewProxy::ViewProxy (ControllerProxy& c, const char* n, Ref<IPlugView> v) : owner (&c), name (n) { in.set (v); const Guard g (shell().lock); c.views.push_back (this); }
ViewProxy::~ViewProxy()
{
    if (frame) frame->view = nullptr;
    const Guard g (shell().lock);
    if (owner != nullptr) owner->views.erase (std::remove (owner->views.begin(), owner->views.end(), this), owner->views.end());
}

// ---- who belongs to whom ----
// Normally the host connects the two proxies directly. A host may also put its own object in between; then the message
// that the controller sends while it is being connected arrives at its component and shows the pair.
void pair (ComponentProxy& a, ControllerProxy& b)
{
    if (a.partner != nullptr) a.partner->partner = nullptr;
    if (b.partner != nullptr) b.partner->partner = nullptr;
    a.partner = &b;
    b.partner = &a;
}

Ref<Vst::IConnectionPoint> behind (Vst::IConnectionPoint* other, ComponentProxy** comp, ControllerProxy** ctrl)
{
    if (auto p = Ref<ProxyBase>::query (other, proxyId))
    {
        if (auto* c = p->asComponent())  { *comp = c; return c->in.connection; }
        if (auto* c = p->asController()) { *ctrl = c; return c->in.connection; }
    }
    return Ref<Vst::IConnectionPoint>::share (other);
}

tresult PLUGIN_API ComponentProxy::connect (IConnectionPoint* other)
{
    ComponentProxy* a = nullptr; ControllerProxy* b = nullptr;
    auto peer = behind (other, &a, &b);
    if (b != nullptr) pair (*this, *b);
    return in.connection->connect (peer.p);
}
tresult PLUGIN_API ComponentProxy::disconnect (IConnectionPoint* other)
{
    ComponentProxy* a = nullptr; ControllerProxy* b = nullptr;
    return in.connection->disconnect (behind (other, &a, &b).p);
}
tresult PLUGIN_API ComponentProxy::notify (Vst::IMessage* m)
{
    if (partner == nullptr && shell().connecting != nullptr) pair (*this, *shell().connecting);
    return in.connection->notify (m);
}
tresult PLUGIN_API ControllerProxy::connect (IConnectionPoint* other)
{
    ComponentProxy* a = nullptr; ControllerProxy* b = nullptr;
    auto peer = behind (other, &a, &b);
    if (a != nullptr) pair (*a, *this);
    shell().connecting = this;
    const auto r = in.connection->connect (peer.p);
    shell().connecting = nullptr;
    return r;
}
tresult PLUGIN_API ControllerProxy::disconnect (IConnectionPoint* other)
{
    ComponentProxy* a = nullptr; ControllerProxy* b = nullptr;
    return in.connection->disconnect (behind (other, &a, &b).p);
}

// ---------------------------------------------------------------------------
//  The exchange
// ---------------------------------------------------------------------------
template <class T> Ref<T> create (IPluginFactory& f, const TUID cid, const TUID iid)
{
    void* o = nullptr;
    return f.createInstance (cid, iid, &o) == kResultOk ? Ref<T>::adopt (static_cast<T*> (o)) : Ref<T>();
}

bool exchange (ComponentProxy& comp, IPluginFactory& factory)
{
    auto* ctrl = comp.partner;
    if (! comp.initialised || ctrl == nullptr || ! ctrl->initialised) return false;

    auto state = Ref<IBStream>::adopt (new MemoryStream), ctrlState = Ref<IBStream>::adopt (new MemoryStream);
    if (comp.in.main->getState (state.p) != kResultOk) return false;
    const bool hasCtrlState = ctrl->in.main->getState (ctrlState.p) == kResultOk;

    // the new one comes up while the old one keeps playing
    ComponentParts nextComp; ControllerParts nextCtrl;
    if (auto c = create<Vst::IComponent> (factory, comp.classId, Vst::IComponent_iid)) nextComp.set (c); else return false;
    if (auto c = create<Vst::IEditController> (factory, ctrl->classId, Vst::IEditController_iid)) nextCtrl.set (c); else return false;
    if (nextComp.main->initialize (comp.context.p) != kResultOk) return false;
    if (nextCtrl.main->initialize (ctrl->context.p) != kResultOk) { nextComp.main->terminate(); return false; }
    if (nextComp.connection && nextCtrl.connection)
    {
        nextComp.connection->connect (nextCtrl.connection.p);
        nextCtrl.connection->connect (nextComp.connection.p);
    }
    auto discard = [] (ComponentParts& a, ControllerParts& b)
    {
        if (a.connection && b.connection) { a.connection->disconnect (b.connection.p); b.connection->disconnect (a.connection.p); }
        b.main->setComponentHandler (nullptr);
        b.main->terminate();
        a.main->terminate();
    };
    if (! comp.prepare (nextComp, state.p)) { discard (nextComp, nextCtrl); return false; }
    state->seek (0, IBStream::kIBSeekSet, nullptr);
    nextCtrl.main->setComponentState (state.p);
    if (hasCtrlState) { ctrlState->seek (0, IBStream::kIBSeekSet, nullptr); nextCtrl.main->setState (ctrlState.p); }
    comp.start (nextComp);

    const auto views = ctrl->views;
    for (auto* v : views) v->close();
    {
        const std::lock_guard<std::mutex> g (comp.audioLock);
        std::swap (comp.in, nextComp);
        comp.playHeld = true;
    }
    std::swap (ctrl->in, nextCtrl);
    ctrl->in.main->setComponentHandler (ctrl->handler.p);
    for (auto* v : views) v->open (*ctrl->in.main.p);

    if (comp.processing && nextComp.audio) nextComp.audio->setProcessing (false);
    if (comp.active) nextComp.main->setActive (false);
    discard (nextComp, nextCtrl);

    if (ctrl->handler) ctrl->handler->restartComponent (Vst::kParamValuesChanged | Vst::kParamTitlesChanged);
    return true;
}

void switchTo (const fs::path& file, int& swapped, int& failed)
{
    swapped = failed = 0;
    auto& s = shell();
    const Guard g (s.lock);
    FirstTry t (file);
    Core next;
    if (t.crashedBefore || ! loadCore (file, next)) { failed = (int) s.components.size(); return; }
    if (s.factoryContext) if (auto f3 = Ref<IPluginFactory3>::query (next.factory.p, IPluginFactory3_iid)) f3->setHostContext (s.factoryContext.p);

    for (auto* c : std::vector<ComponentProxy*> (s.components)) ++(exchange (*c, *next.factory.p) ? swapped : failed);
    if (swapped > 0 || failed == 0) { s.core = next; t.finished (true); }        // for the instances to come
}

void reloadRequest (const char* path, int* swapped, int* failed) { int a = 0, b = 0; switchTo (fs::u8path (path), a, b); if (swapped) *swapped = a; if (failed) *failed = b; }

// ---------------------------------------------------------------------------
class Factory final : public IPluginFactory3
{
public:
    uint32 PLUGIN_API addRef() override  { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        const bool known = same (iid, FUnknown_iid) || same (iid, IPluginFactory_iid) || same (iid, IPluginFactory2_iid) || same (iid, IPluginFactory3_iid);
        *obj = known ? static_cast<IPluginFactory3*> (this) : nullptr;
        return known ? kResultOk : kNoInterface;
    }
    tresult PLUGIN_API getFactoryInfo (PFactoryInfo* i) override { return now()->getFactoryInfo (i); }
    int32 PLUGIN_API countClasses() override                     { return now()->countClasses(); }
    tresult PLUGIN_API getClassInfo (int32 n, PClassInfo* i) override { return now()->getClassInfo (n, i); }
    tresult PLUGIN_API getClassInfo2 (int32 n, PClassInfo2* i) override
    {
        auto f = Ref<IPluginFactory2>::query (now().p, IPluginFactory2_iid);
        return f ? f->getClassInfo2 (n, i) : kNotImplemented;
    }
    tresult PLUGIN_API getClassInfoUnicode (int32 n, PClassInfoW* i) override
    {
        auto f = Ref<IPluginFactory3>::query (now().p, IPluginFactory3_iid);
        return f ? f->getClassInfoUnicode (n, i) : kNotImplemented;
    }
    tresult PLUGIN_API setHostContext (FUnknown* c) override
    {
        { const Guard g (shell().lock); shell().factoryContext = Ref<FUnknown>::share (c); }
        auto f = Ref<IPluginFactory3>::query (now().p, IPluginFactory3_iid);
        return f ? f->setHostContext (c) : kNotImplemented;
    }
    tresult PLUGIN_API createInstance (FIDString cid, FIDString iid, void** obj) override
    {
        *obj = nullptr;
        const Guard g (shell().lock);
        auto made = create<FUnknown> (*now().p, cid, FUnknown_iid);
        if (! made) return now()->createInstance (cid, iid, obj);
        Ref<FUnknown> proxy;
        if (auto c = Ref<Vst::IComponent>::query (made.p, Vst::IComponent_iid))
            proxy = Ref<FUnknown>::adopt (static_cast<Vst::IComponent*> (new ComponentProxy (cid, c)));
        else if (auto e = Ref<Vst::IEditController>::query (made.p, Vst::IEditController_iid))
            proxy = Ref<FUnknown>::adopt (static_cast<Vst::IEditController*> (new ControllerProxy (cid, e)));
        else return made->queryInterface (iid, obj);
        return proxy->queryInterface (iid, obj);
    }
private:
    static Ref<IPluginFactory> now() { const Guard g (shell().lock); return shell().core.factory; }
};
} // namespace

// ---------------------------------------------------------------------------
#ifdef _WIN32
 #define HR_EXPORT extern "C" __declspec (dllexport)
 HR_EXPORT bool InitDll() { return true; }
 HR_EXPORT bool ExitDll() { return true; }
#else
 #define HR_EXPORT extern "C" __attribute__ ((visibility ("default")))
 HR_EXPORT bool ModuleEntry (void*) { return true; }
 HR_EXPORT bool ModuleExit()        { return true; }
#endif

HR_EXPORT IPluginFactory* PLUGIN_API GetPluginFactory()
{
    static auto* f = new Factory;
    return shell().ensureLoaded() ? f : nullptr;
}

// message thread only
HR_EXPORT void HotReload_switch (const char* pathUtf8, int* swapped, int* failed) { reloadRequest (pathUtf8, swapped, failed); }
