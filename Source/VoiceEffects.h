#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>

namespace perf
{

/**
    Two effects for a singer, built into StageRig: put on a microphone's
    audio input, they play from the notes of a keyboard (InputDef::notesFrom
    says which), so the voice follows the chords played.

    Harmony: copies of the voice itself, moved to other notes -- the keys
    held, or the notes of the held chord just above and below the one sung.
    Each copy is the voice cut into single periods and laid down again closer
    together or further apart (TD-PSOLA), so it keeps the singer's own
    vowels; only its pitch is moved. Each period is moved by its own
    measured length, so a copy sits on its key however the voice moves. The singer's own voice goes through as
    it came, with no delay; the copies come about 30 ms after it.

    Vocoder: a synth plays the keys held, and the voice gives it its shape:
    24 bands, the synth's level in each made the voice's. What has no
    pitch -- an "s", a "t" -- comes through from the voice itself, so the
    words stay clear.

    Both are hosted as plugins of their own format, "StageRig"
    (BuiltInEffectsFormat), so StageRig treats them as any effect: they run
    in the plugin host, their settings go on knobs, a sound with them can be
    kept and shared.
*/

/** Some keys, in a fixed array: the audio thread never asks for memory. */
struct KeyList
{
    void add (int key)                  { if (n < 128) k[(size_t) n++] = key; }
    bool empty() const                  { return n == 0; }
    int size() const                    { return n; }
    int operator[] (int i) const        { return k[(size_t) i]; }
    const int* begin() const            { return k.data(); }
    const int* end() const              { return k.data() + n; }
    int* begin()                        { return k.data(); }
    int* end()                          { return k.data() + n; }
    void clear()                        { n = 0; }
private:
    std::array<int, 128> k {};
    int n = 0;
};

/** The keys a voice effect hears held: note-ons and -offs, and the sustain pedal. */
struct HeldKeys
{
    void handle (const juce::MidiMessage&);
    void reset();
    bool sounding (int key) const       { return down[(size_t) key] > 0 || sustained[(size_t) key]; }
    /** Those sounding, the most recently pressed first. */
    KeyList newestFirst() const;
    bool any() const;
    /** Larger for the key pressed later. */
    uint32_t pressOrder (int key) const { return pressedAt[(size_t) key]; }

private:
    std::array<uint8_t, 128> down {};
    std::array<bool, 128> sustained {};
    std::array<uint32_t, 128> pressedAt {};
    uint32_t presses = 0;
    bool pedal = false;
};

class Harmony
{
public:
    enum Mode { keysHeld, aboveAndBelow, twoAbove, twoBelow, oneAbove, oneBelow };
    static const char* const modeNames[];
    static constexpr int numModes = 6;
    static constexpr int maxVoices = 4;

    struct Settings
    {
        int mode = keysHeld;
        float harmonyGain = 0.7f;    // each copy's level, as a gain
        float dryGain = 1.0f;        // the singer's own voice
        float spread = 0.5f;         // 0: every copy in the middle .. 1: wide
        bool holdLastChord = false;  // the copies keep to the last chord after the keys are let go
        /* A chord played a note at a time counts as the chord: each note
           played stays, let go or not, until one comes that belongs to no
           chord with the others (the next chord has begun: see carried) or it
           has been silent for gatherSeconds. */
        bool gatherArpeggios = false;
        /* 1: each copy moves with the singer -- vibrato, a scoop into the
           note, a fall off it -- as a second singer listening would; and a
           little towards where they sit on it, sharp or flat, but it stays
           with the band's note, not theirs.
           0: every copy exactly on its note. */
        float follow = 1.0f;
        /* 0..1: each copy its own singer -- a little late, its own slow
           drift and tuning, its own vocal tract (formants), its own attack. */
        float humanize = 0.5f;
    };

    /** Whether these notes (bit n: the note n semitones above any C) all belong to one chord of up to four notes. */
    static bool oneChord (unsigned pitchClasses);

    void prepare (double sampleRate);
    void reset();
    /** inR may be null (a mono input). Adds nothing to the outputs: writes them. */
    void process (const float* inL, const float* inR, const juce::MidiBuffer& midi, float* outL, float* outR, int numSamples, const Settings&);

