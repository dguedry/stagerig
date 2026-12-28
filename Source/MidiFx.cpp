#include "MidiFx.h"
#include "ExecutablePath.h"
#include "I18n.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <iterator>
#include <bitset>
#include <cstring>

namespace perf
{

using namespace juce;

const char* const MidiFx::arpRates[]   = { "1/4", "1/8", "1/16", "1/8 triplet", "1/32" };
const char* const MidiFx::arpModes[]   = { "Up", "Down", "Up and down", "Random", "As played" };
const char* const MidiFx::chordTypes[] = { "Major", "Minor", "Dominant 7th", "Major 7th", "Minor 7th", "Sus 2", "Sus 4", "Power chord (5th)", "Octave", "Octaves above and below" };
const char* const MidiFx::scaleModes[] = { "Major", "Natural minor", "Harmonic minor", "Dorian", "Mixolydian", "Lydian", "Phrygian",
                                           "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone",
                                           // New ones go on the end: setups store a scale by its place in this list.
                                           "Melodic minor", "Locrian", "Lydian dominant", "Phrygian dominant",
                                           "Double harmonic major (Byzantine)", "Double harmonic minor (gypsy)",
                                           "Diminished (whole-half)", "Diminished (half-whole)" };
const char* const MidiFx::noteNames[]  = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
const char* const MidiFx::bandDegrees[] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
int MidiFx::numArpRates()   { return 5; }
int MidiFx::numArpModes()   { return 5; }
int MidiFx::numChordTypes() { return 10; }
int MidiFx::numScaleModes() { return 19; }

namespace
{
    const double kRateBeats[] = { 1.0, 0.5, 0.25, 1.0 / 3.0, 0.125 };

    const std::vector<int> kChordIntervals[] = {
        { 0, 4, 7 }, { 0, 3, 7 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 },
        { 0, 2, 7 }, { 0, 5, 7 }, { 0, 7 }, { 0, 12 }, { -12, 0, 12 } };

    const std::vector<int> kScaleSteps[] = {
        { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 10 },
        { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 1, 3, 5, 7, 8, 10 },
        { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 4, 6, 8, 10 },
        { 0, 2, 3, 5, 7, 9, 11 }, { 0, 1, 3, 5, 6, 8, 10 }, { 0, 2, 4, 6, 7, 9, 10 }, { 0, 1, 4, 5, 7, 8, 10 },
        { 0, 1, 4, 5, 7, 8, 11 }, { 0, 2, 3, 6, 7, 8, 11 },
        { 0, 2, 3, 5, 6, 8, 9, 11 }, { 0, 1, 3, 4, 6, 7, 9, 10 } };
    static_assert (std::size (kScaleSteps) == 19, "a scale's steps for every name in MidiFx::scaleModes");

    //==========================================================================
    class Arpeggiator : public MidiFx
    {
    public:
        void configure (const EffectDef& d) override
        {
            rate.store (jlimit (0, numArpRates() - 1, d.arpRate));
            mode.store (jlimit (0, numArpModes() - 1, d.arpMode));
            octaves.store (jlimit (1, 4, d.arpOctaves));
            gate.store (jlimit (5, 100, d.arpGate));
            latch.store (d.arpLatch);
        }

        void reset() override
        {
            numHeld = 0; numPressed = 0; sounding = -1; step = 0; samplesToStep = 0; samplesToOff = -1;
        }
        void restartTiming() override { step = 0; samplesToStep = 0; }       // the pattern from its top, on the track's beat

        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double bpm) override
        {
            // Notes are taken; everything else carries on.
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    if (latch.load() && numPressed == 0) numHeld = 0;      // a new chord after letting go replaces the old
                    add (m.getNoteNumber(), (int) m.getVelocity(), m.getChannel());
                    ++numPressed;
                }
                else if (m.isNoteOff())
                {
                    numPressed = jmax (0, numPressed - 1);
                    if (! latch.load()) remove (m.getNoteNumber());
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    numHeld = 0; numPressed = 0;
                    if (sounding >= 0) { out.addEvent (MidiMessage::noteOff (soundingChannel, sounding), meta.samplePosition); sounding = -1; }
                    out.addEvent (m, meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }

            const double stepSamples = jmax (1.0, sampleRate * 60.0 / jmax (20.0, bpm) * kRateBeats[rate.load()]);
            int at = 0;
            while (at < numSamples)
            {
                if (numHeld == 0)
                {
                    if (sounding >= 0) { out.addEvent (MidiMessage::noteOff (soundingChannel, sounding), at); sounding = -1; }
                    samplesToStep = 0;
                    samplesToOff = -1;
                    break;
                }
                // The next thing to happen in this block: the note's end, or the next step.
                int next = numSamples - at;
                if (samplesToOff >= 0) next = jmin (next, samplesToOff);
                next = jmin (next, jmax (0, (int) std::ceil (samplesToStep)));
                if (samplesToOff >= 0 && samplesToOff <= 0 && sounding >= 0)
                {
                    out.addEvent (MidiMessage::noteOff (soundingChannel, sounding), at);
                    sounding = -1;
                    samplesToOff = -1;
                }
                if (samplesToStep <= 0.0)
                {
                    if (sounding >= 0) { out.addEvent (MidiMessage::noteOff (soundingChannel, sounding), at); sounding = -1; }
                    int note, velocity, channel;
                    pick (note, velocity, channel);
                    if (note >= 0 && note <= 127)
                    {
                        out.addEvent (MidiMessage::noteOn (channel, note, (uint8) velocity), at);
                        sounding = note;
                        soundingChannel = channel;
                        samplesToOff = jmax (1, (int) (stepSamples * gate.load() / 100.0));
                    }
                    samplesToStep += stepSamples;
                    continue;
                }
                if (next <= 0) next = 1;
                at += next;
                samplesToStep -= next;
                if (samplesToOff >= 0) samplesToOff -= next;
            }
        }

    private:
        static constexpr int kMax = 32;
        void add (int note, int velocity, int channel)
        {
            for (int i = 0; i < numHeld; ++i) if (heldNote[i] == note) { heldVel[i] = velocity; return; }
            if (numHeld >= kMax) return;
            heldNote[numHeld] = note; heldVel[numHeld] = velocity; heldCh[numHeld] = channel;
            ++numHeld;
        }
        void remove (int note)
        {
            for (int i = 0; i < numHeld; ++i)
                if (heldNote[i] == note)
                {
                    for (int j = i; j + 1 < numHeld; ++j) { heldNote[j] = heldNote[j + 1]; heldVel[j] = heldVel[j + 1]; heldCh[j] = heldCh[j + 1]; }
                    --numHeld;
                    return;
                }
        }
        void pick (int& note, int& velocity, int& channel)
        {
            // The pattern: the held notes in order (as played, or sorted), over the octaves.
            int order[kMax];
            for (int i = 0; i < numHeld; ++i) order[i] = i;
            const int md = mode.load();
            if (md != 4) std::sort (order, order + numHeld, [this] (int a, int b) { return heldNote[a] < heldNote[b]; });
            const int oct = octaves.load();
            const int total = numHeld * oct;
            int idx;
            if (md == 3) idx = random.nextInt (total);
            else if (md == 2 && total > 1)
            {
                const int span = 2 * total - 2;
                const int p = step % span;
                idx = p < total ? p : span - p;
            }
            else if (md == 1) idx = total - 1 - (step % total);
            else idx = step % total;
            ++step;
            const int which = order[idx % numHeld];
            note = heldNote[which] + 12 * (idx / numHeld);
            velocity = heldVel[which];
            channel = heldCh[which];
        }

        std::atomic<int> rate { 2 }, mode { 0 }, octaves { 1 }, gate { 80 };
        std::atomic<bool> latch { false };
        int heldNote[kMax] {}, heldVel[kMax] {}, heldCh[kMax] {};
        int numHeld = 0, numPressed = 0;
        int sounding = -1, soundingChannel = 1, step = 0;
        double samplesToStep = 0.0;
        int samplesToOff = -1;
        Random random;
    };

