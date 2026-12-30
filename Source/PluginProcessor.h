#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Arpeggiator.h"
#include "SynthEngine.h"
#include "GlobalSettings.h"
#include "TuningLink.h"
#include "../HotReload/HotReloadCore.h"
#include <functional>
#include <map>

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

class SFTunePlayerProcessor : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorParameter::Listener
{
public:
    SFTunePlayerProcessor();
    ~SFTunePlayerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { stopRequested = true; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void stopAllNotes() { stopRequested = true; }       // any thread; keys that are held have to be pressed again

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

    // ---- layers: up to 4 sounds played together ----
    // The library, the PRESETS list, all knobs and the single-sound presets work on the active layer.
    // Every layer has its own gain, bend range and octave; tuning, envelope and play mode / portamento are shared.
    static constexpr int maxLayers = 4;
    int  getNumLayers() const { return numLayers; }
    int  getActiveLayer() const { return activeLayer; }
    void addLayer();                       // starts without a sound, with the current knob values, and becomes active
    void removeLayer (int index);          // the last remaining layer cannot be removed
    void setActiveLayer (int index);
    bool isLayerMuted (int index) const { return layers[(size_t) index]->muted.load(); }
    void setLayerMuted (int index, bool muted) { layers[(size_t) index]->muted = muted; ++uiChangeCounter; }
    juce::String describeLayer (int index) const;       // short name, empty without a sound
    juce::File getLayerFile (int index) const { return layers[(size_t) index]->soundFile; }
    int getLayerPresetIndex (int index) const { return layers[(size_t) index]->presetIndex.load(); }
    bool isAnyLayerLoading() const;

    // ---- undo / redo ----
    // Call before anything the user does. Moving a knob is noticed by itself; host automation is not a step.
    void addUndoStep();
    void changeSettings (const std::function<void()>& change);     // a step that changes presets, stars... in GlobalSettings
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { stepHistory (undoStack, redoStack, "Undo"); }
    void redo() { stepHistory (redoStack, undoStack, "Redo"); }

    // ---- the user's own presets (shared across projects); see GlobalSettings for the two kinds ----
    void saveQuickPreset (int slot);
    void recallQuickPreset (int slot);
    juce::String describeCurrentSound() const;
    juce::String describeAllLayers() const;
    juce::SharedResourcePointer<GlobalSettings> settings;
    bool isLoading() const { return cur().loading; }
    juce::File getSoundFile() const { return cur().soundFile; }
    juce::File getLoadingFile() const { return cur().loadingFile; }
    juce::String getLoadingPresetLabel() const { return cur().loadingPresetLabel; }
    const juce::String& getStatus() const { return status; }
    bool statusIsError() const { return statusError; }

    // ---- library browser ----
    void chooseBrowseFolder (const juce::File& folder) { settings->setLibraryFolder (folder); setBrowseFolder (folder); }   // the user's choice: remembered everywhere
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
    int getPresetIndex() const { return cur().presetIndex.load(); }
    juce::String getSoundFileName() const { return cur().soundFile.getFileName(); }
    juce::String getTuningName() const;
    juce::File getTuningFile() const { return tuningKind == TuningKind::equal ? juce::File() : tuningFile; }
    // Instances of one project with the tuning lock on always have the same tuning, base key and base frequency.
    // While it is on, presets leave the tuning alone.
    void setTuningLink (bool on);               // on: gives this one's tuning to every instance of the project; off: only this one
    bool isTuningLinked() const { return tuningLinked; }
    void addTuningStep();                       // instead of addUndoStep() before changing the tuning
    bool tuningUsesBaseNote() const { return tuningKind == TuningKind::scala; }
    double getKeyFrequency (int key) const;     // from the tuning, without the octave setting
    int getOctave() const;
    int getTranspose() const;                   // semitones

    // ---- A4, detune and transpose (kept with the project; presets neither store nor change them) ----
    // Instances of one project with the A4 lock on always have the same A4.
    void setA4Link (bool on);                   // on: locks every instance of the project to this one's A4; off: only this one
    bool isA4Linked() const { return apvts.getRawParameterValue ("a4Link")->load() > 0.5f; }
    double getPitchOffset() const;              // of both together, in semitones
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostProject; }
    std::function<void*()> findProject = [this] { return hostProject.get(); };      // replaced in tests
    ArpParams readArpParams() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    std::atomic<int> uiChangeCounter { 0 };   // bumps when bank/preset/tuning changes

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void rebuildScalaTuning();
    void pushTuning (const TuningTable& t);
    EngineParams readParams() const;

