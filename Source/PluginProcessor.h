#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthEngine.h"
#include "GlobalSettings.h"
#include <functional>

// Runs only the most recently posted job (older pending jobs are dropped).
class LatestJobThread : private juce::Thread
{
public:
    explicit LatestJobThread (const juce::String& name) : juce::Thread (name) {}
    ~LatestJobThread() override { signalThreadShouldExit(); notify(); stopThread (10000); }
    void post (std::function<void()> job)
    {
        { const juce::ScopedLock sl (lock); pending = std::move (job); }
        if (! isThreadRunning()) startThread();
        notify();
    }
private:
    void run() override
    {
        while (! threadShouldExit())
        {
            std::function<void()> job;
            { const juce::ScopedLock sl (lock); std::swap (job, pending); }
            if (job) job(); else wait (-1);
        }
    }
    juce::CriticalSection lock;
    std::function<void()> pending;
};

class SFTunePlayerProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    SFTunePlayerProcessor();
    ~SFTunePlayerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- called from the editor (message thread) ----
    bool loadSoundFile (const juce::File& f, juce::String& message);      // synchronous
    void loadSoundFileAsync (const juce::File& f, int preset = 0, bool preview = false,
                             const juce::String& presetLabel = {});   // background; result via getStatus()
    void previewSound();                                                   // plays a short note (C4) when enabled

    // ---- quick presets (8 one-tap slots, shared across projects) ----
    void saveQuickPreset (int slot);
    void recallQuickPreset (int slot);
    juce::String describeCurrentSound() const;
    juce::SharedResourcePointer<GlobalSettings> settings;
    bool isLoading() const { return loading.load(); }
    juce::File getSoundFile() const { return soundFile; }
    juce::File getLoadingFile() const { return loadingFile; }
    juce::String getLoadingPresetLabel() const { return loadingPresetLabel; }
    const juce::String& getStatus() const { return status; }
    bool statusIsError() const { return statusError; }

    // ---- library browser ----
    void setBrowseFolder (const juce::File& folder);
    void rescanBrowseFolder() { setBrowseFolder (browseFolder); }
    juce::File getBrowseFolder() const { return browseFolder; }
    const juce::Array<juce::File>& getLibraryFiles() const { return libraryFiles; }
    bool isScanning() const { return scanning; }

    // every preset of every SF2 in the folder; filled in the background after the file list
    struct LibraryPreset { int file; juce::String label, searchText; };   // file: index into getLibraryFiles(); searchText: lower-case name
    const std::vector<LibraryPreset>& getLibraryPresets() const { return libraryPresets; }
    bool isIndexingPresets() const { return indexing; }
    std::atomic<int> libraryIndexCounter { 0 };   // bumps when getLibraryPresets() changes
    bool loadTuningFile (const juce::File& f, juce::String& message);
    void resetTuning();
    void selectPreset (int index);

    juce::StringArray getPresetNames() const;
    int getPresetIndex() const { return presetIndex.load(); }
    juce::String getSoundFileName() const { return soundFile.getFileName(); }
    juce::String getTuningName() const;
    bool tuningUsesBaseNote() const { return tuningKind == TuningKind::scala; }
    double getKeyFrequency (int key) const;     // from the tuning, without the octave setting
    int getOctave() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    std::atomic<int> uiChangeCounter { 0 };   // bumps when bank/preset/tuning changes

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void rebuildScalaTuning();
    void pushTuning (const TuningTable& t);
    EngineParams readParams() const;

    juce::CriticalSection engineLock;   // audio thread only ever try-locks
    SynthEngine engine;

    std::shared_ptr<SoundBank> bank;    // also owned by engine
    juce::File soundFile, tuningFile, kbmFile;  // kbmFile: explicitly loaded .kbm
    std::atomic<int> presetIndex { 0 };

    enum class TuningKind { equal, scala, tun } tuningKind = TuningKind::equal;
    ScalaScale scala;
    KeyboardMapping scalaKbm;
    bool scalaHasKbm = false;
    TuningTable tuning = TuningTable::equalTemperament();
    int lastBaseNote = -1; double lastBaseFreq = -1.0;

    void installBank (std::shared_ptr<SoundBank> newBank, const juce::File& f, int preset, const juce::String& warnings);
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    int previewNoteOn = -1;
    void applyState (const juce::ValueTree& state, bool syncLoad, bool preview);
    std::atomic<bool> loading { false };
    std::atomic<int>  loadRequestId { 0 };
    juce::File loadingFile;
    juce::String loadingPresetLabel;
    juce::String status { "Choose a folder or open an SF2 / SFZ file" };
    bool statusError = false;

    juce::File browseFolder;
    juce::Array<juce::File> libraryFiles;
    std::vector<LibraryPreset> libraryPresets;
    bool scanning = false, indexing = false;
    std::atomic<int> scanRequestId { 0 };

    // declared last: destroyed first, so no job runs while members are torn down
    LatestJobThread loader { "SFTunePlayer loader" }, scanner { "SFTunePlayer scanner" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SFTunePlayerProcessor)
};
