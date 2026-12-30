#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace ID
{
    static const juce::String useFileEnv = "useFileEnv", attack = "attack", decay = "decay", sustain = "sustain",
                              release = "release", gain = "gain", bendRange = "bendRange",
                              baseNote = "baseNote", baseFreq = "baseFreq",
                              voices = "voices", glideTime = "glideTime", glideMode = "glideMode",
                              glideCurve = "glideCurve", glidePerOctave = "glidePerOctave", octave = "octave",
                              arpOn = "arpOn", arpMode = "arpMode", arpRate = "arpRate", arpLength = "arpLength", arpOctaves = "arpOctaves",
                              envLock = "envLock", arpLock = "arpLock", voicesLock = "voicesLock", octaveLock = "octaveLock",
                              a4 = "a4", a4Link = "a4Link", detune = "detune", transpose = "transpose";

    // Everything a layer has for itself. Shared by all layers: the tuning (baseNote, baseFreq), the envelope and
    // the play mode / portamento, so that layered sounds behave like one instrument.
    static const juce::StringArray perLayer { gain, bendRange, octave };
    // v1.7.0 / v1.7.1 stored these for every layer, too
    static const juce::StringArray onceStoredPerLayer { useFileEnv, attack, decay, sustain, release,
                                                        voices, glideTime, glideMode, glideCurve, glidePerOctave };
    // Presets leave these alone while the lock next to them (envLock, arpLock, voicesLock, octaveLock) is on.
    static const juce::StringArray envelope { useFileEnv, attack, decay, sustain, release };
    static const juce::StringArray arpeggiator { arpOn, arpMode, arpRate, arpLength, arpOctaves };
    // Belong to the project and the player, never to a preset.
    static const juce::StringArray notInPresets { a4, a4Link, detune, transpose };
    static const juce::Identifier layersTree ("LAYERS"), layerTree ("LAYER");
}

juce::AudioProcessorValueTreeState::ParameterLayout SFTunePlayerProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto timeRange = [] (float max) { NormalisableRange<float> r (0.001f, max, 0.0f); r.setSkewForCentre (0.5f); return r; };
    auto secs = AudioParameterFloatAttributes().withLabel ("s")
                    .withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? String (v * 1000.0f, 1) + " ms" : String (v, 2) + " s"; });

    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { ID::useFileEnv, 1 }, "Use File Envelope", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::attack, 1 },  "Attack",  timeRange (10.0f), 0.005f, secs));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::decay, 1 },   "Decay",   timeRange (20.0f), 0.5f,   secs));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::sustain, 1 }, "Sustain", NormalisableRange<float> (0.0f, 1.0f), 0.8f,
                     AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 0) + " %"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::release, 1 }, "Release", timeRange (20.0f), 0.3f,   secs));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::gain, 1 },    "Gain",    NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f,
                     AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterInt>   (ParameterID { ID::bendRange, 1 }, "Pitch Bend Range", 0, 48, 2,
                     AudioParameterIntAttributes().withLabel ("st").withStringFromValueFunction ([] (int v, int) { return "+/-" + String (v) + " st"; })));
    p.push_back (std::make_unique<AudioParameterInt>   (ParameterID { ID::baseNote, 1 }, "Scale Base Note", 0, 127, 60,
                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return MidiMessage::getMidiNoteName (v, true, true, 4) + " (" + String (v) + ")"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::baseFreq, 1 }, "Scale Base Frequency",
                     NormalisableRange<float> (8.0f, 2000.0f, 0.001f, 0.3f), 261.6256f, AudioParameterFloatAttributes().withLabel ("Hz")));

    // ---- play mode / portamento ----
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { ID::voices, 1 }, "Voices", 1, 32, 32,
                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 1 ? String ("Mono") : String (v); })));
    {
        NormalisableRange<float> r (0.0f, 5.0f, 0.0f); r.setSkewForCentre (0.3f);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::glideTime, 1 }, "Glide Time", r, 0.0f,
                         AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int)
                         { return v < 0.0005f ? String ("Off") : v < 1.0f ? String (v * 1000.0f, 0) + " ms" : String (v, 2) + " s"; })));
    }
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::glideMode, 1 },  "Glide Mode",  StringArray { "Legato", "Always" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::glideCurve, 1 }, "Glide Curve", StringArray { "Smooth", "Linear", "Exponential" }, 0));
    p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { ID::glidePerOctave, 1 }, "Glide Time per Octave", false));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { ID::octave, 1 }, "Octave", -2, 2, 0,
                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v); })));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::envLock, 1 }, "Lock Envelope", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::voicesLock, 1 }, "Lock Max Voices", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::octaveLock, 1 }, "Lock Octave", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::arpLock, 1 }, "Lock Arpeggiator", false));

    // A4: 440 Hz in the middle, 50 cents to either side, even in cents; in steps of 0.1 Hz except for the two ends
    const NormalisableRange<float> a4Range (440.0f * std::exp2 (-50.0f / 1200.0f), 440.0f * std::exp2 (50.0f / 1200.0f),
        [] (float, float, float pos) { return 440.0f * std::exp2 ((pos * 100.0f - 50.0f) / 1200.0f); },
        [] (float, float, float hz)  { return jlimit (0.0f, 1.0f, (1200.0f * std::log2 (hz / 440.0f) + 50.0f) / 100.0f); },
        [] (float lo, float hi, float hz) { return hz < lo + 0.05f ? lo : hz > hi - 0.05f ? hi : std::round (hz * 10.0f) / 10.0f; });
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::a4, 1 }, "A4 Frequency", a4Range, 440.0f,
                     AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " Hz"; })));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { ID::a4Link, 1 }, "Lock A4 Across Players", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::detune, 1 }, "Detune", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
                     AudioParameterFloatAttributes().withLabel ("cents").withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + String (roundToInt (v)) + " c"; })));

    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { ID::transpose, 1 }, "Transpose", -12, 12, 0,
                     AudioParameterIntAttributes().withLabel ("st").withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; })));

    // ---- arpeggiator ----
    StringArray rateNames;
    for (auto& r : ArpParams::rates()) rateNames.add (r.name);
    p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { ID::arpOn, 1 },   "Arpeggiator", false));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::arpMode, 1 }, "Arp Pattern", ArpParams::modeNames(), 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::arpRate, 1 }, "Arp Rate", rateNames, ArpParams::defaultRate));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { ID::arpLength, 1 }, "Arp Note Length", NormalisableRange<float> (0.05f, 2.0f, 0.01f), 1.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
                                                    .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; })));
    p.push_back (std::make_unique<AudioParameterInt>    (ParameterID { ID::arpOctaves, 1 }, "Arp Octaves", 1, 4, 1));
    return { p.begin(), p.end() };
}

