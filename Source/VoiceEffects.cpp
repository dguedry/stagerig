#include "VoiceEffects.h"
#include <algorithm>
#include <cmath>

using namespace juce;

namespace perf
{

//==============================================================================
void HeldKeys::handle (const MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const auto k = (size_t) m.getNoteNumber();
        if (down[k] < 255) ++down[k];
        sustained[k] = false;
        pressedAt[k] = ++presses;
    }
    else if (m.isNoteOff())
    {
        const auto k = (size_t) m.getNoteNumber();
        if (down[k] > 0) --down[k];
        if (down[k] == 0 && pedal) sustained[k] = true;
    }
    else if (m.isSustainPedalOn()) pedal = true;
    else if (m.isSustainPedalOff()) { pedal = false; sustained.fill (false); }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) reset();
}

void HeldKeys::reset()
{
    down.fill (0);
    sustained.fill (false);
    pedal = false;
}

bool HeldKeys::any() const
{
    for (int k = 0; k < 128; ++k) if (sounding (k)) return true;
    return false;
}

KeyList HeldKeys::newestFirst() const
{
    KeyList out;
    for (int k = 0; k < 128; ++k) if (sounding (k)) out.add (k);
    std::sort (out.begin(), out.end(), [this] (int a, int b) { return pressedAt[(size_t) a] > pressedAt[(size_t) b]; });
    return out;
}

//==============================================================================
const char* const Harmony::modeNames[] = { "The keys held", "Above and below my note", "Two above my note", "Two below my note",
                                           "One above my note", "One below my note" };

namespace
{
    constexpr int hopDec = 128;        // a pitch reading every this many reduced samples (about 5 ms)
    constexpr int windowDec = 512;     // over this many (about 21 ms)
    constexpr int decSize = 4096;

