// Exchanges the plug-in inside the shell while it plays, the way "Update now" does in a DAW.
//   HotReloadTest <bundle.vst3> <other core> <assets dir> [plain .vst3 of an older release] [screenshot.png]
//   HotReloadTest --update <bundle.vst3> <assets dir> [screenshot.png]
//       clicks "Update now" in the open editor; SFTP_RELEASE_API must point to a release with a newer core
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
#endif

static int failures = 0;
static void ok (bool good, const juce::String& what) { std::printf ("%s %s\n", good ? "[OK]  " : "[FAIL]", what.toRawUTF8()); std::fflush (stdout); if (! good) ++failures; }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static constexpr double sr = 48000.0;
static constexpr int block = 256;
using Plugin = std::unique_ptr<juce::AudioPluginInstance>;

static Plugin load (const juce::String& path, juce::PluginDescription* out = nullptr)
{
    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> found;
    vst3.findAllTypesForFile (found, path);
    if (found.isEmpty()) return {};
    if (out != nullptr) *out = *found[0];
    juce::String err;
    auto p = vst3.createInstanceFromDescription (*found[0], sr, block, err);
    if (p != nullptr) { p->setPlayConfigDetails (0, 2, sr, block); p->prepareToPlay (sr, block); }
    return p;
}

static juce::MemoryBlock getState (juce::AudioProcessor& p) { juce::MemoryBlock m; p.getStateInformation (m); return m; }

// the plug-in's own XML inside the host's wrapper
static std::unique_ptr<juce::XmlElement> pluginXml (const juce::MemoryBlock& m)
{
    if (auto w = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()))
        if (auto* c = w->getChildByName ("IComponent"))
        {
            juce::MemoryBlock inner; inner.fromBase64Encoding (c->getAllSubText());
            return juce::AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
        }
    return {};
}
static juce::String xmlText (const juce::MemoryBlock& m)
{
    auto x = pluginXml (m);
    if (x == nullptr) return {};
    juce::StringArray lines;                    // the order of the parameters does not matter
    for (auto* c : x->getChildIterator()) lines.add (c->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
    lines.sort (false);
    return x->getStringAttribute ("soundFile") + "|" + x->getStringAttribute ("tuningFile") + "|" + lines.joinIntoString ("\n");
}

static juce::MemoryBlock makeState (const juce::File& assets, std::initializer_list<std::pair<const char*, double>> values, const char* tuning = nullptr)
{
    juce::XmlElement xml ("PARAMS");
    xml.setAttribute ("soundFile", assets.getChildFile ("sine.sf2").getFullPathName());
    xml.setAttribute ("preset", 0);
    if (tuning != nullptr) xml.setAttribute ("tuningFile", assets.getChildFile (tuning).getFullPathName());
    for (auto [id, v] : values) { auto* c = xml.createNewChildElement ("PARAM"); c->setAttribute ("id", id); c->setAttribute ("value", v); }
    juce::MemoryBlock raw; juce::AudioProcessor::copyXmlToBinary (xml, raw);
    juce::XmlElement wrapper ("VST3PluginState");
    wrapper.createNewChildElement ("IComponent")->addTextElement (raw.toBase64Encoding());
    juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (wrapper, m);
    return m;
}

static juce::String id (juce::AudioProcessorParameter* p) { auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); return h != nullptr ? h->getParameterID() : juce::String(); }
static juce::AudioProcessorParameter* param (juce::AudioProcessor& p, const char* name)
{
    for (auto* x : p.getParameters()) if (x->getName (100) == name) return x;
    return nullptr;
}
static juce::StringArray describe (juce::AudioProcessor& p, bool values)
{
    juce::StringArray s;
    for (auto* x : p.getParameters()) s.add (id (x) + " " + x->getName (100) + (values ? " = " + juce::String (x->getValue(), 5) + " / " + x->getCurrentValueAsText() : juce::String()));
    return s;
}