    //==========================================================================
    class Chord : public MidiFx
    {
    public:
        void configure (const EffectDef& d) override { type.store (jlimit (0, numChordTypes() - 1, d.chordType)); }
        void reset() override { for (auto& c : held) for (auto& n : c) n = -1; }
        void process (const MidiBuffer& in, MidiBuffer& out, int, double, double) override
        {
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), key = m.getNoteNumber();
                    held[ch - 1][key] = type.load();           // the chord it was given, so its note-off matches
                    for (int iv : kChordIntervals[held[ch - 1][key]])
                        if (const int n = key + iv; n >= 0 && n <= 127) out.addEvent (MidiMessage::noteOn (ch, n, m.getVelocity()), meta.samplePosition);
                }
                else if (m.isNoteOff())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), key = m.getNoteNumber();
                    const int t = held[ch - 1][key] >= 0 ? held[ch - 1][key] : type.load();
                    held[ch - 1][key] = -1;
                    for (int iv : kChordIntervals[t])
                        if (const int n = key + iv; n >= 0 && n <= 127) out.addEvent (MidiMessage::noteOff (ch, n), meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
        }
    private:
        std::atomic<int> type { 0 };
        int held[16][128];
    };

    //==========================================================================
    /** One controller arrives as another: the mod wheel as the instrument's
        vibrato control, an expression pedal as its filter. The one it listens
        for does not go on as itself; its values 0..127 become low..high (low
        above high turns it round). Everything else passes. */
    class Controller : public MidiFx
    {
    public:
        void configure (const EffectDef& d) override
        {
            from.store (jlimit (0, 127, d.ctrlFrom));
            to.store (jlimit (0, 127, d.ctrlTo));
            low.store (jlimit (0, 127, d.ctrlLow));
            high.store (jlimit (0, 127, d.ctrlHigh));
        }
        void reset() override {}
        void process (const MidiBuffer& in, MidiBuffer& out, int, double, double) override
        {
            const int f = from.load(), t = to.load(), lo = low.load(), hi = high.load();
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isController() && m.getControllerNumber() == f)
                    out.addEvent (MidiMessage::controllerEvent (m.getChannel(), t, jlimit (0, 127, lo + roundToInt ((hi - lo) * m.getControllerValue() / 127.0))), meta.samplePosition);
                else
                    out.addEvent (m, meta.samplePosition);
            }
        }
    private:
        std::atomic<int> from { 1 }, to { 11 }, low { 0 }, high { 127 };
    };

    //==========================================================================
    /** A horn player's falls and shakes, on the pitch wheel. Pulled down, the
        note falls: a quick slurred run down the semitones, dying away, and
        then silence whether or not the key is still held. Pushed up, it
        shakes: slurred up to a higher note and back for as long as the wheel
        is up, faster further up. After Voice, each horn does it on its own
        note. The wheel goes no further; everything else passes. */
    class Falls : public MidiFx
    {
    public:
        Falls() { reset(); }
        void configure (const EffectDef& d) override
        {
            steps.store (jlimit (3, 24, d.fallSteps));
            interval.store (jlimit (1, 12, d.shakeSemitones));
            lowest.store (jlimit (0, 127, d.voiceLow));
            highest.store (jlimit (0, 127, d.voiceHigh));
        }
        void reset() override { for (auto& c : chans) c = {}; }

        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double) override
        {
            rate = sampleRate;
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                const int at = meta.samplePosition;
                const int ch = jlimit (1, 16, jmax (1, m.getChannel()));
                auto& c = chans[ch - 1];
                for (int i = 1; i <= 16; ++i) fireDue (out, i, at);
                if (m.isNoteOn())        keyDown (out, ch, at, m.getNoteNumber(), m.getVelocity());
                else if (m.isNoteOff())  { if (! keyUp (out, ch, at, m.getNoteNumber())) out.addEvent (m, at); }
                else if (m.isPitchWheel())
                {
                    c.wheel = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
                    if (c.wheel > -0.3f) c.armed = true;                                          // let back up: the next pull is another fall
                    if (c.wheel < -0.5f && c.armed) { c.armed = false; fall (out, ch, at); }
                    else if (c.wheel > 0.35f && c.mode == Mode::plain) shake (out, ch, at);
                    else if (c.wheel < 0.25f && c.mode == Mode::shaking)
                    {
                        if (c.sounding != c.main) slurTo (out, ch, at, c.main, c.velocity[c.main]);
                        plain (out, ch, at);
                    }
                }
                else if (m.isController() && m.getControllerNumber() == 64)
                {
                    c.pedal = m.getControllerValue();
                    if (c.mode == Mode::plain) out.addEvent (m, at);                              // sent when the fall or shake is over
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    for (int n = 0; n < 128; ++n) if (c.on[n]) out.addEvent (MidiMessage::noteOff (ch, n), at);
                    const auto wheel = c.wheel; const auto armed = c.armed; const auto pedal = c.pedal; const auto mode = c.mode;
                    c = {};
                    c.wheel = wheel; c.armed = armed; c.pedal = pedal; c.mode = mode;
                    plain (out, ch, at);
                    out.addEvent (m, at);
                }
                else out.addEvent (m, at);
            }
            for (int ch = 1; ch <= 16; ++ch)
            {
                fireDue (out, ch, numSamples);
                auto& c = chans[ch - 1];
                if (c.due >= 0)    c.due -= numSamples;       // still ahead of us, or it would have fired
                if (c.offDue >= 0) c.offDue -= numSamples;
                c.onAt = jmax (-(1 << 28), c.onAt - numSamples);
            }
        }

    private:
        enum class Mode { plain, shaking, falling };
        struct Chan
        {
            bool on[128] {};                      // what the instrument has been told to play
            uint8 count[128] {}, velocity[128] {};
            uint32 pressed[128] {}, presses = 0;  // which key came last
            int main = -1, sounding = -1;         // the last key still held, and the note it is on now
            int ending = -1, offDue = -1;         // the note slurred away from, for a moment longer
            int due = -1, step = 0, onAt = 0;
            float wheel = 0.0f, pace = 1.0f;
            int pedal = 0;
            bool armed = true;
            Mode mode = Mode::plain;
        };

        int samples (double ms) const { return jmax (1, roundToInt (ms * 0.001 * rate)); }
        void start (MidiBuffer& out, int ch, int at, int note, int velocity)
        {
            auto& c = chans[ch - 1];
            stop (out, ch, at, note);
            out.addEvent (MidiMessage::noteOn (ch, note, (uint8) jlimit (1, 127, velocity)), at);
            c.on[note] = true;
        }
        void stop (MidiBuffer& out, int ch, int at, int note)
        {
            auto& c = chans[ch - 1];
            if (note < 0) return;
            if (note == c.ending) c.ending = c.offDue = -1;
            if (! c.on[note]) return;
            out.addEvent (MidiMessage::noteOff (ch, note), at);
            c.on[note] = false;
        }
        /** Ends `note` a moment from now: the next has started, or it has only just begun itself. */
        void stopSoon (MidiBuffer& out, int ch, int at, int note)
        {
            auto& c = chans[ch - 1];
            if (note < 0 || note == c.ending) return;
            stop (out, ch, at, c.ending);
            c.ending = note; c.offDue = at + samples (overlapMs);
        }
        void slurTo (MidiBuffer& out, int ch, int at, int note, int velocity)
        {
            auto& c = chans[ch - 1];
            const int was = c.sounding;
            if (note == was) return;
            if (note == c.ending) c.ending = c.offDue = -1;                                       // it has not stopped yet: it plays on
            else start (out, ch, at, note, velocity);
            stopSoon (out, ch, at, was);
            c.sounding = note; c.onAt = at;
        }
        void silence (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            if (c.sounding >= 0 && at - c.onAt < samples (overlapMs)) stopSoon (out, ch, at, c.sounding);
            else { stop (out, ch, at, c.ending); stop (out, ch, at, c.sounding); }
            c.sounding = -1;
        }

        /** A sustain pedal would hold every note of the run: it is up until the gesture is over. */
        void gesture (MidiBuffer& out, int ch, int at, Mode mode)
        {
            auto& c = chans[ch - 1];
            if (c.mode == Mode::plain && c.pedal > 0) out.addEvent (MidiMessage::controllerEvent (ch, 64, 0), at);
            c.mode = mode;
        }
        void plain (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            if (c.mode != Mode::plain && c.pedal > 0) out.addEvent (MidiMessage::controllerEvent (ch, 64, c.pedal), at);
            c.mode = Mode::plain; c.due = -1;
        }

        void keyDown (MidiBuffer& out, int ch, int at, int key, int velocity)
        {
            auto& c = chans[ch - 1];
            if (c.mode == Mode::falling) { silence (out, ch, at); plain (out, ch, at); }           // the next note is tongued
            if (c.count[key] < 255) ++c.count[key];
            c.velocity[key] = (uint8) velocity;
            c.pressed[key] = ++c.presses;
            if (c.mode == Mode::shaking)
            {
                slurTo (out, ch, at, key, velocity);
                c.due = at + turn (c);
            }
            else { start (out, ch, at, key, velocity); c.sounding = key; c.onAt = at; }
            c.main = key;
            if (c.mode == Mode::plain && c.wheel > 0.35f) shake (out, ch, at);
        }

        /** False for a key it never saw go down. */
        bool keyUp (MidiBuffer& out, int ch, int at, int key)
        {
            auto& c = chans[ch - 1];
            if (c.count[key] == 0) return false;
            if (--c.count[key] > 0) return true;
            if (c.mode == Mode::falling) return true;                                             // the fall ends by itself
            if (key == c.main)
            {
                if (c.mode == Mode::shaking) { silence (out, ch, at); plain (out, ch, at); }
                stop (out, ch, at, key);
                c.main = -1;
                for (int k = 0; k < 128; ++k)
                    if (c.count[k] > 0 && c.on[k] && (c.main < 0 || c.pressed[k] > c.pressed[c.main])) c.main = k;
                c.sounding = c.main;
                if (c.main >= 0 && c.wheel > 0.35f) shake (out, ch, at);
            }
            else if (c.mode == Mode::plain || key != c.sounding) stop (out, ch, at, key);
            return true;
        }

        void shake (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            if (c.main < 0) return;
            gesture (out, ch, at, Mode::shaking);
            c.due = jmax (at, c.onAt + samples (90.0));                                           // the note is heard first
        }
        /** Half a shake: 85 ms with the wheel just up, 60 all the way, and never two quite the same -- the horns are four players. */
        int turn (const Chan& c)
        {
            const float up = jlimit (0.0f, 1.0f, (c.wheel - 0.35f) / 0.65f);
            return samples ((85.0 - 25.0 * up) * (0.94 + 0.12 * player.nextFloat()));
        }

        void fall (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            if (c.main < 0 || c.mode == Mode::falling) return;
            gesture (out, ch, at, Mode::falling);
            for (int n = 0; n < 128; ++n) if (n != c.sounding && n != c.ending) stop (out, ch, at, n);      // no key held under it is left behind
            c.step = 0;
            c.pace = 0.92f + 0.16f * player.nextFloat();
            c.due = jmax (at + samples (12.0 * player.nextFloat()), c.onAt + samples (30.0));
        }

        void fireDue (MidiBuffer& out, int ch, int before)
        {
            auto& c = chans[ch - 1];
            for (;;)
            {
                const bool off = c.offDue >= 0 && c.offDue < before && (c.due < 0 || c.offDue <= c.due);
                if (off) { stop (out, ch, c.offDue, c.ending); continue; }
                if (c.due < 0 || c.due >= before) return;
                const int at = c.due;
                if (c.mode == Mode::shaking)
                {
                    // At the top of its range it shakes with the note below
                    const int up = c.main + interval.load(), other = up <= highest.load() ? up : jmax (0, c.main - interval.load());
                    const bool away = c.sounding == c.main;
                    slurTo (out, ch, at, away ? other : c.main, c.velocity[c.main]);
                    c.due = at + turn (c);
                }
                else
                {
                    const int total = steps.load();
                    const int next = c.sounding - 1;
                    if (c.step >= total || next < lowest.load())
                    {
                        silence (out, ch, at);
                        c.main = -1;
                        plain (out, ch, at);
                        continue;
                    }
                    const float done = (float) (c.step + 1) / (float) total;
                    slurTo (out, ch, at, next, roundToInt ((float) c.velocity[c.main] * (1.0f - 0.8f * done)));
                    c.due = at + samples ((65.0 - 27.0 * c.step / jmax (1, total - 1)) * c.pace);
                    ++c.step;
                }
            }
        }

        static constexpr double overlapMs = 10.0;                                                 // long enough for the instrument to hear a slur
        std::atomic<int> steps { 8 }, interval { 3 }, lowest { 0 }, highest { 127 };
        double rate = 48000.0;
        Random player;
        Chan chans[16];
    };

    //==========================================================================
    class Scale : public MidiFx
    {
    public:
        Scale() { reset(); }
        void configure (const EffectDef& d) override
        {
            root.store (jlimit (0, 11, d.scaleRoot));
            mode.store (jlimit (0, numScaleModes() - 1, d.scaleMode));
        }
        void reset() override
        {
            for (auto& c : mapped) for (auto& n : c) n = -1;
            for (auto& c : sounding) for (auto& n : c) n = 0;
        }
        void process (const MidiBuffer& in, MidiBuffer& out, int, double, double) override
        {
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    /* Two keys can land on one note (C and C# both on C): the
                       note sounds while any of them is down, retriggered by the
                       later one, and lets go only when the last is released. */
                    const int ch = jlimit (1, 16, m.getChannel()), key = m.getNoteNumber();
                    const int to = snap (key);
                    if (mapped[ch - 1][key] >= 0 && sounding[ch - 1][mapped[ch - 1][key]] > 0) --sounding[ch - 1][mapped[ch - 1][key]];   // the same key again
                    if (sounding[ch - 1][to] > 0) out.addEvent (MidiMessage::noteOff (ch, to), meta.samplePosition);
                    mapped[ch - 1][key] = to;
                    ++sounding[ch - 1][to];
                    out.addEvent (MidiMessage::noteOn (ch, to, m.getVelocity()), meta.samplePosition);
                }
                else if (m.isNoteOff())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), key = m.getNoteNumber();
                    const int to = mapped[ch - 1][key] >= 0 ? mapped[ch - 1][key] : snap (key);
                    mapped[ch - 1][key] = -1;
                    if (sounding[ch - 1][to] > 0 && --sounding[ch - 1][to] == 0)
                        out.addEvent (MidiMessage::noteOff (ch, to), meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
        }
    private:
        int snap (int key) const
        {
            // Down to the nearest note of the scale: a wrong note becomes the one just under it.
            const auto& steps = kScaleSteps[mode.load()];
            const int r = root.load();
            for (int n = key; n >= 0 && n > key - 12; --n)
            {
                const int pc = ((n - r) % 12 + 12) % 12;
                if (std::find (steps.begin(), steps.end(), pc) != steps.end()) return n;
            }
            return key;
        }
        std::atomic<int> root { 0 }, mode { 0 };
        int mapped[16][128];
        uint8 sounding[16][128];
    };
}