    void lowPass (double sr, double hz, double q, double& b0, double& b1, double& b2, double& a1, double& a2)
    {
        const double w = MathConstants<double>::twoPi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (1.0 - c) / 2.0 / a0; b1 = (1.0 - c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
}

/** A sample as it may safely go in: one that is not a number (a plugin before this one gone
    wrong) is silence, and nothing is louder than eight times full scale. Without this a single
    bad sample stays in the filters for good. */
static inline float tame (float x) { return std::isfinite (x) ? jlimit (-8.0f, 8.0f, x) : 0.0f; }

void Harmony::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 48000.0;
    decimate = sampleRate > 60000.0 ? 4 : 2;
    in.assign ((size_t) ringSize, 0.0f);
    lp.assign ((size_t) ringSize, 0.0f);
    hi.assign ((size_t) ringSize, 0.0f);
    acc[0].assign ((size_t) ringSize, 0.0f);
    acc[1].assign ((size_t) ringSize, 0.0f);
    dec.assign ((size_t) decSize, 0.0f);
    marks.reserve (4096);
    for (auto* b : { &lp1, &lp2 }) lowPass (sampleRate, 900.0, 0.7071, b->b0, b->b1, b->b2, b->a1, b->a2);
    {
        // The same, turned over: a high pass
        const double w = MathConstants<double>::twoPi * 1500.0 / sampleRate, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1.0 + al;
        hp1.b0 = (1.0 + c) / 2.0 / a0; hp1.b1 = -(1.0 + c) / a0; hp1.b2 = hp1.b0; hp1.a1 = -2.0 * c / a0; hp1.a2 = (1.0 - al) / a0;
    }
    minPeriod = (float) (sampleRate / 1000.0);
    maxPeriod = (float) (sampleRate / 85.0);
    // A period is placed once the voice after it has arrived: 2.5 of the longest, and a little for the block
    latency = (int) std::ceil (2.5 * maxPeriod) + 128;
    reset();
}

void Harmony::reset()
{
    std::fill (in.begin(), in.end(), 0.0f);
    std::fill (lp.begin(), lp.end(), 0.0f);
    std::fill (hi.begin(), hi.end(), 0.0f);
    hp1.z1 = hp1.z2 = 0.0;
    sinceVoiced = 1.0e9;
    for (auto& a : acc) std::fill (a.begin(), a.end(), 0.0f);
    std::fill (dec.begin(), dec.end(), 0.0f);
    lp1.z1 = lp1.z2 = lp2.z1 = lp2.z2 = 0.0;
    written = decWritten = 0;
    sinceDetect = 0;
    gathered.fill (-1.0f); carried.fill (false); anyGathered = false;
    chordHeld = 0; chordWait = 0.0; chordHeardNote = -1;
    lifted.clear(); liftedFor = 0.0;
    voiced = false;
    unvoicedRun = 0;
    heardNote = -1;
    heardRef = 60.0;
    heardFor = voicedFor = 0.0;
    period = 480.0;
    marks.clear();
    lastMark = 0;
    lastMarkVoiced = false;
    lastMarkPos = 0.0;
    static const double cents[] = { 4.0, -5.0, 6.0, -3.0 };
    static const double rates[] = { 5.3, 5.9, 5.0, 6.2 };
    for (int v = 0; v < maxVoices; ++v)
    {
        auto& vo = voices[(size_t) v];
        vo = Voice();
        vo.cents = cents[v];
        vo.vibRate = rates[v];
        vo.vibPhase = v * 1.7;
        vo.random.setSeed (1000 + v);
    }
    keys.reset();
    lastChord.clear();
}

int Harmony::voicesSounding() const
{
    int n = 0;
    for (auto& v : voices) if (v.gain > 0.05) ++n;
    return n;
}

void Harmony::detect()
{
    const int maxLag = (int) std::ceil (maxPeriod / decimate), minLag = jmax (2, (int) (minPeriod / decimate));
    bool found = false;
    double lag = 0.0;
    if (decWritten >= windowDec + maxLag)
    {
        const int64 start = decWritten - windowDec - maxLag;
        auto x = [this, start] (int i) { return dec[(size_t) ((start + i) & (decSize - 1))]; };
        double energy = 0.0;
        for (int i = maxLag; i < maxLag + windowDec; ++i) energy += (double) x (i) * x (i);
        if (std::sqrt (energy / windowDec) > 0.002)
        {
            float cm[1200];
            const int top = jmin (maxLag, 1199);
            double running = 0.0;
            cm[0] = 1.0f;
            for (int tau = 1; tau <= top; ++tau)
            {
                double s = 0.0;
                for (int i = 0; i < windowDec; ++i) { const double df = (double) x (i) - x (i + tau); s += df * df; }
                running += s;
                cm[tau] = running > 0.0 ? (float) (s * tau / running) : 1.0f;
            }
            int best = -1;
            for (int tau = minLag; tau <= top; ++tau)
                if (cm[tau] < 0.2f)
                {
                    while (tau + 1 <= top && cm[tau + 1] < cm[tau]) ++tau;
                    best = tau;
                    break;
                }
            if (best < 0)
            {
                int low = minLag;
                for (int tau = minLag; tau <= top; ++tau) if (cm[tau] < cm[low]) low = tau;
                // A voice already heard is held on to more readily than a new one is believed
                if (cm[low] < (voiced ? 0.45f : 0.3f)) best = low;
            }
            if (best > 0)
            {
                lag = best;
                if (best > minLag && best < top)
                {
                    const double a = cm[best - 1], b = cm[best], c = cm[best + 1], den = a - 2.0 * b + c;
                    if (std::abs (den) > 1e-12) lag += 0.5 * (a - c) / den;
                }
                found = true;
            }
        }
    }

    const double hopSeconds = (double) hopDec * decimate / sampleRate;
    if (found)
    {
        const double p = lag * decimate, note = 69.0 + 12.0 * std::log2 (sampleRate / p / 440.0);
        /* Steady through vibrato -- but quick to settle when the voice comes in:
           a note often starts with a scoop, and its first reading is not the note. */
        if (! voiced) { sungNote = note; voicedFor = 0.0; }
        else
        {
            voicedFor += hopSeconds;
            sungNote += (note - sungNote) * (1.0 - std::exp (-hopSeconds / (voicedFor < 0.15 ? 0.04 : 0.15)));
        }
        period = jlimit ((double) minPeriod, (double) maxPeriod, p);
        voiced = true;
        unvoicedRun = 0;
    }
    else if (++unvoicedRun >= 4)      // ~20 ms without a pitch: a consonant, not a wobble
        voiced = false;
}

void Harmony::placeMarks()
{
    const int64 lowest = written - ringSize / 2;
    if (lastMark < lowest) { lastMark = written - (int64) maxPeriod * 2; lastMarkPos = (double) lastMark; lastMarkVoiced = false; }
    for (;;)
    {
        if (voiced)
        {
            const double p = period;
            const int P = jmax (8, (int) std::lround (p)), half = P / 2;
            const int reach = jmax (2, (int) (p * (lastMarkVoiced ? 0.2 : 0.5)));
            const double guessF = (lastMarkVoiced ? lastMarkPos : (double) lastMark) + p;
            const int64 guess = (int64) std::llround (guessF);
            if (written <= guess + reach + half + 2) break;
            int64 at = guess;
            double frac = 0.0;
            if (lastMarkVoiced)
            {
                /* The same point of the wave one period on: where the period
                   ahead looks most like the one just marked. A copy made of
                   periods cut at the same point each time is clean; cut at
                   whichever peak happened to be highest, it is hoarse. */
                const int stride = jmax (1, P / 160);
                auto likeness = [&] (int64 c)
                {
                    double sxy = 0.0, syy = 0.0;
                    for (int i = -half; i < half; i += stride)
                    {
                        const float a = in[(size_t) ((lastMark + i) & ringMask)], b = in[(size_t) ((c + i) & ringMask)];
                        sxy += (double) a * b; syy += (double) b * b;
                    }
                    return sxy / std::sqrt (syy + 1e-12);
                };
                double best = -1e30;
                for (int64 c = guess - reach; c <= guess + reach; ++c)
                {
                    // A little in favour of one period exactly, so a near tie never jumps
                    const double score = likeness (c) * (1.0 - 0.1 * std::abs ((double) c - guessF) / reach);
                    if (score > best) { best = score; at = c; }
                }
                /* And between samples: a period is rarely a whole number of
                   them, and cut only on whole ones the copy drifts flat. The
                   reference was itself cut that much off, so that goes too. */
                const double a = likeness (at - 1), b = likeness (at), c = likeness (at + 1), den = a - 2.0 * b + c;
                if (den < 0.0) frac = jlimit (-0.5, 0.5, 0.5 * (a - c) / den);
                frac += lastMarkPos - (double) lastMark;
                if (frac > 0.5) { frac -= 1.0; ++at; }
                else if (frac < -0.5) { frac += 1.0; --at; }
            }
            else
            {
                // A voice starting: its strongest point within a period
                float top = -1e9f;
                for (int64 c = guess - reach; c <= guess + reach; ++c)
                    if (const float v = std::abs (in[(size_t) (c & ringMask)]); v > top) { top = v; at = c; }
            }
            const double pos = (double) at + frac;
            // The period as it actually was here, when it is near what was heard
            double length = p;
            if (lastMarkVoiced && pos - lastMarkPos > 0.75 * p && pos - lastMarkPos < 1.33 * p) length = pos - lastMarkPos;
            marks.push_back ({ at, (float) frac, (float) length, true,
                               (float) (69.0 + 12.0 * std::log2 (sampleRate / length / 440.0)), (float) heardRef });
            lastMark = at;
            lastMarkPos = pos;
            lastMarkVoiced = true;
        }
        else
        {
            const auto u = (int64) (sampleRate * 0.005);
            if (written <= lastMark + 2 * u) break;
            lastMark += u;
            marks.push_back ({ lastMark, 0.0f, (float) u, false, (float) heardRef, (float) heardRef });
            lastMarkPos = (double) lastMark;
            lastMarkVoiced = false;
        }
    }
    // Those out of reach go, oldest first (the vector keeps its room: nothing is allocated here)
    size_t gone = 0;
    while (gone < marks.size() && marks[gone].at < lowest) ++gone;
    if (gone > 0) marks.erase (marks.begin(), marks.begin() + (long) gone);
    if (marks.size() > 4000) marks.erase (marks.begin(), marks.begin() + 1000);
}

bool Harmony::oneChord (unsigned pcs)
{
    // Triads are inside these: major 7, 7, minor 7 (and 6), minor-major 7, half diminished (and minor 6),
    // diminished 7, 7 sus4, add 9, minor add 9, augmented, augmented 7
    static const unsigned shapes[] = { 0x891, 0x491, 0x489, 0x889, 0x449, 0x249, 0x4a1, 0x095, 0x08d, 0x111, 0x511 };
    pcs &= 0xfff;
    for (unsigned shape : shapes)
        for (int root = 0; root < 12; ++root)
            if ((pcs & ~(((shape << root) | (shape >> (12 - root))) & 0xfff)) == 0) return true;
    return false;
}

void Harmony::gather (int key)
{
    unsigned pcs = 1u << (key % 12);
    if (! anyGathered) { gathered.fill (-1.0f); carried.fill (false); }
    else
    {
        for (int k = 0; k < 128; ++k) if (gathered[(size_t) k] >= 0.0f && ! carried[(size_t) k]) pcs |= 1u << (k % 12);
        if (! oneChord (pcs))
        {
            // The next chord has begun, from this note (and any still held)
            for (int k = 0; k < 128; ++k)
            {
                if (gathered[(size_t) k] < 0.0f) continue;
                const int from = ((k - key) % 12 + 12) % 12;
                const bool sweet = from == 3 || from == 4 || from == 5 || from == 7 || from == 8 || from == 9;
                if (sweet && ! carried[(size_t) k]) carried[(size_t) k] = true;
                else { gathered[(size_t) k] = -1.0f; carried[(size_t) k] = false; }
            }
        }
        else if ((pcs & (pcs - 1)) != 0)
        {
            // Two notes of this chord are known: what was carried from the last one goes
            for (int k = 0; k < 128; ++k)
                if (carried[(size_t) k]) { carried[(size_t) k] = false; gathered[(size_t) k] = -1.0f; }
        }
    }
    gathered[(size_t) key] = 0.0f;
    carried[(size_t) key] = false;
    anyGathered = true;
}

void Harmony::chooseTargets (const Settings& s)
{
    auto held = keys.newestFirst();
    if (s.gatherArpeggios && anyGathered)
    {
        const float dt = (float) ((double) hopDec * decimate / sampleRate);
        anyGathered = false;
        for (int k = 0; k < 128; ++k)
        {
            auto& g = gathered[(size_t) k];
            if (g < 0.0f) continue;
            if (keys.sounding (k)) { g = 0.0f; anyGathered = true; continue; }
            g += dt;
            if (g > gatherSeconds) { g = -1.0f; carried[(size_t) k] = false; continue; }
            anyGathered = true;
            held.add (k);
        }
        std::sort (held.begin(), held.end(), [this] (int a, int b) { return keys.pressOrder (a) > keys.pressOrder (b); });
    }
    /* Hands come off the keys between one chord and the next. The copies sing through that:
       let go for a moment at every change, they hiccup where a singer would carry on. */
    {
        const double dtHop = (double) hopDec * decimate / sampleRate;
        if (! held.empty()) { lifted = held; liftedFor = 0.0; }
        else if (s.mode != keysHeld && ! lifted.empty() && (liftedFor += dtHop) < 0.12) held = lifted;     // (in "the keys held" the keys are played: let go is let go)
        else lifted.clear();
    }
    if (s.holdLastChord)
    {
        if (! held.empty()) lastChord = held;
        else held = lastChord;
    }
    else lastChord.clear();

    {
        // What note the singer means (see heardNote)
        bool pc[12] = {};
        bool anyHeld = false;
        for (int k : held) { pc[k % 12] = true; anyHeld = true; }
        auto meant = [&] (double x)
        {
            const int semitone = (int) jlimit (0.0, 127.0, std::round (x));
            /* The chord's note, sung sharp or flat, unless the voice is squarely on
               another: a singer between C# and D over a C# chord is singing C#. */
            if (anyHeld && ! (! pc[semitone % 12] && std::abs (x - semitone) < 0.3))
            {
                int best = -1; double near = 0.75;
                for (int n = (int) std::floor (x) - 1; n <= (int) std::ceil (x) + 1; ++n)
                    if (n >= 0 && n < 128 && pc[n % 12] && std::abs (x - n) < near) { near = std::abs (x - n); best = n; }
                if (best >= 0) return best;
            }
            return semitone;
        };
        const double dtHop = (double) hopDec * decimate / sampleRate;
        if (voiced)
        {
            const bool fresh = heardNote < 0 || sinceVoiced > 0.04;       // a new word, phrase or breath: a new note
            heardFor = fresh ? 0.0 : heardFor + dtHop;
            if (fresh)
                for (auto& vo : voices)
                {
                    vo.lateness = 0.6 + 0.8 * vo.random.nextDouble();       // each word comes in its own time
                    vo.scoop = -(15.0 + 35.0 * vo.random.nextDouble());     // and from a little under its note
                }
            // Freely while the note settles; after that only when the voice has clearly gone to another
            if (fresh || heardFor < 0.15 || (std::abs (sungNote - heardNote) > 0.7 && meant (sungNote) != heardNote))
            {
                heardNote = meant (sungNote);
                if (fresh) heardRef = heardNote;
            }
        }
        if (heardNote >= 0) heardRef += (heardNote - heardRef) * (1.0 - std::exp (-dtHop / 0.04));
    }

    KeyList want;
    if (s.mode == keysHeld)
    {
        for (int k : held) if (want.size() < maxVoices) want.add (k);
    }
    else if (! held.empty())
    {
        bool pc[12] = {};
        for (int k : held) pc[k % 12] = true;
        const int sung = heardNote >= 0 ? heardNote : (int) std::lround (sungNote);
        /* A third away at the least: a second or a unison beside the singer is
           a clash, not a harmony (a chord heard as sus2 or maj7 has such a note). */
        KeyList above, below;
        for (int n = sung + 3; n <= sung + 24 && n < 128 && above.size() < 2; ++n) if (pc[n % 12]) above.add (n);
        for (int n = sung - 3; n >= sung - 24 && n >= 0 && below.size() < 2; --n) if (pc[n % 12]) below.add (n);
        auto take = [&] (const KeyList& from, int i) { if (i < from.size()) want.add (from[i]); };
        switch (s.mode)
        {
            case aboveAndBelow: take (above, 0); take (below, 0); break;
            case twoAbove:      take (above, 0); take (above, 1); break;
            case twoBelow:      take (below, 0); take (below, 1); break;
            case oneAbove:      take (above, 0); break;
            case oneBelow:      take (below, 0); break;
            default: break;
        }
    }

    if (s.mode == keysHeld)
    {
        // A key keeps the copy it has; a new one takes one that is free
        std::array<bool, maxVoices> kept {};
        KeyList left;
        for (int k : want)
        {
            bool has = false;
            for (int v = 0; v < maxVoices; ++v)
                if (voices[(size_t) v].on && voices[(size_t) v].key == k) { kept[(size_t) v] = true; has = true; }
            if (! has) left.add (k);
        }
        for (int v = 0; v < maxVoices; ++v)
            if (! kept[(size_t) v]) voices[(size_t) v].on = false;
        for (int k : left)
            for (int v = 0; v < maxVoices; ++v)
                if (! voices[(size_t) v].on && voices[(size_t) v].gain < 0.3)
                {
                    auto& vo = voices[(size_t) v];
                    vo.on = true; vo.key = k;
                    if (vo.gain < 0.01) vo.note = k;
                    vo.wantNote = k;
                    break;
                }
    }
    else if (voiced || want.empty())
    {
        /* A chord is changed a moment before the singer moves to its note. For that moment the
           copies stay where they are: taken to the new chord under the old note at once, and then
           again under the new one, a copy leaps away and back in a tenth of a second. */
        unsigned pcs = 0;
        for (int k : held) pcs |= 1u << (k % 12);
        const double dtHop = (double) hopDec * decimate / sampleRate;
        if (pcs != chordHeld) { chordHeld = pcs; chordWait = s.gatherArpeggios ? 0.0 : 0.1; }      // (an arpeggio changes with every note)
        if (heardNote != chordHeardNote || heardFor < dtHop) { chordHeardNote = heardNote; chordWait = 0.0; }
        chordWait = jmax (0.0, chordWait - dtHop);
        // Through a consonant the copies keep the notes they had
        for (int v = 0; v < maxVoices; ++v)
        {
            auto& vo = voices[(size_t) v];
            if (v < want.size())
            {
                if (! vo.on && vo.gain < 0.01) vo.note = want[v];
                if (chordWait > 0.0 && vo.on && vo.gain > 0.05) continue;
                vo.on = true; vo.key = -1; vo.wantNote = want[v];
            }
            else vo.on = false;
        }
    }

    const double dt = (double) hopDec * decimate / sampleRate;
    const double release = dt / 0.06;
    const double hum = jlimit (0.0, 1.0, (double) s.humanize);
    /* The words: a copy that sang only the vowels would be a pad under the singer, not
       another singer. Through a consonant in or after a word the copies carry its hiss and
       click, unmoved in pitch -- they have none -- and only what is above the voice's own
       notes, so the end of a vowel is not sung twice. Not noise with no word near it. */
    sinceVoiced = voiced ? 0.0 : sinceVoiced + dt;
    int singing = 0;
    for (auto& vo : voices) if (vo.on) ++singing;
    // Three copies saying an "s" together are a hiss louder than the singer's: together they stay about one voice's
    const double consonant = sinceVoiced < 0.25 ? 0.4 / std::sqrt ((double) jmax (1, singing)) : 0.0;
    // Each copy its own singer: how late, its vocal tract, how slowly it comes in
    static const double lateMs[maxVoices]  = { 18.0, 30.0, 12.0, 40.0 };
    static const double slide[maxVoices]   = { 0.03, 0.05, 0.02, 0.06 };     // seconds more to reach a new note
    static const double tract[maxVoices]   = { -0.05, 0.05, -0.08, 0.07 };
    static const double slower[maxVoices]  = { 0.015, 0.035, 0.005, 0.05 };
    for (int v = 0; v < maxVoices; ++v)
    {
        auto& vo = voices[(size_t) v];
        vo.delay = hum * lateMs[v] * vo.lateness * 0.001 * sampleRate;
        /* A voice higher than the singer's has a smaller throat, a lower one a larger: a copy
           moved far with the singer's own exactly is what a machine sounds like. A fifth up, about 9%. */
        const double away = jlimit (-12.0, 12.0, vo.note - heardRef);
        vo.formant = (1.0 + hum * tract[v]) * std::pow (2.0, jmin (1.0, 2.0 * hum) * 0.15 * away / 12.0);
        // A slow wander in tuning, as a singer holding a note has
        if ((vo.driftTimer -= dt) <= 0.0)
        {
            vo.driftTarget = (vo.random.nextDouble() * 2.0 - 1.0) * 7.0;
            vo.driftTimer = 0.3 + 0.5 * vo.random.nextDouble();
            vo.levelTarget = std::pow (10.0, hum * (vo.random.nextDouble() * 2.0 - 1.0) * 2.0 / 20.0);     // up to 2 dB either way
        }
        vo.level += (vo.levelTarget - vo.level) * (1.0 - std::exp (-dt / 0.3));
        vo.scoop *= std::exp (-dt / 0.07);
        vo.drift += (vo.driftTarget - vo.drift) * (1.0 - std::exp (-dt / 0.25));
        // A vibrato of its own, only where it does not carry the singer's
        vo.vibPhase = std::fmod (vo.vibPhase + MathConstants<double>::twoPi * vo.vibRate * dt, MathConstants<double>::twoPi);
        const double vib = std::sin (vo.vibPhase) * 10.0 * (1.0 - jlimit (0.0, 1.0, (double) s.follow));
        vo.offsetCents = hum * (2.0 * vo.cents + vo.drift + vib + vo.scoop);
        const double attack = 1.0 - std::exp (-dt / (0.02 + hum * slower[v]));
        const double to = ! vo.on ? 0.0 : voiced ? 1.0 : consonant;
        // In smoothly, out in a straight line: gone 60 ms after the keys are let go
        if (to > vo.gain) vo.gain += (to - vo.gain) * attack;
        else vo.gain = jmax (to, vo.gain - release);
        vo.note += (vo.wantNote - vo.note) * (1.0 - std::exp (-dt / (0.03 + hum * slide[v])));      // a singer slides to the next note
        const double place = (v == 0 ? -0.5 : v == 1 ? 0.5 : v == 2 ? -1.0 : 1.0) * jlimit (0.0f, 1.0f, s.spread);
        const double angle = (place + 1.0) * MathConstants<double>::pi / 4.0;
        // Equal power, and in the middle as loud in each side as the singer's own voice
        vo.panL = (float) (MathConstants<double>::sqrt2 * std::cos (angle));
        vo.panR = (float) (MathConstants<double>::sqrt2 * std::sin (angle));
    }
}

void Harmony::placeGrains (const Settings& s)
{
    if (marks.empty()) return;
    const int64 readAt = written - latency;
    const double follow = jlimit (0.0, 1.0, (double) s.follow);
    const float* const whole = in.data();
    const float* const hiss = hi.data();
    const double hum = jlimit (0.0, 1.0, (double) s.humanize);
    static const double behind[maxVoices] = { 0.012, 0.030, 0.020, 0.040 };     // seconds each follows the singer's movement after it
    static const double less[maxVoices]   = { 0.10, 0.25, 0.15, 0.30 };         // and how much less of it
    for (int v = 0; v < maxVoices; ++v)
    {
        auto& vo = voices[(size_t) v];
        if (vo.gain < 0.0005) { vo.nextGrain = (double) (readAt + (int64) maxPeriod); continue; }
        if (vo.nextGrain < (double) readAt - maxPeriod) vo.nextGrain = (double) readAt;
        for (int guard = 0; guard < 64; ++guard)
        {
            const double c = vo.nextGrain;
            if ((double) lastMark < c) break;
            // The period nearest where this one goes
            auto it = std::lower_bound (marks.begin(), marks.end(), c, [] (const Mark& m, double at) { return (double) m.at < at; });
            if (it == marks.end()) break;
            if (it != marks.begin() && c - (double) (it - 1)->at < (double) it->at - c) --it;
            const int p = jmax (8, (int) it->length);
            if (it->at + p + 2 > written) break;
            /* Moved by what this very period measured, not by the latest pitch
               heard: that is ~30 ms later, and a voice moving fast would carry
               the copy off its note. On its note, and on that the singer's own
               quick movements here, as much as it follows them. */
            double note = vo.note + vo.offsetCents / 100.0;
            if (it->voiced)
            {
                // Not the singer's every movement at the same instant in every copy: that is one voice, copied
                const double seen = jlimit (-1.5, 1.5, (double) (it->note - it->smooth)), tau = hum * behind[v];
                const double took = (double) it->length / sampleRate;
                /* What is carried is the singer's movement -- vibrato, a scoop, a fall -- not where
                   they have come to rest, past a third of a semitone: a singer a little flat is better
                   kept a true interval from than beaten against, but one sitting a semitone under the
                   note would put every copy a semitone under the band. */
                vo.sits += (seen - vo.sits) * (1.0 - std::exp (-took / 0.2));
                vo.moved += (seen - vo.sits - vo.moved) * (tau > 0.0 ? 1.0 - std::exp (-took / tau) : 1.0);
                note += follow * ((1.0 - hum * less[v]) * vo.moved + jlimit (-0.3, 0.3, vo.sits));
            }
            const double wantPeriod = sampleRate / (440.0 * std::pow (2.0, (note - 69.0) / 12.0));
            const double ratio = it->voiced ? jlimit (0.25, 4.0, (double) it->length / wantPeriod) : 1.0;
            /* Its vocal tract: the period read faster or slower moves the
               formants, while where the periods are laid keeps the note. */
            const double f = jlimit (0.8, 1.25, vo.formant);
            const double half = p / f;
            // Periods laid closer than they came overlap more: kept to the level of the voice
            /* (Fully evened out, a copy far above the singer came out some 5 dB under one below:
               its notes fall where the voice has less. Half of that is given back.) */
            const float g = (float) (vo.gain * vo.level / std::sqrt (std::sqrt (ratio) / f));
            const float gl = g * vo.panL, gr = g * vo.panR;
            const double outCentre = c + vo.delay, srcCentre = (double) it->at + it->frac;
            const double w = MathConstants<double>::pi / half;
            const float* const from = it->voiced ? whole : hiss;
            /* A copy above the singer needs more periods than were sung, so some are used twice.
               The note of a voice repeats from one period to the next; its breath never does, and
               a period laid down twice has the same breath twice: a buzz, the sound of a machine.
               So the breath (what is above the voice's own notes) of a period used again comes
               from the one beside it, and no two in a row are the same. */
            double airShift = 0.0;
            if (it->voiced)
            {
                if (it->at == vo.lastAir)
                {
                    const bool before = it != marks.begin() && (it - 1)->voiced && (double) it->at - (double) (it - 1)->at < 1.5 * p;
                    const bool after = (it + 1) != marks.end() && (it + 1)->voiced && (it + 1)->at + p + 2 <= written
                                         && (double) (it + 1)->at - (double) it->at < 1.5 * p;
                    const auto* other = before && after ? (vo.random.nextBool() ? &*(it - 1) : &*(it + 1))
                                      : before ? &*(it - 1) : after ? &*(it + 1) : nullptr;
                    if (other != nullptr)
                    {
                        airShift = ((double) other->at + other->frac) - srcCentre;
                        vo.lastAir = other->at;
                    }
                }
                else vo.lastAir = it->at;
            }
            else vo.lastAir = -1;
            for (int64 to = (int64) std::ceil (outCentre - half); (double) to < outCentre + half; ++to)
            {
                if (to < readAt) continue;
                const double rel = (double) to - outCentre;
                const double sp = srcCentre + rel * f;
                const int64 i0 = (int64) std::floor (sp);
                const float t = (float) (sp - (double) i0);
                float a = from[(size_t) (i0 & ringMask)], b = from[(size_t) ((i0 + 1) & ringMask)];
                if (airShift != 0.0)
                {
                    // Its own breath out, the neighbour's in
                    const double sq = sp + airShift;
                    const int64 j0 = (int64) std::floor (sq);
                    const float u = (float) (sq - (double) j0);
                    const float ha = hiss[(size_t) (i0 & ringMask)], hb = hiss[(size_t) ((i0 + 1) & ringMask)];
                    const float na = hiss[(size_t) (j0 & ringMask)], nb = hiss[(size_t) ((j0 + 1) & ringMask)];
                    const float own = ha + (hb - ha) * t, theirs = na + (nb - na) * u;
                    const float x = (a + (b - a) * t - own + theirs) * (float) (0.5 + 0.5 * std::cos (w * rel));
                    acc[0][(size_t) (to & ringMask)] += x * gl;
                    acc[1][(size_t) (to & ringMask)] += x * gr;
                    continue;
                }
                const float x = (a + (b - a) * t) * (float) (0.5 + 0.5 * std::cos (w * rel));
                acc[0][(size_t) (to & ringMask)] += x * gl;
                acc[1][(size_t) (to & ringMask)] += x * gr;
            }
            vo.nextGrain += jmax (8.0f, it->length) / ratio;     // the period as measured, not rounded: rounded, a copy goes sharp
        }
    }
}

void Harmony::process (const float* inL, const float* inR, const MidiBuffer& midi, float* outL, float* outR, int numSamples, const Settings& s)
{
    if (! s.gatherArpeggios && anyGathered) { gathered.fill (-1.0f); carried.fill (false); anyGathered = false; }
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        keys.handle (m);
        if (s.gatherArpeggios && m.isNoteOn()) gather (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { gathered.fill (-1.0f); carried.fill (false); anyGathered = false; }
    }
    const float dry = s.dryGain, wet = s.harmonyGain;
    for (int done = 0; done < numSamples;)
    {
        const int n = jmin (64, numSamples - done);
        for (int i = done; i < done + n; ++i)
        {
            const float x = inR != nullptr ? 0.5f * (tame (inL[i]) + tame (inR[i])) : tame (inL[i]);
            const auto at = (size_t) (written & ringMask);
            in[at] = x;
            lp[at] = lp2.run (lp1.run (x));
            hi[at] = hp1.run (x);
            ++written;
            if (written % decimate == 0)
            {
                dec[(size_t) (decWritten & (decSize - 1))] = lp[at];
                ++decWritten;
                if (++sinceDetect >= hopDec) { sinceDetect = 0; detect(); chooseTargets (s); }
            }
        }
        placeMarks();
        placeGrains (s);
        for (int i = done; i < done + n; ++i)
        {
            const int64 r = written - (done + n - i) - latency;
            float hl = 0.0f, hr = 0.0f;
            if (r >= 0)
            {
                const auto at = (size_t) (r & ringMask);
                hl = acc[0][at]; hr = acc[1][at];
                acc[0][at] = acc[1][at] = 0.0f;
            }
            const float l = tame (inL[i]), rr = inR != nullptr ? tame (inR[i]) : l;
            outL[i] = dry * l + wet * hl;
            outR[i] = dry * rr + wet * hr;
        }
        done += n;
    }
}

//==============================================================================
namespace
{
    template <typename B>
    void bandPass (B& b, double sr, double hz, double q)
    {
        const double w = MathConstants<double>::twoPi * hz / sr, al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b.b0 = (float) (al / a0); b.b1 = 0.0f; b.b2 = (float) (-al / a0);
        b.a1 = (float) (-2.0 * std::cos (w) / a0); b.a2 = (float) ((1.0 - al) / a0);
    }
    template <typename B>
    void highPass (B& b, double sr, double hz)
    {
        const double w = MathConstants<double>::twoPi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1.0 + al;
        b.b0 = (float) ((1.0 + c) / 2.0 / a0); b.b1 = (float) (-(1.0 + c) / a0); b.b2 = b.b0;
        b.a1 = (float) (-2.0 * c / a0); b.a2 = (float) ((1.0 - al) / a0);
    }
    inline float polyBlep (double t, double dt)
    {
        if (t < dt) { const double x = t / dt; return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }
}

void Vocoder::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 48000.0;
    const double low = 110.0, high = jmin (7000.0, sampleRate * 0.42);
    for (int i = 0; i < numBands; ++i)
    {
        const double hz = low * std::pow (high / low, (double) i / (numBands - 1));
        auto& b = bands[(size_t) i];
        for (auto* f : { &b.m1, &b.m2, &b.c1, &b.c2 }) bandPass (*f, sampleRate, hz, 5.0);
        /* A synth's high notes are weaker than its low ones, and a voice's consonants and vowel
           colours are weaker than its low notes: each band is lifted by its place, so the words are heard. */
        b.lift = (float) jlimit (0.5, 6.0, std::pow (hz / 300.0, 0.75));
        // Bands to either side in turn: a little width
        const double angle = (1.0 + (i % 2 == 0 ? -1.0 : 1.0)) * MathConstants<double>::pi / 4.0;
        b.panL = (float) (MathConstants<double>::sqrt2 * std::cos (angle)); b.panR = (float) (MathConstants<double>::sqrt2 * std::sin (angle));
    }
    smoothCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * sampleRate)));
    highPass (hiss1, sampleRate, 4500.0);
    highPass (hiss2, sampleRate, 4500.0);
    attackCoef = (float) (1.0 - std::exp (-1.0 / (0.002 * sampleRate)));
    carrierAttack = (float) (1.0 - std::exp (-1.0 / (0.002 * sampleRate)));
    carrierRelease = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
    reset();
}