// A stand-in for the DAW's audio thread: a note every quarter of a second in every plug-in, in real time.
struct Player
{
    explicit Player (std::vector<juce::AudioPluginInstance*> p) : plugins (std::move (p)), last (plugins.size())
    {
        for (auto& l : last) l.assign ((size_t) sr, 0.0f);
        thread = std::thread ([this] { run(); });
    }
    ~Player() { stop(); }
    void stop() { quit = true; if (thread.joinable()) thread.join(); }
    void run()
    {
        juce::AudioBuffer<float> buf (2, block);
        const int every = (int) (sr / 4 / block);
        auto next = std::chrono::steady_clock::now();
        for (int n = 0; ! quit || n % every != 0; ++n)          // ends just before a new note, where frequency() measures
        {
            for (size_t i = 0; i < plugins.size(); ++i)
            {
                juce::MidiBuffer m;
                if (n % every == 0) { m.addEvent (juce::MidiMessage::noteOff (1, 69), 0); m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 1); }
                buf.clear();
                plugins[i]->processBlock (buf, m);
                const float peak = buf.getMagnitude (0, block);
                if (! (peak < 4.0f)) broken = true;
                if (i == 0) { if (peak < 1.0e-4f) longestGap = juce::jmax (longestGap.load(), ++gap); else gap = 0; }
                auto& l = last[i];
                std::move (l.begin() + block, l.end(), l.begin());
                std::copy_n (buf.getReadPointer (0), block, l.end() - block);
            }
            next += std::chrono::microseconds ((int) (1.0e6 * block / sr));
            std::this_thread::sleep_until (next);
        }
    }
    double frequency (size_t i)                             // of the last tenth of a second; call after stop()
    {
        auto& l = last[i]; double first = -1, end = -1; int n = 0;
        for (size_t k = l.size() - (size_t) (0.1 * sr); k < l.size(); ++k)
            if (l[k - 1] < 0 && l[k] >= 0) { const double t = (double) k - 1 + l[k - 1] / (l[k - 1] - l[k]); if (first < 0) first = t; else ++n; end = t; }
        return n > 0 ? n * sr / (end - first) : 0;
    }
    std::vector<juce::AudioPluginInstance*> plugins;
    std::vector<std::vector<float>> last;
    std::atomic<bool> quit { false }, broken { false };
    std::atomic<int> longestGap { 0 };
    int gap = 0;
    std::thread thread;
};

struct Window : juce::DocumentWindow
{
    Window (juce::AudioProcessor& p) : DocumentWindow ("HotReloadTest", juce::Colours::black, 0), proc (p)
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (20);
        setTopLeftPosition (10, 10);
        setVisible (true);
        setAlwaysOnTop (true);
        pump (300);                                         // X11: the window has to exist before the plug-in looks at it
        setContentOwned (p.createEditorIfNeeded(), true);
    }
    juce::Component& editor() { return *getContentComponent(); }
    juce::AudioProcessor& proc;
};

static void screenshot (Window& w, const juce::String& file)
{
    if (file.isEmpty()) return;
    juce::Image img;
   #if JUCE_WINDOWS
    img = juce::createSnapshotOfNativeWindow (w.getWindowHandle());
   #else
    juce::ignoreUnused (w);
    juce::ChildProcess c;                                   // the editor is a foreign window: only the X server can show it
    if (c.start (juce::StringArray { "import", "-window", "root", file })) c.waitForProcessToFinish (10000);
    return;
   #endif
    juce::File f (file); f.deleteFile();
    juce::FileOutputStream os (f);
    if (img.isValid()) juce::PNGImageFormat().writeImageToStream (img, os);
}

