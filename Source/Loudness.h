#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cmath>

namespace perf
{

/** How loud a sound is to the ear, as broadcasters measure it (ITU-R BS.1770):
    its power after the filter that makes a deep bass count for less and a
    bright sound for more, over the last 0.4 s, in LUFS. Every sound turned to
    the same number is about as loud as the next; by plain signal level, a
    bass and a bell set alike are several dB apart. No allocation after
    prepare(): it runs on the audio thread. */
class Loudness
{
public:
    /** What ordinary two-handed playing is matched to. */
    static constexpr float playingTarget = -17.0f;
    /** What one held note at an everyday touch (velocity 90) is matched to: a chord of them makes about the other. */
    static constexpr float noteTarget = -23.0f;
    /** The furthest a sound is turned to match, either way. */
    static constexpr float maxMatchDb = 30.0f;
    static constexpr float silent = -70.0f;

    void prepare (double sampleRate)
    {
        // BS.1770's two filters, worked out for this rate: a shelf for the head, and a high-pass
        const double pi = juce::MathConstants<double>::pi;
        {
            const double f = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (pi * f / sampleRate), vh = std::pow (10.0, g / 20.0), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                      2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        {
            const double f = 38.13547087602444, q = 0.5003270373238773;
            const double k = std::tan (pi * f / sampleRate), a0 = 1.0 + k / q + k * k;
            high = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        stepLength = juce::jmax (1, (int) std::lround (sampleRate * 0.1));
        reset();
    }

    void reset()
    {
        state = {};
        steps = {};
        counts = {};
        stepSum = 0.0; stepAt = 0; numSteps = 0; heard = 0; top = silent; peak = 0.0f;
    }

    void add (const float* left, const float* right, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            peak = juce::jmax (peak, std::abs (left[i]), std::abs (right[i]));
            for (int c = 0; c < 2; ++c)
            {
                const double y = run (high, state[(size_t) (c * 2 + 1)], run (shelf, state[(size_t) (c * 2)], (double) (c == 0 ? left : right)[i]));
                stepSum += y * y;
            }
            if (++stepAt >= stepLength) finishStep();
        }
    }

    /** The loudest 0.4 s so far. */
    float loudest() const                       { return top; }
    /** The highest sample so far, in dB below full scale. */
    float peakDb() const                        { return juce::Decibels::gainToDecibels (peak, -100.0f); }
    /** How far to turn a sound of this loudness to bring it to `target`, its
        peaks kept below `ceilingDb`: a click of a sound is never blown up to
        the loudness of a held chord. 0 when there was nothing to hear. */
    static float matchDb (float lufs, float target, float peakDb, float ceilingDb)
    {
        if (lufs <= silent + 1.0f) return 0.0f;
        const float up = juce::jmin (target - lufs, juce::jmax (0.0f, ceilingDb - peakDb));
        return juce::jlimit (-maxMatchDb, maxMatchDb, std::round (up * 10.0f) / 10.0f);
    }
    /** How many tenths of a second had sound in them. */
    int tenthsHeard() const                     { return heard; }
    /** How loud the playing was: passed by a fifth of it, so neither the one
        hard chord nor the gaps and the notes dying away set it. */
    float playing() const
    {
        int left = juce::jmax (1, heard / 5);
        for (int b = numBins - 1; b >= 0; --b)
            if ((left -= counts[(size_t) b]) <= 0) return silent + ((float) b + 0.5f) * 0.5f;
        return silent;
    }

private:
    struct Filter { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Memory { double z1 = 0, z2 = 0; };
    static double run (const Filter& f, Memory& m, double x)
    {
        const double y = f.b0 * x + m.z1;
        m.z1 = f.b1 * x - f.a1 * y + m.z2;
        m.z2 = f.b2 * x - f.a2 * y;
        return y;
    }
    void finishStep()
    {
        steps[(size_t) (numSteps++ % 4)] = stepSum / (double) stepLength;
        stepSum = 0.0; stepAt = 0;
        if (numSteps < 4) return;
        const double p = (steps[0] + steps[1] + steps[2] + steps[3]) / 4.0;
        const float lufs = p > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (p)) : silent;
        top = juce::jmax (top, lufs);
        if (lufs < -60.0f) return;
        ++heard;
        ++counts[(size_t) juce::jlimit (0, numBins - 1, (int) ((lufs - silent) * 2.0f))];
    }

    static constexpr int numBins = 180;         // half a dB each, from -70 to +20
    Filter shelf, high;
    std::array<Memory, 4> state {};
    std::array<double, 4> steps {};
    std::array<int, numBins> counts {};
    double stepSum = 0.0;
    int stepLength = 4800, stepAt = 0, numSteps = 0, heard = 0;
    float top = silent, peak = 0.0f;
};

/** The loudness of a sampled instrument's notes, worked out from its files
    without playing them to anyone: one note after another across the middle of
    the keyboard (the ends too when the middle has none), each held a second
    and a half, as a slow pad needs to come up. How far to turn it to match every other (Loudness::noteTarget), in
    dB; 0 when it could not be read or made no sound (`lufs`: what it measured).
    Takes a second or two: not on the message thread. */
float matchForInstrument (const juce::File& instrument, float* lufs = nullptr);

} // namespace perf
