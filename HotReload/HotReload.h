#pragma once

// What the shell (the .vst3 the DAW loads) and the core (the real plug-in) tell each other. See Shell.cpp.
// Raise HOTRELOAD_ABI only when an old shell can no longer run a new core: that update needs a restart of the DAW.
#define HOTRELOAD_ABI 1

struct HotReloadShell
{
    int abi;
    // Exchanges the core of all instances for the given file. Message thread only. The caller's own objects (processor,
    // editor) are gone when it returns; its code stays loaded.
    void (*reload) (const char* pathUtf8, int* swapped, int* failed);
};

using HotReloadConnect = void (*) (const HotReloadShell*);      // exported by the core as "HotReload_connect"
