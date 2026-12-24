#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ID
{
    static const juce::String useFileEnv = "useFileEnv", attack = "attack", decay = "decay", sustain = "sustain",
                              release = "release", gain = "gain", bendRange = "bendRange",
                              baseNote = "baseNote", baseFreq = "baseFreq",
                              voices = "voices", glideTime = "glideTime", glideMode = "glideMode",
                              glideCurve = "glideCurve", glidePerOctave = "glidePerOctave", octave = "octave";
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
    return { p.begin(), p.end() };
}

SFTunePlayerProcessor::SFTunePlayerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    startTimerHz (10);
}

SFTunePlayerProcessor::~SFTunePlayerProcessor()
{
    alive->store (false);
    stopTimer();
}

bool SFTunePlayerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SFTunePlayerProcessor::prepareToPlay (double sampleRate, int)
{
    const juce::ScopedLock sl (engineLock);
    engine.prepare (sampleRate);
}

EngineParams SFTunePlayerProcessor::readParams() const
{
    EngineParams p;
    p.useFileEnvelope = apvts.getRawParameterValue (ID::useFileEnv)->load() > 0.5f;
    p.attack  = apvts.getRawParameterValue (ID::attack)->load();
    p.decay   = apvts.getRawParameterValue (ID::decay)->load();
    p.sustain = apvts.getRawParameterValue (ID::sustain)->load();
    p.release = apvts.getRawParameterValue (ID::release)->load();
    p.gainDb  = apvts.getRawParameterValue (ID::gain)->load();
    p.bendRangeSemis = apvts.getRawParameterValue (ID::bendRange)->load();
    p.octave    = getOctave();
    p.maxPoly   = juce::jlimit (1, 32, (int) apvts.getRawParameterValue (ID::voices)->load());
    p.glideTime = apvts.getRawParameterValue (ID::glideTime)->load();
    if (p.glideTime < 0.0005f) p.glideTime = 0.0f;
    p.glideMode  = apvts.getRawParameterValue (ID::glideMode)->load() > 0.5f ? EngineParams::GlideMode::always : EngineParams::GlideMode::legato;
    const int curve = (int) apvts.getRawParameterValue (ID::glideCurve)->load();
    p.glideCurve = curve == 1 ? EngineParams::GlideCurve::linear : curve == 2 ? EngineParams::GlideCurve::exponential : EngineParams::GlideCurve::smooth;
    p.glideTimePerOctave = apvts.getRawParameterValue (ID::glidePerOctave)->load() > 0.5f;
    return p;
}

void SFTunePlayerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    const juce::ScopedTryLock tl (engineLock);
    if (! tl.isLocked()) { buffer.clear(); return; }   // a file is being swapped in

    engine.setParams (readParams());
    engine.render (buffer, midi);
    if (engine.consumePresetChangedFlag())
    {
        presetIndex = engine.getPresetIndex();
        ++uiChangeCounter;
    }
    midi.clear();
}