namespace
{
    /** A scale run from each key, as a string section plays one: press the
        third and the notes climb the scale from it, in time, and the last
        one sits there while the key is held. A chord pressed is a run in
        each voice, harmonised in the scale. */
    class Run : public MidiFx
    {
    public:
        Run() { reset(); }
        void configure (const EffectDef& d) override
        {
            root.store (jlimit (0, 11, d.scaleRoot));
            mode.store (jlimit (0, MidiFx::numScaleModes() - 1, d.scaleMode));
            notes.store (jlimit (2, 16, d.runNotes));
            beats.store (jlimit (0.25f, 16.0f, d.runBeats));
            degree.store (jlimit (0, 6, d.runDegree));
            down.store (d.runDown != 0);
            toKey.store (d.runToKey != 0);
            holdLast.store (d.runHoldLast);
        }
        void reset() override { for (auto& v : voices) v.key = -1; }
        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double bpm) override
        {
            // The whole run takes `beats`; its last note lands at the end of them.
            const double stepSamples = jmax (1.0, sampleRate * 60.0 / jmax (20.0, bpm) * (double) beats.load() / (double) jmax (1, notes.load() - 1));
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    const int ch = jlimit (1, 16, m.getChannel());
                    auto* v = find (ch, m.getNoteNumber());
                    if (v == nullptr) v = free();
                    if (v == nullptr) continue;
                    if (v->key >= 0 && v->sounding >= 0) out.addEvent (MidiMessage::noteOff (v->channel, v->sounding), meta.samplePosition);
                    plan (*v, ch, m.getNoteNumber(), (int) m.getVelocity());
                    advance (out, *v, meta.samplePosition);                 // the first note, as the key goes down
                    v->samplesToStep = meta.samplePosition + stepSamples;   // the next one a step later
                }
                else if (m.isNoteOff())
                {
                    if (auto* v = find (jlimit (1, 16, m.getChannel()), m.getNoteNumber()))
                    {
                        /* A key let go mid-run does not stop it: a run is a
                           gesture, and a tap plays the whole of it. It carries
                           on to its last note, which then lifts a step later
                           like the others. Let go after the run has landed,
                           the held last note lifts now. */
                        if (v->index < v->count) v->keyUp = true;
                        else
                        {
                            if (v->sounding >= 0) out.addEvent (MidiMessage::noteOff (v->channel, v->sounding), meta.samplePosition);
                            v->key = -1;
                        }
                    }
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    reset();
                    out.addEvent (m, meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
            // Each voice steps on its own clock; a step inside this block lands at its sample.
            for (auto& v : voices)
            {
                if (v.key < 0 || v.index >= v.count) continue;
                while (v.samplesToStep < (double) numSamples && v.index < v.count)
                {
                    advance (out, v, (int) jmax (0.0, v.samplesToStep));
                    if (v.index >= v.count)
                    {
                        if (v.keyUp) v.key = -1;      // ran on after the key came up: done with it, nothing sounding
                        break;
                    }
                    v.samplesToStep += stepSamples;
                }
                if (v.index < v.count) v.samplesToStep -= numSamples;
            }
        }

    private:
        struct Voice { int key = -1, channel = 1, velocity = 100, sounding = -1; int seq[17]; int count = 0, index = 0; double samplesToStep = 0.0; bool keyUp = false; };
        static constexpr int kVoices = 16;
        Voice voices[kVoices];

        Voice* find (int ch, int key) { for (auto& v : voices) if (v.key == key && v.channel == ch) return &v; return nullptr; }
        Voice* free() { for (auto& v : voices) if (v.key < 0) return &v; return nullptr; }

        bool inScale (int note) const
        {
            const auto& steps = kScaleSteps[mode.load()];
            const int pc = ((note - root.load()) % 12 + 12) % 12;
            return std::find (steps.begin(), steps.end(), pc) != steps.end();
        }
        int snapDown (int note) const { for (int n = note; n >= 0 && n > note - 12; --n) if (inScale (n)) return n; return note; }
        int step (int note, int dir) const { for (int n = note + dir; n >= 0 && n <= 127; n += dir) if (inScale (n)) return n; return -1; }

        void plan (Voice& v, int ch, int key, int velocity)
        {
            v.key = key; v.channel = ch; v.velocity = velocity; v.sounding = -1; v.index = 0; v.count = 0; v.keyUp = false;
            const int n = notes.load(), dir = down.load() ? -1 : 1;
            int start = snapDown (key);
            for (int i = 0; i < degree.load(); ++i) { const int p = step (start, 1); if (p < 0) break; start = p; }   // from a degree above the key
            if (toKey.load())
            {
                // Lands on the key: begin n - 1 scale notes before it, against the run's direction.
                for (int i = 1; i < n; ++i) { const int p = step (start, -dir); if (p < 0) break; start = p; }
            }
            int cur = start;
            for (int i = 0; i < n && cur >= 0; ++i)
            {
                v.seq[v.count++] = cur;
                cur = step (cur, dir);
            }
        }

        void advance (MidiBuffer& out, Voice& v, int at)
        {
            if (v.sounding >= 0) { out.addEvent (MidiMessage::noteOff (v.channel, v.sounding), at); v.sounding = -1; }
            if (v.index >= v.count) return;
            const int note = v.seq[v.index++];
            if (note < 0) return;                                      // the step that only lets the last note go
            out.addEvent (MidiMessage::noteOn (v.channel, note, (uint8) v.velocity), at);
            v.sounding = note;
            // The last note: held while the key is, or let go at the next step like the rest (as it is when the key is already up).
            if (v.index >= v.count && (! holdLast.load() || v.keyUp) && v.count < 17) v.seq[v.count++] = -1;
        }

        std::atomic<int> root { 0 }, mode { 0 }, notes { 8 }, degree { 0 };
        std::atomic<float> beats { 1.0f };
        std::atomic<bool> down { false }, toKey { false }, holdLast { true };
    };
}

namespace
{
    /** A big band section: each key plays the chord on that step of the key,
        a 6th on the tonic, 7ths on the others, voiced as the player set
        them. The melody is the key pressed; the band fills in under it. */
    class BigBand : public MidiFx
    {
    public:
        BigBand() { reset(); }
        void configure (const EffectDef& d) override
        {
            root.store (MidiFx::bandMajorRoot (jlimit (0, 11, d.scaleRoot), jlimit (0, MidiFx::numScaleModes() - 1, d.scaleMode)));
            for (int r = 0; r < 12; ++r)
            {
                const auto& row = (size_t) r < d.bandChords.size() ? d.bandChords[(size_t) r] : std::vector<int>();
                const int n = jmin (kMaxNotes, (int) row.size());
                for (int i = 0; i < n; ++i) table[r][i].store (row[(size_t) i]);
                count[r].store (n);
            }
        }
        void reset() override
        {
            for (auto& c : notes) for (auto& k : c) for (auto& n : k) n = kNone;
            for (auto& c : sounding) for (auto& n : c) n = 0;
        }
        void process (const MidiBuffer& in, MidiBuffer& out, int, double, double) override
        {
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), key = m.getNoteNumber();
                    auto* mine = notes[ch - 1][key];
                    if (mine[0] != kNone) release (out, ch, key, meta.samplePosition);      // the same key again
                    const int pc = ((key - root.load()) % 12 + 12) % 12;
                    const int n = count[pc].load();
                    int slot = 0;
                    auto play = [&] (int note)
                    {
                        if (note < 0 || note > 127 || slot >= kMaxNotes) return;
                        for (int i = 0; i < slot; ++i) if (mine[i] == note) return;          // a doubled note in the voicing
                        /* Two chords can share a note (C6 and Am7 share all four):
                           it sounds while either is down, retriggered by the later. */
                        if (sounding[ch - 1][note] > 0) out.addEvent (MidiMessage::noteOff (ch, note), meta.samplePosition);
                        ++sounding[ch - 1][note];
                        mine[slot++] = (uint8) note;
                        out.addEvent (MidiMessage::noteOn (ch, note, m.getVelocity()), meta.samplePosition);
                    };
                    if (n == 0) play (key);                                                  // no chord on this step: the key alone
                    for (int i = 0; i < n; ++i) play (key + table[pc][i].load());
                }
                else if (m.isNoteOff())
                {
                    release (out, jlimit (1, 16, m.getChannel()), m.getNoteNumber(), meta.samplePosition);
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    // That channel's notes are gone: forget them, and only them.
                    const int ch = jlimit (1, 16, m.getChannel());
                    for (auto& k : notes[ch - 1]) for (auto& n : k) n = kNone;
                    for (auto& n : sounding[ch - 1]) n = 0;
                    out.addEvent (m, meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
        }
    private:
        static constexpr int kMaxNotes = MidiFx::maxBandNotes;
        static constexpr uint8 kNone = 255;
        void release (MidiBuffer& out, int ch, int key, int at)
        {
            auto* mine = notes[ch - 1][key];
            for (int i = 0; i < kMaxNotes && mine[i] != kNone; ++i)
            {
                const int note = mine[i];
                if (sounding[ch - 1][note] > 0 && --sounding[ch - 1][note] == 0) out.addEvent (MidiMessage::noteOff (ch, note), at);
                mine[i] = kNone;
            }
        }
        std::atomic<int> root { 0 };
        std::atomic<int> table[12][kMaxNotes];
        std::atomic<int> count[12];
        uint8 notes[16][128][kMaxNotes];
        uint8 sounding[16][128];
    };

    //==========================================================================
    // Chord names and their notes, for the big band's table.
    struct ChordQuality { const char* name; std::vector<int> notes; };
    const ChordQuality kQualities[] = {
        { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } }, { "6", { 0, 4, 7, 9 } }, { "m6", { 0, 3, 7, 9 } },
        { "7", { 0, 4, 7, 10 } }, { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } }, { "m7b5", { 0, 3, 6, 10 } },
        { "dim", { 0, 3, 6 } }, { "dim7", { 0, 3, 6, 9 } }, { "aug", { 0, 4, 8 } }, { "7#5", { 0, 4, 8, 10 } }, { "7b5", { 0, 4, 6, 10 } },
        { "9", { 0, 4, 7, 10, 14 } }, { "m9", { 0, 3, 7, 10, 14 } }, { "maj9", { 0, 4, 7, 11, 14 } }, { "6/9", { 0, 4, 7, 9, 14 } },
        { "7b9", { 0, 4, 7, 10, 13 } }, { "7#9", { 0, 4, 7, 10, 15 } }, { "13", { 0, 4, 7, 10, 21 } }, { "11", { 0, 7, 10, 14, 17 } },
        { "sus4", { 0, 5, 7 } }, { "sus2", { 0, 2, 7 } }, { "7sus4", { 0, 5, 7, 10 } }, { "mMaj7", { 0, 3, 7, 11 } },
        { "add9", { 0, 4, 7, 14 } }, { "madd9", { 0, 3, 7, 14 } }, { "5", { 0, 7 } }, { "m6/9", { 0, 3, 7, 9, 14 } } };

    /** The pitch class a note or chord name starts with, and how long that root is; -1 when it is not one. */
    int rootOf (const String& s, int& length, int* raw = nullptr)
    {
        length = 0;
        if (s.isEmpty()) return -1;
        const juce_wchar c = CharacterFunctions::toUpperCase (s[0]);
        if (c < 'A' || c > 'G') return -1;
        static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };
        int pc = base[c - 'A'];
        length = 1;
        while (length < s.length())
        {
            const juce_wchar a = s[length];
            if (a == '#' || a == 0x266F) ++pc;
            else if (a == 'b' || a == 0x266D) --pc;
            else break;
            ++length;
        }
        if (raw != nullptr) *raw = pc;                    // unwrapped: Cb is -1, B# is 12
        return (pc % 12 + 12) % 12;
    }

    String normaliseQuality (String q)
    {
        q = q.removeCharacters (" ()");
        q = q.replace ("M7", "maj7").replace ("M9", "maj9").replace (String (CharPointer_UTF8 ("\xce\x94")), "maj7")
             .replace (String (CharPointer_UTF8 ("\xc2\xb0")), "dim").replace (String (CharPointer_UTF8 ("\xc3\xb8")), "m7b5").replace ("+", "aug")
             .replace ("min", "m").replace ("Maj", "maj").replace ("MAJ", "maj").replace ("-", "m").replace ("dom", "").replace ("69", "6/9");
        if (q.startsWith ("mmaj7")) return "mMaj7";
        if (q == "M") return "";                          // CM is C major, not C minor
        if (q == "M6") return "6";
        return q;
    }

    /** The quality whose notes these are, with the first note the root: "m7", or null. */
    const ChordQuality* qualityOf (const std::vector<int>& offsets)
    {
        if (offsets.empty()) return nullptr;
        std::vector<int> mine;
        for (int o : offsets) { const int pc = ((o - offsets[0]) % 12 + 12) % 12; if (std::find (mine.begin(), mine.end(), pc) == mine.end()) mine.push_back (pc); }
        std::sort (mine.begin(), mine.end());
        for (const auto& q : kQualities)
        {
            std::vector<int> theirs;
            for (int o : q.notes) { const int pc = o % 12; if (std::find (theirs.begin(), theirs.end(), pc) == theirs.end()) theirs.push_back (pc); }
            std::sort (theirs.begin(), theirs.end());
            if (theirs == mine) return &q;
        }
        return nullptr;
    }
}

int MidiFx::bandMajorRoot (int root, int mode)
{
    static const int up[] = { 0, 3, 3, 10, 5, 7, 8, 0, 3, 3, 0,     // major, natural minor, harmonic minor, dorian, mixolydian, lydian, phrygian, major pent, minor pent, blues, whole tone
                              3, 1, 0, 0, 0, 3, 3, 0 };          // melodic minor, locrian, lydian dominant, phrygian dominant, double harmonic major and minor, diminished x2
    static_assert (std::size (up) == 19, "a major root for every scale");
    return (root + up[jlimit (0, (int) std::size (up) - 1, mode)]) % 12;
}

