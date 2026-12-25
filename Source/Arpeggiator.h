#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <vector>

// ============================================================================
//  Turns held keys into a rhythmic pattern (MIDI in, MIDI out; audio thread only).
//  Time is counted in quarter notes. While the host plays, steps sit on the host's beat grid;
//  otherwise the pattern runs freely from the first key at the host's tempo.
// ============================================================================
struct ArpParams
{
    enum Mode { up, down, upDown, downUp, asPlayed, random };
    static juce::StringArray modeNames() { return { "Up", "Down", "Up + Down", "Down + Up", "As played", "Random" }; }

    struct Rate { const char* name; double quarters; };
    static const std::vector<Rate>& rates()
    {
        static const std::vector<Rate> r {
            { "1/1", 4.0 }, { "1/2 dotted", 3.0 }, { "1/2", 2.0 }, { "1/2 triplet", 4.0 / 3.0 },
            { "1/4 dotted", 1.5 }, { "1/4", 1.0 }, { "1/4 triplet", 2.0 / 3.0 },
            { "1/8 dotted", 0.75 }, { "1/8", 0.5 }, { "1/8 triplet", 1.0 / 3.0 },
            { "1/16 dotted", 0.375 }, { "1/16", 0.25 }, { "1/16 triplet", 1.0 / 6.0 },
            { "1/32", 0.125 }, { "1/32 triplet", 1.0 / 12.0 }, { "1/64", 0.0625 } };
        return r;
    }
    static constexpr int defaultRate = 8;       // 1/8

    bool on = false;
    int mode = up;
    double step = 0.5;          // quarter notes
    double length = 1.0;        // of a step: below 1 = gaps between the notes, above 1 = they overlap
    int octaves = 1;
    int keysPerOctave = 12;     // e.g. 19 in 19-EDO
};

class Arpeggiator
{
public:
    struct Key { int note, velocity, channel; };
    static constexpr int previewChannel = 16;

    Arpeggiator()
    {
        for (auto* v : { &held, &sorted, &sequence }) v->reserve (128 * 8);
        sounding.reserve (256);
        output.ensureSize (8192);
    }

    // The order in which the keys are played, one full round. 'keys' in the order they were pressed.
    static void buildSequence (const std::vector<Key>& keys, const ArpParams& p, std::vector<Key>& sorted, std::vector<Key>& out)
    {
        sorted.assign (keys.begin(), keys.end());
        if (p.mode != ArpParams::asPlayed)
            std::sort (sorted.begin(), sorted.end(), [] (const Key& a, const Key& b) { return a.note < b.note; });
        out.clear();
        for (int o = 0; o < p.octaves; ++o)
            for (auto k : sorted)
            {
                k.note += o * p.keysPerOctave;
                if (k.note < 128) out.push_back (k);
            }
        if (p.mode == ArpParams::down || p.mode == ArpParams::downUp) std::reverse (out.begin(), out.end());
        if (p.mode == ArpParams::upDown || p.mode == ArpParams::downUp)
            for (int i = (int) out.size() - 2; i > 0; --i) out.push_back (Key (out[(size_t) i]));     // the turning points sound once
    }

    void reset() { held.clear(); sounding.clear(); direct.fill (0); starting = false; previewSounding = -1; }

    // hostPpq: the host's position while it plays, otherwise nullptr.
    // previewNote: a note-on for it on previewChannel is the "preview sound" and is not arpeggiated.
    void process (juce::MidiBuffer& midi, int numSamples, double sampleRate, double bpm, const double* hostPpq, const ArpParams& p, int previewNote)
    {
        perSample = juce::jlimit (1.0, 2000.0, bpm) / 60.0 / sampleRate;
        output.clear();
        cursor = 0;

        blockStart = clock;
        if (hostPpq != nullptr)
        {
            blockStart = *hostPpq;
            const double jump = blockStart - clock;
            if (! gridded || std::abs (jump) > 0.02)            // playback started, looped or was moved
            {
                for (auto& s : sounding) s.off += jump;
                nextStep = gridAtOrAfter (blockStart, p.step);
            }
        }
        gridded = hostPpq != nullptr;

        // the preview is over but its note-off got lost on the way
        if (previewSounding >= 0 && previewNote != previewSounding)
        {
            direct[(size_t) ((previewChannel - 1) * 128 + previewSounding)] = 0;
            output.addEvent (juce::MidiMessage::noteOff (previewChannel, previewSounding), 0);
            previewSounding = -1;
        }

        if (p.on != wasOn)
        {
            wasOn = p.on;
            for (int i = 0; i < (int) direct.size(); ++i)       // keys that were sounding by themselves
                if (p.on && direct[(size_t) i] != 0) { output.addEvent (juce::MidiMessage::noteOff (i / 128 + 1, i % 128), 0); direct[(size_t) i] = 0; }
            stopAll (0);
            starting = p.on && ! held.empty();
        }
        if (std::abs (p.step - lastStep) > 1.0e-9)
        {
            lastStep = p.step;
            nextStep = gridded ? gridAtOrAfter (blockStart, p.step) : std::min (nextStep, blockStart + p.step);
        }

        auto it = midi.begin();
        const auto end = midi.end();
        for (;;)
        {
            const int eventAt = it != end ? juce::jlimit (cursor, std::max (cursor, numSamples - 1), (*it).samplePosition) : INT_MAX;
            int offAt = INT_MAX;
            for (auto& s : sounding) offAt = std::min (offAt, sampleOf (s.off));
            const int stepAt = ! p.on || held.empty() ? INT_MAX : starting ? cursor : sampleOf (nextStep);

            // at the same time: note-offs, then what is played, then the next note of the pattern
            const int now = std::min ({ offAt, eventAt, stepAt });
            if (now == INT_MAX || (now >= numSamples && now != eventAt)) break;
            cursor = now;
            if (offAt == now)        stopUntil (blockStart + now * perSample + 1.0e-9, now);
            else if (eventAt == now) { handle ((*it).getMessage(), p, previewNote); ++it; }
            else                     playStep (p);
        }
        clock = blockStart + numSamples * perSample;
        midi.swapWith (output);
    }

private:
    struct Sounding { int note, channel; double off; };