    // What it heard last, for the checks
    float detectedHz() const            { return voiced ? (float) (sampleRate / period) : 0.0f; }
    int latencySamples() const          { return latency; }
    int voicesSounding() const;
    int heardNoteNow() const            { return heardNote; }
    double sungNoteNow() const          { return sungNote; }

private:
    void detect();
    void placeMarks();
    void chooseTargets (const Settings&);
    void placeGrains (const Settings&);

    double sampleRate = 48000.0;
    static constexpr int ringSize = 1 << 15, ringMask = ringSize - 1;
    std::vector<float> in, lp, hi, acc[2];      // hi: the voice above 1.5 kHz, where the consonants are
    juce::int64 written = 0;           // input samples so far

    // The note sung: found on a 2:1 (or 4:1) reduced copy of the low-passed voice
    int decimate = 2;
    std::vector<float> dec;
    juce::int64 decWritten = 0;
    int sinceDetect = 0;
    bool voiced = false;
    double period = 480.0;             // in samples at the full rate
    double sungNote = 60.0;            // smoothed: steady through vibrato
    /* The note the singer means, as a second singer would hear it: the chord's
       note nearest, kept until the voice has clearly gone to another -- not
       whatever semitone a scoop or a flat moment happens to pass. The copies
       harmonise against it, and carry the singer's movement from it (heardRef,
       which glides to it so that a new note never makes a copy jump). */
    int heardNote = -1;
    double heardRef = 60.0;
    double heardFor = 0.0;             // seconds since the singer came in: the first reading of a note is often a scoop
    double voicedFor = 0.0;
    int unvoicedRun = 0;

    // Low pass for finding the pitch and its periods: two biquads at 900 Hz
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                    float run (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; } };
    Biquad lp1, lp2, hp1;
    double sinceVoiced = 1.0e9;        // seconds since a note was last heard in the voice

    // The periods of the voice: where each starts, and how long it is
    /* A period: it starts at at + frac. note is its own pitch, smooth the
       singer's note smoothed as it was then: their difference is the
       singer's quick movement there, which a following copy carries. */
    struct Mark { juce::int64 at; float frac; float length; bool voiced; float note; float smooth; };
    std::vector<Mark> marks;           // oldest first; trimmed as they fall out of reach
    juce::int64 lastMark = 0;
    bool lastMarkVoiced = false;
    double lastMarkPos = 0.0;          // lastMark with its fraction of a sample

    struct Voice
    {
        int key = -1;                  // the key it is on, in "the keys held"
        double note = 60.0, wantNote = 60.0;
        double gain = 0.0;             // its envelope
        bool on = false;
        double nextGrain = 0.0;        // where its next period goes, in input time
        float panL = 0.7f, panR = 0.7f;
        double cents = 0.0;            // each a little off the others, as singers are
        // Humanize: each its own singer
        double delay = 0.0;            // samples later than the voice
        double lateness = 1.0;         // this word's share of its usual lateness: a singer is never as late twice
        double formant = 1.0;          // its vocal tract, against the singer's
        double drift = 0.0, driftTarget = 0.0, driftTimer = 0.0;   // cents, wandering slowly
        double vibPhase = 0.0, vibRate = 5.5;
        double offsetCents = 0.0;      // all of it together, now
        double scoop = 0.0;            // cents under its note as a word starts, rising to it
        double sits = 0.0;             // where the singer has come to rest against their note, semitones
        double moved = 0.0;            // the singer's quick movement as this one follows it: a little behind, a little less
        double level = 1.0, levelTarget = 1.0;      // no singer holds one level
        juce::int64 lastAir = -1;      // the period its last one took its breath from (see placeGrains)
        juce::Random random;
    };
    std::array<Voice, maxVoices> voices;
    HeldKeys keys;
    KeyList lastChord;                 // the held chord, kept for holdLastChord
    static constexpr float gatherSeconds = 2.0f;
    std::array<float, 128> gathered;   // gatherArpeggios: seconds a note played has been silent; under 0, not one of them
    /* The last chord's notes that sound well with the first note of the next
       (a third, fourth, fifth or sixth from it): kept until a second note of
       the new chord comes, so the copies are never left with one note to sing. */
    std::array<bool, 128> carried {};
    bool anyGathered = false;
    unsigned chordHeld = 0;            // the held chord's notes, as last seen; and how long the copies still wait for the singer to follow it
    double chordWait = 0.0;
    int chordHeardNote = -1;
    KeyList lifted;                    // the chord just let go, sung on for a moment in case the next is coming
    double liftedFor = 0.0;
    void gather (int key);
    int latency = 1536;
    float minPeriod = 40, maxPeriod = 560;
};