bool MidiFx::parseBandChord (const String& text, int rowRoot, std::vector<int>& offsets)
{
    offsets.clear();
    auto tokens = StringArray::fromTokens (text.replaceCharacter (',', ' '), " \t", "");
    tokens.removeEmptyStrings();
    if (tokens.isEmpty()) return true;
    auto nearest = [rowRoot] (int pc) { int d = ((pc - rowRoot) % 12 + 12) % 12; return d >= 6 ? d - 12 : d; };   // -6..5 from the step's root: a tritone away sits below
    /* One token that reads as a chord name is the chord: G7 and C6 are
       chords here, not notes in the seventh and sixth octaves. */
    if (tokens.size() == 1)
    {
        int len;
        const int pc = rootOf (tokens[0], len);
        if (pc < 0) return false;
        const auto rest = tokens[0].substring (len);
        const bool sixNine = rest.contains ("6/9") || rest.contains ("69");
        const bool minorSixNine = sixNine && rest.startsWith ("m") && ! rest.startsWithIgnoreCase ("maj");
        const auto quality = sixNine ? String (minorSixNine ? "m6/9" : "6/9") : normaliseQuality (rest.upToFirstOccurrenceOf ("/", false, false));
        for (const auto& q : kQualities)
            if (quality == q.name || (quality != "M" && quality.toLowerCase() == String (q.name).toLowerCase()))
            {
                const int base = nearest (pc);
                if (! sixNine && rest.contains ("/"))
                {
                    // A slash bass goes under the chord, the nearest one below its root: C6/E puts the E below, F/C the C.
                    int bl;
                    const int bass = rootOf (rest.fromFirstOccurrenceOf ("/", false, false), bl);
                    if (bass < 0) return false;
                    const int bassPc = ((bass - rowRoot) % 12 + 12) % 12;
                    int down = ((base - bassPc) % 12 + 12) % 12;
                    if (down == 0) down = 12;
                    offsets.push_back (base - down);
                }
                for (int n : q.notes) offsets.push_back (base + n);
                return offsets.size() <= (size_t) maxBandNotes;
            }
    }
    /* Notes: every token a note name, with an octave or without. With one
       the note is placed exactly, the key pressed standing in octave 4;
       without, the first sits nearest the key and each next one climbs. */
    auto octaveOf = [] (const String& t, int len) -> int
    {
        const auto rest = t.substring (len);
        if (rest.isEmpty()) return 99;                                       // none given
        if (rest.length() <= 2 && rest.containsOnly ("-0123456789") && rest != "-") return rest.getIntValue();
        return 98;                                                           // not a note
    };
    for (const auto& t : tokens) { int len; if (rootOf (t, len) < 0 || octaveOf (t, len) == 98) return false; }
    if (tokens.size() > maxBandNotes) return false;
    int len, prev = 0;
    for (int i = 0; i < tokens.size(); ++i)
    {
        int raw = 0;
        const int pc = rootOf (tokens[i], len, &raw);
        const int oct = octaveOf (tokens[i], len);
        if (oct != 99) prev = raw + 12 * (oct + 1) - (60 + rowRoot);                                       // placed: the key is 60 + its pitch class; Cb4 is B3
        else if (i == 0) prev = nearest (pc);
        else { int d = ((pc - rowRoot - prev) % 12 + 12) % 12; if (d == 0) d = 12; prev += d; }        // each the next one up
        if (prev < -36 || prev > 36) return false;
        offsets.push_back (prev);
    }
    return true;
}

