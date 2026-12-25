#include "TuningLink.h"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wnon-virtual-dtor", "-Wshadow-field-in-constructor")
#include <pluginterfaces/base/ftypes.h>
#include <pluginterfaces/base/funknown.h>

// From REAPER's SDK (reaper_vst3_interfaces.h); available from the host application in REAPER 5.02+
struct ReaperHostApplication : public Steinberg::FUnknown
{
    virtual void* PLUGIN_API getReaperApi (const char* name) = 0;
    virtual void* PLUGIN_API getReaperParent (Steinberg::uint32 which) = 0;     // 1 = track, 2 = take, 3 = project
    virtual void* PLUGIN_API reaperExtended (Steinberg::uint32 call, void*, void*, void*) = 0;
};
static const Steinberg::TUID reaperHostApplicationId = INLINE_UID (0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);
JUCE_END_IGNORE_WARNINGS_GCC_LIKE

HostProject::~HostProject() { if (reaper != nullptr) static_cast<ReaperHostApplication*> (reaper)->release(); }

void HostProject::setIHostApplication (Steinberg::FUnknown* host)
{
    void* found = nullptr;
    if (host == nullptr || host->queryInterface (reaperHostApplicationId, &found) != Steinberg::kResultOk || found == nullptr) return;
    if (reaper != nullptr) static_cast<ReaperHostApplication*> (reaper)->release();
    reaper = found;
}

void* HostProject::get() const { return reaper != nullptr ? static_cast<ReaperHostApplication*> (reaper)->getReaperParent (3) : nullptr; }