SFTunePlayerProcessor::SFTunePlayerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& l : layers) l = std::make_unique<Layer>();
    a4Index = apvts.getParameter (ID::a4)->getParameterIndex();
    baseNoteIndex = apvts.getParameter (ID::baseNote)->getParameterIndex();
    baseFreqIndex = apvts.getParameter (ID::baseFreq)->getParameterIndex();
    instances->all.push_back (this);
    for (auto* prm : getParameters()) prm->addListener (this);
    HotReloadCore::beforeSwitch = [] { juce::SharedResourcePointer<GlobalSettings>()->saveNow(); };
    startTimerHz (10);
}

SFTunePlayerProcessor::~SFTunePlayerProcessor()
{
    alive->store (false);
    ++scanRequestId;                        // stops a scan that is still running
    for (auto* prm : getParameters()) prm->removeListener (this);
    instances->all.erase (std::remove (instances->all.begin(), instances->all.end(), this), instances->all.end());
    stopTimer();
}

bool SFTunePlayerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SFTunePlayerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock sl (engineLock);
    for (auto& l : layers) l->engine.prepare (sampleRate);
    mixBuffer.setSize (2, juce::jmax (samplesPerBlock, 4096));
    arp.reset();
    delayedMidi.ensureSize (4096);
}

// 'value' returns a parameter's value by ID: the live parameters or the ones stored in a layer
template <typename Getter>
static EngineParams toEngineParams (Getter&& value)
{
    EngineParams p;
    p.useFileEnvelope = value (ID::useFileEnv) > 0.5f;
    p.attack  = value (ID::attack);
    p.decay   = value (ID::decay);
    p.sustain = value (ID::sustain);
    p.release = value (ID::release);
    p.gainDb  = value (ID::gain);
    p.tuneSemis   = 12.0f * std::log2 (value (ID::a4) / 440.0f);
    p.detuneSemis = value (ID::detune) / 100.0f;
    p.bendRangeSemis = value (ID::bendRange);
    p.transpose = juce::roundToInt (value (ID::transpose));
    p.octave    = juce::roundToInt (value (ID::octave));
    p.maxPoly   = juce::jlimit (1, 32, (int) value (ID::voices));
    p.glideTime = value (ID::glideTime);
    if (p.glideTime < 0.0005f) p.glideTime = 0.0f;
    p.glideMode  = value (ID::glideMode) > 0.5f ? EngineParams::GlideMode::always : EngineParams::GlideMode::legato;
    const int curve = (int) value (ID::glideCurve);
    p.glideCurve = curve == 1 ? EngineParams::GlideCurve::linear : curve == 2 ? EngineParams::GlideCurve::exponential : EngineParams::GlideCurve::smooth;
    p.glideTimePerOctave = value (ID::glidePerOctave) > 0.5f;
    return p;
}

ArpParams SFTunePlayerProcessor::readArpParams() const
{
    auto value = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    const auto& rates = ArpParams::rates();
    ArpParams p;
    p.on      = value (ID::arpOn) > 0.5f;
    p.mode    = juce::roundToInt (value (ID::arpMode));
    p.step    = rates[(size_t) juce::jlimit (0, (int) rates.size() - 1, juce::roundToInt (value (ID::arpRate)))].quarters;
    p.length  = value (ID::arpLength);
    p.octaves = juce::roundToInt (value (ID::arpOctaves));
    p.keysPerOctave = arpOctaveKeys.load();
    return p;
}

EngineParams SFTunePlayerProcessor::readParams() const
{
    return toEngineParams ([this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); });
}

EngineParams SFTunePlayerProcessor::makeParams (const std::map<juce::String, float>& v) const
{
    return toEngineParams ([this, &v] (const juce::String& id)
    {
        const auto it = v.find (id);
        if (it != v.end()) return it->second;
        auto* prm = apvts.getParameter (id);
        return prm->convertFrom0to1 (prm->getDefaultValue());
    });
}

// Note-offs that arrive while the plug-in is bypassed are not seen: nothing may be left sounding.
void SFTunePlayerProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    stopRequested = true;
    buffer.clear();
    midi.clear();
}

void SFTunePlayerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPosition = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            playing = position->getIsPlaying();
            if (const auto b = position->getBpm()) bpm = *b;
            if (const auto q = position->getPpqPosition()) { ppq = *q; hasPosition = true; }
        }

    // Playback was stopped: end every note, also those the host sends no note-off for or the sustain pedal holds.
    if (stopRequested.exchange (false) || (wasPlaying && ! playing))
    {
        keyboardState.reset();
        arp.reset();
        delayedMidi.clear();
        stopNotes = true;
    }
    wasPlaying = playing;

    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    arp.process (midi, buffer.getNumSamples(), getSampleRate(), bpm, playing && hasPosition ? &ppq : nullptr, readArpParams(), previewNoteOn.load());

    const juce::ScopedTryLock tl (engineLock);
    if (! tl.isLocked())    // a file is being swapped in: stay silent, but keep the notes for the next block
    {
        for (const auto m : midi) delayedMidi.addEvent (m.getMessage(), 0);
        midi.clear();
        buffer.clear();
        return;
    }
    if (! delayedMidi.isEmpty())
    {
        delayedMidi.addEvents (midi, 0, -1, 0);         // equal times keep their order: older events first
        midi.swapWith (delayedMidi);
        delayedMidi.clear();
    }

    if (stopNotes)
    {
        for (int i = 0; i < numLayers; ++i) layers[(size_t) i]->engine.allNotesOff (false);     // with their normal release
        stopNotes = false;
    }

    const int numSamples = buffer.getNumSamples(), numChannels = juce::jmin (2, buffer.getNumChannels());
    buffer.clear();
    mixBuffer.setSize (numChannels, numSamples, false, false, true);
    const auto live = readParams();
    for (int i = 0; i < numLayers; ++i)
    {
        auto& l = *layers[(size_t) i];
        l.engine.setRespondsToProgramChange (i == audioActive);
        auto params = live;                 // envelope and play mode / portamento are the same for all layers
        if (i != audioActive)               // ... these are not (see ID::perLayer)
        {
            params.gainDb = l.params.gainDb;
            params.bendRangeSemis = l.params.bendRangeSemis;
            params.octave = l.params.octave;
        }
        l.engine.setParams (params);
        l.engine.render (mixBuffer, midi);          // also when muted, so held keys stay in step
        if (! l.muted.load())
            for (int c = 0; c < numChannels; ++c) buffer.addFrom (c, 0, mixBuffer, c, 0, numSamples);
        if (l.engine.consumePresetChangedFlag())
        {
            l.presetIndex = l.engine.getPresetIndex();
            ++uiChangeCounter;
        }
    }
    midi.clear();
}

