#pragma once
#include "SoundBank.h"
#include "Tuning.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

struct EngineParams
{
    bool  useFileEnvelope = false;  // true = envelope from SF2/SFZ, false = manual ADSR below
    float attack = 0.005f, decay = 0.3f, sustain = 0.8f, release = 0.3f; // seconds / 0..1
    float gainDb = 0.0f;
    float bendRangeSemis = 2.0f;
    float tuneSemis = 0.0f;         // from the A4 setting: moves everything that has a pitch
    float detuneSemis = 0.0f;
    int   transpose = 0;            // semitones; like the octave: for new notes, unpitched sounds stay
    int   octave = 0;               // transposes new notes by whole octaves (exactly 2:1 in every tuning)

    // ---- play mode / portamento ----
    int   maxPoly = 32;             // simultaneous notes; 1 = mono (legato)
    float glideTime = 0.0f;         // seconds; 0 = no portamento
    enum class GlideMode  { always, legato } glideMode = GlideMode::legato;   // legato: only while another key is held
    enum class GlideCurve { smooth, linear, exponential } glideCurve = GlideCurve::smooth;
    bool  glideTimePerOctave = false;   // false: every glide takes glideTime; true: glideTime per 12 semitones
};

class SynthEngine
{
public:
    static constexpr int maxVoices = 96;

    void prepare (double sampleRate);
    void setBank (std::shared_ptr<SoundBank> newBank, int presetIndex);
    void setPreset (int index);
    void setTuning (const TuningTable& t);
    void setParams (const EngineParams& p) { params = p; }

    void setRespondsToProgramChange (bool b) { respondsToProgramChange = b; }
    int  getPresetIndex() const { return presetIndex; }
    bool consumePresetChangedFlag() { auto f = presetChangedByMidi; presetChangedByMidi = false; return f; }
    const TuningTable& getTuning() const { return tuning; }

    void allNotesOff (bool immediate);
    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi);
    int  activeVoiceCount() const;

private:
    struct Voice
    {
        bool active = false;
        const Region* region = nullptr;
        int note = 0, velocity = 0, channel = 1;
        bool keyDown = false, sustainedByPedal = false, isReleaseTrigger = false;
        double pos = 0.0;

        // pitch in "tuned semitones" (TuningTable::semitones); glides move between two of these
        double pitch = 60.0, glideFrom = 60.0, glideTo = 60.0;
        double glideT = 1.0, glideStep = 0.0;   // progress 0..1 and per-sample increment
        bool   gliding = false;
        float gainL = 0.0f, gainR = 0.0f;
        uint64_t startOrder = 0;

        // envelope
        enum Stage { delay, attack, hold, decay, sustain, release, done } stage = done;
        float level = 0.0f, stageTime = 0.0f;
        EnvelopeSpec env;
        float releaseCoef = 0.0f, decayCoef = 0.0f;
        bool  fastRelease = false;
    };

    static constexpr double noPitch = -1000.0;
    void handleMidi (const juce::MidiMessage& m);
    void noteOn (int ch, int note, int vel);
    void noteOff (int ch, int note);
    void startVoice (const Region& r, int ch, int note, int vel, bool releaseTrig, double glideFromPitch = noPitch);
    double notePitch (int note) const { return tuning.semitones (note) + 12.0 * params.octave + params.transpose; }
    int  regionKey (int note) const;           // key used to choose samples, following the octave setting
    void startGlide (Voice& v, double fromPitch, double toPitch);
    void retargetHeldVoices (int channel, int newNote);    // mono legato: move sounding voices to a new key
    bool isHeld (const Voice& v) const { return v.active && ! v.isReleaseTrigger && v.stage != Voice::release && (v.keyDown || v.sustainedByPedal); }
    double glideShape (double t) const;
    double voiceSemis (const Voice& v) const;
    void enterRelease (Voice& v, bool fast = false);
    void renderVoice (Voice& v, float* L, float* R, int n);
    double pitchIncrement (const Voice& v) const;
    static bool loops (const Voice& v);
    float  readSample (const Voice& v, int ch, int64_t i) const;

    std::shared_ptr<SoundBank> bank;
    int presetIndex = 0;
    TuningTable tuning = TuningTable::equalTemperament();
    EngineParams params;

    double sampleRate = 44100.0;
    std::array<Voice, maxVoices> voices;
    uint64_t voiceCounter = 0;

    bool sustainPedal = false;
    float pitchBend = 0.0f;              // -1..+1
    float cc7 = 1.0f, cc11 = 1.0f;
    int bankMsb = 0, bankLsb = 0;
    bool presetChangedByMidi = false, respondsToProgramChange = true;
    std::array<int, 128> lastVelocity {};

    std::vector<std::pair<int, int>> noteStack;   // held keys (channel, note) in press order (mono / legato)
    double lastPitch = 60.0;
    bool   hasLastPitch = false;
};