void Vocoder::reset()
{
    for (auto& b : bands) { b.m1.clear(); b.m2.clear(); b.c1.clear(); b.c2.clear(); b.envM = b.smooth1 = b.smooth2 = 0.0f; }
    for (auto& n : notes) n = Note();
    hiss1.clear(); hiss2.clear();
    keys.reset();
    lead = Lead(); bendSemis = modWheel = 0.0f; fullness = 1.0f;
}

int Vocoder::notesSounding() const
{
    int n = 0;
    for (auto& x : notes) if (x.key >= 0 && x.amp > 0.05f) ++n;
    if (lead.amp > 0.05f) ++n;
    return n;
}

void Vocoder::process (const float* inL, const float* inR, const MidiBuffer& midi, float* outL, float* outR, int numSamples, const Settings& s)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        keys.handle (m);
        if (m.isPitchWheel()) bendSemis = 2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isControllerOfType (1)) modWheel = (float) m.getControllerValue() / 127.0f;
    }
    // Funk lead plays one note: the last key pressed that is still held
    const bool isLead = s.sound == funkLead;
    {
        const auto held = keys.newestFirst();
        const int want = isLead && ! held.empty() ? held[0] : -1;
        if (want >= 0)
        {
            if (! lead.gate && lead.amp < 0.01f) lead.semis = want + 12 * jlimit (-2, 2, s.octave);     // from silence it starts on the note
            lead.key = want; lead.gate = true;
        }
        else lead.gate = false;
    }
    const double leadTarget = lead.key + 12 * jlimit (-2, 2, s.octave);
    const double glide = 1.0 - std::exp (-1.0 / (0.045 * sampleRate));          // about a twentieth of a second to slide
    // The synth plays what is held: a note for each key, the oldest let go to make room
    for (auto& n : notes) if (n.key >= 0 && (isLead || ! keys.sounding (n.key))) n.gate = false;
    for (int k = 0; k < 128; ++k)
    {
        if (isLead || ! keys.sounding (k)) continue;
        bool has = false;
        for (auto& n : notes) if (n.key == k && n.gate) has = true;
        if (has) continue;
        Note* use = nullptr;
        for (auto& n : notes) if (n.key < 0) { use = &n; break; }
        if (use == nullptr) for (auto& n : notes) if (! n.gate && (use == nullptr || n.amp < use->amp)) use = &n;
        if (use == nullptr) for (auto& n : notes) if (use == nullptr || n.age < use->age) use = &n;
        double hz = 440.0 * std::pow (2.0, (k + 12 * jlimit (-2, 2, s.octave) - 69) / 12.0);
        while (hz > 0.2 * sampleRate) hz *= 0.5;          // a note the rate cannot carry is played an octave lower, not left to run away
        use->key = k; use->gate = true; use->age = ++clock;
        use->inc1 = hz * std::pow (2.0, 0.07 / 12.0) / sampleRate;
        use->inc2 = hz * std::pow (2.0, -0.07 / 12.0) / sampleRate;
        use->inc3 = hz * std::pow (2.0, 0.19 / 12.0) / sampleRate;        // the wider pair, for Strings
        use->inc4 = hz * std::pow (2.0, -0.19 / 12.0) / sampleRate;
    }

    const float release = (float) (1.0 - std::exp (-1.0 / (jlimit (5.0f, 500.0f, s.releaseMs) * 0.001 * sampleRate)));
    // How loud each synth is under the same voice: set so that every one comes out about as loud as the voice
    static const float makeup[numSounds] = { 31.0f, 31.0f, 26.0f, 23.0f, 17.0f };
    const float loud = makeup[jlimit (0, numSounds - 1, s.sound)] * s.level;
    for (int i = 0; i < numSamples; ++i)
    {
        const float xl = tame (inL[i]), xr = inR != nullptr ? tame (inR[i]) : xl;
        const float x = 0.5f * (xl + xr);
        float carrier = 0.0f, held = 0.0f;
        if (isLead || lead.amp > 1e-4f)
        {
            lead.amp += ((lead.gate ? 1.0f : 0.0f) - lead.amp) * (lead.gate ? carrierAttack : carrierRelease);
            if (lead.gate) lead.semis += (leadTarget - lead.semis) * glide;
            lead.vib += 5.6 / sampleRate; if (lead.vib >= 1.0) lead.vib -= 1.0;
            const double note = lead.semis + bendSemis + 0.35 * modWheel * std::sin (MathConstants<double>::twoPi * lead.vib);
            const double inc = jmin (0.2, 440.0 * std::pow (2.0, (note - 69.0) / 12.0) / sampleRate);
            auto saw = [] (double ph, double dt) { return (float) (2.0 * ph - 1.0) - polyBlep (ph, dt); };
            // One hard saw with a narrow pulse on it for the edge: no second voice, so nothing softens it
            const double late = lead.phase + 0.12 >= 1.0 ? lead.phase - 0.88 : lead.phase + 0.12;
            carrier += lead.amp * (0.26f * saw (lead.phase, inc) + 0.06f * (saw (lead.phase, inc) - saw (late, inc)));
            lead.phase += inc; if (lead.phase >= 1.0) lead.phase -= std::floor (lead.phase);
            held += lead.amp;
        }
        for (auto& n : notes)
        {
            if (n.key < 0) continue;

            n.amp += ((n.gate ? 1.0f : 0.0f) - n.amp) * (n.gate ? carrierAttack : carrierRelease);
            held += n.amp;
            if (! n.gate && n.amp < 1e-4f) { n.key = -1; n.amp = 0.0f; continue; }
            auto saw = [] (double ph, double inc) { return (float) (2.0 * ph - 1.0) - polyBlep (ph, inc); };
            auto square = [&saw] (double ph, double inc) { const double half = ph + 0.5 >= 1.0 ? ph - 0.5 : ph + 0.5; return 0.5f * (saw (ph, inc) - saw (half, inc)); };
            switch (s.sound)
            {
                case hollow:    // two squares: the odd harmonics only, as a clarinet or an old game
                    carrier += n.amp * 0.15f * (square (n.phase1, n.inc1) + square (n.phase2, n.inc2)); break;
                case strings:   // four saws spread wide: an ensemble
                    carrier += n.amp * 0.09f * (saw (n.phase1, n.inc1) + saw (n.phase2, n.inc2) + saw (n.phase3, n.inc3) + saw (n.phase4, n.inc4)); break;
                case organ:     // drawbars: the note, octaves and fifths above it, pure tones
                {
                    static const int harmonic[] = { 1, 2, 3, 4, 6, 8 };
                    static const float pull[] = { 1.0f, 0.8f, 0.6f, 0.5f, 0.3f, 0.25f };
                    float o = 0.0f;
                    for (int h = 0; h < 6; ++h)
                        if (harmonic[h] * n.inc1 < 0.45)
                            o += pull[h] * (std::sin ((float) (MathConstants<double>::twoPi * harmonic[h] * n.phase1))
                                          + std::sin ((float) (MathConstants<double>::twoPi * harmonic[h] * n.phase2)));
                    carrier += n.amp * 0.07f * o; break;
                }
                case funkLead:  // played above, as one note
                    break;
                default:        // bright: two saws a little apart
                    carrier += n.amp * 0.15f * (saw (n.phase1, n.inc1) + saw (n.phase2, n.inc2)); break;
            }
            n.phase1 += n.inc1; if (n.phase1 >= 1.0) n.phase1 -= std::floor (n.phase1);
            n.phase2 += n.inc2; if (n.phase2 >= 1.0) n.phase2 -= std::floor (n.phase2);
            n.phase3 += n.inc3; if (n.phase3 >= 1.0) n.phase3 -= std::floor (n.phase3);
            n.phase4 += n.inc4; if (n.phase4 >= 1.0) n.phase4 -= std::floor (n.phase4);
        }
        // More keys are a fuller sound, not a louder one
        fullness += (jmax (1.0f, held) - fullness) * carrierAttack;
        carrier /= std::sqrt (fullness);

        /* The classic way: the synth through a row of narrow filters, each one turned up and down
           by the voice's level in the same filter. Nothing is corrected by the synth's own level
           in a band: that made every synth sound alike, and raised the gaps between its notes. */
        float vocL = 0.0f, vocR = 0.0f;
        const float width = 0.25f;
        for (auto& b : bands)
        {
            const float ym = b.m2.run (b.m1.run (x));
            const float yc = b.c2.run (b.c1.run (carrier));
            const float am = std::abs (ym);
            b.envM += (am - b.envM) * (am > b.envM ? attackCoef : release);
            /* The voice's level in the band without the beat of its own pitch in it (smoothed twice):
               left in, that beat is a rasp on every note. */
            b.smooth1 += (b.envM - b.smooth1) * smoothCoef;
            b.smooth2 += (b.smooth1 - b.smooth2) * smoothCoef;
            const float y = yc * b.smooth2 * b.lift;
            vocL += y * (1.0f + width * (b.panL - 1.0f)); vocR += y * (1.0f + width * (b.panR - 1.0f));
        }
        const float hiss = hiss2.run (hiss1.run (x)) * s.consonants * 1.5f;
        const float out = loud;
        outL[i] = vocL * out + hiss + s.dryGain * xl;
        outR[i] = vocR * out + hiss + s.dryGain * xr;
    }
}