    static double gridAtOrAfter (double t, double step) { return std::ceil (t / step - 1.0e-6) * step; }

    // Rounded up, so that keys released exactly on a step (hosts round down or to nearest) are gone before it.
    int sampleOf (double t) const
    {
        const double s = std::ceil ((t - blockStart) / perSample - 1.0e-4);
        return s >= 1.0e9 ? INT_MAX - 1 : std::max (cursor, (int) std::max (0.0, s));
    }

    void stopUntil (double t, int sample)
    {
        for (size_t i = 0; i < sounding.size();)
        {
            if (sounding[i].off > t && sampleOf (sounding[i].off) > sample) { ++i; continue; }
            output.addEvent (juce::MidiMessage::noteOff (sounding[i].channel, sounding[i].note), sample);
            sounding.erase (sounding.begin() + (std::ptrdiff_t) i);
        }
    }

    void stopAll (int sample)
    {
        for (auto& s : sounding) output.addEvent (juce::MidiMessage::noteOff (s.channel, s.note), sample);
        sounding.clear();
    }

    void handle (const juce::MidiMessage& m, const ArpParams& p, int previewNote)
    {
        if (m.isNoteOnOrOff())
        {
            const int note = m.getNoteNumber(), channel = m.getChannel();
            auto& sounds = direct[(size_t) ((channel - 1) * 128 + note)];
            const bool preview = channel == previewChannel && (m.isNoteOn() ? note == previewNote : sounds == 2);
            if (! preview)
            {
                held.erase (std::remove_if (held.begin(), held.end(), [&] (const Key& k) { return k.note == note && k.channel == channel; }), held.end());
                if (m.isNoteOn())
                {
                    if (held.empty()) { starting = p.on; index = 0; }
                    held.push_back ({ note, m.getVelocity(), channel });
                }
                if (p.on) return;
            }
            sounds = m.isNoteOn() ? (preview ? 2 : 1) : 0;
            if (preview) previewSounding = m.isNoteOn() ? note : -1;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            held.clear();
            stopAll (cursor);
            direct.fill (0);
        }
        output.addEvent (m, cursor);
    }

    void playStep (const ArpParams& p)
    {
        const double t = starting ? blockStart + cursor * perSample : nextStep;
        starting = false;
        // A key played a little before or after the beat starts at once; the pattern then falls in with the grid.
        nextStep = gridded ? gridAtOrAfter (t + 0.5 * p.step, p.step) : t + p.step;
        stopUntil (t + 1.0e-6, cursor);

        buildSequence (held, p, sorted, sequence);
        if (sequence.empty()) return;
        const int size = (int) sequence.size();
        if (p.mode == ArpParams::random)
        {
            int i = rng.nextInt (size);
            if (size > 1 && sequence[(size_t) i].note == lastNote) i = (i + 1 + rng.nextInt (size - 1)) % size;   // no note twice in a row
            index = i;
        }
        const auto key = sequence[(size_t) (index % size)];
        index = (index + 1) % size;
        lastNote = key.note;

        for (size_t i = 0; i < sounding.size();)                // a long note that comes round again
        {
            if (sounding[i].note != key.note || sounding[i].channel != key.channel) { ++i; continue; }
            output.addEvent (juce::MidiMessage::noteOff (key.channel, key.note), cursor);
            sounding.erase (sounding.begin() + (std::ptrdiff_t) i);
        }
        output.addEvent (juce::MidiMessage::noteOn (key.channel, key.note, (juce::uint8) key.velocity), cursor);
        sounding.push_back ({ key.note, key.channel, t + p.length * (nextStep - t) });
    }

    std::vector<Key> held, sorted, sequence;
    std::vector<Sounding> sounding;
    std::array<juce::uint8, 16 * 128> direct {};    // notes passed on as they are: 1 = arpeggiator off, 2 = preview
    juce::MidiBuffer output;
    juce::Random rng;
    double clock = 0.0, blockStart = 0.0, nextStep = 0.0, perSample = 1.0e-5, lastStep = 0.0;
    int cursor = 0, index = 0, lastNote = -1, previewSounding = -1;
    bool wasOn = false, starting = false, gridded = false;
};