String MidiFx::bandChordNotes (int rowRoot, const std::vector<int>& offsets, bool flats, bool octaves)
{
    static const char* sharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flatNames[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    StringArray names;
    for (int o : offsets)
    {
        const int note = 60 + rowRoot + o;                                   // the key pressed in octave 4
        names.add (String ((flats ? flatNames : sharps)[(note % 12 + 12) % 12]) + (octaves ? String (note / 12 - 1) : String()));
    }
    return names.joinIntoString (" ");
}

String MidiFx::bandChordName (int rowRoot, const std::vector<int>& offsets, bool flats)
{
    if (offsets.empty()) return {};
    if (const auto* q = qualityOf (offsets))
    {
        static const char* sharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* flatNames[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        return String ((flats ? flatNames : sharps)[((rowRoot + offsets[0]) % 12 + 12) % 12]) + q->name;
    }
    return bandChordNotes (rowRoot, offsets, flats);
}

namespace
{
    /** A player's unevenness, put back: each note lands a little late, by a
        different amount every time, and a little louder or softer. The note
        off waits by the same amount as its note on, so lengths are kept and
        an off can never overtake its on. */
    class Humanize : public MidiFx
    {
    public:
        Humanize() { reset(); }
        void configure (const EffectDef& d) override
        {
            timingMs.store (jlimit (0, 100, d.humanTimingMs));
            velocity.store (jlimit (0, 64, d.humanVelocity));
        }
        void reset() override
        {
            numPending = 0;
            for (auto& c : delayOf) for (auto& n : c) n = 0;
            for (auto& c : lastAt) for (auto& n : c) n = 0;
        }
        void restartTiming() override {}              // what is waiting still goes out: a delayed note-off must arrive
        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double) override
        {
            // What earlier blocks left for this one.
            int kept = 0;
            for (int i = 0; i < numPending; ++i)
            {
                auto& p = pending[i];
                if (p.samplesLeft < numSamples) out.addEvent (p.data, p.size, p.samplesLeft);
                else { p.samplesLeft -= numSamples; pending[kept++] = p; }
            }
            numPending = kept;

            const int maxDelay = (int) (sampleRate * timingMs.load() / 1000.0);
            const int vel = velocity.load();
            blockStart = clock;
            clock += numSamples;
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                /* Each event of a pitch goes out no earlier than the last one
                   of that pitch did: a second press of a note still waiting, or
                   a chord effect's off-and-on retrigger, keeps its order. */
                if (m.isNoteOn())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), note = m.getNoteNumber();
                    const int delay = maxDelay > 0 ? random.nextInt (maxDelay + 1) : 0;
                    delayOf[ch - 1][note] = delay;
                    const int v = vel > 0 ? jlimit (1, 127, (int) m.getVelocity() + random.nextInt (2 * vel + 1) - vel) : (int) m.getVelocity();
                    schedule (out, MidiMessage::noteOn (ch, note, (uint8) v), inOrder (ch, note, meta.samplePosition + delay), numSamples);
                }
                else if (m.isNoteOff())
                {
                    const int ch = jlimit (1, 16, m.getChannel()), note = m.getNoteNumber();
                    schedule (out, m, inOrder (ch, note, meta.samplePosition + delayOf[ch - 1][note]), numSamples);
                    delayOf[ch - 1][note] = 0;
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    // Everything waiting goes now, then the panic itself.
                    for (int i = 0; i < numPending; ++i) out.addEvent (pending[i].data, pending[i].size, meta.samplePosition);
                    numPending = 0;
                    out.addEvent (m, meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
        }
    private:
        struct Pending { uint8 data[3]; int size; int samplesLeft; };
        static constexpr int kMaxPending = 512;
        void schedule (MidiBuffer& out, const MidiMessage& m, int at, int numSamples)
        {
            if (at < numSamples) { out.addEvent (m, at); return; }
            if (numPending >= kMaxPending || m.getRawDataSize() > 3) { out.addEvent (m, numSamples - 1); return; }    // full: now rather than never
            auto& p = pending[numPending++];
            p.size = m.getRawDataSize();
            std::memcpy (p.data, m.getRawData(), (size_t) p.size);
            p.samplesLeft = at - numSamples;
        }
        /** The block position for an event of this pitch: `at`, or later if one of the pitch is already due later. */
        int inOrder (int ch, int note, int at)
        {
            juce::int64 when = blockStart + at;
            when = jmax (when, lastAt[ch - 1][note]);
            lastAt[ch - 1][note] = when;
            return (int) (when - blockStart);
        }
        std::atomic<int> timingMs { 12 }, velocity { 10 };
        Pending pending[kMaxPending];
        int numPending = 0;
        int delayOf[16][128];
        juce::int64 lastAt[16][128] {};
        juce::int64 clock = 0, blockStart = 0;          // samples since the effect began
        Random random;
    };

    //==========================================================================
    /** A short MIDI file from each key: a lick, a fill, a riff, moved so that
        it begins on the key pressed (or sits where it was written), at the
        rig's tempo, at the key's velocity. A tap plays the whole of it, or
        it stops when the key does; it can repeat while the key is held. */
    class Phrase : public MidiFx
    {
    public:
        Phrase() { reset(); }
        void configure (const EffectDef& d) override
        {
            /* Two copies of the notes: the audio thread reads one while this
               fills the other, then they swap. Before writing, wait for the
               audio thread to have taken up the last swap -- otherwise two
               changes in one block would write the table being played. It
               takes it up within a block; a program that is not playing never
               will, so the wait is short and then gives up. */
            for (int i = 0; i < 50 && reading.load() != active.load(); ++i) Thread::sleep (1);
            auto& t = tables[1 - active.load()];
            t.count = jmin (kMaxNotes, (int) d.phraseNotes.size());
            float end = 0.0f;
            for (int i = 0; i < t.count; ++i)
            {
                const auto& n = d.phraseNotes[(size_t) i];
                t.beat[i] = jmax (0.0f, n.beat); t.length[i] = jmax (1.0f / 32.0f, n.length); t.note[i] = jlimit (0, 127, n.note); t.velocity[i] = jlimit (1, 127, n.velocity);
                end = jmax (end, t.beat[i] + t.length[i]);
            }
            t.beats = jmax (0.25f, d.phraseBeats > 0.0f ? d.phraseBeats : std::ceil (end));
            t.root = d.phraseRoot >= 0 ? d.phraseRoot : t.count > 0 ? t.note[0] : 60;
            t.fixed = d.phraseRoot == -2;                                   // drums: every key plays it as written
            active.store (1 - active.load());
            stop.store (d.phraseStop);
            loop.store (d.phraseLoop);
        }
        void reset() override
        {
            for (auto& v : voices) { v.key = -1; v.numSounding = 0; }
            for (auto& c : sounding) for (auto& n : c) n = 0;
            for (auto& c : passed) for (auto& n : c) n = false;
        }
        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double bpm) override
        {
            const int which = active.load();
            reading.store (which);
            const auto& t = tables[which];
            const double spb = sampleRate * 60.0 / jmax (20.0, bpm);          // samples per beat, at the tempo now
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    const int ch = jlimit (1, 16, m.getChannel());
                    auto* v = find (ch, m.getNoteNumber());
                    if (v == nullptr) v = free();
                    if (v == nullptr) continue;
                    if (v->key >= 0) release (out, *v, meta.samplePosition);
                    v->key = m.getNoteNumber(); v->channel = ch; v->velocity = (int) m.getVelocity();
                    v->transpose = t.fixed ? 0 : v->key - t.root; v->elapsed = -(double) meta.samplePosition; v->keyUp = false;
                    v->onDone.reset(); v->offDone.reset();
                    if (t.count == 0)                                                                 // nothing loaded: the key itself
                    {
                        out.addEvent (m, meta.samplePosition);
                        passed[ch - 1][m.getNoteNumber()] = true;
                        v->key = -1;
                    }
                }
                else if (m.isNoteOff())
                {
                    const int ch = jlimit (1, 16, m.getChannel());
                    if (passed[ch - 1][m.getNoteNumber()])
                    {
                        // Its note-on went straight through, whatever has been loaded since: so does its note-off.
                        passed[ch - 1][m.getNoteNumber()] = false;
                        out.addEvent (m, meta.samplePosition);
                    }
                    else if (auto* v = find (ch, m.getNoteNumber()))
                    {
                        if (stop.load()) { release (out, *v, meta.samplePosition); v->key = -1; }
                        else v->keyUp = true;
                    }
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    // That channel's phrases stop and are forgotten; the others play on.
                    const int ch = jlimit (1, 16, m.getChannel());
                    for (auto& v : voices) if (v.key >= 0 && v.channel == ch) { v.key = -1; v.numSounding = 0; }
                    for (auto& n : sounding[ch - 1]) n = 0;
                    for (auto& n : passed[ch - 1]) n = false;
                    out.addEvent (m, meta.samplePosition);
                }
                else
                    out.addEvent (m, meta.samplePosition);
            }
            // Each voice plays the notes whose time falls in this block; at the phrase's end it lets go, and goes round again if it repeats.
            const double lengthSamples = jmax (1.0, (double) t.beats * spb);
            for (auto& v : voices)
            {
                if (v.key < 0) continue;
                double from = v.elapsed;          // phrase time at the block sample `offset`
                int offset = 0, remaining = numSamples;
                while (remaining > 0 && v.key >= 0)
                {
                    const double to = from + remaining, windowEnd = jmin (to, lengthSamples);
                    for (int i = 0; i < t.count; ++i)
                    {
                        const double onAt = t.beat[i] * spb, offAt = (double) (t.beat[i] + t.length[i]) * spb;
                        // Due by the end of this window: a tempo raised mid-phrase brings notes forward, never skips them.
                        if (! v.onDone[(size_t) i] && onAt < windowEnd)
                        {
                            v.onDone[(size_t) i] = true;
                            const int note = t.note[i] + v.transpose;
                            if (note >= 0 && note <= 127 && v.numSounding < kMaxSounding)
                            {
                                const int at = jlimit (0, numSamples - 1, offset + jmax (0, (int) (onAt - from)));
                                if (sounding[v.channel - 1][note] > 0) out.addEvent (MidiMessage::noteOff (v.channel, note), at);   // another voice has it: retrigger
                                ++sounding[v.channel - 1][note];
                                v.soundingNote[v.numSounding] = (uint8) note; v.soundingIndex[v.numSounding++] = (int16) i;
                                out.addEvent (MidiMessage::noteOn (v.channel, note, (uint8) jlimit (1, 127, t.velocity[i] * v.velocity / 100)), at);
                            }
                        }
                        if (v.onDone[(size_t) i] && ! v.offDone[(size_t) i] && offAt < windowEnd)
                        {
                            v.offDone[(size_t) i] = true;
                            endNote (out, v, i, jlimit (0, numSamples - 1, offset + jmax (0, (int) (offAt - from))));
                        }
                    }
                    if (to < lengthSamples) { v.elapsed = to; break; }
                    // The end of the phrase falls in this block: whatever is still sounding lets go there.
                    const int consumed = jmax (1, (int) std::ceil (lengthSamples - from));
                    release (out, v, jlimit (0, numSamples - 1, offset + consumed - 1));
                    if (loop.load() && ! v.keyUp && t.count > 0)
                    {
                        v.onDone.reset(); v.offDone.reset();
                        offset += consumed; remaining -= consumed; from = 0.0; v.elapsed = 0.0;
                    }
                    else
                        v.key = -1;                // played out; a tap plays the whole of it, so nothing waits for the key
                }
            }
        }

    private:
        static constexpr int kMaxNotes = 512, kVoices = 16, kMaxSounding = 32;
        struct Table { int count = 0; float beat[kMaxNotes], length[kMaxNotes]; int note[kMaxNotes], velocity[kMaxNotes]; float beats = 0.0f; int root = 60; bool fixed = false; };
        struct Voice
        {
            int key = -1, channel = 1, velocity = 100, transpose = 0;
            double elapsed = 0.0;                 // samples since the key went down, at the start of this block
            bool keyUp = false;
            std::bitset<kMaxNotes> onDone, offDone;
            uint8 soundingNote[kMaxSounding]; int16 soundingIndex[kMaxSounding]; int numSounding = 0;
        };
        Table tables[2];
        std::atomic<int> active { 0 }, reading { 0 };    // the table to play, and the one the audio thread last took up
        bool passed[16][128] {};                          // keys that went straight through while nothing was loaded
        std::atomic<bool> stop { false }, loop { false };
        Voice voices[kVoices];
        uint8 sounding[16][128];

        Voice* find (int ch, int key) { for (auto& v : voices) if (v.key == key && v.channel == ch) return &v; return nullptr; }
        Voice* free() { for (auto& v : voices) if (v.key < 0) return &v; return nullptr; }
        void endNote (MidiBuffer& out, Voice& v, int index, int at)
        {
            for (int k = 0; k < v.numSounding; ++k)
                if (v.soundingIndex[k] == index)
                {
                    const int note = v.soundingNote[k];
                    if (sounding[v.channel - 1][note] > 0 && --sounding[v.channel - 1][note] == 0) out.addEvent (MidiMessage::noteOff (v.channel, note), at);
                    v.soundingNote[k] = v.soundingNote[v.numSounding - 1]; v.soundingIndex[k] = v.soundingIndex[v.numSounding - 1]; --v.numSounding;
                    return;
                }
        }
        void release (MidiBuffer& out, Voice& v, int at)
        {
            while (v.numSounding > 0) endNote (out, v, v.soundingIndex[0], at);
        }
    };

    //==========================================================================
    /** One note of what is held: the top, the 2nd from the top ... or the
        lowest. On four horns, each with its own number, a chord is shared out
        a note apiece.

        Fingers do not land or lift together, so the notes are not taken as
        they come. Keys going down within the gather time are one chord: the
        voices move once, when it is over, and a voice already on its note
        plays on without a new attack. A key coming up stops the voice that
        was on it, at once, and nothing else: the other horns hold. Only if
        keys are still down a moment later does a voice left with nothing take
        its note of what remains -- so a chord let go a finger at a time does
        not make the horns jump about on the way out.

        Going from one chord to the next with the fingers overlapping is told
        from adding to what is held. Each new key is paired with the old key
        nearest it, which is taken to be on its way up: so one finger moving a
        step while the rest hold moves one horn, and a whole hand moving moves
        them all, at once and with no gap. A key that comes by itself and is
        not a step from any old key is a note added. As the old keys come up
        the guess is put right; one still down a moment after the last new
        key is part of the chord after all. Keys that have only just gone
        down are never taken to be leaving: a chord rolled is one chord.

        Each instrument has its range. A note outside it is played the octave
        that is inside, as a section does, not left out. */
    class Voice : public MidiFx
    {
    public:
        Voice() { reset(); }
        void configure (const EffectDef& d) override
        {
            pick.store (jlimit (0, 8, d.voicePick));
            whenShort.store (jlimit (0, 2, d.voiceShort));
            gatherMs.store (jlimit (0, 50, d.voiceGatherMs));
            lowest.store (jlimit (0, 127, d.voiceLow));
            highest.store (jlimit (0, 127, d.voiceHigh));
            trill.store (jlimit (0, 4, d.voiceTrill));
            trillRate.store (jlimit (2.0f, 12.0f, d.voiceTrillRate));
            bendRange.store (d.voiceBend == 100 ? 100 : jlimit (0, 48, d.voiceBend));
        }
        void reset() override { for (auto& c : chans) { c = {}; } }

        void process (const MidiBuffer& in, MidiBuffer& out, int numSamples, double sampleRate, double) override
        {
            rate = sampleRate;
            const int gather = samples (gatherMs.load());
            /* Long enough for a hand to come off a chord, finger by finger,
               without the horns chasing the keys that are left on the way up. */
            const int rejoin = samples (200.0);
            /* No note shorter than this: a key tapped inside the gather time
               would start and end on one sample, and samplers hang on that. */
            const int shortest = jmax (1, samples (10.0));
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                const int at = meta.samplePosition;
                fireDue (out, at);                       // what fell due before this event
                const int ch = jlimit (1, 16, jmax (1, m.getChannel()));
                auto& c = chans[ch - 1];
                if (m.isNoteOn())
                {
                    const int key = m.getNoteNumber();
                    if (c.count[key]++ == 0) ++c.held;
                    c.velocity[key] = m.getVelocity();
                    if (c.gatherDue < 0)
                    {
                        c.gatherDue = at + gather;                       // from the chord's first key
                        c.gatherCap = at + 3 * gather;
                        if (c.settleDue < 0)                             // not in the middle of a change: what is held is the old chord now
                            for (int k = 0; k < 128; ++k) c.fresh[k] = c.alone[k] = c.doubt[k] = false;
                    }
                    else c.gatherDue = jmax (c.gatherDue, jmin (c.gatherCap, at + gather * 6 / 10));      // fingers still landing: a little longer
                    c.fresh[key] = c.struck[key] = true;
                    c.alone[key] = false;
                    c.downAt[key] = clock + at;
                    c.rejoinDue = -1; c.resort = false;                  // the chord's own sharing-out covers it
                }
                else if (m.isNoteOff())
                {
                    const int key = m.getNoteNumber();
                    if (c.count[key] == 0) continue;                     // not one of ours
                    // A key tapped shorter than the gather time still plays: the chord is settled first.
                    if (c.gatherDue >= 0) { c.gatherDue = -1; gathered (out, ch, at); }
                    if (--c.count[key] > 0) continue;                    // two keys gave this note: the other still holds it
                    --c.held;
                    const bool changing = c.settleDue >= 0 && c.held > 0;
                    const bool wasFresh = c.fresh[key], inDoubt = c.doubt[key];
                    if (key != c.tap) c.liftAt = clock + at;
                    c.fresh[key] = c.alone[key] = c.doubt[key] = c.struck[key] = false;
                    if (c.held == 0) endChange (c);
                    if (changing)
                    {
                        /* In the middle of a change of chord. An old key up tells which finger moved:
                           each horn goes to its note of what the chord is turning out to be, with no gap. */
                        if (! wasFresh) c.gone[key] = true;
                        resolve (out, ch, at);
                        checkTrill (ch, at);
                        continue;
                    }
                    if (trill.load() == 4) tapLetGo (out, ch, at, key);
                    if (c.trillDue >= 0 && c.sounding >= 0 && (key == c.source || key == c.partner))
                        trillEnds (out, ch, at, key);                    // the other of the two keys is still down: it plays on
                    if (c.sounding >= 0 && (c.source == key || c.held == 0))
                    {
                        if (at - c.onAt >= shortest)
                            out.addEvent (MidiMessage::noteOff (ch, c.sounding), at);
                        else
                        {
                            if (c.offNote >= 0) out.addEvent (MidiMessage::noteOff (ch, c.offNote), at);
                            c.offNote = c.sounding; c.offOn = c.onAt; c.offDue = c.onAt + shortest;
                        }
                        c.sounding = c.main = c.source = c.partner = -1;
                        c.trillDue = -1;
                    }
                    if (c.held > 0)
                    {
                        c.gone[key] = true;
                        /* A key that was taken as added to the chord, and comes up after all: it was a
                           finger slow to lift. The horns go to their notes of what is left -- unless the
                           whole hand is on its way up. */
                        if (inDoubt && c.rejoinDue < 0) { c.resort = true; c.rejoinDue = at + samples (30.0); }
                        else                            { c.resort = false; c.rejoinDue = at + rejoin; }
                    }
                    else c.rejoinDue = -1;
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    if (c.sounding >= 0) out.addEvent (MidiMessage::noteOff (ch, c.sounding), at);
                    if (c.offNote >= 0) out.addEvent (MidiMessage::noteOff (ch, c.offNote), at);
                    const auto pedal = c.pedal; const auto push = c.push; const auto wheel = c.wheel;
                    c = {};
                    c.pedal = pedal; c.push = push; c.wheel = wheel;
                    if (bendRange.load() > 0) sendBend (out, c, ch, at);
                    out.addEvent (m, at);
                }
                else
                {
                    const int how = trill.load();
                    if (bendRange.load() > 0 && bendRange.load() != 100 && m.isPitchWheel())
                    {
                        // The wheel is ours to send: the instrument's has been set wide for the trill, and the player's still bends a whole step.
                        c.wheel = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
                        sendBend (out, c, ch, at);
                        continue;
                    }
                    if (m.isController() && m.getControllerNumber() == 64) c.pedal = m.getControllerValue() >= 64;
                    if (how == 2 && m.isController() && m.getControllerNumber() == 1) { c.push = m.getControllerValue(); checkTrill (ch, at); continue; }      // the wheel is the trill's: not vibrato as well
                    if (how == 3 && (m.isChannelPressure() || m.isAftertouch())) { c.push = m.isChannelPressure() ? m.getChannelPressureValue() : m.getAfterTouchValue(); checkTrill (ch, at); continue; }
                    out.addEvent (m, at);
                }
                checkTrill (ch, at);
            }
            fireDue (out, numSamples);
            for (int ch = 1; ch <= 16; ++ch)
            {
                auto& c = chans[ch - 1];
                checkTrill (ch, jmax (0, numSamples - 1));
                for (auto* due : { &c.gatherDue, &c.rejoinDue, &c.settleDue, &c.trillDue }) if (*due >= 0) *due = jmax (0, *due - numSamples);
                c.gatherCap -= numSamples;
                if (c.gliding)
                {
                    // The flip of the lips: quick, but not a jump
                    const int length = jmax (1, samples (flipMs));
                    for (int p = c.glideAt >= 0 ? c.glideAt : c.glideAt + ((-c.glideAt + 31) / 32) * 32; p < numSamples && c.gliding; p += 32)
                    {
                        const float t = (float) (p - c.glideAt) / (float) length;
                        if (t >= 1.0f) { c.bendNow = (float) c.bent; c.gliding = false; }
                        else           c.bendNow = c.bendFrom + ((float) c.bent - c.bendFrom) * (t * t * (3.0f - 2.0f * t));
                        sendBend (out, c, ch, p);
                    }
                    c.glideAt -= numSamples;
                }
                if (c.offNote >= 0)   c.offDue -= numSamples;
                c.onAt = jmax (-1000000, c.onAt - numSamples);
                c.offOn = jmax (-1000000, c.offOn - numSamples);
            }
            clock += numSamples;
        }
    private:
        struct Chan
        {
            uint8 count[128] {};        // how many keys hold each note (a chord effect ahead may give one note twice)
            uint8 velocity[128] {};
            bool fresh[128] {};         // pressed in the chord that came last: the others, if still held, are old
            bool struck[128] {};        // pressed since the last sharing-out
            bool alone[128] {};         // a fresh key that came by itself: one finger, not a hand
            bool gone[128] {};          // let go a moment ago with others held: a finger on its way to another key, perhaps
            bool doubt[128] {};         // held through a change, and taken to have stayed: it may yet come up
            int64 downAt[128] {};       // when each key went down
            int64 liftAt = -(int64) 1 << 40;   // when a key that was not a trill's tap was last let go
            bool resort = false;        // the rejoin moves every horn, not only a silent one
            int gatherCap = 0;          // the gather time is never stretched past this
            int held = 0;               // notes with a count
            int sounding = -1, source = -1;    // the note this voice plays, and the held key it comes from
            int main = -1, partner = -1;       // the note it is on when not trilling, and the key of the one it trills with
            int gatherDue = -1, rejoinDue = -1, settleDue = -1, trillDue = -1;  // block positions; -1 = not waiting
            int offNote = -1, offDue = -1;     // a note that ends a little later than it was let go: its note-off, waiting
            int offOn = -1000000;       // and where that note began
            int onAt = -1000000;        // where this voice's last note began (block position, going negative as blocks pass)
            int tap = -1, tapBase = -1; // a key played above what is held, and the top of what it was played over
            bool tapOverOne = false;    // that was a single key: it may be the next note of a line, not a trill
            int push = 0;               // how far up the wheel is, or how hard the key is pressed
            int bent = 0;               // semitones the sounding note is bent, or is on its way to: what is heard is sounding + bent
            float bendNow = 0, bendFrom = 0;   // where the bend is, and where this flip began
            int glideAt = 0; bool gliding = false;
            float wheel = 0;            // the player's own pitch wheel, -1 to 1
            int ccUp = 0, ccDown = 0;   // what the instrument's own bend controls were last sent
            bool bendSent = false;      // the instrument has been told where the wheel is
            bool pedal = false;         // the sustain pedal is down: what was let go rings on, and nothing is added to it
        };

        int samples (double ms) const { return (int) (rate * ms / 1000.0); }
        static constexpr double flipMs = 18.0;

        /** The note heard: the one sounding, bent or not. */
        static int pitchNow (const Chan& c) { return c.sounding < 0 ? -1 : c.sounding + c.bent; }
        bool canBend (const Chan& c, int semitones) const { const int range = bendRange.load(); return range > 0 && c.sounding >= 0 && std::abs (semitones) <= jmin (7, range); }      // (lips flip a fifth at most)
        static void bendTo (Chan& c, int at, int semitones) { c.bent = semitones; c.bendFrom = c.bendNow; c.glideAt = at; c.gliding = true; }
        void sendBend (MidiBuffer& out, Chan& c, int ch, int at)
        {
            if (bendRange.load() == 100)
            {
                // The instrument's own controls: CC 117 up, 118 down, ten steps a semitone. The pitch wheel is left to the player.
                const int up = jlimit (0, 127, roundToInt (jmax (0.0f, c.bendNow) * 10.0f)), down = jlimit (0, 127, roundToInt (jmax (0.0f, -c.bendNow) * 10.0f));
                if (up != c.ccUp || ! c.bendSent)     out.addEvent (MidiMessage::controllerEvent (ch, 117, up), at);
                if (down != c.ccDown || ! c.bendSent) out.addEvent (MidiMessage::controllerEvent (ch, 118, down), at);
                c.ccUp = up; c.ccDown = down; c.bendSent = true;
                return;
            }
            const float range = (float) jmax (1, bendRange.load());
            const float v = jlimit (-1.0f, 1.0f, (c.wheel * jmin (2.0f, range) + c.bendNow) / range);
            out.addEvent (MidiMessage::pitchWheel (ch, jlimit (0, 16383, 8192 + roundToInt (v * (v < 0 ? 8192.0f : 8191.0f)))), at);
            c.bendSent = true;
        }
        /** Before a note that starts: the bend is off, at once. */
        void unbend (MidiBuffer& out, Chan& c, int ch, int at)
        {
            if (bendRange.load() == 0 || (c.bent == 0 && c.bendNow == 0.0f && ! c.gliding && c.bendSent)) return;
            c.bent = 0; c.bendNow = 0; c.gliding = false;
            sendBend (out, c, ch, at);
        }
        static int numOld (const Chan& c) { int n = 0; for (int k = 0; k < 128; ++k) n += c.count[k] > 0 && ! c.fresh[k] ? 1 : 0; return n; }

        /** Everything due before `before`, in this block. */
        void fireDue (MidiBuffer& out, int before)
        {
            for (int ch = 1; ch <= 16; ++ch)
            {
                auto& c = chans[ch - 1];
                for (;;)        // in the order they fall due: one may set off another
                {
                    constexpr int never = std::numeric_limits<int>::max();
                    auto when = [before] (bool waiting, int due) { return waiting && due < before ? due : never; };
                    const int off    = when (c.offNote >= 0, c.offDue);
                    const int gather = when (c.gatherDue >= 0, c.gatherDue);
                    const int settle = when (c.settleDue >= 0, c.settleDue);
                    const int rejoin = when (c.rejoinDue >= 0, c.rejoinDue);
                    const int turn   = when (c.trillDue >= 0, c.trillDue);
                    const int first = jmin (jmin (off, gather, rejoin), settle, turn);
                    if (first == never) break;
                    const int at = jmax (0, first);
                    if (gather == first)       { c.gatherDue = -1; gathered (out, ch, at); }
                    else if (settle == first)  { settled (out, ch, at); }
                    else if (off == first)     { out.addEvent (MidiMessage::noteOff (ch, c.offNote), at); c.offNote = -1; }
                    else if (rejoin == first)
                    {
                        const bool all = c.resort;
                        c.rejoinDue = -1; c.resort = false;
                        for (auto& g : c.gone) g = false;
                        if (! c.pedal) share (out, ch, at, all);
                    }
                    else                       turnTrill (out, ch, at);
                }
            }
        }

        /** The chord just played is all down: whose note is whose. */
        void gathered (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            int strike = 0, only = -1;
            for (int k = 0; k < 128; ++k) if (c.struck[k]) { c.struck[k] = false; if (c.count[k] > 0) { ++strike; only = k; } }
            if (strike == 1) c.alone[only] = true;
            const int old = numOld (c), now = c.held - old;
            int oldTop = -1, newTop = -1;
            for (int k = 0; k < 128; ++k) if (c.count[k] > 0) (c.fresh[k] ? newTop : oldTop) = k;
            if (trill.load() == 4 && c.settleDue < 0)
            {
                /* One key played above those held is the top horn's alone: it slurs up to it, and
                   back when the key is let go (tapLetGo). The rest of the section holds its notes --
                   unless one key is all that is held: then every horn is on that note, and they
                   all go up and back together. One horn leaving a unison is a second against the
                   rest, not a trill. */
                /* Not a key of the chord let go a moment before: then the hand is moving to the next chord,
                   and every horn goes to its note of it. (A trill lets go only the key above.) */
                const bool handMoving = old > 1 && clock + at - c.liftAt < samples (250.0);
                if (now == 1 && old > 0 && newTop > oldTop && newTop - oldTop <= 12 && ! handMoving)
                {
                    if (c.tap < 0 || c.count[c.tap] == 0 || c.count[c.tapBase] == 0) { c.tapBase = oldTop; c.tapOverOne = old == 1; }
                    c.tap = newTop;
                    if (pick.load() == 1 || c.tapOverOne)
                    {
                        const int to = inRange (newTop);
                        if (canBend (c, to - c.sounding)) { bendTo (c, at, to - c.sounding); c.main = to; c.source = newTop; c.partner = -1; c.trillDue = -1; }
                        else moveTo (out, ch, at, to, newTop, true);
                    }
                    /* Nothing is changing: the keys let go a moment ago are not still on their way
                       somewhere, or the next chord would be paired with keys long up. */
                    endChange (c);
                    return;
                }
                if (now > 1) c.tap = c.tapBase = -1;
            }
            if (strike > 0 || c.settleDue < 0) c.settleDue = at + samples (120.0);      // an old key still down that long after the last new one is staying
            resolve (out, ch, at);
        }

        /** New keys with old ones still under them: which of the old are on their way up?
            Each new key is paired with the old key nearest it -- one let go a moment ago, or
            one still down, which is then taken to be leaving. A key that came by itself is a
            finger moving only if it is a step from an old key; otherwise it is a note added.
            Returns how many old keys still down are taken to be leaving, and whether every
            new key took the place of one already up. */
        int pairUp (const Chan& c, int at, bool* leaving, bool& allPlaced) const
        {
            const int64 settledBy = clock + at - samples (80.0);      // a key only just down is part of what is being played, not on its way up
            int news[16], cands[32], numNew = 0, numCand = 0;
            for (int k = 127; k >= 0; --k)
            {
                leaving[k] = false;
                if (c.count[k] > 0 && c.fresh[k]) { if (numNew < 16) news[numNew++] = k; }
                else if (((c.count[k] > 0 && c.downAt[k] <= settledBy) || (c.count[k] == 0 && c.gone[k])) && numCand < 32) cands[numCand++] = k;
            }
            bool newDone[16] {}, candDone[32] {};
            int guesses = 0, placed = 0;
            for (;;)
            {
                int best = std::numeric_limits<int>::max(), bn = -1, bc = -1;
                for (int i = 0; i < numNew; ++i)
                {
                    if (newDone[i]) continue;
                    for (int j = 0; j < numCand; ++j)
                    {
                        if (candDone[j]) continue;
                        const bool down = c.count[cands[j]] > 0;
                        const int far = std::abs (news[i] - cands[j]);
                        if (down && c.alone[news[i]] && far > 2) continue;
                        const int cost = far * 4 + (down ? 2 : 0) + (cands[j] < news[i] ? 1 : 0);
                        if (cost < best) { best = cost; bn = i; bc = j; }
                    }
                }
                if (bn < 0) break;
                newDone[bn] = candDone[bc] = true;
                if (c.count[cands[bc]] > 0) { leaving[cands[bc]] = true; ++guesses; } else ++placed;
            }
            allPlaced = placed == numNew;
            return guesses;
        }

        /** In a change of chord: the horn goes to its note of the new keys and the old ones
            taken to be staying. When nothing is left to find out, the change is over. */
        void resolve (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            bool leaving[128], allPlaced = false;
            const int guesses = numOld (c) == 0 ? 0 : pairUp (c, at, leaving, allPlaced);
            if (numOld (c) == 0 || (guesses == 0 && allPlaced)) { endChange (c); share (out, ch, at, true); return; }
            share (out, ch, at, true, leaving);
        }

        /** Long enough since the last new key: the old keys still down are part of the chord. */
        void settled (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            bool leaving[128], allPlaced = false;
            pairUp (c, at, leaving, allPlaced);
            endChange (c);
            for (int k = 0; k < 128; ++k) c.doubt[k] = leaving[k];
            share (out, ch, at, true);
        }

        static void endChange (Chan& c)
        {
            c.settleDue = -1;
            for (int k = 0; k < 128; ++k) { c.gone[k] = c.doubt[k] = false; c.fresh[k] = c.count[k] > 0; }
        }

        /** Puts the voice on its note of what is held now. `move`: even if it
            is playing another (a new chord); otherwise only if it is silent. */
        void share (MidiBuffer& out, int ch, int at, bool move, const bool* without = nullptr)
        {
            auto& c = chans[ch - 1];
            if (! move && c.sounding >= 0) return;
            int note = -1, from = -1;
            if (c.held > 0)
            {
                const int want = pick.load();
                int top = -1, low = -1, nth = -1, seen = 0;
                for (int k = 127; k >= 0; --k)
                    if (c.count[k] > 0 && ! (without != nullptr && without[k]))
                    {
                        if (top < 0) top = k;
                        low = k;
                        if (++seen == want) nth = k;
                    }
                /* In a change, a horn with no note of its own in the new chord stays where it is
                   while its key is down: the keys may be more notes for the chord, not another chord. */
                if (without != nullptr && want != 0 && nth < 0 && c.sounding >= 0 && c.source >= 0 && c.count[c.source] > 0) return;
                if (want == 0)      note = from = low;
                else if (nth >= 0)  note = from = nth;
                else switch (whenShort.load())
                {
                    case 0:  note = from = low; break;
                    case 1:  from = top; note = top >= 12 ? top - 12 : top; break;
                    default: break;
                }
            }
            moveTo (out, ch, at, note >= 0 ? inRange (note) : -1, from, move);
        }

        int inRange (int note) const
        {
            const int low = lowest.load(), high = highest.load();
            while (note < low && note + 12 <= jmin (127, high)) note += 12;
            while (note > high && note - 12 >= low) note -= 12;
            return note;
        }

        void moveTo (MidiBuffer& out, int ch, int at, int note, int from, bool move)
        {
            auto& c = chans[ch - 1];
            if (note == c.main && (note < 0 || c.sounding >= 0)) { c.source = from; return; }
            const bool resumes = note >= 0 && note == c.offNote;      // struck again before its short note was over: it plays on
            const bool endsOneJustBegun = c.offNote >= 0 && at <= c.offOn;
            if (note >= 0 && ! resumes && (at <= c.onAt || endsOneJustBegun))
            {
                // This voice began a note on this very sample: the next begins a sample later, so no note has no length.
                (move ? c.gatherDue : c.rejoinDue) = jmax (c.onAt, endsOneJustBegun ? c.offOn : c.onAt) + 1;
                return;
            }
            const int was = c.sounding, wasOn = c.onAt;
            if (resumes) { c.offNote = -1; c.onAt = c.offOn; }
            c.sounding = c.main = note; c.source = from;
            c.partner = -1; c.trillDue = -1;
            if (note >= 0 && (resumes || note == was) && c.bent != 0) bendTo (c, at, 0);      // the same note, as it is without the bend
            if (note >= 0 && ! resumes && note != was)
            {
                endNow (out, ch, at);
                unbend (out, c, ch, at);
                out.addEvent (MidiMessage::noteOn (ch, note, (uint8) jlimit (1, 127, (int) c.velocity[from])), at);
                c.onAt = at;
            }
            if (was >= 0 && was != note) endSlurred (out, ch, at, was, wasOn);
        }

        /** The note before, let go a moment after the next began: an instrument that slurs hears a slur, and no other hears a gap. */
        void endSlurred (MidiBuffer& out, int ch, int at, int note, int began)
        {
            auto& c = chans[ch - 1];
            if (c.offNote >= 0 && at <= c.offOn && at > began)
            {
                // The one already waiting to end began on this very sample: it keeps its few milliseconds, and this one ends now.
                out.addEvent (MidiMessage::noteOff (ch, note), at);
                return;
            }
            endNow (out, ch, at);
            c.offNote = note; c.offOn = began;
            c.offDue = jmax (at + jmax (1, samples (5.0)), began + samples (10.0));      // and never no length at all
        }

        /** What is still waiting to end, ended: never more than two notes at once. */
        void endNow (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            if (c.offNote >= 0) out.addEvent (MidiMessage::noteOff (ch, c.offNote), at);
            c.offNote = -1;
        }

        //======================================================================
        // The lip trill: to the next held note below and back, a slur each way
        int halfTurn (Chan& c)
        {
            const double r = trillRate.load() * (trill.load() >= 2 ? 0.75 + 0.6 * jlimit (0, 127, c.push) / 127.0 : 1.0);
            return jmax (samples (30.0), (int) (rate / (2.0 * r) * (0.94 + 0.12 * lips.nextDouble())));      // lips are not a clock
        }

        /** The key it would trill with now, or -1. */
        int partnerFor (const Chan& c) const
        {
            const int how = trill.load();
            if (how == 0 || how == 4 || c.sounding < 0 || c.source < 0 || c.count[c.source] == 0 || c.settleDue >= 0 || (how >= 2 && c.push < 12)) return -1;
            for (int k = c.source - 1; k >= jmax (0, c.source - 12); --k)
                if (c.count[k] > 0) return k + c.main - c.source >= jmax (0, lowest.load()) ? k : -1;       // below the horn's lowest note: it has no such note
            return -1;
        }

        void checkTrill (int ch, int at)
        {
            auto& c = chans[ch - 1];
            const int with = partnerFor (c);
            if (with < 0 && c.trillDue < 0) return;
            if (with < 0)
            {
                // It ends on its own note, a sample from now: what else comes with this event may move it first.
                if (c.partner >= 0) { c.partner = -1; c.trillDue = c.sounding >= 0 && pitchNow (c) != c.main ? at + 1 : -1; }
                return;
            }
            c.partner = with;
            if (c.trillDue < 0) c.trillDue = at + jmax (halfTurn (c), trill.load() == 1 ? samples (110.0) : 0);      // two keys on their way past each other are not a trill
        }

        void turnTrill (MidiBuffer& out, int ch, int at)
        {
            auto& c = chans[ch - 1];
            c.trillDue = -1;
            if (c.sounding < 0) return;
            if (c.partner < 0) { if (c.source >= 0 && ! turnTo (out, ch, at, c.main, c.source)) c.trillDue = at + 1; return; }
            const bool away = pitchNow (c) == c.main;
            turnTo (out, ch, at, away ? jlimit (0, 127, c.partner + c.main - c.source) : c.main, away ? c.partner : c.source);
            c.trillDue = at + halfTurn (c);
        }

        /** False if it cannot turn on this sample: the note it would end began on it, and no note has no length. */
        bool turnTo (MidiBuffer& out, int ch, int at, int note, int key)
        {
            auto& c = chans[ch - 1];
            if (note == pitchNow (c)) return true;
            if (canBend (c, note - c.sounding)) { bendTo (c, at, note - c.sounding); return true; }      // one note, and the lips flip it
            if (c.offNote >= 0 && note != c.offNote && at <= c.offOn) return false;
            const int was = c.sounding, wasOn = c.onAt;
            if (note == c.offNote) { c.offNote = -1; c.onAt = c.offOn; if (c.bent != 0) bendTo (c, at, 0); }        // it has not ended yet: it plays on
            else { endNow (out, ch, at); unbend (out, c, ch, at); c.onAt = at; out.addEvent (MidiMessage::noteOn (ch, note, (uint8) jlimit (1, 127, (int) c.velocity[key])), at); }
            c.sounding = note;
            endSlurred (out, ch, at, was, wasOn);
            return true;
        }

        /** The trill played by hand: the key above is let go, and the horn slurs back to the one still held. */
        void tapLetGo (MidiBuffer& out, int ch, int at, int key)
        {
            auto& c = chans[ch - 1];
            if (c.tap < 0) return;
            if (key == c.tapBase)
            {
                // The note underneath let go first: it was a line, and the horns doubling it go on to the next note.
                const bool line = c.tapOverOne && c.count[c.tap] > 0;
                c.tap = c.tapBase = -1;
                if (line && pick.load() != 1 && c.sounding >= 0 && c.source == key) share (out, ch, at, true);
                return;
            }
            if (key != c.tap) return;
            int top = c.tapBase;
            for (int k = c.tapBase + 1; k < 128; ++k) if (c.count[k] > 0) top = k;
            c.tap = top > c.tapBase ? top : -1;
            if ((pick.load() != 1 && ! c.tapOverOne) || c.sounding < 0 || c.source != key) return;
            /* As long after the key as a note is after its own, so the trill is as even as the hand
               -- and a hand coming off everything at once does not leave a blip of the lower note. */
            c.main = inRange (top); c.source = top; c.partner = -1;
            c.trillDue = jmax (at + samples (gatherMs.load()), c.onAt + jmax (1, samples (10.0)));
        }

        /** One of the trill's two keys came up: it stays on the other. */
        void trillEnds (MidiBuffer& out, int ch, int at, int key)
        {
            auto& c = chans[ch - 1];
            const int stays = key == c.source ? c.partner : c.source;
            const int note = key == c.source ? jlimit (0, 127, c.partner + c.main - c.source) : c.main;
            c.trillDue = c.partner = -1;
            if (stays < 0 || c.count[stays] == 0 || at <= c.onAt) return;       // (several keys up on one sample: one landing is enough)
            const bool turned = turnTo (out, ch, at, note, stays);
            c.main = note; c.source = stays;
            if (! turned) c.trillDue = at + 1;
        }

        std::atomic<int> pick { 1 }, whenShort { 0 }, gatherMs { 10 }, lowest { 0 }, highest { 127 }, trill { 0 }, bendRange { 0 };
        std::atomic<float> trillRate { 6.0f };
        double rate = 48000.0;
        int64 clock = 0;
        Random lips { 20261216 };
        Chan chans[16];
    };
}

