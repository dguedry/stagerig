#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <array>
#include <atomic>
#include <vector>

namespace juce::dsp { class FFT; }

namespace perf
{

/**
    The chords an audio input plays -- a guitar strummed -- heard and turned
    into the notes of the chord, held, as a keyboard holding it would send.
    A microphone that "hears the chords of" a guitar's input then has its
    Harmony or Vocoder follow the guitarist (InputDef::notesFromName).

    How it hears them: a chromagram -- how much of each of the twelve notes
    is sounding, over two octaves from C3 and their second harmonics -- is
    matched against the shapes of 108 chords (major, minor, diminished,
    augmented, sus2, sus4, maj7, m7, 7), the nearest taken. Adapted from
    Adam Stark's Chord Detector and Chromagram (Copyright (C) 2008-2014
    Queen Mary University of London, GPL-3; github.com/adamstark), made to
    run on the audio thread without asking for memory, on a shorter window,
    and with a chord taken only once it holds steady.

    A change of chord is heard 0.1-0.3 s after the strum. Quiet for most of
    a second, the chord is let go.
*/
class ChordFollow
{
public:
    enum Quality { major, minor, diminished, augmented, sus2, sus4, major7, minor7, dominant7, numQualities };

    ChordFollow();
    ~ChordFollow();
    /** No memory is asked for here: safe on the audio thread when the rate changes. */
    void prepare (double sampleRate);
    /** Listens to a block (r may be null); adds to `notes` the note-offs and
        note-ons of a change of chord, at the block's start. */
    void process (const float* l, const float* r, int numSamples, juce::MidiBuffer& notes);
    /** Lets go of the chord held, into `notes`. */
    void letGo (juce::MidiBuffer& notes);

    /** The chord held now, as "Am", "G7"; empty when none. */
    juce::String chordName() const;
    int root() const                    { return heldRoot.load(); }
    int quality() const                 { return heldQuality.load(); }
    int notesHeld (int* out) const;     // the keys held now; returns how many (up to 4)
    /** The last analysis: its best chord and how much of the sound was in it (for the checks). */
    int lastBest = -1;
    float lastConfidence = 0.0f, lastSeventh = 0.0f;

    static juce::String nameOf (int root, int quality);
    static int tonesOf (int quality, int* intervals);   // returns 3 or 4

private:
    void analyse();
    int classify (float& confidence);

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hop = 256;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> ring, work, window;
    int ringAt = 0, sinceHop = 0, filled = 0;

    double rate = 48000.0, decRate = 12000.0;
    int decimate = 4, phase = 0;
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    Biquad lp1, lp2;

    std::array<double, 12> chroma {};
    std::array<std::array<double, 12>, 108> profiles {};

    int candidate = -1, candidateRuns = 0;
    int heldIndex = -1;
    std::atomic<int> heldRoot { -1 }, heldQuality { -1 };   // read by the screens
    std::array<int, 4> held {};
    int numHeld = 0;
    double quietSeconds = 0.0, lastRecentDb = -200.0, sinceStrum = 10.0;
    bool pendingLetGo = false;
    int pendingChord = -1;
};

} // namespace perf
