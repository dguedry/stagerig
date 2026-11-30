#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Model.h"

namespace perf
{
class PluginHost;

/** A ready sound: one program in a file of its own -- its instruments,
    effects, splits, levels and knob mappings -- to open into any program.
    StageRig Sounds ships them beside its instruments; a player saves their
    own from any program (into "My sounds" beside the settings).

    The file is JSON: { "stagerigSound": 1, "name", "kind", "about",
    "program": the program as a setup holds it }. Two things make one travel:

    - A sampled instrument inside the sound's own folder is written relative
      to the file, so a pack works wherever it was unpacked. Any other is
      written where it is, and found again by its name if it moved.
    - An effect may carry "orElse": other effects to use, in order, when its
      plugin is not on this computer -- Dragonfly's reverb, or Calf's where a
      Linux has no Dragonfly. One with no stand-in is left out, and said so. */
struct SoundFiles
{
    static constexpr const char* extension = ".stagerig-sound";

    struct Info
    {
        juce::File file;
        juce::String name, kind, about, library;
        /** The plugins it plays that this computer does not have, by name. */
        juce::StringArray needs;
    };

    /** Every ready sound on this computer, sorted by kind then name: in the
        folders instruments are looked for, and in My sounds. */
    static juce::Array<Info> installed (const juce::File& settingsFolder, PluginHost&);

    /** Where a player's own sounds are saved. */
    static juce::File mySoundsFolder (const juce::File& settingsFolder);

    /** Writes `program` as a sound; its kind is one of SfzSynth::categories(). */
    static bool write (const juce::File&, const ProgramDef& program, const juce::String& kind,
                       const juce::String& about, juce::String& error);

    /** Reads a sound into `program`, ready to put in place: stand-ins chosen,
        sampled instruments found. `left` lists what will not play here (an
        instrument whose plugin is missing, an effect left out), for the player;
        `missing`, if given, gets those plugins' descriptions, for installing them;
        `standIns`, if given, sentences on what plays in place of something the
        sound named (findPlugin), for the status line. */
    static bool read (const juce::File&, const juce::File& settingsFolder, PluginHost&,
                      ProgramDef& program, juce::StringArray& left, juce::String& error,
                      juce::Array<juce::PluginDescription>* missing = nullptr, juce::StringArray* standIns = nullptr);

    /** Whether the plugin a description names is on this computer (a sampled
        instrument: or one that stands in for it, SfzSynth::find). */
    static bool pluginExists (const juce::PluginDescription&, const juce::File& settingsFolder, PluginHost&);

    /** The plugin a description names, or one to play in its place: a sampled
        instrument's stand-in (SfzSynth::standInFor); a plugin this computer
        knows under another path (a sound made elsewhere names that computer's
        paths), or failing that in another format. `d` becomes what was found.
        `standIn`, if given, gets a sentence when what plays is not quite what
        was named, else stays empty. False: nothing here fits. */
    static bool findPlugin (juce::PluginDescription& d, const juce::File& settingsFolder, PluginHost&, juce::String* standIn = nullptr);

    /** findPlugin for every instrument and effect of a whole setup, as it is
        opened: a setup made on another computer (the demo, one a friend sent)
        names that computer's paths. What is here as named is left alone; what
        is found another way is pointed at it, its state converted when the
        format changed. `changed` gets a line for each stand-in, `missing` the
        names of what nothing here fits. Returns how many were re-pointed. */
    static int resolveSetup (Setup&, const juce::File& settingsFolder, PluginHost&, juce::StringArray* changed = nullptr, juce::StringArray* missing = nullptr);

    /** What identifies a plugin wherever it is installed, whatever its file is
        called, on Windows or Linux alike: "vst3:<class id hash>", "clap:<id>",
        "lv2:<uri>"; empty for a sampled instrument and for formats without one. */
    static juce::String stableId (const juce::PluginDescription&);
    /** Puts a stable id back into a description that has only a name, format and
        maker (a library entry), so findPlugin can match on it. */
    static void applyStableId (juce::PluginDescription&, const juce::String& stableId);

    /** The pairings you chose: what plays in place of an instrument a sound named
        that this computer lacks (Stand-ins.json beside the settings, by the
        wanted plugin's format and name). findPlugin takes them before guessing. */
    static juce::File standInsFile (const juce::File& settingsFolder);
    static void rememberStandIn (const juce::File& settingsFolder, const juce::PluginDescription& wanted, const juce::PluginDescription& chosen);
    static bool rememberedStandIn (const juce::File& settingsFolder, const juce::PluginDescription& wanted, juce::PluginDescription& chosen);
};

} // namespace perf