// ---------------------------------------------------------------------------
std::map<juce::String, float> SFTunePlayerProcessor::liveValues() const
{
    std::map<juce::String, float> v;
    for (auto& id : ID::perLayer) v[id] = apvts.getRawParameterValue (id)->load();
    return v;
}

void SFTunePlayerProcessor::setLiveValues (const std::map<juce::String, float>& v)
{
    for (auto& id : ID::perLayer)
    {
        auto* prm = apvts.getParameter (id);
        const auto it = v.find (id);
        const float normalised = it != v.end() ? prm->convertTo0to1 (it->second) : prm->getDefaultValue();
        if (std::abs (normalised - prm->getValue()) > 1.0e-7f) prm->setValueNotifyingHost (normalised);
    }
}

void SFTunePlayerProcessor::setActiveLayer (int index)
{
    if (index == activeLayer || ! juce::isPositiveAndBelow (index, numLayers)) return;
    auto& old = cur();
    old.values = liveValues();
    {
        const juce::ScopedLock sl (engineLock);
        old.params = makeParams (old.values);
        audioActive = -1;                   // every layer uses its stored values while the knobs move over
    }
    activeLayer = index;
    setLiveValues (cur().values);
    setAudioActive (index);
    status = "Layer " + juce::String (index + 1) + ": " + (cur().bank != nullptr ? describeCurrentSound() : juce::String ("pick a sound from the library"));
    statusError = false;
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::addLayer()
{
    if (numLayers >= maxLayers) return;
    auto& l = *layers[(size_t) numLayers];
    clearLayer (l);
    l.values = liveValues();
    {
        const juce::ScopedLock sl (engineLock);
        l.params = makeParams (l.values);
        ++numLayers;
    }
    setActiveLayer (numLayers - 1);
}

void SFTunePlayerProcessor::removeLayer (int index)
{
    if (numLayers <= 1 || ! juce::isPositiveAndBelow (index, numLayers)) return;
    if (index == activeLayer) setActiveLayer (index > 0 ? index - 1 : 1);
    auto& removed = *layers[(size_t) index];
    {
        const juce::ScopedLock sl (engineLock);
        std::rotate (layers.begin() + index, layers.begin() + index + 1, layers.begin() + numLayers);
        --numLayers;
        if (activeLayer > index) --activeLayer;
        audioActive = activeLayer;
    }
    clearLayer (removed);
    status = "Layer removed";
    statusError = false;
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::clearLayer (Layer& l)
{
    ++l.loadRequestId;                      // drops a load that is still running
    l.loading = false;
    l.loadingFile = juce::File();
    l.loadingPresetLabel = {};
    {
        const juce::ScopedLock sl (engineLock);
        l.engine.setBank (nullptr, 0);
    }
    l.bank = nullptr;
    l.soundFile = juce::File();
    l.presetIndex = 0;
    l.muted = false;
    l.values.clear();
}

bool SFTunePlayerProcessor::isAnyLayerLoading() const
{
    for (int i = 0; i < numLayers; ++i) if (layers[(size_t) i]->loading) return true;
    return false;
}

// Layers using the same file share one copy of its samples.
std::shared_ptr<SoundBank> SFTunePlayerProcessor::findLoadedBank (const juce::File& f, const Layer& except) const
{
    for (int i = 0; i < numLayers; ++i)
    {
        auto& l = *layers[(size_t) i];
        if (&l != &except && l.bank != nullptr && l.soundFile == f) return l.bank;
    }
    return nullptr;
}

void SFTunePlayerProcessor::installBank (Layer& l, std::shared_ptr<SoundBank> newBank, const juce::File& f, int preset, const juce::String& warnings)
{
    {
        const juce::ScopedLock sl (engineLock);
        l.engine.setBank (newBank, preset);
        l.bank = newBank;
        l.soundFile = f;
        l.presetIndex = l.engine.getPresetIndex();
    }
    if (&l == &cur())
    {
        int regions = 0;
        for (auto& p : newBank->presets) regions += (int) p.regions.size();
        status = f.getFileName() + "  -  " + juce::String ((int) newBank->presets.size()) + " preset(s), "
               + juce::String (regions) + " region(s)" + (warnings.isNotEmpty() ? "  /  " + warnings : juce::String());
        statusError = false;
    }
    ++uiChangeCounter;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool SFTunePlayerProcessor::loadSoundFile (const juce::File& f, juce::String& message)
{
    auto& l = cur();
    restoreLayerSound (l, juce::ValueTree ("LAYER", { { "soundFile", f.getFullPathName() }, { "preset", 0 } }), true, false);
    message = status;
    return l.soundFile == f && ! statusError;
}

// A preset found by the library search is identified by its label, not by its position. -1 if it isn't there.
static int findPreset (const SoundBank& bank, const juce::String& label)
{
    for (int i = 0; i < (int) bank.presets.size(); ++i)
    {
        auto& p = bank.presets[(size_t) i];
        if (SoundBankLoader::presetLabel (p.bank, p.program, p.name) == label) return i;
    }
    return -1;
}

void SFTunePlayerProcessor::loadSoundFileAsync (const juce::File& f, int preset, bool preview, const juce::String& presetLabel)
{
    loadIntoLayer (cur(), f, preset, preview, presetLabel);
}

void SFTunePlayerProcessor::loadIntoLayer (Layer& l, const juce::File& f, int preset, bool preview, const juce::String& presetLabel)
{
    const int id = ++l.loadRequestId;

    auto install = [this, &l, f, preset, preview, presetLabel] (std::shared_ptr<SoundBank> b, juce::String warnings)
    {
        int index = preset;
        if (presetLabel.isNotEmpty())
        {
            index = findPreset (*b, presetLabel);
            if (index < 0) { index = 0; warnings = "Preset \"" + presetLabel + "\" has no playable sound"; }
        }
        l.loading = false;
        installBank (l, b, f, index, warnings);
        if (preview) previewPending = true;
        previewWhenLoaded();
    };

    if (auto shared = findLoadedBank (f, l)) { install (shared, {}); return; }

    l.loadingFile = f;
    l.loadingPresetLabel = presetLabel;
    l.loading = true;
    if (&l == &cur()) { status = "Loading " + f.getFileName() + " ..."; statusError = false; }
    ++uiChangeCounter;

    l.loader.post ([this, &l, f, id, install, alive = alive]
    {
        if (id != l.loadRequestId.load()) return;              // a newer request already exists
        juce::String err;
        auto newBank = SoundBankLoader::load (f, err);
        juce::MessageManager::callAsync ([this, &l, f, id, install, alive, newBank, err]
        {
            if (! alive->load() || id != l.loadRequestId.load()) return;   // superseded, layer removed or plugin closed
            if (newBank == nullptr)
            {
                l.loading = false;
                status = "Load failed: " + f.getFileName() + " - " + err;
                statusError = true;
                ++uiChangeCounter;
                previewWhenLoaded();
                return;
            }
            auto shared = findLoadedBank (f, l);
            install (shared != nullptr ? shared : newBank, err);
        });
    });
}

// Recalling a layer preset loads several files: play the preview once, when all of them are there.
void SFTunePlayerProcessor::previewWhenLoaded()
{
    if (! previewPending || isAnyLayerLoading()) return;
    previewPending = false;
    previewSound();
}

void SFTunePlayerProcessor::previewSound()
{
    if (! settings->previewEnabled()) return;
    bool anySound = false;
    for (int i = 0; i < numLayers; ++i) anySound = anySound || layers[(size_t) i]->bank != nullptr;
    if (! anySound) return;
    int note = 60;
    for (int d = 0; d < 24 && ! tuning.isMapped (note); ++d)   // C4 may be unmapped in a .kbm
        note = (d % 2 == 0) ? 60 + d / 2 + 1 : 60 - d / 2 - 1;
    if (previewNoteOn >= 0) keyboardState.noteOff (Arpeggiator::previewChannel, previewNoteOn, 0.0f);
    previewNoteOn = note;
    keyboardState.noteOn (Arpeggiator::previewChannel, note, 0.8f);
    juce::Timer::callAfterDelay (650, [this, note, count = ++previewCount, alive = alive]
    {
        if (! alive->load() || count != previewCount) return;      // a newer preview is sounding
        keyboardState.noteOff (Arpeggiator::previewChannel, note, 0.0f);
        previewNoteOn = -1;
    });
}

juce::String SFTunePlayerProcessor::describeCurrentSound() const
{
    auto& l = cur();
    juce::String name = l.soundFile.getFileNameWithoutExtension();
    if (l.bank != nullptr && l.bank->presets.size() > 1 && juce::isPositiveAndBelow (l.presetIndex.load(), (int) l.bank->presets.size()))
        name << " / " << l.bank->presets[(size_t) l.presetIndex.load()].name;
    return name.isEmpty() ? juce::String ("Untitled") : name;
}

juce::String SFTunePlayerProcessor::describeLayer (int index) const
{
    auto& l = *layers[(size_t) index];
    if (l.loading) return l.loadingFile.getFileNameWithoutExtension() + " ...";
    if (l.bank != nullptr && l.bank->presets.size() > 1 && juce::isPositiveAndBelow (l.presetIndex.load(), (int) l.bank->presets.size()))
        return l.bank->presets[(size_t) l.presetIndex.load()].name;
    return l.soundFile.getFileNameWithoutExtension();
}

juce::String SFTunePlayerProcessor::describeAllLayers() const
{
    juce::StringArray names;
    for (int i = 0; i < numLayers; ++i) names.add (describeLayer (i));
    names.removeEmptyStrings();
    return names.isEmpty() ? juce::String ("Untitled") : names.joinIntoString (" + ");
}

// The top level always describes the active layer the way older versions saved a sound; LAYERS holds all of them.
juce::ValueTree SFTunePlayerProcessor::createState (bool withLayers)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName (ID::layersTree), nullptr);
    state.setProperty ("soundFile", cur().soundFile.getFullPathName(), nullptr);
    state.setProperty ("preset", cur().presetIndex.load(), nullptr);
    state.setProperty ("tuningFile", tuningKind == TuningKind::equal ? juce::String() : tuningFile.getFullPathName(), nullptr);
    state.setProperty ("kbmFile", tuningKind == TuningKind::scala ? kbmFile.getFullPathName() : juce::String(), nullptr);
    if (! withLayers) return state;
    state.setProperty ("tuningLock", tuningLinked, nullptr);

    juce::ValueTree all (ID::layersTree);
    all.setProperty ("active", activeLayer, nullptr);
    for (int i = 0; i < numLayers; ++i)
    {
        auto& l = *layers[(size_t) i];
        juce::ValueTree t (ID::layerTree);
        t.setProperty ("soundFile", l.soundFile.getFullPathName(), nullptr);
        t.setProperty ("preset", l.presetIndex.load(), nullptr);
        t.setProperty ("muted", l.muted.load(), nullptr);
        for (auto& [id, v] : i == activeLayer ? liveValues() : l.values) t.setProperty (id, v, nullptr);
        all.appendChild (t, nullptr);
    }
    state.appendChild (all, nullptr);
    return state;
}

void SFTunePlayerProcessor::addUndoStep()
{
    Step now { createState (true).toXmlString(), {} };
    const bool same = ! undoStack.empty() && undoStack.back().settings.empty() && undoStack.back().state == now.state;
    if (! same) pushUndoStep (std::move (now));
    lastGestureParam = -1;
    redoStack.clear();
}

void SFTunePlayerProcessor::changeSettings (const std::function<void()>& change)
{
    Step step { createState (true).toXmlString(), {} };
    const auto before = settings->getUndoValues();
    change();
    const auto after = settings->getUndoValues();
    auto valueIn = [] (const std::map<juce::String, juce::String>& m, const juce::String& key) { const auto it = m.find (key); return it != m.end() ? it->second : juce::String(); };
    auto keys = before;
    keys.insert (after.begin(), after.end());               // a new preset has keys that were not there before
    for (auto& [key, unused] : keys)
        if (valueIn (before, key) != valueIn (after, key)) step.settings.push_back ({ key, valueIn (after, key), valueIn (before, key) });
    lastGestureParam = -1;
    if (step.settings.empty()) return;
    pushUndoStep (std::move (step));
    redoStack.clear();
}

void SFTunePlayerProcessor::pushUndoStep (Step step)
{
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::parameterGestureChanged (int index, bool starting)
{
    if (! juce::MessageManager::existsAndIsCurrentThread()) return;
    // turning the mouse wheel is a row of tiny gestures: one step for all of them
    if (index == a4Index) movingA4 = starting;
    const auto now = juce::Time::getMillisecondCounter();
    if (starting && ! (index == lastGestureParam && now - lastGestureTime < 700))
    {
        addUndoStep();
        if (index == a4Index && ! undoStack.empty()) undoStack.back().movesA4 = true;
        if ((index == baseNoteIndex || index == baseFreqIndex) && ! undoStack.empty()) undoStack.back().movesTuning = true;
    }
    lastGestureParam = index;
    lastGestureTime = now;
}

void SFTunePlayerProcessor::stepHistory (std::vector<Step>& from, std::vector<Step>& to, const char* name)
{
    lastGestureParam = -1;
    const auto now = createState (true).toXmlString();
    const auto nowTree = juce::ValueTree::fromXml (now);
    for (auto& step : from)                 // A4 may have been moved from another instance since
    {
        auto t = juce::ValueTree::fromXml (step.state);
        auto keepParam = [&] (const juce::String& id) { t.getChildWithProperty ("id", id).setProperty ("value", nowTree.getChildWithProperty ("id", id).getProperty ("value"), nullptr); };
        if (! step.movesA4) for (auto& id : { ID::a4, ID::a4Link }) keepParam (id);
        if (tuningLinked && ! step.movesTuning)
        {
            for (auto& id : { ID::baseNote, ID::baseFreq }) keepParam (id);
            for (auto* id : { "tuningFile", "kbmFile", "tuningLock" }) t.setProperty (id, nowTree.getProperty (id), nullptr);
        }
        step.state = t.toXmlString();
    }
    if (! isAnyLayerLoading())
        while (! from.empty() && from.back().settings.empty() && from.back().state == now) from.pop_back();      // steps that changed nothing
    if (from.empty()) { status = juce::String ("Nothing to ") + juce::String (name).toLowerCase(); statusError = false; ++uiChangeCounter; return; }

    const auto target = from.back();
    from.pop_back();
    Step back { now, {}, target.movesA4, target.movesTuning };
    for (auto& c : target.settings) back.settings.push_back ({ c.key, c.value, c.expected });
    to.push_back (std::move (back));

    auto sounds = [] (const juce::ValueTree& state)
    {
        juce::String s;
        for (const auto& l : state.getChildWithName (ID::layersTree))
            s << l.getProperty ("soundFile").toString() << "|" << l.getProperty ("preset").toString() << "|" << l.getProperty ("muted").toString() << "\n";
        return s;
    };
    const auto before = juce::ValueTree::fromXml (now), after = juce::ValueTree::fromXml (target.state);
    settings->apply (target.settings);
    const bool wasLinked = tuningLinked;
    if (now != target.state || isAnyLayerLoading()) applyState (after, false, sounds (before) != sounds (after), true);
    if (target.movesA4 && isA4Linked()) shareA4();
    if (target.movesTuning && tuningLinked && (wasLinked || ! joinTuning())) shareTuning();       // locked again: back to the others
    if (! statusError) status = name;
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::saveQuickPreset (int slot)
{
    if (slot < 0) return;
    const bool layered = GlobalSettings::isLayerSlot (slot);
    const auto name = layered ? describeAllLayers() : describeCurrentSound();
    auto state = createState (layered);
    state.removeProperty ("tuningLock", nullptr);
    for (auto& id : ID::notInPresets) state.removeChild (state.getChildWithProperty ("id", id), nullptr);
    if (layered)                            // layer presets never contain the tuning
    {
        for (auto* id : { "tuningFile", "kbmFile" }) state.removeProperty (id, nullptr);
        for (auto& id : { ID::baseNote, ID::baseFreq }) state.removeChild (state.getChildWithProperty ("id", id), nullptr);
    }
    if (auto xml = state.createXml())
        settings->setSlot (slot, name, xml->toString (juce::XmlElement::TextFormat().singleLine()));
    status = juce::String (layered ? "Saved layer preset: " : "Saved single preset: ") + name;
    statusError = false;
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::recallQuickPreset (int slot)
{
    auto xml = juce::parseXML (settings->getSlotXml (slot));
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    const bool octaveLocked = apvts.getRawParameterValue (ID::octaveLock)->load() > 0.5f;

    if (! GlobalSettings::isLayerSlot (slot) && numLayers > 1)
    {
        // a single sound goes into the selected layer; the other layers and what they share (tuning, envelope, play mode) stay as they are
        std::map<juce::String, float> v;
        for (const auto& child : state)
            if (ID::perLayer.contains (child.getProperty ("id").toString()))
                v[child.getProperty ("id").toString()] = (float) child.getProperty ("value");
        if (octaveLocked) v[ID::octave] = (float) getOctave();
        setLiveValues (v);
        restoreLayerSound (cur(), state, false, true);
        ++uiChangeCounter;
        return;
    }
    juce::StringArray keep { ID::envLock, ID::arpLock, ID::voicesLock, ID::octaveLock };
    keep.addArray (ID::notInPresets);
    if (apvts.getRawParameterValue (ID::envLock)->load() > 0.5f) keep.addArray (ID::envelope);
    if (apvts.getRawParameterValue (ID::voicesLock)->load() > 0.5f) keep.add (ID::voices);
    // layer presets saved before v1.15.1 still contain a tuning, which is ignored
    const bool keepTuning = tuningLinked || GlobalSettings::isLayerSlot (slot);
    if (keepTuning) keep.addArray ({ ID::baseNote, ID::baseFreq });
    const bool hasArpeggiator = state.getChildWithProperty ("id", ID::arpOn).isValid();        // not in presets from before v1.9.0
    if (! hasArpeggiator || apvts.getRawParameterValue (ID::arpLock)->load() > 0.5f) keep.addArray (ID::arpeggiator);
    for (auto& id : keep)
    {
        for (auto layer : state.getChildWithName (ID::layersTree)) layer.removeProperty (id, nullptr);      // v1.7.0 / v1.7.1 stored it there, too
        state.removeChild (state.getChildWithProperty ("id", id), nullptr);
        state.appendChild (juce::ValueTree ("PARAM", { { "id", id }, { "value", apvts.getRawParameterValue (id)->load() } }), nullptr);
    }
    if (octaveLocked)                       // each layer keeps its octave; layers that the preset adds get the selected one's
    {
        const float selected = apvts.getRawParameterValue (ID::octave)->load();
        auto octaveOf = [&] (int i)
        {
            if (i == activeLayer || i >= numLayers) return selected;
            const auto& values = layers[(size_t) i]->values;
            const auto it = values.find (ID::octave);
            return it != values.end() ? it->second : 0.0f;
        };
        auto saved = state.getChildWithName (ID::layersTree);
        for (int i = 0; i < saved.getNumChildren(); ++i) saved.getChild (i).setProperty (ID::octave, octaveOf (i), nullptr);
        const int active = juce::jlimit (0, juce::jmax (0, saved.getNumChildren() - 1), (int) saved.getProperty ("active", 0));
        state.removeChild (state.getChildWithProperty ("id", ID::octave), nullptr);
        state.appendChild (juce::ValueTree ("PARAM", { { "id", ID::octave }, { "value", octaveOf (active) } }), nullptr);
    }
    applyState (state, false, true, false, keepTuning);
}

// Loads the "soundFile" / "preset" saved in 'source' into a layer.
bool SFTunePlayerProcessor::restoreLayerSound (Layer& l, const juce::ValueTree& source, bool syncLoad, bool preview)
{
    const auto path = source.getProperty ("soundFile").toString();
    const int preset = (int) source.getProperty ("preset", 0);
    if (path.isEmpty()) return false;
    const juce::File sf (path);
    if (! sf.existsAsFile())
    {
        status = "File not found: " + path;
        statusError = true;
        ++uiChangeCounter;
        return false;
    }
    if (sf == l.soundFile && l.bank != nullptr)
    {
        ++l.loadRequestId;                  // a different file may still be loading
        l.loading = false;
        selectLayerPreset (l, preset);
        if (preview) previewPending = true;
        previewWhenLoaded();
    }
    else if (syncLoad)
    {
        ++l.loadRequestId;
        l.loading = false;
        juce::String err;
        auto b = findLoadedBank (sf, l);
        if (b == nullptr) b = SoundBankLoader::load (sf, err);
        if (b != nullptr) installBank (l, b, sf, preset, err);
        else { status = "Load failed: " + sf.getFileName() + " - " + err; statusError = true; ++uiChangeCounter; }
    }
    else loadIntoLayer (l, sf, preset, preview, {});
    return true;
}

// Applies a complete saved state: parameters, layers, tuning. Used by DAW state recall and quick presets.
void SFTunePlayerProcessor::applyState (const juce::ValueTree& stateIn, bool syncLoad, bool preview, bool clearEmptyLayers, bool keepTuning)
{
    auto state = stateIn.createCopy();
    auto saved = state.getChildWithName (ID::layersTree);
    state.removeChild (saved, nullptr);
    if (saved.getNumChildren() == 0)        // a single sound (also everything saved before layers existed)
    {
        saved = juce::ValueTree (ID::layersTree);
        juce::ValueTree only (ID::layerTree);
        only.copyPropertiesFrom (state, nullptr);
        saved.appendChild (only, nullptr);
    }

    // Layered sounds from v1.7.0 / v1.7.1: envelope and portamento come from layer 1, whichever layer was selected.
    for (auto& id : ID::onceStoredPerLayer)
    {
        const auto first = saved.getChild (0);
        if (! first.hasProperty (id)) continue;
        auto param = state.getChildWithProperty ("id", id);
        if (! param.isValid())
        {
            param = juce::ValueTree ("PARAM", { { "id", id } });
            state.appendChild (param, nullptr);
        }
        param.setProperty ("value", first.getProperty (id), nullptr);
    }

    const int count = juce::jlimit (1, maxLayers, saved.getNumChildren());
    const int active = juce::jlimit (0, count - 1, (int) saved.getProperty ("active", 0));
    {
        const juce::ScopedLock sl (engineLock);
        numLayers = count;
        audioActive = -1;
        activeLayer = active;
    }
    for (int i = count; i < maxLayers; ++i) clearLayer (*layers[(size_t) i]);
    for (int i = 0; i < count; ++i)
    {
        auto& l = *layers[(size_t) i];
        const auto t = saved.getChild (i);
        if ((count > 1 || clearEmptyLayers) && t.getProperty ("soundFile").toString().isEmpty()) clearLayer (l);
        l.muted = (bool) t.getProperty ("muted", false);
        l.values.clear();
        for (auto& id : ID::perLayer) if (t.hasProperty (id)) l.values[id] = (float) t.getProperty (id);
        const juce::ScopedLock sl (engineLock);
        l.params = makeParams (l.values);
    }
    if (state.getType() == apvts.state.getType())
    {
        applyingState = true;               // half of a state must not reach the linked instances
        apvts.replaceState (state);         // = the active layer's values
        applyingState = false;
    }
    setAudioActive (active);

    bool anySound = false;
    for (int i = 0; i < count; ++i)
        anySound = restoreLayerSound (*layers[(size_t) i], saved.getChild (i), syncLoad, false) || anySound;

    juce::String msg;
    if (! keepTuning)
    {
        tuningLinked = state.getProperty ("tuningLock", tuningLinked);
        const juce::ScopedValueSetter<bool> quiet (quietTuning, true);
        const auto tuningPath = state.getProperty ("tuningFile").toString(), kbmPath = state.getProperty ("kbmFile").toString();
        const auto tf = tuningPath.isNotEmpty() ? settings->findTuning (juce::File (tuningPath)) : juce::File();
        if (tf.existsAsFile())
        {
            loadTuningFile (tf, msg);
            const auto kf = kbmPath.isNotEmpty() ? juce::File (kbmPath) : juce::File();
            if (kf.existsAsFile()) loadTuningFile (kf, msg);
            else if (kf != juce::File())
            {
                const auto pair = settings->findMappedTuning (juce::File (tuningPath), kf);
                if (pair.existsAsFile()) loadTuningFile (pair, msg);
            }
        }
        else resetTuning();
        lastBaseNote = (int) apvts.getRawParameterValue (ID::baseNote)->load();
        lastBaseFreq = apvts.getRawParameterValue (ID::baseFreq)->load();
    }
    ++uiChangeCounter;

    // once, with every layer and the tuning in place
    if (preview && anySound) { previewPending = true; previewWhenLoaded(); }
}

void SFTunePlayerProcessor::setBrowseFolder (const juce::File& folder)
{
    browseFolder = folder;
    const int id = ++scanRequestId;
    libraryPresets.clear();     // refers to libraryFiles by index
    indexing = false;
    if (! folder.isDirectory()) { libraryFiles.clear(); scanning = false; ++uiChangeCounter; return; }
    scanning = true;
    ++uiChangeCounter;

    scanner.post ([this, folder, id, alive = alive]
    {
        juce::Array<juce::File> found;
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.sf2;*.sfz;*.SF2;*.SFZ", juce::File::findFiles))
        {
            found.addIfNotAlreadyThere (entry.getFile());
            if (found.size() >= 20000 || id != scanRequestId.load()) break;
        }
        std::sort (found.begin(), found.end(), [&folder] (const juce::File& a, const juce::File& b)
        {
            return a.getRelativePathFrom (folder).compareNatural (b.getRelativePathFrom (folder)) < 0;
        });
        juce::MessageManager::callAsync ([this, id, alive, found]
        {
            if (! alive->load() || id != scanRequestId.load()) return;
            libraryFiles = found;
            scanning = false;
            indexing = true;
            ++uiChangeCounter;
        });

        // then read the preset names of every SF2, handing them over in batches
        std::vector<LibraryPreset> batch;
        auto lastPost = juce::Time::getMillisecondCounter();
        for (int i = 0; i <= found.size(); ++i)
        {
            if (! alive->load() || id != scanRequestId.load()) return;
            const bool done = i == found.size();
            if (! done && found.getReference (i).hasFileExtension ("sf2"))
                for (auto& label : SoundBankLoader::listSF2Presets (found.getReference (i)))
                    batch.push_back ({ i, label, label.fromFirstOccurrenceOf ("  ", false, false).toLowerCase() });

            if (! done && juce::Time::getMillisecondCounter() - lastPost < 500) continue;
            lastPost = juce::Time::getMillisecondCounter();
            juce::MessageManager::callAsync ([this, id, alive, done, b = std::move (batch)]
            {
                if (! alive->load() || id != scanRequestId.load()) return;
                libraryPresets.insert (libraryPresets.end(), b.begin(), b.end());
                if (done) indexing = false;
                ++libraryIndexCounter;
            });
            batch.clear();
        }
    });
}

void SFTunePlayerProcessor::selectPreset (int index) { selectLayerPreset (cur(), index); }

void SFTunePlayerProcessor::selectLayerPreset (Layer& l, int index)
{
    const juce::ScopedLock sl (engineLock);
    l.engine.setPreset (index);
    l.presetIndex = l.engine.getPresetIndex();
    ++uiChangeCounter;
}

juce::StringArray SFTunePlayerProcessor::getPresetNames() const
{
    juce::StringArray names;
    if (auto b = cur().bank)
        for (auto& p : b->presets)
            names.add (SoundBankLoader::presetLabel (p.bank, p.program, p.name));
    return names;
}

int SFTunePlayerProcessor::getNumPrograms() { return cur().bank != nullptr ? std::max (1, (int) cur().bank->presets.size()) : 1; }
int SFTunePlayerProcessor::getCurrentProgram() { return cur().presetIndex.load(); }
void SFTunePlayerProcessor::setCurrentProgram (int index) { if (cur().bank != nullptr) selectPreset (index); }
const juce::String SFTunePlayerProcessor::getProgramName (int index)
{
    const auto& bank = cur().bank;
    if (bank != nullptr && juce::isPositiveAndBelow (index, (int) bank->presets.size())) return bank->presets[(size_t) index].name;
    return "Default";
}

// ---------------------------------------------------------------------------
void SFTunePlayerProcessor::pushTuning (const TuningTable& t)
{
    tuning = t;
    int octaveKeys = 0;                     // how many keys make an octave in this tuning (12-TET: 12)
    for (int base = 60; base < 72 && octaveKeys == 0; ++base)
        for (int k = 1; base + k < 128 && octaveKeys == 0; ++k)
            if (t.isMapped (base) && t.isMapped (base + k) && std::abs (1200.0 * std::log2 (t.freq[(size_t) (base + k)] / t.freq[(size_t) base]) - 1200.0) < 10.0)
                octaveKeys = k;
    arpOctaveKeys = octaveKeys > 0 ? octaveKeys : 12;
    const juce::ScopedLock sl (engineLock);
    for (auto& l : layers) l->engine.setTuning (t);
}

void SFTunePlayerProcessor::rebuildScalaTuning()
{
    KeyboardMapping kbm = scalaKbm;
    if (! scalaHasKbm)
    {
        kbm = KeyboardMapping();
        kbm.middleNote = kbm.referenceNote = (int) apvts.getRawParameterValue (ID::baseNote)->load();
        kbm.referenceFreq = apvts.getRawParameterValue (ID::baseFreq)->load();
    }
    auto t = TuningLoader::fromScala (scala, kbm);
    t.name = tuning.name;
    pushTuning (t);
}

bool SFTunePlayerProcessor::loadTuningFile (const juce::File& f, juce::String& message)
{
    const auto ext = f.getFileExtension().toLowerCase();
    const auto text = f.loadFileAsString();
    juce::String err;

    if (ext == ".scl")
    {
        ScalaScale s;
        if (! s.parse (text, err)) { message = "Tuning load failed: " + err; return false; }
        scala = s;
        tuningKind = TuningKind::scala;
        tuningFile = f;
        scalaHasKbm = false;
        kbmFile = juce::File();
        auto siblingKbm = f.withFileExtension ("kbm");          // same-named .kbm is picked up automatically
        if (siblingKbm.existsAsFile() && scalaKbm.parse (siblingKbm.loadFileAsString(), err)) scalaHasKbm = true;
        tuning.name = f.getFileName() + (scalaHasKbm ? " + " + siblingKbm.getFileName() : juce::String());
        rebuildScalaTuning();
        settings->rememberTuning (f, ! quietTuning);
        message = "Scale: " + tuning.name + "  (" + juce::String ((int) scala.cents.size()) + " notes/period, period "
                + juce::String (scala.cents.back(), 2) + " cents)  " + scala.description;
    }
    else if (ext == ".kbm")
    {
        if (tuningKind != TuningKind::scala) { message = "Load a .scl first, then a .kbm to remap it"; return false; }
        KeyboardMapping k;
        if (! k.parse (text, err)) { message = "Mapping load failed: " + err; return false; }
        scalaKbm = k; scalaHasKbm = true; kbmFile = f;
        tuning.name = tuningFile.getFileName() + " + " + f.getFileName();
        rebuildScalaTuning();
        settings->rememberTuning (tuningFile, ! quietTuning, f);
        message = "Keyboard mapping: " + f.getFileName();
    }
    else if (ext == ".tun")
    {
        TuningTable t;
        if (! TuningLoader::loadTun (text, t, err)) { message = "Tuning load failed: " + err; return false; }
        t.name = f.getFileName();
        tuningKind = TuningKind::tun;
        tuningFile = f;
        pushTuning (t);
        settings->rememberTuning (f, ! quietTuning);
        message = "Tuning: " + t.name + (t.description.isNotEmpty() ? "  " + t.description : juce::String());
    }
    else { message = "Unsupported tuning file (.scl / .kbm / .tun)"; return false; }

    ++uiChangeCounter;
    tuningChanged();
    return true;
}

void SFTunePlayerProcessor::resetTuning()
{
    tuningKind = TuningKind::equal;
    tuningFile = juce::File();
    kbmFile = juce::File();
    scalaHasKbm = false;
    pushTuning (TuningTable::equalTemperament());
    ++uiChangeCounter;
    tuningChanged();
}

// ---- the tuning shared by locked instances ----
std::vector<SFTunePlayerProcessor*> SFTunePlayerProcessor::tuningLinkedInstances()
{
    std::vector<SFTunePlayerProcessor*> found;
    auto* project = findProject();
    for (auto* other : instances->all) if (other != this && other->tuningLinked && other->findProject() == project) found.push_back (other);
    return found;
}

void SFTunePlayerProcessor::tuningChanged() { if (tuningLinked && ! quietTuning) shareTuning(); }

void SFTunePlayerProcessor::shareTuning() { for (auto* other : tuningLinkedInstances()) other->copyTuningFrom (*this); }

void SFTunePlayerProcessor::copyTuningFrom (const SFTunePlayerProcessor& o)
{
    const juce::ScopedValueSetter<bool> quiet (quietTuning, true);
    tuningKind = o.tuningKind; tuningFile = o.tuningFile; kbmFile = o.kbmFile;
    scala = o.scala; scalaKbm = o.scalaKbm; scalaHasKbm = o.scalaHasKbm;
    for (auto& id : { ID::baseNote, ID::baseFreq }) setParameter (id, o.apvts.getRawParameterValue (id)->load());
    lastBaseNote = (int) apvts.getRawParameterValue (ID::baseNote)->load();
    lastBaseFreq = apvts.getRawParameterValue (ID::baseFreq)->load();
    pushTuning (o.tuning);
    ++uiChangeCounter;
}

bool SFTunePlayerProcessor::joinTuning()
{
    const auto others = tuningLinkedInstances();
    if (! others.empty()) copyTuningFrom (*others.front());
    return ! others.empty();
}

void SFTunePlayerProcessor::addTuningStep()
{
    addUndoStep();
    if (! undoStack.empty()) undoStack.back().movesTuning = true;
}

void SFTunePlayerProcessor::setTuningLink (bool on)
{
    addTuningStep();
    tuningLinked = on;
    if (on)
    {
        auto* project = findProject();
        for (auto* other : instances->all) if (other != this && other->findProject() == project) { other->tuningLinked = true; ++other->uiChangeCounter; }
        shareTuning();
    }
    ++uiChangeCounter;
}

juce::String SFTunePlayerProcessor::getTuningName() const { return tuning.name; }

int SFTunePlayerProcessor::getTranspose() const { return juce::roundToInt (apvts.getRawParameterValue (ID::transpose)->load()); }
int SFTunePlayerProcessor::getOctave() const { return juce::roundToInt (apvts.getRawParameterValue (ID::octave)->load()); }

double SFTunePlayerProcessor::getKeyFrequency (int key) const
{
    return juce::isPositiveAndBelow (key, 128) ? tuning.freq[(size_t) key] : 0.0;
}

// ---------------------------------------------------------------------------
double SFTunePlayerProcessor::getPitchOffset() const
{
    const auto p = readParams();
    return p.tuneSemis + p.detuneSemis;
}

void SFTunePlayerProcessor::setParameter (const juce::String& id, float value)
{
    auto* prm = apvts.getParameter (id);
    const float v = prm->convertTo0to1 (value);
    if (std::abs (v - prm->getValue()) > 1.0e-6f) prm->setValueNotifyingHost (v);
}

std::vector<SFTunePlayerProcessor*> SFTunePlayerProcessor::linkedInstances()
{
    std::vector<SFTunePlayerProcessor*> found;
    auto* project = findProject();
    for (auto* other : instances->all) if (other != this && other->isA4Linked() && other->findProject() == project) found.push_back (other);
    return found;
}

// Asks the parameter itself: while it notifies its listeners, getRawParameterValue() can still be the old value.
float SFTunePlayerProcessor::getA4() const
{
    auto* prm = apvts.getParameter (ID::a4);
    return prm->convertFrom0to1 (prm->getValue());
}

void SFTunePlayerProcessor::shareA4()
{
    if (instances->updating) return;
    const juce::ScopedValueSetter<bool> busy (instances->updating, true);
    for (auto* other : linkedInstances()) other->setParameter (ID::a4, getA4());
}

void SFTunePlayerProcessor::joinLinkedInstances()
{
    const auto others = linkedInstances();
    if (others.empty() || instances->updating) return;
    const juce::ScopedValueSetter<bool> busy (instances->updating, true);
    if (settled || isA4Linked()) setParameter (ID::a4, others.front()->getA4());
}

void SFTunePlayerProcessor::setA4Link (bool on)
{
    addUndoStep();
    undoStack.back().movesA4 = true;
    setParameter (ID::a4Link, on ? 1.0f : 0.0f);
    if (! on) return;
    auto* project = findProject();
    for (auto* other : instances->all) if (other != this && other->findProject() == project) other->setParameter (ID::a4Link, 1.0f);
    shareA4();
}

void SFTunePlayerProcessor::parameterValueChanged (int index, float)
{
    if (index != a4Index || applyingState || ! isA4Linked()) return;
    if (movingA4 && juce::MessageManager::existsAndIsCurrentThread()) shareA4();
    else a4Moved = true;                    // set by the host (on any thread): it would miss changes made from inside its own call, so the timer passes it on
}

void SFTunePlayerProcessor::timerCallback()
{
    if (! settled)                          // newly inserted into a project whose players are locked together
    {
        settled = true;
        if (! linkedInstances().empty()) { setParameter (ID::a4Link, 1.0f); joinLinkedInstances(); }
        if (joinTuning()) { tuningLinked = true; ++uiChangeCounter; }
    }
    if (tuningMoved) { tuningMoved = false; tuningChanged(); }
    if (a4Moved.exchange (false) && isA4Linked()) shareA4();

    // Base note / frequency only matter for .scl without .kbm; recompute on the message thread.
    const int bn = (int) apvts.getRawParameterValue (ID::baseNote)->load();
    const double bf = apvts.getRawParameterValue (ID::baseFreq)->load();
    if (bn != lastBaseNote || std::abs (bf - lastBaseFreq) > 1.0e-9)
    {
        lastBaseNote = bn; lastBaseFreq = bf;
        if (tuningKind == TuningKind::scala && ! scalaHasKbm) { rebuildScalaTuning(); ++uiChangeCounter; tuningChanged(); }
    }
}

// ---------------------------------------------------------------------------
void SFTunePlayerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = createState (true);
    state.setProperty ("browseFolder", browseFolder.getFullPathName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void SFTunePlayerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    // The folder chosen last is used in every project; the project's own one only if there is none (or it is gone).
    const juce::File saved (state.getProperty ("browseFolder").toString());
    if (saved.isDirectory() && settings->getLibraryFolder() == juce::File()) settings->setLibraryFolder (saved);    // from before it was remembered
    const auto remembered = settings->getLibraryFolder();
    const auto folder = remembered.isDirectory() ? remembered : saved;
    if (folder.isDirectory() && folder != browseFolder) setBrowseFolder (folder);
    if (! state.hasProperty ("tuningLock")) state.setProperty ("tuningLock", false, nullptr);      // from before v1.15.0
    applyState (state, true, false);
    if (settled) tuningMoved = true;        // the host's own undo; the timer passes it on if locked
    else if (tuningLinked) joinTuning();
    if (! settled) joinLinkedInstances();   // opened with a project, copied or pasted
    else if (isA4Linked()) a4Moved = true;  // the host's own undo
    settled = true;
}

juce::AudioProcessorEditor* SFTunePlayerProcessor::createEditor()
{
    // a new instance starts with the folder chosen last (only now: hosts also create instances just to scan the plug-in)
    if (const auto remembered = settings->getLibraryFolder(); ! browseFolder.isDirectory() && remembered.isDirectory()) setBrowseFolder (remembered);
    return new SFTunePlayerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SFTunePlayerProcessor(); }
