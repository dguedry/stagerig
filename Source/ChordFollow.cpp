/*
    Chord detection from audio, adapted from Adam Stark's
    Chord Detector and Chromagram:

      Copyright (C) 2008-2014  Queen Mary University of London
      Author: Adam Stark

      This program is free software: you can redistribute it and/or modify
      it under the terms of the GNU General Public License as published by
      the Free Software Foundation, either version 3 of the License, or
      (at your option) any later version.

    Changes for StageRig: JUCE's FFT in place of FFTW / Kiss FFT; every
    buffer made once, so it runs on the audio thread; a 4096-point window at
    about 12 kHz (0.34 s) recomputed every 256 samples; a chord taken only
    after it holds for three analyses running and stands out from noise; a
    level gate that lets go of the chord when the instrument is quiet.
*/

#include "ChordFollow.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>

namespace perf
{
using namespace juce;

namespace
{
    // Each quality's intervals above the root, and where its 12 profiles start
    const int qualityTones[ChordFollow::numQualities][4] = {
        { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 3, 6, -1 }, { 0, 4, 8, -1 }, { 0, 2, 7, -1 }, { 0, 5, 7, -1 },
        { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 10 } };
    const char* const qualitySuffix[ChordFollow::numQualities] = { "", "m", "dim", "aug", "sus2", "sus4", "maj7", "m7", "7" };
    const char* const noteNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
}

ChordFollow::~ChordFollow() = default;

ChordFollow::ChordFollow()
{
    fft = std::make_unique<dsp::FFT> (fftOrder);
    ring.assign ((size_t) fftSize, 0.0f);
    work.assign ((size_t) fftSize * 2, 0.0f);
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = (float) (0.54 - 0.46 * std::cos (MathConstants<double>::twoPi * i / fftSize));   // Hamming, as Stark's
    for (int q = 0; q < numQualities; ++q)
        for (int r = 0; r < 12; ++r)
            for (int t = 0; t < 4; ++t)
                if (qualityTones[q][t] >= 0) profiles[(size_t) (q * 12 + r)][(size_t) ((r + qualityTones[q][t]) % 12)] = 1.0;
    prepare (48000.0);
}

void ChordFollow::prepare (double sampleRate)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    decimate = jmax (1, (int) std::lround (rate / 12000.0));
    decRate = rate / decimate;
    // Low pass before thinning out: two biquads at 0.4 of the new Nyquist
    const double w = MathConstants<double>::twoPi * (0.4 * decRate / 2.0) / rate, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1.0 + al;
    for (auto* b : { &lp1, &lp2 })
    {
        b->b0 = (1.0 - c) / 2.0 / a0; b->b1 = (1.0 - c) / a0; b->b2 = b->b0; b->a1 = -2.0 * c / a0; b->a2 = (1.0 - al) / a0;
        b->z1 = b->z2 = 0.0;
    }
    std::fill (ring.begin(), ring.end(), 0.0f);
    ringAt = sinceHop = filled = phase = 0;
    candidate = -1; candidateRuns = 0;
    quietSeconds = 0.0;
    lastRecentDb = -200.0;
    sinceStrum = 10.0;
}

int ChordFollow::tonesOf (int q, int* intervals)
{
    int n = 0;
    for (int t = 0; t < 4; ++t) if (qualityTones[q][t] >= 0) intervals[n++] = qualityTones[q][t];
    return n;
}

String ChordFollow::nameOf (int root, int q)
{
    if (root < 0 || q < 0 || q >= numQualities) return {};
    return String (noteNames[root % 12]) + qualitySuffix[q];
}

String ChordFollow::chordName() const   { return nameOf (heldRoot.load(), heldQuality.load()); }

int ChordFollow::notesHeld (int* out) const
{
    for (int i = 0; i < numHeld; ++i) out[i] = held[(size_t) i];
    return numHeld;
}

void ChordFollow::letGo (MidiBuffer& notes)
{
    for (int i = 0; i < numHeld; ++i) notes.addEvent (MidiMessage::noteOff (1, held[(size_t) i]), 0);
    numHeld = 0;
    heldIndex = -1;
    heldRoot = -1;
    heldQuality = -1;
}

void ChordFollow::process (const float* l, const float* r, int numSamples, MidiBuffer& notes)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const double x = r != nullptr ? 0.5 * ((double) l[i] + r[i]) : (double) l[i];
        const double y = lp2.run (lp1.run (x));
        if (++phase < decimate) continue;
        phase = 0;
        ring[(size_t) ringAt] = (float) y;
        ringAt = (ringAt + 1) & (fftSize - 1);
        if (filled < fftSize) ++filled;
        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            pendingLetGo = false;
            pendingChord = -1;
            analyse();
            if (pendingLetGo) letGo (notes);
            if (pendingChord >= 0 && pendingChord != heldIndex)
            {
                letGo (notes);
                heldIndex = pendingChord;
                heldRoot = pendingChord % 12;
                heldQuality = pendingChord / 12;
                int iv[4];
                const int n = tonesOf (pendingChord / 12, iv);
                numHeld = 0;
                for (int t = 0; t < n; ++t)
                {
                    // The chord from the root at or above C4: where a voice's harmony sits
                    held[(size_t) numHeld] = 60 + pendingChord % 12 + iv[t];
                    notes.addEvent (MidiMessage::noteOn (1, held[(size_t) numHeld], (uint8) 100), 0);
                    ++numHeld;
                }
            }
        }
    }
}

