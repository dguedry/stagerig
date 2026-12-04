#pragma once

#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>

namespace perf
{
/** What note a sound is, for the tuner on an audio input: the YIN pitch
    detector (de Cheveigné and Kawahara, 2002) on a stretch of the signal,
    and the note and cents that pitch is nearest. Runs on the message
    thread, never the audio thread. */
struct Tuner
{
    struct Reading
    {
        float hz = 0.0f;           // 0: no clear pitch (silence, noise, a chord)
        int midiNote = -1;         // nearest equal-tempered note, A4 = 69
        float cents = 0.0f;        // how far from it, -50..+50
        juce::String name() const
        {
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            return midiNote < 0 ? juce::String() : juce::String (names[midiNote % 12]) + juce::String (midiNote / 12 - 1);
        }
    };

    /** `samples`: mono, the newest last. Finds pitches from about 30 Hz (a
        five-string bass's low B) to 1.5 kHz. `a4` is the reference, 440. */
    static Reading detect (const float* samples, int n, double sampleRate, float a4 = 440.0f)
    {
        Reading r;
        if (n < 256 || sampleRate <= 0.0) return r;

        // Too quiet to say: nothing rather than a guess from the noise floor.
        double energy = 0.0;
        for (int i = 0; i < n; ++i) energy += (double) samples[i] * samples[i];
        if (std::sqrt (energy / n) < 0.003) return r;

        const int maxLag = juce::jmin (n / 2, (int) (sampleRate / 30.0));
        const int minLag = juce::jmax (2, (int) (sampleRate / 1500.0));
        const int w = n - maxLag;
        if (w < 64 || maxLag <= minLag) return r;

        std::vector<float> d ((size_t) maxLag + 1, 0.0f);
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double sum = 0.0;
            for (int i = 0; i < w; ++i)
            {
                const double diff = (double) samples[i] - samples[i + tau];
                sum += diff * diff;
            }
            d[(size_t) tau] = (float) sum;
        }
        // Cumulative mean normalised difference.
        std::vector<float> cm ((size_t) maxLag + 1, 1.0f);
        double running = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            running += d[(size_t) tau];
            cm[(size_t) tau] = running > 0.0 ? (float) (d[(size_t) tau] * tau / running) : 1.0f;
        }
        int best = -1;
        for (int tau = minLag; tau <= maxLag; ++tau)
            if (cm[(size_t) tau] < 0.12f)
            {
                while (tau + 1 <= maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) return r;

        // Between the samples: a parabola through the dip.
        double lag = best;
        if (best > 1 && best < maxLag)
        {
            const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1e-12) lag += 0.5 * (a - c) / den;
        }
        r.hz = (float) (sampleRate / lag);
        const double note = 69.0 + 12.0 * std::log2 (r.hz / a4);
        r.midiNote = (int) std::lround (note);
        r.cents = (float) ((note - r.midiNote) * 100.0);
        if (r.midiNote < 0 || r.midiNote > 127) r = {};
        return r;
    }
};
} // namespace perf
