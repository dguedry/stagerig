#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace sfz { class Sfizz; }

namespace perf
{

/** The built-in sampler: an SFZ instrument -- a sampled piano, say -- played
    with nothing to install. The engine is sfizz, compiled in
    (external/sfizz, BSD); it keeps the start of every sample in memory and
    reads the rest from disk as notes are played, so a piano of a gigabyte
    or two costs a small part of that.

    Made on a loader thread, played on the audio thread, like the General
    MIDI player: one synth is one instrument at one sample rate, and a
    change of either is a new synth swapped in. */
class SfzSynth
{
public:
    ~SfzSynth();

    /** An instrument found on this computer. */
    struct Instrument
    {
        juce::String name;      // as a setup names it: the file's name without ".sfz" (or ".dspreset")
        juce::File file;
        juce::String category;  // what kind of sound it is, from its name: "Pianos & Keys" (categoryOf)
        juce::String family;    // its name without the playing style: "Baroque Alto Recorder"
        juce::String style;     // the playing style, or empty: "Staccato" (splitStyle)
        juce::String library;   // the library it is part of: the folder it was found in
        juce::String path;      // its path below the folder it was found under: "StageRig Pianos/Accurate-Salamander Grand Piano/Grand Piano.sfz"
    };
    /** Every SFZ instrument (and Decent Sampler preset) on this computer, by name: the system's folders,
        the "Instruments" folder beside the settings and the sample libraries
        chosen in StageRig (libraries()), a few folders deep. A file reached
        twice (a library linked into Instruments and chosen as well) is listed once. */
    static juce::Array<Instrument> installedInstruments (const juce::File& settingsFolder);
    /** Where an instrument is, said so that another computer can find the same
        one: its library and its folders below it, "VSCO 2 CE/Strings/Violins.sfz".
        Never this computer's own path. find() takes it as its `path`. */
    static juce::String placeOf (const Instrument&);

    /** The kinds of sound instruments are sorted into, in the order menus list them. */
    static juce::StringArray categories();
    /** The kind of sound a name is, read from the instrument words in it
        ("Grand Piano, Steinway B" is Pianos & Keys, "Conga" Drums &
        Percussion). The same rule for every library: no list per library,
        and its folders are not read, since libraries name them as they like.
        "Other" when no word is known. */
    static juce::String categoryOf (const juce::String& name);
    /** "Baroque Alto Recorder - Staccato" is the Baroque Alto Recorder played
        staccato. The part after the last " - " is a playing style only when
        every word of it is one (Staccato, Sustain, Soft Mallet...): "TX81Z -
        FM Piano" is a sound of its own, and stays whole. */
    static void splitStyle (const juce::String& name, juce::String& family, juce::String& style);
    /** Of a family's files, the one to start with: no style, else Normal or Sustain, a keyswitch last. */
    static int styleRank (const juce::String& style);

    /** The sample libraries chosen in StageRig (Options): folders anywhere,
        read where they are. Kept one a line in "Sample libraries.txt" beside
        the settings, which the plugin host reads too. */
    static juce::Array<juce::File> libraries (const juce::File& settingsFolder);
    /** Where instruments are looked for: the shared folders, which hold a
        library a folder (isLibrary false), then each chosen library. Ready
        sounds (SoundFiles.h) are looked for in the same places. */
    struct Root { juce::File dir; bool isLibrary; };
    static std::vector<Root> searchRoots (const juce::File& settingsFolder);
    static bool addLibrary (const juce::File& settingsFolder, const juce::File& folder);
    static void removeLibrary (const juce::File& settingsFolder, const juce::File& folder);
    /** A library as it was downloaded, a .zip (or .dslibrary), unpacked beside
        itself: into the one folder the zip holds, or a folder of the zip's
        name. Unpacked already: that folder, left as it is. None (`error`
        set): File(). Slow for a big library: not on the message thread. */
    static juce::File unpackDownload (const juce::File& zipFile, juce::String& error);
    /** The file a setup means by a name and a path: the path if it is there,
        else the installed instrument of that name, else one to stand in for it
        (standInFor), named in `standIn` when given. None: File(). */
    static juce::File find (const juce::File& settingsFolder, const juce::String& name, const juce::String& path, juce::String* standIn = nullptr);
    /** An installed instrument to play in place of one this computer lacks:
        the same library here under another name -- the sounds package's
        Accurate-Salamander Grand Piano for a sound's SalamanderGrandPianoV3 --
        told by a word the wanted name shares with a library's name that is
        not a kind of sound or a playing style. Of that library, the instrument
        whose name shares most with the wanted one, plain before styled.
        nullptr when nothing fits. */
    static const Instrument* standInFor (const juce::String& wanted, const juce::Array<Instrument>& installed);
    /** Where an instrument is, for a sentence: its folder, and the library when that is another folder. */
    static juce::String whereOf (const Instrument&);

    /** A synth at this rate with the instrument loaded, or null (and `error` set). */
    static std::unique_ptr<SfzSynth> create (double sampleRate, int blockSize, const juce::File& instrument, juce::String& error);

    /** A control the instrument's maker named: a MIDI controller that
        changes its sound (reverb, release, a microphone's level). */
    struct Control
    {
        int cc = 0;
        juce::String name;
        float value = 0.0f;     // 0..1, as the instrument starts
    };
    /** The instrument's named controls, in controller order. Before it is played. */
    std::vector<Control> controls() const;
    /** Audio thread: a control moved, 0..1. */
    void setControl (int cc, float value);

    /** For rendering that nobody hears as it happens: each sample is waited for, however slow the disk. Before it is played. */
    void waitForSamples();
    /** Audio thread: every note and sound off, now. */
    void silence();
    /** Audio thread: renders `numSamples` with the events in `midi` at their
        sample positions, adding the result into left and right. Channels are
        not told apart: an SFZ instrument is one instrument. */
    void renderAdding (const juce::MidiBuffer& midi, float* left, float* right, int numSamples);

private:
    SfzSynth();
    std::unique_ptr<sfz::Sfizz> synth;
    juce::AudioBuffer<float> scratch;
    int maxBlock = 0;
    /* A note let go at the very sample it began (a key tapped through a note
       effect) hangs in some libraries: the release is given a sample later,
       in the next piece if this one has no room left. */
    int16_t startedAt[128] = {};
    uint8_t lateOff[128] = {};
    int numLateOff = 0;
};

} // namespace perf