std::unique_ptr<MidiFx> MidiFx::create (const EffectDef& def)
{
    std::unique_ptr<MidiFx> fx;
    switch (def.kind)
    {
        case EffectDef::Kind::arpeggio: fx = std::make_unique<Arpeggiator>(); break;
        case EffectDef::Kind::chord:    fx = std::make_unique<Chord>(); break;
        case EffectDef::Kind::scale:    fx = std::make_unique<Scale>(); break;
        case EffectDef::Kind::run:      fx = std::make_unique<Run>(); break;
        case EffectDef::Kind::bigBand:  fx = std::make_unique<BigBand>(); break;
        case EffectDef::Kind::humanize: fx = std::make_unique<Humanize>(); break;
        case EffectDef::Kind::phrase:   fx = std::make_unique<Phrase>(); break;
        case EffectDef::Kind::voice:    fx = std::make_unique<Voice>(); break;
        case EffectDef::Kind::controller: fx = std::make_unique<Controller>(); break;
        case EffectDef::Kind::falls:    fx = std::make_unique<Falls>(); break;
        default: return nullptr;
    }
    fx->configure (def);
    fx->reset();
    return fx;
}

String MidiFx::controllerName (int cc)
{
    switch (cc)
    {
        case 1:  return tr ("The mod wheel");
        case 2:  return tr ("Breath (CC 2)");
        case 4:  return tr ("Foot pedal (CC 4)");
        case 7:  return tr ("Volume (CC 7)");
        case 11: return tr ("Expression (CC 11)");
        case 64: return tr ("The sustain pedal");
        case 70: return tr ("CC 70  (sound variation; vibrato on the modelled brass)");
        case 71: return tr ("Resonance (CC 71)");
        case 74: return tr ("Brightness (CC 74)");
        default: return tr ("CC {cc}", { { "cc", String (cc) } });
    }
}

