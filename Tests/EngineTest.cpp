// Offline engine test: loads soundfonts + tunings, renders notes and measures the pitch.
#include "Arpeggiator.h"
#include "SynthEngine.h"
#include "UpdateChecker.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

static int failures = 0;

static double measureFreq (const juce::AudioBuffer<float>& b, double sr, int from, int to)
{
    const float* x = b.getReadPointer (0);
    double first = -1, last = -1; int crossings = 0;
    for (int i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0) first = t; else ++crossings;
            last = t;
        }
    return crossings > 0 ? crossings * sr / (last - first) : 0.0;
}

static float rms (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0; const float* x = b.getReadPointer (0);
    for (int i = from; i < to; ++i) s += x[i] * x[i];
    return (float) std::sqrt (s / std::max (1, to - from));
}

static juce::AudioBuffer<float> play (SynthEngine& e, int note, double sr, double holdSec, double totalSec, int vel = 100)
{
    const int total = (int) (sr * totalSec), block = 512;
    juce::AudioBuffer<float> out (2, total), tmp (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        tmp.setSize (2, n, false, false, true);
        juce::MidiBuffer m;
        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), 0);
        const int offAt = (int) (holdSec * sr);
        if (offAt >= pos && offAt < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, note), offAt - pos);
        e.render (tmp, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, tmp, c, 0, n);
    }
    return out;
}

static void check (const char* what, double got, double expect, double tolCents = 1.0)
{
    const double cents = (got > 0 && expect > 0) ? 1200.0 * std::log2 (got / expect) : 9999.0;
    const bool ok = std::abs (cents) <= tolCents;
    if (! ok) ++failures;
    std::printf ("%s %-46s expected %10.4f Hz  got %10.4f Hz  (%+.3f c)\n", ok ? "[OK]  " : "[FAIL]", what, expect, got, cents);
}

static void checkTrue (const char* what, bool cond, const juce::String& detail = {})
{
    if (! cond) ++failures;
    std::printf ("%s %s %s\n", cond ? "[OK]  " : "[FAIL]", what, detail.toRawUTF8());
}

struct Ev { double t; juce::MidiMessage m; };
static juce::AudioBuffer<float> renderEvents (SynthEngine& e, double sr, double totalSec, std::vector<Ev> evs)
{
    const int total = (int) (sr * totalSec), block = 256;
    juce::AudioBuffer<float> out (2, total), tmp (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        tmp.setSize (2, n, false, false, true);
        juce::MidiBuffer m;
        for (auto& ev : evs)
        {
            const int at = (int) (ev.t * sr);
            if (at >= pos && at < pos + n) m.addEvent (ev.m, at - pos);
        }
        e.render (tmp, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, tmp, c, 0, n);
    }
    return out;
}
static juce::MidiMessage on (int n)  { return juce::MidiMessage::noteOn (1, n, (juce::uint8) 100); }
static juce::MidiMessage off (int n) { return juce::MidiMessage::noteOff (1, n); }
static double hz (int key) { return 440.0 * std::pow (2.0, (key - 69) / 12.0); }