//==============================================================================
namespace
{
    /** One of the two, as a plugin: its settings are its parameters, so they go on knobs. */
    class VoiceEffectInstance final : public AudioPluginInstance
    {
    public:
        VoiceEffectInstance (const PluginDescription& d, bool makeVocoder)
            : AudioPluginInstance (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                                    .withOutput ("Output", AudioChannelSet::stereo(), true)),
              description (d), isVocoder (makeVocoder)
        {
            auto db = [] (float v) { return String (v, 1) + " dB"; };
            if (isVocoder)
            {
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (level = new AudioParameterFloat (ParameterID { "level", 1 }, "Vocoder level", NormalisableRange<float> (-30.0f, 12.0f, 0.1f), 0.0f,
                                                               AudioParameterFloatAttributes().withStringFromValueFunction ([db] (float v, int) { return db (v); }))));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (dry = new AudioParameterFloat (ParameterID { "dry", 1 }, "Dry voice", NormalisableRange<float> (-60.0f, 6.0f, 0.1f), -60.0f,
                                                             AudioParameterFloatAttributes().withStringFromValueFunction ([db] (float v, int) { return v <= -59.9f ? String ("Off") : db (v); }))));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (consonants = new AudioParameterFloat (ParameterID { "consonants", 1 }, "Consonants", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f)));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (releaseMs = new AudioParameterFloat (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (5.0f, 300.0f, 1.0f, 0.5f), 40.0f,
                                                                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " ms"; }))));
                addHostedParameter (std::unique_ptr<AudioParameterChoice> (octave = new AudioParameterChoice (ParameterID { "octave", 1 }, "Octave", StringArray { "Two down", "One down", "As played", "One up", "Two up" }, 2)));
                StringArray sounds;
                for (int k = 0; k < Vocoder::numSounds; ++k) sounds.add (Vocoder::soundNames[k]);
                // Last, so the knobs already on it keep their places; a setup from before has none and gets Bright
                addHostedParameter (std::unique_ptr<AudioParameterChoice> (sound = new AudioParameterChoice (ParameterID { "sound", 1 }, "Sound", sounds, 0)));
            }
            else
            {
                StringArray modes;
                for (int m = 0; m < Harmony::numModes; ++m) modes.add (Harmony::modeNames[m]);
                addHostedParameter (std::unique_ptr<AudioParameterChoice> (mode = new AudioParameterChoice (ParameterID { "mode", 1 }, "Harmony notes", modes, 0)));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (level = new AudioParameterFloat (ParameterID { "level", 1 }, "Harmony level", NormalisableRange<float> (-30.0f, 6.0f, 0.1f), -3.0f,
                                                               AudioParameterFloatAttributes().withStringFromValueFunction ([db] (float v, int) { return db (v); }))));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (dry = new AudioParameterFloat (ParameterID { "dry", 1 }, "Dry voice", NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f,
                                                             AudioParameterFloatAttributes().withStringFromValueFunction ([db] (float v, int) { return v <= -59.9f ? String ("Off") : db (v); }))));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (spread = new AudioParameterFloat (ParameterID { "spread", 1 }, "Spread", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f)));
                addHostedParameter (std::unique_ptr<AudioParameterBool> (hold = new AudioParameterBool (ParameterID { "hold", 1 }, "Hold the last chord", false)));
                auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; });
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (follow = new AudioParameterFloat (ParameterID { "follow", 1 }, "Follow my voice", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, percent)));
                addHostedParameter (std::unique_ptr<AudioParameterFloat> (humanize = new AudioParameterFloat (ParameterID { "humanize", 1 }, "Humanize", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, percent)));
                addHostedParameter (std::unique_ptr<AudioParameterBool> (gatherBox = new AudioParameterBool (ParameterID { "gather", 1 }, "Gather arpeggios", false)));
            }
        }

        const String getName() const override                   { return description.name; }
        bool acceptsMidi() const override                       { return true; }
        bool producesMidi() const override                      { return false; }
        double getTailLengthSeconds() const override            { return 0.0; }
        AudioProcessorEditor* createEditor() override           { return new GenericAudioProcessorEditor (*this); }
        bool hasEditor() const override                         { return true; }
        int getNumPrograms() override                           { return 1; }
        int getCurrentProgram() override                        { return 0; }
        void setCurrentProgram (int) override                   {}
        const String getProgramName (int) override              { return {}; }
        void changeProgramName (int, const String&) override    {}
        void fillInPluginDescription (PluginDescription& d) const override { d = description; }
        bool isBusesLayoutSupported (const BusesLayout& l) const override
        {
            return l.getMainOutputChannelSet() == AudioChannelSet::stereo() && ! l.getMainInputChannelSet().isDisabled();
        }

        void prepareToPlay (double sampleRate, int) override
        {
            if (isVocoder) vocoder.prepare (sampleRate);
            else harmony.prepare (sampleRate);
        }
        void releaseResources() override {}

        void processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi) override
        {
            const ScopedNoDenormals noDenormals;
            const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
            if (chans < 1) return;
            const float* inL = buffer.getReadPointer (0);
            const float* inR = chans > 1 ? buffer.getReadPointer (1) : nullptr;
            float* outL = buffer.getWritePointer (0);
            float* outR = chans > 1 ? buffer.getWritePointer (1) : outL;
            auto gain = [] (AudioParameterFloat* p) { return p->get() <= -59.9f ? 0.0f : Decibels::decibelsToGain (p->get()); };
            if (isVocoder)
            {
                Vocoder::Settings s;
                s.level = gain (level); s.dryGain = gain (dry); s.consonants = consonants->get();
                s.releaseMs = releaseMs->get(); s.octave = octave->getIndex() - 2; s.sound = sound->getIndex();
                vocoder.process (inL, inR, midi, outL, outR, n, s);
            }
            else
            {
                Harmony::Settings s;
                s.mode = mode->getIndex(); s.harmonyGain = gain (level); s.dryGain = gain (dry);
                s.spread = spread->get(); s.holdLastChord = hold->get();
                s.follow = follow->get(); s.humanize = humanize->get();
                s.gatherArpeggios = gatherBox->get();
                harmony.process (inL, inR, midi, outL, outR, n, s);
            }
            midi.clear();
        }

        void getStateInformation (MemoryBlock& dest) override
        {
            XmlElement xml ("VOICEEFFECT");
            for (auto* p : getParameters())
                if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (p))
                    xml.setAttribute (w->paramID, (double) p->getValue());
            copyXmlToBinary (xml, dest);
        }
        void setStateInformation (const void* data, int size) override
        {
            if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName ("VOICEEFFECT"))
                for (auto* p : getParameters())
                    if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (p); w != nullptr && xml->hasAttribute (w->paramID))
                        p->setValueNotifyingHost ((float) xml->getDoubleAttribute (w->paramID));
        }

    private:
        PluginDescription description;
        const bool isVocoder;
        Harmony harmony;
        Vocoder vocoder;
        AudioParameterFloat* level = nullptr;
        AudioParameterFloat* dry = nullptr;
        AudioParameterFloat* consonants = nullptr;
        AudioParameterFloat* releaseMs = nullptr;
        AudioParameterFloat* spread = nullptr;
        AudioParameterChoice* octave = nullptr;
        AudioParameterChoice* sound = nullptr;
        AudioParameterChoice* mode = nullptr;
        AudioParameterBool* hold = nullptr;
        AudioParameterBool* gatherBox = nullptr;
        AudioParameterFloat* follow = nullptr;
        AudioParameterFloat* humanize = nullptr;
    };
}