void ChordFollow::analyse()
{
    if (filled < fftSize / 4) return;
    // The window, oldest first
    double energy = 0.0;
    for (int i = 0; i < fftSize; ++i)
    {
        const float v = ring[(size_t) ((ringAt + i) & (fftSize - 1))];
        energy += (double) v * v;
        work[(size_t) i] = v * window[(size_t) i];
    }
    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    const double hopSeconds = (double) hop / decRate;
    // The newest quarter only, for the gate: a chord rings, silence is silence
    double recent = 0.0;
    for (int i = fftSize * 3 / 4; i < fftSize; ++i) { const float v = ring[(size_t) ((ringAt + i) & (fftSize - 1))]; recent += (double) v * v; }
    const double recentDb = 10.0 * std::log10 (recent / (fftSize / 4) + 1e-20);
    if (recentDb < -55.0)
    {
        lastRecentDb = recentDb;
        quietSeconds += hopSeconds;
        candidate = -1; candidateRuns = 0;
        if (quietSeconds > 0.8 && heldIndex >= 0) pendingLetGo = true;
        return;
    }
    quietSeconds = 0.0;
    ignoreUnused (energy);

    /* A strum: what came before it is forgotten, so the new chord is heard
       alone and not mixed with the end of the last (which read C after G7
       as Cmaj7). Heard again once a quarter of the window has come. */
    double newest = 0.0, before = 0.0;
    for (int i = fftSize - hop; i < fftSize; ++i) { const float v = ring[(size_t) ((ringAt + i) & (fftSize - 1))]; newest += (double) v * v; }
    for (int i = fftSize - 5 * hop; i < fftSize - hop; ++i) { const float v = ring[(size_t) ((ringAt + i) & (fftSize - 1))]; before += (double) v * v; }
    const double jumpDb = 10.0 * std::log10 ((newest / hop + 1e-20) / (before / (4 * hop) + 1e-20));
    if (jumpDb > 6.0 && filled >= fftSize / 4)
    {
        const int keep = 2 * hop;
        for (int i = 0; i < fftSize - keep; ++i) ring[(size_t) ((ringAt + i) & (fftSize - 1))] = 0.0f;
        filled = keep;
        candidate = -1; candidateRuns = 0;
        sinceStrum = 0.0;
    }
    sinceStrum += hopSeconds;
    lastRecentDb = recentDb;
    if (filled < fftSize * 3 / 8) return;       // 0.13 s of the new chord: less, and its notes cannot be told apart
    if (filled < fftSize)
    {
        // Partly filled: the window over what there is, the rest silence
        for (int i = 0; i < fftSize; ++i)
        {
            const int age = fftSize - 1 - i;      // 0 = newest
            work[(size_t) i] = age < filled ? ring[(size_t) ((ringAt + i) & (fftSize - 1))]
                                                * (float) (0.54 - 0.46 * std::cos (MathConstants<double>::twoPi * (filled - 1 - age) / filled)) : 0.0f;
        }
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
    }

    fft->performFrequencyOnlyForwardTransform (work.data(), true);
    for (int k = 0; k <= fftSize / 2; ++k) work[(size_t) k] = std::sqrt (work[(size_t) k]);   // as Stark's: the root of the magnitude

    // The chromagram, as Stark's: two octaves from C3, two harmonics each
    const double binHz = decRate / fftSize;
    const int numOctaves = 2, numHarmonics = 2, search = 2;
    for (int n = 0; n < 12; ++n)
    {
        double sum = 0.0;
        const double f = 130.81278265 * std::pow (2.0, n / 12.0);
        for (int oct = 1; oct <= numOctaves; ++oct)
        {
            /* The low octave's notes are 8 to 14 Hz apart: told apart only in
               a full window (0.34 s of sound), and then looked for closely.
               Sooner after a strum, or looked for widely, an E3 is heard as
               some F3 too, and A minor as F major 7. Until then the octave
               above speaks for the chord. */
            if (oct == 1 && filled < fftSize * 7 / 8) continue;
            const int reach = oct == 1 ? 1 : search;
            for (int h = 1; h <= numHarmonics; ++h)
            {
                const int centre = (int) std::lround (f * oct * h / binHz);
                double top = 0.0;
                for (int k = jmax (0, centre - reach * h); k <= jmin (fftSize / 2, centre + reach * h); ++k)
                    top = jmax (top, (double) work[(size_t) k]);
                sum += top / h;
            }
        }
        chroma[(size_t) n] = sum;
    }

    float confidence = 0.0f;
    const int best = classify (confidence);
    lastBest = best; lastConfidence = confidence;
    if (best < 0 || confidence < 0.45f) { candidate = -1; candidateRuns = 0; return; }
    if (best == candidate) ++candidateRuns;
    else { candidate = best; candidateRuns = 1; }
    if (candidateRuns >= 3) pendingChord = best;
}