String MidiFx::scaleName (int mode)
{
    // In scaleModes' order; the names themselves stay in English there, for what is not shown.
    const String names[] = { tr ("Major"), tr ("Natural minor"), tr ("Harmonic minor"), tr ("Dorian"), tr ("Mixolydian"), tr ("Lydian"), tr ("Phrygian"),
                             tr ("Major pentatonic"), tr ("Minor pentatonic"), tr ("Blues"), tr ("Whole tone"),
                             tr ("Melodic minor"), tr ("Locrian"), tr ("Lydian dominant"), tr ("Phrygian dominant"),
                             tr ("Double harmonic major (Byzantine)"), tr ("Double harmonic minor (gypsy)"),
                             tr ("Diminished (whole-half)"), tr ("Diminished (half-whole)") };
    static_assert (std::size (names) == 19, "a shown name for every scale");
    return names[jlimit (0, numScaleModes() - 1, mode)];
}

String MidiFx::keyName (int root, int mode)
{
    // German writes its scales with a capital in the middle of a line too: C Dur.
    const auto scale = scaleName (mode);
    return String (noteNames[jlimit (0, 11, root)]) + " " + (i18n::current() == "de" ? scale : scale.toLowerCase());
}

bool MidiFx::keyIsMinor (int mode)
{
    return mode == 1 || mode == 2 || mode == 3 || mode == 6 || mode == 8 || mode == 9      // natural and harmonic minor, dorian, phrygian, minor pentatonic, blues
        || mode == 11 || mode == 12 || mode == 16 || mode == 17;                          // melodic minor, locrian, double harmonic minor, whole-half diminished
}