// ---------------------------------------------------------------------------
void SFTunePlayerProcessor::installBank (std::shared_ptr<SoundBank> newBank, const juce::File& f, int preset, const juce::String& warnings)
{
    {
        const juce::ScopedLock sl (engineLock);
        engine.setBank (newBank, preset);
        bank = newBank;
        soundFile = f;
        presetIndex = engine.getPresetIndex();
    }
    int regions = 0;
    for (auto& p : newBank->presets) regions += (int) p.regions.size();
    status = f.getFileName() + "  -  " + juce::String ((int) newBank->presets.size()) + " preset(s), "
           + juce::String (regions) + " region(s)" + (warnings.isNotEmpty() ? "  /  " + warnings : juce::String());
    statusError = false;
    ++uiChangeCounter;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool SFTunePlayerProcessor::loadSoundFile (const juce::File& f, juce::String& message)
{
    juce::String err;
    auto newBank = SoundBankLoader::load (f, err);
    if (newBank == nullptr) { message = status = "Load failed: " + f.getFileName() + " - " + err; statusError = true; ++uiChangeCounter; return false; }
    installBank (newBank, f, 0, err);
    message = status;
    return true;
}

void SFTunePlayerProcessor::loadSoundFileAsync (const juce::File& f, int preset, bool preview, const juce::String& presetLabel)
{
    const int id = ++loadRequestId;
    loadingFile = f;
    loadingPresetLabel = presetLabel;
    loading = true;
    status = "Loading " + f.getFileName() + " ...";
    statusError = false;
    ++uiChangeCounter;

    loader.post ([this, f, preset, id, preview, presetLabel, alive = alive]
    {
        if (id != loadRequestId.load()) return;              // a newer request already exists
        juce::String err;
        auto newBank = SoundBankLoader::load (f, err);
        // a preset found by the library search is identified by its label, not by its position
        int index = preset;
        if (newBank != nullptr && presetLabel.isNotEmpty())
        {
            index = -1;
            for (int i = 0; i < (int) newBank->presets.size() && index < 0; ++i)
            {
                auto& p = newBank->presets[(size_t) i];
                if (SoundBankLoader::presetLabel (p.bank, p.program, p.name) == presetLabel) index = i;
            }
            if (index < 0) { index = 0; err = "Preset \"" + presetLabel + "\" has no playable sound"; }
        }
        juce::MessageManager::callAsync ([this, f, preset = index, id, preview, alive, newBank, err]
        {
            if (! alive->load() || id != loadRequestId.load()) return;   // superseded or plugin closed
            loading = false;
            if (newBank == nullptr)
            {
                status = "Load failed: " + f.getFileName() + " - " + err;
                statusError = true;
                ++uiChangeCounter;
                return;
            }
            installBank (newBank, f, preset, err);
            if (preview) previewSound();
        });
    });
}

void SFTunePlayerProcessor::previewSound()
{
    if (! settings->previewEnabled() || bank == nullptr) return;
    int note = 60;
    for (int d = 0; d < 24 && ! tuning.isMapped (note); ++d)   // C4 may be unmapped in a .kbm
        note = (d % 2 == 0) ? 60 + d / 2 + 1 : 60 - d / 2 - 1;
    if (previewNoteOn >= 0) keyboardState.noteOff (1, previewNoteOn, 0.0f);
    previewNoteOn = note;
    keyboardState.noteOn (1, note, 0.8f);
    juce::Timer::callAfterDelay (650, [this, note, alive = alive]
    {
        if (! alive->load() || previewNoteOn != note) return;
        keyboardState.noteOff (1, note, 0.0f);
        previewNoteOn = -1;
    });
}

juce::String SFTunePlayerProcessor::describeCurrentSound() const
{
    juce::String name = soundFile.getFileNameWithoutExtension();
    if (bank != nullptr && bank->presets.size() > 1 && juce::isPositiveAndBelow (presetIndex.load(), (int) bank->presets.size()))
        name << " / " << bank->presets[(size_t) presetIndex.load()].name;
    return name.isEmpty() ? juce::String ("Untitled") : name;
}

void SFTunePlayerProcessor::saveQuickPreset (int slot)
{
    if (! juce::isPositiveAndBelow (slot, GlobalSettings::numSlots)) return;
    auto state = apvts.copyState();
    state.setProperty ("soundFile", soundFile.getFullPathName(), nullptr);
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("tuningFile", tuningKind == TuningKind::equal ? juce::String() : tuningFile.getFullPathName(), nullptr);
    state.setProperty ("kbmFile", tuningKind == TuningKind::scala ? kbmFile.getFullPathName() : juce::String(), nullptr);
    if (auto xml = state.createXml())
        settings->setSlot (slot, describeCurrentSound(), xml->toString (juce::XmlElement::TextFormat().singleLine()));
    status = "Saved to quick preset " + juce::String (slot + 1) + ": " + describeCurrentSound();
    statusError = false;
    ++uiChangeCounter;
}

void SFTunePlayerProcessor::recallQuickPreset (int slot)
{
    auto xml = juce::parseXML (settings->getSlotXml (slot));
    if (xml == nullptr) return;
    applyState (juce::ValueTree::fromXml (*xml), false, true);
}

// Applies a saved state: parameters, sound file + preset, tuning. Used by DAW state recall and quick presets.
void SFTunePlayerProcessor::applyState (const juce::ValueTree& stateIn, bool syncLoad, bool preview)
{
    auto state = stateIn.createCopy();
    if (state.getType() == apvts.state.getType())
        apvts.replaceState (state);

    juce::String msg;
    const juce::File sf (state.getProperty ("soundFile").toString());
    const int preset = (int) state.getProperty ("preset", 0);
    if (sf.existsAsFile())
    {
        if (sf == soundFile && bank != nullptr && ! loading) { selectPreset (preset); if (preview) previewSound(); }
        else if (syncLoad) { if (loadSoundFile (sf, msg)) selectPreset (preset); }
        else loadSoundFileAsync (sf, preset, preview);
    }
    else if (sf != juce::File())
    {
        status = "File not found: " + sf.getFullPathName();
        statusError = true;
    }

    const juce::File tf (state.getProperty ("tuningFile").toString());
    if (tf.existsAsFile())
    {
        loadTuningFile (tf, msg);
        const juce::File kf (state.getProperty ("kbmFile").toString());
        if (kf.existsAsFile()) loadTuningFile (kf, msg);
    }
    else resetTuning();
    ++uiChangeCounter;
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

void SFTunePlayerProcessor::selectPreset (int index)
{
    const juce::ScopedLock sl (engineLock);
    engine.setPreset (index);
    presetIndex = engine.getPresetIndex();
    ++uiChangeCounter;
}

juce::StringArray SFTunePlayerProcessor::getPresetNames() const
{
    juce::StringArray names;
    if (auto b = bank)
        for (auto& p : b->presets)
            names.add (SoundBankLoader::presetLabel (p.bank, p.program, p.name));
    return names;
}

int SFTunePlayerProcessor::getNumPrograms() { return bank != nullptr ? std::max (1, (int) bank->presets.size()) : 1; }
int SFTunePlayerProcessor::getCurrentProgram() { return presetIndex.load(); }
void SFTunePlayerProcessor::setCurrentProgram (int index) { if (bank != nullptr) selectPreset (index); }
const juce::String SFTunePlayerProcessor::getProgramName (int index)
{
    if (bank != nullptr && juce::isPositiveAndBelow (index, (int) bank->presets.size())) return bank->presets[(size_t) index].name;
    return "Default";
}

// ---------------------------------------------------------------------------
void SFTunePlayerProcessor::pushTuning (const TuningTable& t)
{
    tuning = t;
    const juce::ScopedLock sl (engineLock);
    engine.setTuning (t);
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
        message = "Tuning: " + t.name + (t.description.isNotEmpty() ? "  " + t.description : juce::String());
    }
    else { message = "Unsupported tuning file (.scl / .kbm / .tun)"; return false; }

    ++uiChangeCounter;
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
}

juce::String SFTunePlayerProcessor::getTuningName() const { return tuning.name; }

int SFTunePlayerProcessor::getOctave() const { return juce::roundToInt (apvts.getRawParameterValue (ID::octave)->load()); }

double SFTunePlayerProcessor::getKeyFrequency (int key) const
{
    return juce::isPositiveAndBelow (key, 128) ? tuning.freq[(size_t) key] : 0.0;
}

void SFTunePlayerProcessor::timerCallback()
{
    // Base note / frequency only matter for .scl without .kbm; recompute on the message thread.
    const int bn = (int) apvts.getRawParameterValue (ID::baseNote)->load();
    const double bf = apvts.getRawParameterValue (ID::baseFreq)->load();
    if (bn != lastBaseNote || std::abs (bf - lastBaseFreq) > 1.0e-9)
    {
        lastBaseNote = bn; lastBaseFreq = bf;
        if (tuningKind == TuningKind::scala && ! scalaHasKbm) { rebuildScalaTuning(); ++uiChangeCounter; }
    }
}

// ---------------------------------------------------------------------------
void SFTunePlayerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("soundFile", soundFile.getFullPathName(), nullptr);
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("tuningFile", tuningFile.getFullPathName(), nullptr);
    state.setProperty ("browseFolder", browseFolder.getFullPathName(), nullptr);
    state.setProperty ("kbmFile", tuningKind == TuningKind::scala ? kbmFile.getFullPathName() : juce::String(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void SFTunePlayerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    const juce::File bf (state.getProperty ("browseFolder").toString());
    if (bf.isDirectory()) setBrowseFolder (bf);
    applyState (state, true, false);
}

juce::AudioProcessorEditor* SFTunePlayerProcessor::createEditor() { return new SFTunePlayerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SFTunePlayerProcessor(); }
