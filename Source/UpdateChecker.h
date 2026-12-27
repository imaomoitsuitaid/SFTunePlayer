#pragma once
#include <juce_events/juce_events.h>
#include <functional>

// ============================================================================
//  Checks GitHub Releases for a newer version and either exchanges the plug-in in
//  the running DAW or (on Windows) downloads and launches the installer. One instance per process (use SharedResourcePointer),
//  so several plugin instances in a DAW only check once.
// ============================================================================

struct ReleaseInfo
{
    juce::String version;        // e.g. "1.0.3" (without leading 'v')
    juce::String pageUrl;        // release page
    juce::String installerUrl;   // direct link to *Setup*.exe asset (may be empty)
    juce::String coreUrl;        // the plug-in alone, for an exchange without restarting the DAW (see HotReload/Shell.cpp); may be empty
    juce::String coreSha256;     // lower-case hex, may be empty
    juce::int64  coreSize = 0;
    juce::String notes;          // release body (first lines)
};

namespace UpdateUtils
{
    // true if a > b, comparing dotted numeric versions ("v1.2.10" > "1.2.9")
    bool isNewer (const juce::String& a, const juce::String& b);
    // Parses the JSON of GET /repos/{owner}/{repo}/releases/latest
    // coreAsset: name of the file for this system and shell, see coreAssetName()
    bool parseLatestRelease (const juce::String& json, ReleaseInfo& out, const juce::String& coreAsset = {});
    juce::String coreAssetName (int shellAbi);
}

class UpdateChecker : private juce::Thread
{
public:
    enum class State { idle, checking, upToDate, updateAvailable, downloading, launched, failed, disabled };

    UpdateChecker();
    ~UpdateChecker() override;

    void checkNow();                       // safe to call repeatedly; runs in background
    void downloadAndInstall();             // inside the shell: exchange the plug-in at once; else on Windows: download the installer & run it; others: open the release page

    State getState() const;
    juce::String getStatusText() const;
    ReleaseInfo getLatest() const;
    static juce::String currentVersion();
    static juce::String repository();      // "owner/repo" baked in at build time

    // Listeners are called on the message thread whenever the state changes.
    juce::ChangeBroadcaster broadcaster;

private:
    void run() override;
    void setState (State s, const juce::String& text);
    bool doCheck();
    bool doDownload();
    bool downloadCore (const ReleaseInfo&);
    bool download (const juce::String& url, const juce::File& target);
    bool coreFailed = false;               // then the next click takes the installer

    mutable juce::CriticalSection lock;
    State state = State::idle;
    juce::String statusText;
    ReleaseInfo latest;
    bool wantDownload = false;
    float progress = 0.0f;
};