class Vocoder
{
public:
    static constexpr int numBands = 24, maxNotes = 8;
    /** What the synth sounds like under the voice. Bright is what it always was. */
    enum Sound { bright, hollow, strings, organ, funkLead, numSounds };
    static constexpr const char* soundNames[numSounds] = { "Bright", "Hollow", "Strings", "Organ", "Funk lead" };

    struct Settings
    {
        float level = 1.0f;            // the vocoder's own output, as a gain
        float dryGain = 0.0f;          // the voice as it came, beside it
        float consonants = 0.5f;       // how much of the voice's hiss comes through
        float releaseMs = 40.0f;       // how fast a band lets go when the voice does
        int octave = 0;                // the synth an octave down or up
        int sound = bright;            // the synth's tone (Sound)
    };

    void prepare (double sampleRate);
    void reset();
    void process (const float* inL, const float* inR, const juce::MidiBuffer& midi, float* outL, float* outR, int numSamples, const Settings&);
    int notesSounding() const;

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void clear() { z1 = z2 = 0; }
    };
    struct Band { Biquad m1, m2, c1, c2; float envM = 0, smooth1 = 0, smooth2 = 0, lift = 1, panL = 1, panR = 1; };
    struct Note { int key = -1; double phase1 = 0, phase2 = 0, inc1 = 0, inc2 = 0, phase3 = 0, phase4 = 0, inc3 = 0, inc4 = 0; float amp = 0; bool gate = false; juce::uint32 age = 0; };

    double sampleRate = 48000.0;
    std::array<Band, numBands> bands;
    std::array<Note, maxNotes> notes;
    Biquad hiss1, hiss2;
    HeldKeys keys;
    juce::uint32 clock = 0;
    juce::uint32 noise = 22222;
    float attackCoef = 0, carrierAttack = 0, carrierRelease = 0, smoothCoef = 0, fullness = 1;
    /* Funk lead: one note at a time, the last key pressed, sliding to it from
       the one before; bent by the pitch wheel and shaken by the mod wheel. */
    struct Lead { int key = -1; double semis = 60.0, phase = 0, vib = 0; float amp = 0; bool gate = false; } lead;
    float bendSemis = 0.0f, modWheel = 0.0f;
};

/** The format the two are hosted as. Their identifiers: "stagerig:harmony", "stagerig:vocoder". */
class BuiltInEffectsFormat : public juce::AudioPluginFormat
{
public:
    static juce::String getFormatName()                 { return "StageRig"; }
    juce::String getName() const override               { return getFormatName(); }

    static juce::StringArray identifiers()              { return { "stagerig:harmony", "stagerig:vocoder" }; }
    /** The description of one of them, by identifier (or by name); an empty one if it is not one of these. */
    static juce::PluginDescription describe (const juce::String& identifierOrName);
    static bool isBuiltIn (const juce::PluginDescription& d)    { return d.pluginFormatName == getFormatName(); }
    /** What the effect menu says beside each. */
    static juce::String whatItDoes (const juce::String& identifier);

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String& fileOrIdentifier) override;
    bool fileMightContainThisPluginType (const juce::String& f) override    { return identifiers().contains (f); }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return describe (f).name; }
    bool pluginNeedsRescanning (const juce::PluginDescription&) override     { return false; }
    bool doesPluginStillExist (const juce::PluginDescription& d) override    { return identifiers().contains (d.fileOrIdentifier); }
    bool canScanForPlugins() const override             { return false; }
    bool isTrivialToScan() const override               { return true; }
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return identifiers(); }
    juce::FileSearchPath getDefaultLocationsToSearch() override              { return {}; }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

    static std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&, double sampleRate, int blockSize, juce::String& error);

private:
    void createPluginInstance (const juce::PluginDescription&, double initialSampleRate, int initialBufferSize, PluginCreationCallback) override;
};

} // namespace perf
