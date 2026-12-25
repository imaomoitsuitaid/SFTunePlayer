#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

class SFTunePlayerProcessor;

// Tells which project of the host an instance belongs to. Only REAPER can say (it may have several open in tabs);
// in other hosts the answer is nullptr for every instance, i.e. they all count as one project.
class HostProject : public juce::VST3ClientExtensions
{
public:
    ~HostProject() override;
    void setIHostApplication (Steinberg::FUnknown*) override;
    void* get() const;

private:
    void* reaper = nullptr;
};

// Every instance in this process; used to move A4 in all linked ones together. Message thread only.
struct InstanceList
{
    std::vector<SFTunePlayerProcessor*> all;
    bool updating = false;
};