bool MidiFx::keyPrefersFlats (int root, int mode)
{
    const int major = ((keyIsMinor (mode) ? root + 3 : root) % 12 + 12) % 12;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1 || major == 6;
}

String MidiFx::describe (const EffectDef& d)
{
    // The tables' names, kept in English there and shown through tr().
    [[maybe_unused]] static const auto shown = trNames ("1/8 triplet", "Up", "Down", "Up and down", "Random", "As played",
                                                        "Major", "Minor", "Dominant 7th", "Major 7th", "Minor 7th", "Sus 2", "Sus 4", "Power chord (5th)", "Octave", "Octaves above and below");
    /* A length of time: half a beat, a beat, two beats, a bar, or so many. */
    const auto howLong = [] (float b)
    {
        return std::abs (b - 0.5f) < 0.01f ? tr ("half a beat") : std::abs (b - 1.0f) < 0.01f ? tr ("a beat") : std::abs (b - 2.0f) < 0.01f ? tr ("two beats")
             : std::abs (b - 4.0f) < 0.01f ? tr ("a bar")
             : tr ("{n} beats", { { "n", std::abs (b - std::round (b)) < 0.01f ? String ((int) std::round (b)) : String (b, 2) } });
    };
    switch (d.kind)
    {
        case EffectDef::Kind::arpeggio:
        {
            StringArray all { tr (arpRates[jlimit (0, numArpRates() - 1, d.arpRate)]), tr (arpModes[jlimit (0, numArpModes() - 1, d.arpMode)]).toLowerCase(),
                              trn (jlimit (1, 4, d.arpOctaves), "{n} octave", "{n} octaves") };
            if (d.arpLatch) all.add (tr ("latched"));
            return all.joinIntoString (", ");
        }
        case EffectDef::Kind::chord:
            return tr (chordTypes[jlimit (0, numChordTypes() - 1, d.chordType)]);
        case EffectDef::Kind::scale:
            return keyName (d.scaleRoot, d.scaleMode);
        case EffectDef::Kind::run:
        {
            const String ordinals[] = { {}, tr ("2nd"), tr ("3rd"), tr ("4th"), tr ("5th"), tr ("6th"), tr ("7th") };
            const int n = jlimit (2, 16, d.runNotes);
            const String length = n == 8 ? tr ("an octave") : n == 15 ? tr ("two octaves") : trn (n, "{n} note", "{n} notes");
            const String way = d.runDown ? tr ("{length} down", { { "length", length } }) : tr ("{length} up", { { "length", length } });
            const String start = d.runToKey ? tr ("to the key") : d.runDegree > 0 ? tr ("from the {nth} above the key", { { "nth", ordinals[jlimit (1, 6, d.runDegree)] } }) : tr ("from the key");
            return tr ("{key}, {way} {start} in {time}", { { "key", keyName (d.scaleRoot, d.scaleMode) }, { "way", way }, { "start", start }, { "time", howLong (d.runBeats) } });
        }
        case EffectDef::Kind::bigBand:
        {
            // The key, then the chords on its scale steps: "C major: C6 Dm7 Em7 F6 G7 Am7 Bm7b5".
            const int major = bandMajorRoot (jlimit (0, 11, d.scaleRoot), jlimit (0, numScaleModes() - 1, d.scaleMode));
            const bool flats = keyPrefersFlats (d.scaleRoot, d.scaleMode);
            StringArray chords;
            for (int step : { 0, 2, 4, 5, 7, 9, 11 })
                if ((size_t) step < d.bandChords.size() && ! d.bandChords[(size_t) step].empty())
                    chords.add (bandChordName ((major + step) % 12, d.bandChords[(size_t) step], flats));
            return keyName (d.scaleRoot, d.scaleMode) + ": " + (chords.isEmpty() ? tr ("no chords") : chords.joinIntoString (" "));
        }
        case EffectDef::Kind::falls:
            return trn (jlimit (1, 12, d.shakeSemitones), "wheel down falls {fall} semitones, wheel up shakes {n} semitone", "wheel down falls {fall} semitones, wheel up shakes {n} semitones",
                        { { "fall", String (jlimit (3, 24, d.fallSteps)) } })
                   + (d.voiceLow > 0 || d.voiceHigh < 127 ? ", " + tr ("{low} to {high}", { { "low", MidiMessage::getMidiNoteName (d.voiceLow, true, true, 4) },
                                                                                            { "high", MidiMessage::getMidiNoteName (d.voiceHigh, true, true, 4) } }) : String());
        case EffectDef::Kind::controller:
        {
            const int lo = jlimit (0, 127, d.ctrlLow), hi = jlimit (0, 127, d.ctrlHigh);
            const auto to = d.ctrlTo == 1 ? tr ("the mod wheel") : d.ctrlTo == 64 ? tr ("the sustain pedal") : controllerName (d.ctrlTo);
            return tr ("{from} plays {to}", { { "from", controllerName (d.ctrlFrom) }, { "to", to } })
                   + (lo == 0 && hi == 127 ? String() : ", " + tr ("{low} to {high}", { { "low", String (lo) }, { "high", String (hi) } }));
        }
        case EffectDef::Kind::humanize:
        {
            const int t = jlimit (0, 100, d.humanTimingMs), v = jlimit (0, 64, d.humanVelocity);
            if (t == 0 && v == 0) return tr ("as played");
            StringArray all;
            if (t > 0) all.add (tr ("up to {ms} ms late", { { "ms", String (t) } }));
            if (v > 0) all.add (tr ("velocity {change}", { { "change", String (CharPointer_UTF8 ("\xc2\xb1")) + String (v) } }));
            return all.joinIntoString (", ");
        }
        case EffectDef::Kind::phrase:
        {
            if (d.phraseNotes.empty()) return tr ("no MIDI file yet: Settings... loads one");
            StringArray all { tr ("{name}: {notes} over {time}", { { "name", d.phraseName }, { "notes", trn ((int) d.phraseNotes.size(), "{n} note", "{n} notes") }, { "time", howLong (d.phraseBeats) } }) };
            all.add (d.phraseRoot == -2 ? tr ("as written whatever the key") : d.phraseRoot < 0 ? tr ("starting on the key")
                                        : tr ("as written from {note}", { { "note", MidiMessage::getMidiNoteName (d.phraseRoot, true, true, 4) } }));
            if (d.phraseLoop) all.add (tr ("repeating"));
            if (d.phraseStop) all.add (tr ("stops with the key"));
            return all.joinIntoString (", ");
        }
        case EffectDef::Kind::voice:
        {
            StringArray all { voiceName (d.voicePick) };
            if (d.voicePick != 0 && d.voicePick != 1)
                all.add (d.voiceShort == 0 ? tr ("or the lowest when fewer are held")
                       : d.voiceShort == 1 ? tr ("or the top note an octave down when fewer are held")
                                           : tr ("silent when fewer are held"));
            if (d.voiceLow > 0 || d.voiceHigh < 127)
                all.add (tr ("{low} to {high}", { { "low", MidiMessage::getMidiNoteName (d.voiceLow, true, true, 4) }, { "high", MidiMessage::getMidiNoteName (d.voiceHigh, true, true, 4) } }));
            if (d.voiceTrill == 1) all.add (tr ("trills between two keys"));
            if (d.voiceTrill == 2) all.add (tr ("lip trill on the mod wheel"));
            if (d.voiceTrill == 3) all.add (tr ("lip trill on aftertouch"));
            if (d.voiceTrill == 4) all.add (tr ("lip trill by tapping a higher key"));
            return all.joinIntoString (", ");
        }
        default: return {};
    }
}

const std::vector<MidiFx::Range>& MidiFx::hornRanges()
{
    // Shown through tr(), in the menu of ranges.
    [[maybe_unused]] static const auto shown = trNames ("Trumpet", "Flugelhorn", "French horn", "Trombone", "Tuba", "Soprano sax", "Alto sax", "Tenor sax", "Baritone sax", "Flute", "Clarinet");
    static const std::vector<Range> ranges { { "Trumpet", 52, 84 }, { "Flugelhorn", 52, 81 }, { "French horn", 41, 77 }, { "Trombone", 40, 65 }, { "Tuba", 28, 58 },
                                             { "Soprano sax", 56, 87 }, { "Alto sax", 49, 80 }, { "Tenor sax", 44, 76 }, { "Baritone sax", 36, 68 },
                                             { "Flute", 60, 96 }, { "Clarinet", 50, 91 } };
    return ranges;
}

String MidiFx::voiceName (int pick)
{
    const String names[] = { tr ("the lowest note held"), tr ("the top note"), tr ("the 2nd note from the top"), tr ("the 3rd from the top"), tr ("the 4th from the top"),
                                   tr ("the 5th from the top"), tr ("the 6th from the top"), tr ("the 7th from the top"), tr ("the 8th from the top") };
    return names[jlimit (0, 8, pick)];
}

bool MidiFx::importPhrase (const File& file, EffectDef& def, String& error)
{
    MidiFile mf;
    FileInputStream in (file);
    if (! file.existsAsFile() || ! in.openedOk() || ! mf.readFrom (in)) { error = file.getFileName() + ": " + tr ("not a MIDI file StageRig can read"); return false; }
    /* Beats, not seconds: the phrase plays at the rig's tempo. A file timed
       in SMPTE frames has no beats, so its seconds are read at 120. */
    const short format = mf.getTimeFormat();
    double ticksPerBeat = format > 0 ? (double) format : 0.0;
    if (ticksPerBeat <= 0.0) { mf.convertTimestampTicksToSeconds(); ticksPerBeat = 0.5; }
    std::vector<EffectDef::PhraseNote> notes;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        MidiMessageSequence track (*mf.getTrack (t));
        track.updateMatchedPairs();
        for (int i = 0; i < track.getNumEvents(); ++i)
        {
            const auto* e = track.getEventPointer (i);
            if (! e->message.isNoteOn()) continue;
            const double on = e->message.getTimeStamp() / ticksPerBeat;
            const double off = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / ticksPerBeat : on + 1.0;
            notes.push_back ({ (float) on, (float) jmax (1.0 / 32.0, off - on), e->message.getNoteNumber(), jmax (1, (int) e->message.getVelocity()) });
        }
    }
    if (notes.empty()) { error = file.getFileName() + ": " + tr ("no notes in it"); return false; }
    std::stable_sort (notes.begin(), notes.end(), [] (const EffectDef::PhraseNote& a, const EffectDef::PhraseNote& b) { return a.beat < b.beat || (a.beat == b.beat && a.note < b.note); });
    if (notes.size() > 512) notes.resize (512);
    // From its first note: the phrase begins as the key goes down.
    const float first = notes.front().beat;
    float end = 0.0f;
    for (auto& n : notes) { n.beat -= first; end = jmax (end, n.beat + n.length); }
    def.phraseNotes = std::move (notes);
    def.phraseBeats = jmax (1.0f, std::ceil (end - 0.001f));
    def.phraseName = file.getFileNameWithoutExtension();
    return true;
}

File MidiFx::phraseLibraryFolder()
{
    const File exe = executableFile();
    std::vector<File> candidates;
    candidates.push_back (exe.getParentDirectory().getParentDirectory().getChildFile ("share/stagerig/phrases"));   // bin/../share
    candidates.push_back (File ("/usr/local/share/stagerig/phrases"));
    candidates.push_back (File ("/usr/share/stagerig/phrases"));
    File dir = exe.getParentDirectory();
    for (int up = 0; up < 6; ++up, dir = dir.getParentDirectory())                              // the source tree, from a build folder
        candidates.push_back (dir.getChildFile ("Resources/phrases"));
    for (const auto& c : candidates) if (c.isDirectory()) return c;
    return {};
}

} // namespace perf
