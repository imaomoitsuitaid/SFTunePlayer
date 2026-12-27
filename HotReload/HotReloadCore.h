#pragma once
#include <juce_events/juce_events.h>
#include <functional>

// The core's side of HotReload: put this and HotReloadCore.cpp into the JUCE plug-in.
namespace HotReloadCore
{
    int  shellAbi();                                        // 0 = not running inside a shell (e.g. the standalone app)
    juce::File downloadFolder (const juce::String& product);  // where the shell looks for downloaded cores
    juce::String coreFileName (const juce::String& version);

    // Message thread, and not from inside a callback of the editor or processor (use MessageManager::callAsync):
    // both are gone when this returns true. 'beforeSwitch' is called first; write unsaved settings there, the new core
    // reads them from disk.
    bool switchTo (const juce::File& core);
    extern std::function<void()> beforeSwitch;
}