int main (int argc, char** argv)
{
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const double sr = 48000.0;

    // ---------------- SF2 ----------------
    juce::String err;
    auto sf2 = SoundBankLoader::load (dir.getChildFile ("sine.sf2"), err);
    checkTrue ("SF2 loads", sf2 != nullptr, err);
    if (sf2 == nullptr) return 1;
    checkTrue ("SF2 has 2 presets", sf2->presets.size() == 2, juce::String ((int) sf2->presets.size()));

    SynthEngine e;
    e.prepare (sr);
    EngineParams p; p.attack = 0.001f; p.decay = 0.01f; p.sustain = 1.0f; p.release = 0.05f;
    e.setParams (p);
    e.setBank (sf2, 0);

    auto measureNote = [&] (int note) { auto b = play (e, note, sr, 0.9, 1.0); return measureFreq (b, sr, (int) (0.2 * sr), (int) (0.8 * sr)); };

    check ("SF2 12-TET A4 (69)", measureNote (69), 440.0);
    check ("SF2 12-TET C4 (60)", measureNote (60), 261.6256);
    check ("SF2 12-TET A5 (81)", measureNote (81), 880.0);
    e.setPreset (1);
    check ("SF2 preset-level coarseTune +12 on A4", measureNote (69), 880.0);
    e.setPreset (0);

    // loop: still sounding after the sample's natural length (1 s of data, render 1.5 s held)
    {
        auto b = play (e, 69, sr, 1.45, 1.5);
        checkTrue ("SF2 loop sustains past sample end", rms (b, (int) (1.2 * sr), (int) (1.4 * sr)) > 0.05f);
    }
    // ADSR: release brings it to silence; sustain level honoured
    {
        EngineParams q = p; q.sustain = 0.25f; q.decay = 0.05f; q.release = 0.1f;
        e.setParams (q);
        auto b = play (e, 69, sr, 0.5, 1.2);
        const float sus = rms (b, (int) (0.3 * sr), (int) (0.45 * sr));
        const float peak = rms (b, 0, (int) (0.003 * sr) + 1);
        auto bFull = (e.setParams (p), play (e, 69, sr, 0.5, 0.6));
        const float full = rms (bFull, (int) (0.3 * sr), (int) (0.45 * sr));
        checkTrue ("ADSR sustain 25% ~ 0.25x amplitude", std::abs (sus / full - 0.25f) < 0.02f, juce::String (sus / full, 3));
        checkTrue ("ADSR release -> silence", rms (b, (int) (1.0 * sr), (int) (1.2 * sr)) < 1e-4f, juce::String (rms (b, (int) (1.0 * sr), (int) (1.2 * sr))));
        (void) peak;
        checkTrue ("voices freed after release", e.activeVoiceCount() == 0, juce::String (e.activeVoiceCount()));
    }

    // ---------------- Tunings ----------------
    {
        ScalaScale s; checkTrue ("19edo.scl parses", s.parse (dir.getChildFile ("19edo.scl").loadFileAsString(), err), err);
        KeyboardMapping k; k.middleNote = k.referenceNote = 60; k.referenceFreq = 261.6255653;
        auto t = TuningLoader::fromScala (s, k);
        e.setTuning (t);
        check ("19-EDO key 60 (base)", measureNote (60), 261.6255653);
        check ("19-EDO key 61 (+1 step = 63.16c)", measureNote (61), 261.6255653 * std::pow (2.0, 1.0 / 19.0));
        check ("19-EDO key 79 (+19 steps = octave)", measureNote (79), 523.2511306);
        check ("19-EDO key 50 (-10 steps)", measureNote (50), 261.6255653 * std::pow (2.0, -10.0 / 19.0));

        k.middleNote = k.referenceNote = 69; k.referenceFreq = 432.0;     // base note / freq change
        e.setTuning (TuningLoader::fromScala (s, k));
        check ("19-EDO base A4=432, key 70", measureNote (70), 432.0 * std::pow (2.0, 1.0 / 19.0));
    }
    {
        ScalaScale s; s.parse (dir.getChildFile ("just.scl").loadFileAsString(), err);
        KeyboardMapping k; checkTrue ("whitekeys.kbm parses", k.parse (dir.getChildFile ("whitekeys.kbm").loadFileAsString(), err), err);
        auto t = TuningLoader::fromScala (s, k);
        e.setTuning (t);
        check ("Just+kbm A4 = reference 440", measureNote (69), 440.0);
        check ("Just+kbm C4 = 440 * 3/5", measureNote (60), 264.0);
        check ("Just+kbm E4 = 264 * 5/4", measureNote (64), 330.0);
        check ("Just+kbm C5 = 528", measureNote (72), 528.0);
        checkTrue ("Just+kbm C#4 unmapped -> silent", ! t.isMapped (61) && rms (play (e, 61, sr, 0.3, 0.4), 0, (int) (0.3 * sr)) == 0.0f);
    }
    {
        TuningTable t; checkTrue ("plus25.tun parses", TuningLoader::loadTun (dir.getChildFile ("plus25.tun").loadFileAsString(), t, err), err);
        e.setTuning (t);
        check ("TUN key 69 = 440 * 2^(25/1200)", measureNote (69), 440.0 * std::pow (2.0, 25.0 / 1200.0));
        check ("TUN [Exact Tuning] key 60 = 6013.6863c", measureNote (60), 8.1757989156 * std::pow (2.0, 6013.6863 / 1200.0));
    }
    e.setTuning (TuningTable::equalTemperament());

    // ---------------- SFZ ----------------
    auto sfz = SoundBankLoader::load (dir.getChildFile ("test.sfz"), err);
    checkTrue ("SFZ loads (default_path, #define, spaces in path, note names)", sfz != nullptr, err);
    if (sfz != nullptr)
    {
        checkTrue ("SFZ has 2 regions", sfz->presets[0].regions.size() == 2, juce::String ((int) sfz->presets[0].regions.size()));
        e.setBank (sfz, 0);
        const double base = 220.5;  // sample's real pitch, mapped to key 57
        check ("SFZ key 57 (keycenter)", measureNote (57), base);
        check ("SFZ key 62 (+5 st)", measureNote (62), base * std::pow (2.0, 5.0 / 12.0));
        check ("SFZ key 69 (region 2, tune +50c)", measureNote (69), base * std::pow (2.0, (12 + 0.5) / 12.0));
        auto b = play (e, 57, sr, 1.4, 1.5);
        checkTrue ("SFZ loop_continuous sustains", rms (b, (int) (1.1 * sr), (int) (1.35 * sr)) > 0.05f);

        // file envelope from SFZ (ampeg_release=0.2)
        EngineParams q = p; q.useFileEnvelope = true; e.setParams (q);
        auto r = play (e, 57, sr, 0.3, 1.0);
        checkTrue ("SFZ file envelope: still audible 50ms after note-off", rms (r, (int) (0.34 * sr), (int) (0.36 * sr)) > 0.01f);
        checkTrue ("SFZ file envelope: silent after release", rms (r, (int) (0.8 * sr), (int) (1.0 * sr)) < 1e-4f);

        // microtonal on SFZ
        ScalaScale s; s.parse (dir.getChildFile ("19edo.scl").loadFileAsString(), err);
        KeyboardMapping k;
        e.setParams (p);
        e.setTuning (TuningLoader::fromScala (s, k));
        check ("SFZ + 19-EDO key 61", measureNote (61), base * std::pow (2.0, (60 - 57) / 12.0) * std::pow (2.0, 1.0 / 19.0));
    }

    // ---------------- Portamento / voices ----------------
    {
        e.setBank (sf2, 0);
        e.setTuning (TuningTable::equalTemperament());
        auto f = [&] (const juce::AudioBuffer<float>& b, double a, double z) { return measureFreq (b, sr, (int) (a * sr), (int) (z * sr)); };

        EngineParams g = p; g.maxPoly = 1; g.glideTime = 0.2f; g.glideMode = EngineParams::GlideMode::legato;
        e.setParams (g);
        auto b = renderEvents (e, sr, 1.6, { { 0.0, on (60) }, { 0.5, on (72) }, { 1.0, off (72) }, { 1.5, off (60) } });
        check ("Mono: first note C4 before glide", f (b, 0.2, 0.48), hz (60));
        const double mid = f (b, 0.58, 0.62);
        checkTrue ("Mono legato glide: halfway pitch between C4 and C5", mid > hz (60) * 1.2 && mid < hz (72) * 0.85, juce::String (mid, 2) + " Hz");
        check ("Mono legato glide: arrives at C5", f (b, 0.75, 0.98), hz (72));
        check ("Mono: release C5 while C4 held -> glides back to C4", f (b, 1.25, 1.48), hz (60));
        {
            // pitch must move monotonically (no jumps) during the glide: check 10 ms windows
            double prev = 0; bool mono = true;
            for (double t = 0.51; t < 0.70; t += 0.01) { const double x = f (b, t, t + 0.012); if (prev > 0 && x < prev - 1.0) mono = false; prev = x; }
            checkTrue ("Mono legato glide is smooth/monotonic", mono);
        }
        // legato: the envelope is not restarted (no dip in level around the second note-on)
        checkTrue ("Mono legato: no retrigger dip", rms (b, (int) (0.50 * sr), (int) (0.52 * sr)) > 0.8f * rms (b, (int) (0.40 * sr), (int) (0.42 * sr)));

        // legato mode: detached notes do NOT glide
        auto d = renderEvents (e, sr, 1.0, { { 0.0, on (60) }, { 0.3, off (60) }, { 0.4, on (72) }, { 0.95, off (72) } });
        check ("Legato mode: separate notes jump (no glide)", f (d, 0.41, 0.45), hz (72));
        // always mode: detached notes DO glide
        g.glideMode = EngineParams::GlideMode::always; e.setParams (g);
        auto a = renderEvents (e, sr, 1.0, { { 0.0, on (60) }, { 0.3, off (60) }, { 0.4, on (72) }, { 0.95, off (72) } });
        checkTrue ("Always mode: separate notes glide", f (a, 0.42, 0.46) < hz (72) * 0.9, juce::String (f (a, 0.42, 0.46), 2));
        check ("Always mode: arrives", f (a, 0.7, 0.9), hz (72));

        // poly with glide (Always): new chord voice starts from last pitch
        g.maxPoly = 8; e.setParams (g);
        auto pg = renderEvents (e, sr, 1.0, { { 0.0, on (69) }, { 0.3, off (69) }, { 0.35, on (81) }, { 0.95, off (81) } });
        check ("Poly glide arrives at A5", f (pg, 0.7, 0.9), 880.0);

        // polyphony limit: 3 notes with maxPoly 2 -> oldest is cut
        g.glideTime = 0.0f; g.maxPoly = 2; e.setParams (g);
        renderEvents (e, sr, 0.3, { { 0.0, on (60) }, { 0.05, on (64) }, { 0.1, on (67) } });
        checkTrue ("Voices=2: only 2 notes sounding after 3 key presses", e.activeVoiceCount() == 2, juce::String (e.activeVoiceCount()));
        e.allNotesOff (true);

        // microtonal glide (19-EDO): ends exactly on the tuned pitch
        ScalaScale s19; s19.parse (dir.getChildFile ("19edo.scl").loadFileAsString(), err);
        KeyboardMapping k; e.setTuning (TuningLoader::fromScala (s19, k));
        g.maxPoly = 1; g.glideTime = 0.1f; g.glideMode = EngineParams::GlideMode::legato; e.setParams (g);
        auto m19 = renderEvents (e, sr, 0.8, { { 0.0, on (60) }, { 0.2, on (65) }, { 0.75, off (65) }, { 0.76, off (60) } });
        check ("19-EDO glide C4 -> key 65 (+5 steps)", f (m19, 0.45, 0.7), 261.6255653 * std::pow (2.0, 5.0 / 19.0));
        e.setTuning (TuningTable::equalTemperament());
        e.setParams (p);
    }

    // ---------------- Octave ----------------
    {
        juce::String err;
        const double sr = 48000.0;
        auto fr = [&] (SynthEngine& en, int note) { en.allNotesOff (true); auto b = play (en, note, sr, 0.5, 0.6); return measureFreq (b, sr, (int) (0.1 * sr), (int) (0.45 * sr)); };
        SynthEngine e; e.prepare (sr);
        e.setBank (SoundBankLoader::load (dir.getChildFile ("sine.sf2"), err), 0);
        EngineParams p;
        for (int oct = -2; oct <= 2; ++oct)
        {
            p.octave = oct; e.setParams (p);
            check (("Octave " + juce::String (oct) + ": A4").toRawUTF8(), fr (e, 69), 440.0 * std::pow (2.0, oct));
        }
        p.octave = 0;
        for (int st : { -12, -5, 1, 7, 12 })
        {
            p.transpose = st; e.setParams (p);
            check (("Transpose " + juce::String (st) + ": A4").toRawUTF8(), fr (e, 69), 440.0 * std::exp2 (st / 12.0));
        }
        p.octave = -1; p.transpose = 3; e.setParams (p);
        check ("Octave -1, transpose +3", fr (e, 69), 220.0 * std::exp2 (3.0 / 12.0));
        p.transpose = 0;
        ScalaScale s19; s19.parse (dir.getChildFile ("19edo.scl").loadFileAsString(), err);
        KeyboardMapping k; e.setTuning (TuningLoader::fromScala (s19, k));
        p.octave = 0; p.transpose = 2; e.setParams (p);
        check ("Transpose +2 in 19-EDO: key 65", fr (e, 65), 261.6255653 * std::exp2 (5.0 / 19.0 + 2.0 / 12.0));
        p.transpose = 0; p.octave = 1; e.setParams (p);
        check ("Octave +1 in 19-EDO: key 65 is exactly 2:1", fr (e, 65), 2.0 * 261.6255653 * std::pow (2.0, 5.0 / 19.0));
        e.setTuning (TuningTable::equalTemperament());

        // glide keeps working below pitch 0 and ends in the shifted octave; note-off releases the right voice
        p.octave = -2; p.maxPoly = 1; p.glideTime = 0.1f; e.setParams (p);
        auto g = renderEvents (e, sr, 0.8, { { 0.0, juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100) }, { 0.2, juce::MidiMessage::noteOn (1, 81, (juce::uint8) 100) },
                                             { 0.75, juce::MidiMessage::noteOff (1, 81) }, { 0.76, juce::MidiMessage::noteOff (1, 69) } });
        check ("Octave -2 with glide A4 -> A5", measureFreq (g, sr, (int) (0.45 * sr), (int) (0.7 * sr)), 220.0);

        // key ranges: an instrument that only covers keys 60-71, plus an unpitched drum on key 40
        auto bank = std::make_shared<SoundBank> (*SoundBankLoader::load (dir.getChildFile ("sine.sf2"), err));
        auto proto = bank->presets[0].regions[0];
        auto& regs = bank->presets[0].regions; regs.clear();
        auto a = proto; a.loKey = 60; a.hiKey = 71; regs.push_back (a);
        auto d = proto; d.loKey = d.hiKey = 40; d.keyTrack = 0.0f; regs.push_back (d);
        SynthEngine e2; e2.prepare (sr); e2.setBank (bank, 0);
        EngineParams q; e2.setParams (q);
        const double drum = fr (e2, 40);
        q.octave = 1; e2.setParams (q);
        check ("Octave +1 beyond the sampled range still sounds", fr (e2, 69), 880.0);
        check ("Octave leaves unpitched sounds alone", fr (e2, 40), drum);
        q.octave = 0; q.transpose = 5; e2.setParams (q);
        check ("Transpose beyond the sampled range still sounds", fr (e2, 69), 440.0 * std::exp2 (5.0 / 12.0));
        check ("Transpose leaves unpitched sounds alone", fr (e2, 40), drum);
        renderEvents (e2, sr, 1.2, { { 0.0, juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100) }, { 0.2, juce::MidiMessage::noteOff (1, 69) } });
        checkTrue ("Octave: note-off releases the note", e2.activeVoiceCount() == 0);
    }

    // ---------------- Arpeggiator ----------------
    {
        using MM = juce::MidiMessage;
        struct Ev { double at; MM m; };                 // seconds in, quarter notes (120 bpm) out
        struct Note { int note; double start, end; };
        // 'host': quarter-note position at the first sample, or NaN when stopped. 'loopAt': jumps back to 0 there.
        auto run = [] (Arpeggiator& a, ArpParams p, std::vector<Ev> evs, double seconds, double host = std::nan (""), double loopAt = 1.0e9)
        {
            const double fs = 48000.0; const int block = 441;
            std::vector<Note> notes; std::map<int, size_t> open;
            double ppq = host;
            for (int pos = 0; pos < (int) (seconds * fs); pos += block)
            {
                juce::MidiBuffer m;
                for (auto& e : evs) { const int s = (int) (e.at * fs); if (s >= pos && s < pos + block) m.addEvent (e.m, s - pos); }
                const double now = ppq;
                a.process (m, block, fs, 120.0, std::isnan (host) ? nullptr : &now, p, 60);
                for (const auto meta : m)
                {
                    const auto msg = meta.getMessage(); const double t = (pos + meta.samplePosition) / fs * 2.0;
                    if (msg.isNoteOn()) { open[msg.getNoteNumber()] = notes.size(); notes.push_back ({ msg.getNoteNumber(), t, -1.0 }); }
                    if (msg.isNoteOff()) { auto it = open.find (msg.getNoteNumber()); if (it != open.end()) { notes[it->second].end = t; open.erase (it); } }
                }
                ppq += block / fs * 2.0;
                if (ppq >= loopAt) ppq -= loopAt;
            }
            return notes;
        };
        auto on  = [] (double t, int n, int ch = 1) { return Ev { t, MM::noteOn (ch, n, (juce::uint8) 90) }; };
        auto off = [] (double t, int n, int ch = 1) { return Ev { t, MM::noteOff (ch, n) }; };
        auto names = [] (const std::vector<Note>& ns) { juce::String s; for (auto& n : ns) s << n.note << " "; return s.trim(); };
        auto near = [] (double a, double b) { return std::abs (a - b) < 0.0002; };
        const std::vector<Ev> chord { on (0.0, 60), on (0.0, 67), on (0.0, 64), off (1.25, 60), off (1.25, 64), off (1.25, 67) };    // 5 eighths
        ArpParams p; p.on = true;

        const char* expected[] = { "60 64 67 60 64", "67 64 60 67 64", "60 64 67 64 60", "67 64 60 64 67", "60 67 64 60 67" };
        for (int mode = 0; mode < 5; ++mode)
            for (double host : { std::nan (""), 8.0, 7.9999999 })
            {
                Arpeggiator a; p.mode = mode;
                const auto ns = run (a, p, chord, 2.0, host);
                bool grid = ns.size() == 5;
                for (size_t i = 0; grid && i < ns.size(); ++i) grid = near (ns[i].start, 0.5 * (double) i) && near (ns[i].end, 0.5 * (double) i + 0.5);
                checkTrue (("Arp " + ArpParams::modeNames()[mode] + (std::isnan (host) ? " (stopped)" : " (playing)")).toRawUTF8(), names (ns) == expected[mode] && grid, names (ns));
            }

        p.mode = ArpParams::upDown;
        for (double length : { 0.05, 0.4, 1.2, 2.0 })
        {
            Arpeggiator a; p.length = length;
            const auto ns = run (a, p, chord, 3.0, 0.0);
            bool good = ns.size() == 5;
            for (size_t i = 0; good && i < ns.size(); ++i) good = near (ns[i].start, 0.5 * (double) i) && near (ns[i].end, 0.5 * (double) i + 0.5 * length);
            checkTrue (("Arp note length " + juce::String (length * 100) + " %").toRawUTF8(), good);
        }
        {
            Arpeggiator a; p.length = 2.0;
            const auto ns = run (a, p, { on (0.0, 60), off (1.0, 60) }, 2.0);
            bool good = ns.size() == 4;
            for (size_t i = 0; good && i < ns.size(); ++i) good = ns[i].end > ns[i].start && (i == 3 || ns[i].end <= ns[i + 1].start);
            checkTrue ("Arp: one key with long notes repeats without hanging", good);
        }
        p.length = 1.0; p.mode = ArpParams::up;
        for (auto& r : ArpParams::rates())
        {
            Arpeggiator a; p.step = r.quarters;
            const auto ns = run (a, p, { on (0.0, 60), on (0.0, 64) }, 8.0, 0.0);
            bool good = (int) ns.size() == (int) std::ceil (16.0 / r.quarters - 1.0e-6) || (int) ns.size() == (int) std::ceil (16.0 / r.quarters - 1.0e-6) + 1;
            for (size_t i = 0; good && i < ns.size(); ++i) good = near (ns[i].start, r.quarters * (double) i);
            checkTrue (("Arp rate " + juce::String (r.name)).toRawUTF8(), good, juce::String ((int) ns.size()) + " notes");
        }
        p.step = 0.5;
        {
            Arpeggiator a; p.octaves = 3; p.keysPerOctave = 19;
            const auto ns = run (a, p, { on (0.0, 40), on (0.0, 45), off (1.5, 40), off (1.5, 45) }, 2.0);
            checkTrue ("Arp octaves follow the tuning (19 keys)", names (ns) == "40 45 59 64 78 83", names (ns));
            p.octaves = 4; p.keysPerOctave = 12;
            Arpeggiator b;
            checkTrue ("Arp octaves stop at the top key", names (run (b, p, { on (0.0, 110), off (1.0, 110) }, 1.5)) == "110 122 110 122");
            p.octaves = 1;
        }
        {
            Arpeggiator a;                              // 30 ms late: starts at once, then on the beat
            const auto ns = run (a, p, { on (0.03, 60), on (0.035, 64) }, 0.95, 0.0);
            checkTrue ("Arp: a late key joins the beat", ns.size() == 4 && near (ns[0].start, 0.06) && near (ns[1].start, 0.5) && near (ns[2].start, 1.0));
            Arpeggiator b;                              // 30 ms early
            const auto e = run (b, p, { on (0.22, 60), on (0.225, 64) }, 0.95, 0.0);
            checkTrue ("Arp: an early key is not doubled on the beat", e.size() == 3 && near (e[0].start, 0.44) && near (e[1].start, 1.0));
            Arpeggiator c;                              // looping over 2 quarters with the keys held
            const auto l = run (c, p, { on (0.0, 60), on (0.0, 64) }, 4.0, 0.0, 2.0);
            bool closed = true; for (size_t i = 0; i + 2 < l.size(); ++i) closed = closed && l[i].end > l[i].start && l[i].end - l[i].start < 0.6;
            checkTrue ("Arp: looping playback keeps going, no hanging notes", l.size() >= 15 && l.size() <= 17 && closed, juce::String ((int) l.size()));
        }
        {
            Arpeggiator a; p.mode = ArpParams::random;
            const auto ns = run (a, p, { on (0.0, 60), on (0.0, 64), on (0.0, 67) }, 20.0);
            bool repeats = false; std::set<int> seen;
            for (size_t i = 0; i < ns.size(); ++i) { seen.insert (ns[i].note); repeats = repeats || (i > 0 && ns[i].note == ns[i - 1].note); }
            checkTrue ("Arp random: every key, none twice in a row", seen.size() == 3 && ! repeats);
            p.mode = ArpParams::up;
        }
        {
            Arpeggiator a; auto o = p; o.on = false;
            const auto plain = run (a, o, { on (0.1, 60), on (0.1, 64) }, 0.5);
            checkTrue ("Arp off: keys pass straight through", names (plain) == "60 64" && near (plain[0].start, 0.2));
            const auto started = run (a, p, {}, 0.95);     // switched on with the keys still down
            checkTrue ("Arp switched on while keys are held", names (started) == "60 64 60 64");
            const auto stopped = run (a, o, {}, 0.5);
            checkTrue ("Arp switched off: silence", stopped.empty());
        }
        {
            Arpeggiator a;
            const auto ns = run (a, p, { on (0.0, 60, 16), off (0.65, 60, 16) }, 1.0);
            checkTrue ("Arp leaves the preview sound alone", ns.size() == 1 && near (ns[0].end, 1.3));
            Arpeggiator b;
            const auto s = run (b, p, { on (0.0, 60), { 0.6, MM::allNotesOff (1) } }, 1.0);
            checkTrue ("Arp: all notes off stops it", s.size() == 3 && s.back().end > 0);
        }
        // overlapping notes slide with Max Voices 1
        {
            SynthEngine e; e.prepare (sr);
            juce::String loadError;
            e.setBank (SoundBankLoader::load (dir.getChildFile ("sine.sf2"), loadError), 0);
            auto freqAfterStep = [&] (double length)
            {
                EngineParams q; q.maxPoly = 1; q.glideTime = 1.0f; q.attack = 0.001f; e.setParams (q); e.allNotesOff (true);
                Arpeggiator a; auto o = p; o.length = length; o.step = 1.0;
                const int block = 256; juce::AudioBuffer<float> out (2, block * 200), tmp (2, block);
                for (int b = 0; b < 200; ++b)
                {
                    juce::MidiBuffer m;
                    if (b == 0) { m.addEvent (MM::noteOn (1, 57, (juce::uint8) 100), 0); m.addEvent (MM::noteOn (1, 69, (juce::uint8) 100), 0); }
                    a.process (m, block, sr, 120.0, nullptr, o, -1);
                    e.render (tmp, m);
                    for (int c = 0; c < 2; ++c) out.copyFrom (c, b * block, tmp, c, 0, block);
                }
                return measureFreq (out, sr, (int) (0.52 * sr), (int) (0.57 * sr));
            };
            const double sliding = freqAfterStep (1.2), jumping = freqAfterStep (0.9);
            checkTrue ("Arp length 120 % + Max Voices 1: slides", sliding > 215 && sliding < 260, juce::String (sliding, 1) + " Hz");
            checkTrue ("Arp length 90 %: jumps", std::abs (jumping - 440.0) < 5.0, juce::String (jumping, 1) + " Hz");
        }
    }

    // ---------------- A4 and detune ----------------
    {
        juce::String e1;
        auto bank = std::make_shared<SoundBank> (*SoundBankLoader::load (dir.getChildFile ("sine.sf2"), e1));
        auto drum = bank->presets[0].regions[0]; drum.loKey = drum.hiKey = 40; drum.keyTrack = 0.0f;
        for (auto& r : bank->presets[0].regions) r.loKey = 41;
        bank->presets[0].regions.push_back (drum);
        SynthEngine s; s.prepare (sr); s.setBank (bank, 0);
        EngineParams q; q.attack = 0.001f; q.sustain = 1.0f; s.setParams (q);
        auto f = [&] (int n) { auto b = play (s, n, sr, 0.9, 1.0); return measureFreq (b, sr, (int) (0.2 * sr), (int) (0.8 * sr)); };
        const double drumFreq = f (40);
        q.tuneSemis = 12.0f * std::log2 (442.0f / 440.0f); s.setParams (q);
        check ("A4 = 442: A4", f (69), 442.0);
        check ("A4 = 442: C4", f (60), 261.6255653 * 442.0 / 440.0);
        check ("A4 = 442 leaves unpitched sounds alone", f (40), drumFreq);
        q.detuneSemis = -0.123f; s.setParams (q);
        check ("A4 = 442, detune -12.3 cents", f (69), 442.0 * std::exp2 (-12.3 / 1200.0));
        q.octave = 1; s.setParams (q);
        check ("... one octave up", f (69), 884.0 * std::exp2 (-12.3 / 1200.0));
    }

    // ---------------- Hanging notes ----------------
    {
        using MM = juce::MidiMessage;
        juce::String e1;
        auto bank = SoundBankLoader::load (dir.getChildFile ("sine.sf2"), e1);
        auto settle = [&] (SynthEngine& s, juce::MidiBuffer m, double seconds)
        {
            juce::AudioBuffer<float> b (2, 256);
            for (int i = 0; i < (int) (seconds * sr / 256); ++i) { s.render (b, m); m.clear(); }
        };
        auto send = [] (std::initializer_list<MM> ms) { juce::MidiBuffer b; for (auto& m : ms) b.addEvent (m, 0); return b; };
        auto key = [] (int ch, int n) { return MM::noteOn (ch, n, (juce::uint8) 100); };
        EngineParams q; q.attack = 0.001f; q.release = 0.02f; q.sustain = 1.0f;
        {
            auto mono = q; mono.maxPoly = 1;
            SynthEngine s; s.prepare (sr); s.setBank (bank, 0); s.setParams (mono);
            settle (s, send ({ key (16, 60) }), 0.1);               // preview sound
            settle (s, send ({ key (1, 64) }), 0.1);                // a key pressed while it sounds
            settle (s, send ({ MM::noteOff (16, 60) }), 0.1);
            checkTrue ("Mono: key pressed during the preview keeps sounding", s.activeVoiceCount() > 0);
            settle (s, send ({ MM::noteOff (1, 64) }), 0.3);
            checkTrue ("Mono: ... and stops when released", s.activeVoiceCount() == 0);
            settle (s, send ({ key (1, 64) }), 0.1);
            settle (s, send ({ key (16, 60) }), 0.1);
            settle (s, send ({ MM::noteOff (16, 60) }), 0.1);
            settle (s, send ({ MM::noteOff (1, 64) }), 0.3);
            checkTrue ("Mono: preview while a key is held", s.activeVoiceCount() == 0);
        }
        {
            auto looped = std::make_shared<SoundBank> (*bank);      // a release sample that contains a loop
            auto r = looped->presets[0].regions[0]; r.trigger = Trigger::release; r.loopMode = LoopMode::continuous;
            looped->presets[0].regions.push_back (r);
            SynthEngine s; s.prepare (sr); s.setBank (looped, 0); s.setParams (q);
            settle (s, send ({ key (1, 60) }), 0.1);
            settle (s, send ({ MM::noteOff (1, 60) }), 6.0);
            checkTrue ("Release sample with a loop ends", s.activeVoiceCount() == 0);
        }
        // anything at all, then every key and the pedal up: silence
        int hanging = 0; juce::String firstSeed;
        for (int seed = 0; seed < 400; ++seed)
        {
            juce::Random rng (seed);
            SynthEngine s; s.prepare (sr); s.setBank (bank, 0);
            Arpeggiator a; ArpParams ap; auto ep = q;
            int preview = -1;
            std::set<int> down;
            juce::AudioBuffer<float> b (2, 256);
            auto block = [&] (juce::MidiBuffer m)
            {
                a.process (m, 256, sr, 140.0, nullptr, ap, preview);
                s.setParams (ep); s.render (b, m);
            };
            for (int step = 0; step < 150; ++step)
            {
                juce::MidiBuffer m;
                const int n = 58 + rng.nextInt (6);
                switch (rng.nextInt (12))
                {
                    case 0: case 1: case 2: case 3: m.addEvent (key (1, n), rng.nextInt (256)); down.insert (n); break;
                    case 4: case 5: case 6: m.addEvent (MM::noteOff (1, n), rng.nextInt (256)); down.erase (n); break;
                    case 7: if (preview < 0) { preview = 60; m.addEvent (key (16, 60), 0); } else { m.addEvent (MM::noteOff (16, 60), 0); } break;
                    case 8: ep.maxPoly = rng.nextBool() ? 1 : 1 + rng.nextInt (4); ep.glideTime = rng.nextBool() ? 0.05f : 0.0f; break;
                    case 9: ap.on = rng.nextBool(); ap.step = 0.125; ap.length = 0.2 + rng.nextDouble() * 1.8; ap.mode = rng.nextInt (6); break;
                    case 10: m.addEvent (MM::controllerEvent (1, 64, rng.nextBool() ? 127 : 0), rng.nextInt (256)); break;
                    default: ep.octave = rng.nextInt (3) - 1; break;
                }
                const bool previewEnds = m.getNumEvents() > 0 && preview >= 0 && (*m.begin()).getMessage().isNoteOff() && (*m.begin()).getMessage().getChannel() == 16;
                block (m);
                if (previewEnds) preview = -1;
            }
            juce::MidiBuffer up;
            for (int n : down) up.addEvent (MM::noteOff (1, n), 0);
            if (preview >= 0) up.addEvent (MM::noteOff (16, 60), 0);
            up.addEvent (MM::controllerEvent (1, 64, 0), 0);
            block (up); preview = -1;
            for (int i = 0; i < 150; ++i) block ({});
            if (s.activeVoiceCount() > 0) { ++hanging; firstSeed << seed << " "; }
        }
        checkTrue ("400 random performances: silence once everything is released", hanging == 0, juce::String (hanging) + " hang: " + firstSeed.substring (0, 60));
    }

    // ---------------- Updater ----------------
    checkTrue ("isNewer 1.0.1 > 1.0.0",   UpdateUtils::isNewer ("1.0.1", "1.0.0"));
    checkTrue ("isNewer v1.2.10 > 1.2.9", UpdateUtils::isNewer ("v1.2.10", "1.2.9"));
    checkTrue ("isNewer 2.0 > 1.9.9",     UpdateUtils::isNewer ("2.0", "1.9.9"));
    checkTrue ("not newer: same version", ! UpdateUtils::isNewer ("v1.0.0", "1.0.0"));
    checkTrue ("not newer: older",        ! UpdateUtils::isNewer ("1.0.0", "1.0.1"));
    {
        const char* json = R"({"tag_name":"v1.0.3","html_url":"https://github.com/x/y/releases/tag/v1.0.3","body":"fix",
            "assets":[{"name":"SFTunePlayer-macOS.zip","browser_download_url":"https://e/mac.zip"},
                      {"name":"SFTunePlayer-Setup.exe","browser_download_url":"https://e/setup.exe"},
                      {"name":"core1","size":12345678,"digest":"sha256:ABcd","browser_download_url":"https://e/core1"}]})";
        ReleaseInfo r;
        const bool ok = UpdateUtils::parseLatestRelease (json, r);
        checkTrue ("parse release JSON (version, installer asset)", ok && r.version == "1.0.3" && r.installerUrl == "https://e/setup.exe",
                   r.version + " " + r.installerUrl);
        checkTrue ("no core unless asked for", r.coreUrl.isEmpty());
        checkTrue ("core for this shell", UpdateUtils::parseLatestRelease (json, r, "core1") && r.coreUrl == "https://e/core1" && r.coreSize == 12345678 && r.coreSha256 == "abcd");
        checkTrue ("no core for another shell", UpdateUtils::parseLatestRelease (json, r, "core2") && r.coreUrl.isEmpty() && r.installerUrl.isNotEmpty());
        checkTrue ("reject non-release JSON", ! UpdateUtils::parseLatestRelease (R"({"message":"Not Found"})", r));
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