int ChordFollow::classify (float& confidence)
{
    /* A string's overtones: its third lands on the note's fifth, its fifth on
       its major third. Taken away (Stark's took a tenth of the fifth): left,
       C-E-G sounds a B and reads as Cmaj7, and G reads as Bm7. */
    std::array<double, 12> c = chroma;
    for (int i = 0; i < 12; ++i)
    {
        c[(size_t) ((i + 7) % 12)] -= 0.3 * chroma[(size_t) i];
        c[(size_t) ((i + 4) % 12)] -= 0.15 * chroma[(size_t) i];
    }
    for (auto& v : c) v = jmax (0.0, v);
    double total = 0.0;
    for (auto v : c) total += v * v;
    if (total <= 0.0) return -1;

    const double bias = 1.06;
    double scores[108], best = 1e300, second = 1e300;
    int index = -1;
    /* With only the start of a chord heard, major or minor is all that can
       be told: a 7th, a diminished, a sus waits for the whole window -- a
       triad's harmony is right meanwhile, a wrong guess at the rest is not. */
    const bool whole = filled >= fftSize * 7 / 8;
    for (int j = 0; j < 108; ++j)
    {
        const int q = j / 12;
        if (! whole && q != major && q != minor) { scores[j] = 1e300; continue; }
        const double n = q >= major7 ? 4.0 : 3.0;
        // Stark's: the energy outside the chord, the plain triads and 7ths a little favoured
        const double useBias = (q == sus2 || q == sus4 || q == major7) ? 1.0 : bias;
        double outside = 0.0;
        for (int i = 0; i < 12; ++i) outside += (1.0 - profiles[(size_t) j][(size_t) i]) * c[(size_t) i] * c[(size_t) i];
        scores[j] = std::sqrt (outside) / ((12.0 - n) * useBias);
        if (scores[j] < best) { second = best; best = scores[j]; index = j; }
        else if (scores[j] < second) second = scores[j];
    }
    /* The 7th, by itself: the triad first -- a 7th chord taken as its triad --
       then the 7th added when that note is plainly played, as strong as
       nearly half the triad's notes; kept, once heard, down to a third. An
       overtone alone never makes a C into Cmaj7, nor loses a G7 its F. */
    auto triadOf = [] (int j) { const int q = j / 12; return (q == minor7 ? minor : q == major7 || q == dominant7 ? major : q) * 12 + j % 12; };
    auto withSeventh = [&] (int triad, int was)
    {
        const int q = triad / 12, root = triad % 12;
        if (q != major && q != minor) return triad;
        const double level = (c[(size_t) root] + c[(size_t) ((root + (q == minor ? 3 : 4)) % 12)] + c[(size_t) ((root + 7) % 12)]) / 3.0;
        /* How strong, to be added and to be kept. The 7th of a 7th chord is
           no overtone of its triad; a minor chord's 7th and a major chord's
           major 7th are the third's own third harmonic, which a ringing
           string sounds by itself -- they must be plainly played. Missed, a
           maj7 reads as its triad, and a harmony on the triad is right. */
        auto has = [&] (int interval, int asChord, double add, double keep)
        {
            return c[(size_t) ((root + interval) % 12)] >= (was == asChord * 12 + root ? keep : add) * level;
        };
        if (q == major && has (10, dominant7, 0.45, 0.3)) return (int) dominant7 * 12 + root;
        if (q == minor && has (10, minor7, 0.65, 0.45)) return (int) minor7 * 12 + root;
        if (q == major && has (11, major7, 0.85, 0.6)) return (int) major7 * 12 + root;
        return triad;
    };
    int triad = triadOf (index);
    // The chord held keeps its place unless another is clearly nearer: no flicker on a passing overtone
    /* ...and, with no strum since it was taken, unless another is far
       nearer: a chord dying away is not a change to its relative minor. */
    if (const int ht = heldIndex >= 0 ? triadOf (heldIndex) : -1; ht >= 0 && triad != ht && scores[ht] < 1e299
        && scores[triad] > (sinceStrum < 0.6 ? 0.9 : 0.6) * scores[ht]) triad = ht;
    index = whole ? withSeventh (triad, heldIndex) : (heldIndex >= 0 && triadOf (heldIndex) == triad ? heldIndex : triad);
    {
        const int root = index % 12;
        const double level = (c[(size_t) root] + c[(size_t) ((root + 4) % 12)] + c[(size_t) ((root + 7) % 12)]) / 3.0;
        lastSeventh = level > 0 ? (float) (c[(size_t) ((root + 11) % 12)] / level) : 0.0f;
    }

    // How clearly it stands out: how much of the sound is in the chord, against noise
    double inside = 0.0;
    for (int i = 0; i < 12; ++i) inside += profiles[(size_t) triad][(size_t) i] * c[(size_t) i] * c[(size_t) i];
    confidence = (float) (inside / total);        // three notes of twelve: noise gives a quarter
    ignoreUnused (second);
    return index;
}

} // namespace perf
