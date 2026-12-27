#include "HotReloadCore.h"
#include "HotReload.h"

namespace
{
    const HotReloadShell* shell = nullptr;
}

#if JUCE_WINDOWS
 #define HR_CORE_EXPORT extern "C" __declspec (dllexport)
#else
 #define HR_CORE_EXPORT extern "C" __attribute__ ((visibility ("default"), used))
#endif

HR_CORE_EXPORT void HotReload_connect (const HotReloadShell* s)
{
    shell = s;
    // The exchange runs inside a message of this core and deletes its last instance. JUCE would then delete the message
    // manager that is still delivering that message, so keep it for as long as the process lives.
    static auto* pinned = new juce::ScopedJuceInitialiser_GUI();
    juce::ignoreUnused (pinned);
}

std::function<void()> HotReloadCore::beforeSwitch;

int HotReloadCore::shellAbi() { return shell != nullptr ? shell->abi : 0; }

juce::File HotReloadCore::downloadFolder (const juce::String& product)
{
    if (const auto test = juce::SystemStats::getEnvironmentVariable ("HOTRELOAD_CORES", {}); test.isNotEmpty()) return juce::File (test);
   #if JUCE_WINDOWS
    const auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #else
    const auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share");
   #endif
    return base.getChildFile (product).getChildFile ("cores");
}

juce::String HotReloadCore::coreFileName (const juce::String& version)
{
   #if JUCE_WINDOWS
    return "core-" + version + ".dll";
   #else
    return "core-" + version + ".so";
   #endif
}

bool HotReloadCore::switchTo (const juce::File& core)
{
    if (shell == nullptr) return false;
    if (beforeSwitch) beforeSwitch();
    int swapped = 0, failed = 0;
    shell->reload (core.getFullPathName().toRawUTF8(), &swapped, &failed);
    return swapped > 0 && failed == 0;
}
