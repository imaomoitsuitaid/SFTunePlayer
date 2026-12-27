#include "UpdateChecker.h"
#include "../HotReload/HotReloadCore.h"
#include <juce_cryptography/juce_cryptography.h>

#ifndef SFTP_GITHUB_REPO
 #define SFTP_GITHUB_REPO ""
#endif
#ifndef SFTP_VERSION_STRING
 #ifdef JucePlugin_VersionString
  #define SFTP_VERSION_STRING JucePlugin_VersionString
 #else
  #define SFTP_VERSION_STRING "0.0.0"
 #endif
#endif

// ---------------------------------------------------------------------------
bool UpdateUtils::isNewer (const juce::String& a, const juce::String& b)
{
    auto parts = [] (juce::String v)
    {
        v = v.trim().trimCharactersAtStart ("vV");
        v = v.upToFirstOccurrenceOf ("-", false, false);   // ignore "-beta" suffixes
        juce::StringArray s; s.addTokens (v, ".", "");
        std::vector<int> n;
        for (auto& p : s) n.push_back (p.getIntValue());
        while (n.size() < 3) n.push_back (0);
        return n;
    };
    const auto x = parts (a), y = parts (b);
    for (size_t i = 0; i < std::max (x.size(), y.size()); ++i)
    {
        const int xi = i < x.size() ? x[i] : 0, yi = i < y.size() ? y[i] : 0;
        if (xi != yi) return xi > yi;
    }
    return false;
}

juce::String UpdateUtils::coreAssetName (int shellAbi)
{
   #if JUCE_WINDOWS
    return "SFTunePlayer-Core" + juce::String (shellAbi) + "-win64.dll";
   #else
    return "SFTunePlayer-Core" + juce::String (shellAbi) + "-linux64.so";
   #endif
}

bool UpdateUtils::parseLatestRelease (const juce::String& json, ReleaseInfo& out, const juce::String& coreAsset)
{
    const auto v = juce::JSON::parse (json);
    auto* obj = v.getDynamicObject();
    if (obj == nullptr || ! obj->hasProperty ("tag_name")) return false;

    out.version = obj->getProperty ("tag_name").toString().trimCharactersAtStart ("vV");
    out.pageUrl = obj->getProperty ("html_url").toString();
    out.notes   = obj->getProperty ("body").toString().substring (0, 400);
    out.installerUrl = {};
    out.coreUrl = {}; out.coreSha256 = {}; out.coreSize = 0;

    if (auto* assets = obj->getProperty ("assets").getArray())
        for (auto& a : *assets)
        {
            const auto name = a["name"].toString();
            if (out.installerUrl.isEmpty() && name.endsWithIgnoreCase (".exe") && name.containsIgnoreCase ("setup"))
                out.installerUrl = a["browser_download_url"].toString();
            if (coreAsset.isNotEmpty() && name == coreAsset)
            {
                out.coreUrl    = a["browser_download_url"].toString();
                out.coreSize   = (juce::int64) a["size"];
                out.coreSha256 = a["digest"].toString().fromFirstOccurrenceOf ("sha256:", false, true).toLowerCase();
            }
        }
    return out.version.isNotEmpty();
}

// ---------------------------------------------------------------------------
UpdateChecker::UpdateChecker() : juce::Thread ("SFTunePlayer update check")
{
    if (repository().isEmpty()) setState (State::disabled, "v" + currentVersion());
}

UpdateChecker::~UpdateChecker() { stopThread (8000); }

juce::String UpdateChecker::currentVersion() { return SFTP_VERSION_STRING; }
juce::String UpdateChecker::repository()     { return SFTP_GITHUB_REPO; }

UpdateChecker::State UpdateChecker::getState() const { const juce::ScopedLock sl (lock); return state; }
juce::String UpdateChecker::getStatusText() const    { const juce::ScopedLock sl (lock); return statusText; }
ReleaseInfo UpdateChecker::getLatest() const         { const juce::ScopedLock sl (lock); return latest; }

void UpdateChecker::setState (State s, const juce::String& text)
{
    {
        const juce::ScopedLock sl (lock);
        state = s; statusText = text;
    }
    broadcaster.sendChangeMessage();   // asynchronous -> delivered on the message thread
}

void UpdateChecker::checkNow()
{
    const auto s = getState();
    if (s == State::disabled || s == State::checking || s == State::downloading || isThreadRunning()) return;
    wantDownload = false;
    startThread();
}

void UpdateChecker::downloadAndInstall()
{
    if (getState() != State::updateAvailable || isThreadRunning()) return;
    if (getLatest().coreUrl.isNotEmpty() && ! coreFailed)
    {
        wantDownload = true;
        startThread();
        return;
    }
   #if JUCE_WINDOWS
    if (getLatest().installerUrl.isNotEmpty())
    {
        wantDownload = true;
        startThread();
        return;
    }
   #endif
    juce::URL (getLatest().pageUrl).launchInDefaultBrowser();
}

void UpdateChecker::run()
{
    if (wantDownload) doDownload();
    else              doCheck();
}

