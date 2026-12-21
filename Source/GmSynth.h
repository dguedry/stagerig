#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>

namespace perf
{

/** A General MIDI synth for backing-track MIDI files: FluidSynth playing a
    GM soundfont (GeneralUser GS from the StageRig Plugins pack by default).

    FluidSynth is loaded when first needed rather than linked, so StageRig
    builds and runs without it; a MIDI file's channels then have to be sent
    to your own sounds. One soundfont stays in memory once loaded, shared by
    every synth made from it, so changing songs does not read 140 MB again.

    Threads: create() and the destructor anywhere but the audio thread (it
    reads the soundfont); handle() and render() on the audio thread only. */
class GmSynth
{
public:
    ~GmSynth();

    /** Is FluidSynth there to be loaded? */
    static bool isAvailable();
    /** The soundfont to use: `preferred` if it exists, else GeneralUser GS from the
        StageRig Plugins pack, else the system's GM soundfont (FluidR3_GM, then
        default-GM, then TimGM6mb). None found: empty. */
    static juce::File findSoundfont (const juce::File& preferred = {});
    /** The file name of the pack's soundfont, in packSoundfontFolders(). */
    static constexpr const char* packDefault = "GeneralUser-GS.sf2";
    /** Where the StageRig Plugins pack keeps soundfonts: the user's install, then the package's. */
    static juce::Array<juce::File> packSoundfontFolders();
    /** Every soundfont on this computer, by name: the system's folders, the
        "Soundfonts" folder beside the settings, and the Plugins pack's. */
    static juce::Array<juce::File> installedSoundfonts (const juce::File& settingsFolder);
    /** Why there is no GM player, in words for the status line; empty when there is one. */
    static juce::String unavailableReason (const juce::File& preferred = {});

    /** A synth at this rate with the soundfont loaded, or null (and `error` set). */
    static std::unique_ptr<GmSynth> create (double sampleRate, const juce::File& soundfont, juce::String& error);

    /** Audio thread: one MIDI message. */
    void handle (const juce::MidiMessage&);
    /** Audio thread: a system exclusive message (GS and GM resets and settings). */
    void handleSysEx (const juce::MidiMessage&);
    /** Audio thread: every note and sound off, now (a stop; not a vamp's seam, which lets notes go). */
    void silence();
    /** Audio thread: back to how it started, reverb and chorus emptied (before playing again). */
    void reset();
    /** Audio thread: renders `numSamples` with the events in `midi` at their
        sample positions, adding gain * the result into left and right. */
    void renderAdding (const juce::MidiBuffer& midi, float* left, float* right, int numSamples, float startGain, float endGain);

    /** The 128 General MIDI program names, 0-based. */
    static const char* programName (int program);

    /** One preset in a soundfont: bank 128 holds the drum kits. */
    struct Preset { int bank = 0, program = 0; juce::String name; };
    /** The presets a soundfont holds, read from its own table (sf2 and sf3);
        empty when it cannot be read. Kept after the first read; any thread. */
    static std::vector<Preset> presets (const juce::File& soundfont);
    /** The soundfont the rig's players use when they have none of their own: what
        names their sounds. Set by the engine; any thread. */
    static void setNamingSoundfont (const juce::File& rigChoice);
    static juce::File namingSoundfont();

    /* An instrument as one number, as a player's channel and a sound choice
       keep it: the program (0-127) for bank 0, as always, or variationBase +
       bank * 128 + program for a variation in another bank (GS soundfonts such
       as GeneralUser GS have 133 of them). A drum kit on channel 10 is its
       program; in a list of sounds that holds both, kitBase + program. */
    static constexpr int variationBase = 100000, kitBase = 1000;
    static int instrumentCode (int bank, int program) { return bank <= 0 ? program : variationBase + bank * 128 + program; }
    static int bankOf (int code)    { return code >= variationBase ? (code - variationBase) / 128 : 0; }
    static int programOf (int code) { return code >= variationBase ? (code - variationBase) % 128 : code; }
    static bool isKitChoice (int code) { return code >= kitBase && code < kitBase + 128; }
    /** A channel's instrument as saved, made sound: -1 (as the notes say), 0-127, or a variation's code. */
    static int validCode (int code)
    {
        if (code >= variationBase) return code < variationBase + 128 * 128 ? code : 127;
        return juce::jlimit (-1, 127, code);
    }

private:
    GmSynth() = default;
    void* settings = nullptr;
    void* synth = nullptr;
    juce::AudioBuffer<float> scratch { 2, 2048 };
};

} // namespace perf