    Arpeggiator arp;                    // audio thread only
    bool wasPlaying = false, stopNotes = false;     // audio thread only
    std::atomic<bool> stopRequested { false };
    std::atomic<int> arpOctaveKeys { 12 };
    HostProject hostProject;
    juce::SharedResourcePointer<InstanceList> instances;
    std::vector<SFTunePlayerProcessor*> linkedInstances();      // the others in this project with the lock on
    void setParameter (const juce::String& id, float value);
    float getA4() const;
    void shareA4();
    void joinLinkedInstances();
    bool movingA4 = false;                                      // the knob is being held
    std::atomic<bool> a4Moved { false }, applyingState { false };
    bool settled = false;                                       // had its first state, or is a fresh instance that has looked for others
    int a4Index = -1;
    bool tuningLinked = false, tuningMoved = false, quietTuning = false;    // quiet: a state is being applied or received
    int baseNoteIndex = -1, baseFreqIndex = -1;
    std::vector<SFTunePlayerProcessor*> tuningLinkedInstances();
    void tuningChanged();
    void shareTuning();
    void copyTuningFrom (const SFTunePlayerProcessor&);
    bool joinTuning();

    juce::CriticalSection engineLock;   // audio thread only ever try-locks

    struct Layer
    {
        SynthEngine engine;
        std::shared_ptr<SoundBank> bank;    // also owned by engine
        juce::File soundFile;
        std::atomic<int> presetIndex { 0 };
        std::atomic<bool> muted { false };

        // knob values while the layer is not the active one (the active layer uses the live parameters)
        std::map<juce::String, float> values;
        EngineParams params;                // the same for the audio thread; guarded by engineLock

        bool loading = false;               // message thread
        juce::File loadingFile;
        juce::String loadingPresetLabel;
        std::atomic<int> loadRequestId { 0 };
        LatestJobThread loader { "SFTunePlayer loader" };   // last member: stops before the rest goes away
    };
    std::array<std::unique_ptr<Layer>, maxLayers> layers;   // order, numLayers and audioActive: guarded by engineLock
    int numLayers = 1, activeLayer = 0;
    int audioActive = 0;                    // layer driven by the live parameters; -1 while switching
    juce::AudioBuffer<float> mixBuffer;
    juce::MidiBuffer delayedMidi;           // audio thread: events of blocks skipped because engineLock was taken
    Layer& cur() const { return *layers[(size_t) activeLayer]; }

    std::map<juce::String, float> liveValues() const;
    void setLiveValues (const std::map<juce::String, float>&);
    EngineParams makeParams (const std::map<juce::String, float>&) const;
    void setAudioActive (int index) { const juce::ScopedLock sl (engineLock); audioActive = index; }
    void clearLayer (Layer&);
    std::shared_ptr<SoundBank> findLoadedBank (const juce::File&, const Layer& except) const;
    void loadIntoLayer (Layer&, const juce::File&, int preset, bool preview, const juce::String& presetLabel);
    bool restoreLayerSound (Layer&, const juce::ValueTree& source, bool syncLoad, bool preview);
    void selectLayerPreset (Layer&, int index);
    void previewWhenLoaded();
    juce::ValueTree createState (bool withLayers);

    juce::File tuningFile, kbmFile;  // kbmFile: explicitly loaded .kbm

    enum class TuningKind { equal, scala, tun } tuningKind = TuningKind::equal;
    ScalaScale scala;
    KeyboardMapping scalaKbm;
    bool scalaHasKbm = false;
    TuningTable tuning = TuningTable::equalTemperament();
    int lastBaseNote = -1; double lastBaseFreq = -1.0;

    void installBank (Layer&, std::shared_ptr<SoundBank> newBank, const juce::File& f, int preset, const juce::String& warnings);
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<int> previewNoteOn { -1 };
    int previewCount = 0;
    bool previewPending = false;
    void applyState (const juce::ValueTree& state, bool syncLoad, bool preview, bool clearEmptyLayers = false, bool keepTuning = false);

    struct Step
    {
        juce::String state;                             // to go back to
        std::vector<GlobalSettings::Change> settings;   // to put back
        bool movesA4 = false;                           // A4 is shared with other instances: only its own steps bring it back
        bool movesTuning = false;                       // the same for a locked tuning
    };
    void pushUndoStep (Step);
    void stepHistory (std::vector<Step>& from, std::vector<Step>& to, const char* name);
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int index, bool starting) override;
    std::vector<Step> undoStack, redoStack;
    int lastGestureParam = -1;
    juce::uint32 lastGestureTime = 0;
    juce::String status { "Choose a folder or open an SF2 / SFZ file" };
    bool statusError = false;

    juce::File browseFolder;
    juce::Array<juce::File> libraryFiles;
    std::vector<LibraryPreset> libraryPresets;
    bool scanning = false, indexing = false;
    std::atomic<int> scanRequestId { 0 };

    // declared last: destroyed first, so no job runs while members are torn down
    LatestJobThread scanner { "SFTunePlayer scanner" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SFTunePlayerProcessor)
};