static int runUpdate (int argc, char** argv)
{
    auto p = load (argv[2]);
    ok (p != nullptr, "loaded");
    if (p == nullptr) return 1;
    const juce::File assets (argv[3]), cores (juce::SystemStats::getEnvironmentVariable ("HOTRELOAD_CORES", {}));
    auto s = makeState (assets, { { "attack", 0.001 }, { "sustain", 1.0 }, { "detune", 25 } });
    p->setStateInformation (s.getData(), (int) s.getSize());
    Window w (*p);
    pump (3000);                                            // the check for updates runs when the editor opens
    Player play ({ p.get() });
    pump (500);

    auto pos = w.editor().localPointToGlobal (juce::Point<int> (w.editor().getWidth() - 67, 22));
   #if JUCE_WINDOWS
    SetCursorPos (pos.x, pos.y); pump (200);
    mouse_event (MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0); pump (100); mouse_event (MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
   #else
    juce::ChildProcess c; c.start (juce::StringArray { "python3", juce::SystemStats::getEnvironmentVariable ("CLICKER", {}), juce::String (pos.x), juce::String (pos.y) });
   #endif
    auto switched = [&] { return cores.findChildFiles (juce::File::findFiles, false, "*.ok").size() > 0; };
    for (int i = 0; i < 100 && ! switched(); ++i) pump (100);
    ok (switched(), "Update now: downloaded and exchanged");
    pump (2500);
    if (argc > 4) screenshot (w, argv[4]);
    play.stop();
    ok (! play.broken && play.longestGap <= 3, "sound went on, longest gap " + juce::String (play.longestGap.load() * 1000.0 * block / sr, 1) + " ms");
    ok (std::abs (1200 * std::log2 (play.frequency (0) / 440.0) - 25) < 1, "same settings afterwards");
    return failures;
}

int main (int argc, char** argv)
{
    if (argc < 4) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    juce::SystemStats::setApplicationCrashHandler ([] (void*) { std::printf ("CRASH\n%s\n", juce::SystemStats::getStackBacktrace().toRawUTF8()); std::fflush (stdout); });
    if (juce::String (argv[1]) == "--update") return runUpdate (argc, argv);

    const juce::File bundle (argv[1]), other (argv[2]), assets (argv[3]);
    juce::PluginDescription desc;
    auto a = load (argv[1], &desc), b = load (argv[1]), c = load (argv[1]);
    ok (a != nullptr && b != nullptr && c != nullptr, "three instances: " + desc.name + " " + desc.version);
    if (failures > 0) return 1;

    juce::File binary;
    for (auto& f : bundle.findChildFiles (juce::File::findFiles, true)) if (! f.getFileName().startsWith ("core-") && f.getParentDirectory().getFileName().startsWith ("x86_64")) binary = f;
    juce::DynamicLibrary lib; lib.open (binary.getFullPathName());
    auto change = (void (*) (const char*, int*, int*)) lib.getFunction ("HotReload_switch");
    ok (change != nullptr, "shell found: " + binary.getFileName());
    if (change == nullptr) return 1;
    auto exchange = [&] (const juce::File& f) { int good = 0, bad = 0; change (f.getFullPathName().toRawUTF8(), &good, &bad); return std::make_pair (good, bad); };

    auto sa = makeState (assets, { { "attack", 0.001 }, { "sustain", 1.0 }, { "a4", 442 }, { "a4Link", 1 }, { "detune", 10 }, { "voices", 7 }, { "gain", -3 } });
    auto sb = makeState (assets, { { "attack", 0.001 }, { "sustain", 1.0 }, { "a4", 442 }, { "a4Link", 1 }, { "transpose", 3 } });
    auto sc = makeState (assets, { { "attack", 0.001 }, { "sustain", 1.0 }, { "baseNote", 60 }, { "baseFreq", 261.6255653 } }, "19edo.scl");
    a->setStateInformation (sa.getData(), (int) sa.getSize());
    b->setStateInformation (sb.getData(), (int) sb.getSize());
    c->setStateInformation (sc.getData(), (int) sc.getSize());
    pump (300);

    // ---- an older release, without the shell, against this one ----
    if (argc > 4 && juce::String (argv[4]).isNotEmpty())
    {
        juce::PluginDescription oldDesc;
        auto old = load (argv[4], &oldDesc);
        ok (old != nullptr && oldDesc.uniqueId == desc.uniqueId && oldDesc.deprecatedUid == desc.deprecatedUid && oldDesc.name == desc.name, "the DAW sees the same plug-in as before");
        if (old != nullptr)
        {
            const auto x = describe (*old, false), y = describe (*a, false);
            bool prefix = x.size() <= y.size();
            for (int i = 0; prefix && i < x.size(); ++i) prefix = x[i] == y[i];
            ok (prefix && x.size() > 20, "same parameter IDs in the same order (" + juce::String (x.size()) + "), so automation fits");
            old->setStateInformation (sa.getData(), (int) sa.getSize());
            if (auto* p = param (*old, "Glide Time")) p->setValueNotifyingHost (0.3f);
            pump (300);
            const auto saved = getState (*old);
            auto fresh = load (argv[1]);
            fresh->setStateInformation (saved.getData(), (int) saved.getSize());
            pump (300);
            ok (xmlText (saved).isNotEmpty() && xmlText (getState (*fresh)) == xmlText (saved) && describe (*fresh, true) == describe (*old, true), "a project saved with it opens with the same settings");
        }
    }

    juce::AudioPluginInstance* all[] { a.get(), b.get(), c.get() };
    auto a4Follows = [&] (float value)
    {
        juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer none;
        param (*a, "A4 Frequency")->setValueNotifyingHost (value);
        for (int i = 0; i < 6; ++i) { std::thread ([&] { for (auto* p : all) p->processBlock (buf, none); }).join(); pump (150); }
        std::printf ("         A4: %s / %s\n", param (*a, "A4 Frequency")->getCurrentValueAsText().toRawUTF8(), param (*b, "A4 Frequency")->getCurrentValueAsText().toRawUTF8());
        return std::abs (param (*b, "A4 Frequency")->getValue() - value) < 0.01f;
    };
    const float a4 = param (*a, "A4 Frequency")->getValue();
    ok (a4Follows (0.7f) && a4Follows (a4), "A4 lock connects the players");

    // ---- one exchange, everything open and playing ----
    auto w = std::make_unique<Window> (*a);
    pump (500);
    const int width = w->editor().getWidth(), height = w->editor().getHeight();
    const juce::String before[] { xmlText (getState (*a)), xmlText (getState (*b)), xmlText (getState (*c)) };
    const juce::StringArray values[] { describe (*a, true), describe (*b, true), describe (*c, true) };
    {
        Player play ({ a.get(), b.get(), c.get() });
        pump (1000);
        ok (play.longestGap <= 2, "playing");
        const auto start = juce::Time::getMillisecondCounterHiRes();
        const auto [good, bad] = exchange (other);
        std::printf ("         took %.0f ms\n", juce::Time::getMillisecondCounterHiRes() - start);
        ok (good == 3 && bad == 0, "exchanged in " + juce::String (good) + " of 3 instances while playing");
        pump (1200);
        play.stop();
        ok (! play.broken && play.longestGap <= 3, "longest gap in the sound " + juce::String (play.longestGap.load() * 1000.0 * block / sr, 1) + " ms");
        const double want[] { 442.0 * std::exp2 (10 / 1200.0), 442.0 * std::exp2 (3 / 12.0), 261.6255653 * std::exp2 (9 / 19.0) };
        for (size_t i = 0; i < 3; ++i) ok (std::abs (1200 * std::log2 (play.frequency (i) / want[i])) < 1, "instance " + juce::String (i + 1) + " in tune: " + juce::String (play.frequency (i), 3) + " Hz");
    }
    bool same = true;
    for (int i = 0; i < 3; ++i) same = same && before[i].isNotEmpty() && xmlText (getState (*all[i])) == before[i] && describe (*all[i], true) == values[i];
    ok (same, "all settings and parameters as before");
    ok (w->editor().getWidth() == width && w->editor().getHeight() == height, "editor window kept its size");
    if (argc > 5) screenshot (*w, argv[5]);

    // ---- it goes on working ----
    ok (a4Follows (0.25f), "A4 lock still connects the players");
    auto d = load (argv[1]);
    ok (d != nullptr && d->getParameters().size() == a->getParameters().size(), "a new instance after the exchange");

    // ---- again and again, with the window open and closed ----
    const auto own = binary.getParentDirectory().findChildFiles (juce::File::findFiles, false, "core-*")[0];
    bool fine = true;
    {
        Player play ({ a.get(), b.get(), c.get(), d.get() });
        for (int i = 0; i < 20; ++i)
        {
            if (i == 10) w.reset();
            const auto [good, bad] = exchange (i % 2 == 0 ? own : other);
            fine = fine && good == 4 && bad == 0;
            pump (60);
        }
        ok (fine && ! play.broken, "20 more exchanges in a row");
    }
    ok (xmlText (getState (*c)) == before[2], "still the same settings");

    const auto junk = juce::File::createTempFile (".bin"); junk.replaceWithText ("not a plug-in");
    const auto bad = exchange (junk); junk.deleteFile(); junk.withFileExtension (".bin.trying").deleteFile();
    ok (bad.first == 0 && bad.second == 4 && xmlText (getState (*c)) == before[2], "a broken file changes nothing");
    juce::File (junk.getFullPathName() + ".trying").deleteFile();

    for (auto* p : { &a, &b, &c, &d }) { p->reset(); std::printf ("         removed\n"); std::fflush (stdout); }
    pump (200);
    std::printf ("         loading again\n"); std::fflush (stdout);
    auto e = load (argv[1]);
    ok (e != nullptr, "loads again after all were removed");
    e.reset();
    std::printf ("%s\n", failures == 0 ? "ALL HOT RELOAD TESTS PASSED" : "HOT RELOAD TESTS FAILED");
    return failures;
}