bool UpdateChecker::doCheck()
{
    setState (State::checking, "Checking for updates...");

    // (the environment variable is for the tests, which bring their own release)
    const juce::URL url (juce::SystemStats::getEnvironmentVariable ("SFTP_RELEASE_API", "https://api.github.com/repos/" + repository() + "/releases/latest"));
    int status = 0;
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                             .withConnectionTimeoutMs (6000)
                                             .withStatusCode (&status)
                                             .withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: SFTunePlayer"));
    if (stream == nullptr || status != 200)
    {
        setState (State::failed, "v" + currentVersion() + " (update check failed" + (status > 0 ? ": HTTP " + juce::String (status) : juce::String()) + ")");
        return false;
    }

    ReleaseInfo info;
    if (! UpdateUtils::parseLatestRelease (stream->readEntireStreamAsString(), info,
                                          HotReloadCore::shellAbi() > 0 ? UpdateUtils::coreAssetName (HotReloadCore::shellAbi()) : juce::String()))
    {
        setState (State::failed, "v" + currentVersion() + " (could not read release info)");
        return false;
    }

    { const juce::ScopedLock sl (lock); latest = info; }

    if (UpdateUtils::isNewer (info.version, currentVersion()))
        setState (State::updateAvailable, "Update available: v" + info.version + " (you have v" + currentVersion() + ")");
    else
        setState (State::upToDate, "v" + currentVersion() + " - up to date");
    return true;
}

bool UpdateChecker::doDownload()
{
    // The last check may be hours old (it runs once per DAW session): fetch the newest release, not the one seen then.
    if (! doCheck() || getState() != State::updateAvailable) return false;

    const auto info = getLatest();
    setState (State::downloading, "Downloading v" + info.version + "...");
    if (info.coreUrl.isNotEmpty() && ! coreFailed) return downloadCore (info);

    auto target = juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("SFTunePlayer-Setup-" + info.version + ".exe");
    if (! download (info.installerUrl, target))
    {
        if (threadShouldExit()) return false;
        setState (State::updateAvailable, "Download failed - opening the release page instead");
        juce::MessageManager::callAsync ([u = info.pageUrl] { juce::URL (u).launchInDefaultBrowser(); });
        return false;
    }

    if (target.getSize() < 100 * 1024)   // an installer is never this small: probably an error page
    {
        target.deleteFile();
        setState (State::failed, "Downloaded file looks invalid");
        return false;
    }

    // The installer closes / waits for the DAW itself (it uses the Windows Restart Manager).
    juce::MessageManager::callAsync ([target] { target.startAsProcess(); });
    setState (State::launched, "Installer started - after it finishes, restart your DAW to use the new version");
    return true;
}

bool UpdateChecker::download (const juce::String& address, const juce::File& target)
{
    target.deleteFile();
    int status = 0;
    auto in = juce::URL (address).createInputStream (
                  juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                      .withConnectionTimeoutMs (15000).withStatusCode (&status).withNumRedirectsToFollow (8)
                      .withExtraHeaders ("User-Agent: SFTunePlayer"));
    if (in == nullptr || status != 200) return false;

    juce::FileOutputStream out (target);
    if (! out.openedOk()) return false;
    juce::HeapBlock<char> buf (65536);
    bool ok = true;
    for (;;)
    {
        if (threadShouldExit()) { ok = false; break; }
        const auto n = in->read (buf.get(), 65536);
        if (n < 0) ok = false;
        if (n <= 0) break;
        if (! out.write (buf.get(), (size_t) n)) { ok = false; break; }
    }
    out.flush();
    return ok && out.getStatus().wasOk();
}

// Fetches the new plug-in into the shell's folder and has the shell exchange it in every running instance.
bool UpdateChecker::downloadCore (const ReleaseInfo& info)
{
    auto intact = [&info] (const juce::File& f)
    {
        return f.existsAsFile() && f.getSize() == info.coreSize && f.getSize() > 100 * 1024
            && (info.coreSha256.isEmpty() || juce::SHA256 (f).toHexString() == info.coreSha256);
    };
    const auto folder = HotReloadCore::downloadFolder ("SF Tune Player");
    const auto core = folder.getChildFile (HotReloadCore::coreFileName (info.version));
    folder.createDirectory();

    if (! intact (core))                    // (another DAW may have fetched it already)
    {
        const auto part = folder.getNonexistentChildFile ("download", ".part", false);
        const bool ok = download (info.coreUrl, part) && intact (part) && part.moveFileTo (core);
        if (! ok)
        {
            part.deleteFile();
            if (threadShouldExit()) return false;
            coreFailed = true;
            setState (State::updateAvailable, "Download failed - click again to use the installer");
            return false;
        }
    }

    juce::MessageManager::callAsync ([core]
    {
        juce::SharedResourcePointer<UpdateChecker> self;        // the editor and the processor are gone after a successful switch
        self->stopThread (8000);
        if (HotReloadCore::switchTo (core)) return;
        self->coreFailed = true;
        self->setState (State::updateAvailable, "Could not switch while running - click again to use the installer");
    });
    return true;
}
