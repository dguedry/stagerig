#pragma once

#include "Engine.h"

namespace perf
{

/** A song in a file of its own, to give to another player or carry to another
    computer: the sounds each keyboard plays, the song's parts, its tempo, key
    and notes, and every chart on its stand. The backing track's recordings stay
    behind (they are large, and seldom the player's to give).

    The file is a zip: song.json, and the charts as they are in charts/.
    song.json: { "stagerigSong": 1, "name", "about", "main": which keyboard
    carries the song, "keyboards": [ { "name", "start", "sounds": [ programs as
    a setup holds them ] } ], "song": the song as a setup holds it, its
    inputs and programs counted within this file }.

    A song made on two keyboards can be opened on one: see Share. Nothing in
    the setup is replaced by opening one: its sounds go into empty places. */
struct SongFiles
{
    static constexpr const char* extension = ".stagerig-song";

    /** One of the keyboards the song was made on. */
    struct Keyboard
    {
        juce::String name;
        std::vector<ProgramDef> sounds;
        int start = -1;                  // which of `sounds` the song begins on; -1: left alone
        /** The name of the sound it begins on (or the first it plays). */
        juce::String soundName() const;
    };

    struct Song
    {
        juce::String about;
        int main = 0;                    // index into keyboards
        std::vector<Keyboard> keyboards;
        SongDef song;                    // its name, notes, parts...; inputs and programs are indexes into `keyboards` and their `sounds`
        struct ChartFile { juce::String name; juce::MemoryBlock data; };
        std::vector<ChartFile> charts;   // the files SongDef::charts names
    };

    /** A song of the setup, ready to write. `notes` gets a sentence for each
        thing that cannot travel with it. */
    static bool take (Engine&, int songIndex, const juce::File& settingsFolder, Song&, juce::StringArray& notes, juce::String& error);

    static bool write (const juce::File&, const Song&, juce::String& error);

    /** Reads one, its plugins found or stood in for on this computer (as
        SoundFiles::read). `left`: what will not play here; `standIns`: what
        plays in place of something the song named. */
    static bool read (const juce::File&, const juce::File& settingsFolder, PluginHost&, Song&, juce::StringArray& left,
                      juce::String& error, juce::StringArray* standIns = nullptr);

    //==============================================================================
    /** What one keyboard does when two of the song's land on it. */
    enum class Share
    {
        split,       // both at once: the first one's sounds below the split key, the other's from it up
        onePart,     // only `keep`'s part
        turns        // each in turn: every part of the song becomes one part per keyboard, stepped with Next part
    };

    struct Fit
    {
        /** For each of the song's keyboards, the input that plays it, or -1 to leave it out. */
        std::vector<int> to;
        Share share = Share::split;
        int keep = 0;                    // onePart: which of the song's keyboards
        int lower = -1;                  // split: which of them goes on the left; -1: lowerOf()
        int splitKey = 60;               // split: the lowest key of the upper side
        /** Split: how many octaves each side sounds from where it is played. */
        int lowerOctave = 0, upperOctave = 0;
        /** Split: which side the sustain pedal holds. */
        enum class Pedal { both, lower, upper };
        Pedal pedal = Pedal::both;
    };

    /** The first two of the song's keyboards that go to one input, or {-1, -1}. */
    static std::pair<int, int> sharing (const Fit&);
    /** Of two of the song's keyboards, the one that belongs on the left: by what they are called, else the second. */
    static int lowerOf (const Song&, int a, int b);

    /** Where each keyboard goes on this setup unless told otherwise: the input
        of the same name, else one not taken yet, else (more keyboards than
        inputs) the one the main part is on, or shares. */
    static Fit suggest (const Song&, const std::vector<InputDef>&);

    /** The song made over for its inputs: keyboard k of the result is what
        input inputs[k] plays. */
    struct Fitted { std::vector<int> inputs; std::vector<Keyboard> keyboards; SongDef song; };
    static bool fit (const Song&, const Fit&, Fitted&, juce::String& error);

    /** Two sounds as one program, split at `fit.splitKey`. */
    static ProgramDef splitSounds (const ProgramDef* lower, const ProgramDef* upper, const Fit&);

    /** Puts it in the setup: its sounds in empty places, its charts beside the
        setup's, the song at the end of the list. Its index, or -1 with nothing changed. */
    static int place (Engine&, const Song&, const Fitted&, juce::String& error);
};

} // namespace perf