PluginDescription BuiltInEffectsFormat::describe (const String& idOrName)
{
    PluginDescription d;
    const bool harmony = idOrName == "stagerig:harmony" || idOrName.equalsIgnoreCase ("Harmony");
    const bool vocoder = idOrName == "stagerig:vocoder" || idOrName.equalsIgnoreCase ("Vocoder");
    if (! harmony && ! vocoder) return d;
    d.name = harmony ? "Harmony" : "Vocoder";
    d.descriptiveName = d.name;
    d.pluginFormatName = getFormatName();
    d.category = "Effect|Voice";
    d.manufacturerName = "StageRig";
    d.version = "1";
    d.fileOrIdentifier = harmony ? "stagerig:harmony" : "stagerig:vocoder";
    d.uniqueId = d.deprecatedUid = d.fileOrIdentifier.hashCode();
    d.isInstrument = false;
    d.numInputChannels = 2;
    d.numOutputChannels = 2;
    return d;
}

String BuiltInEffectsFormat::whatItDoes (const String& id)
{
    return id == "stagerig:harmony" ? "your voice, and copies of it singing the chord you play"
                                    : "a synth playing the keys you hold, shaped by your voice";
}

void BuiltInEffectsFormat::findAllTypesForFile (OwnedArray<PluginDescription>& results, const String& id)
{
    if (identifiers().contains (id)) results.add (new PluginDescription (describe (id)));
}

std::unique_ptr<AudioPluginInstance> BuiltInEffectsFormat::createInstance (const PluginDescription& d, double sampleRate, int blockSize, String& error)
{
    if (! identifiers().contains (d.fileOrIdentifier)) { error = d.name + " is not one of StageRig's own effects"; return nullptr; }
    auto made = std::make_unique<VoiceEffectInstance> (describe (d.fileOrIdentifier), d.fileOrIdentifier == "stagerig:vocoder");
    made->setPlayConfigDetails (2, 2, sampleRate, jmax (16, blockSize));
    made->prepareToPlay (sampleRate, jmax (16, blockSize));
    return made;
}

void BuiltInEffectsFormat::createPluginInstance (const PluginDescription& d, double sampleRate, int blockSize, PluginCreationCallback callback)
{
    String error;
    auto instance = createInstance (d, sampleRate, blockSize, error);
    callback (std::move (instance), error);
}

} // namespace perf
