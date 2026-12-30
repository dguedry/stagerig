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
        /** What makes the sound: its plugins by name ("Surge XT"), "sampled" for
            sampled instruments; "Surge XT + sampled" for a layer of both. */
        juce::String engine;
        /** The plugins it plays that this computer does not have, by name. */
        juce::StringArray needs;
        /** Leads its group (or its kind, where the kind has no groups), before the rest by name:
            the file says "first" (StageRig Sounds' own piano). */
        bool first = false;
        /** The menu within its kind that it is found in ("Acoustic pianos"): what the file says,
            else groupOf. Empty for a kind that needs none. */
        juce::String group;
        /** It has a panel of knobs and switches made for it (StageRig's own grands, Rhodes, organs; a player's too). */
        bool knobs = false;

        /** The name with the engine after it, "Warm Pad (Surge XT)"; alone when it says the engine already ("Six Sines Bass"). */
        juce::String title() const { return withEngine (name, engine); }
    };

    static juce::String withEngine (const juce::String& name, const juce::String& engine);
    /** The groups a kind is laid out in, in menu order; none for most kinds. */
    static juce::StringArray groupsOf (const juce::String& kind);
    /** Which of them a sound of that name belongs in, by the instrument its name says; empty when it says none. */
    static juce::String groupOf (const juce::String& kind, const juce::String& name);
    /** Info::engine for a sound playing these instruments. */
    static juce::String engineOf (const std::vector<juce::PluginDescription>& instruments);

    /** Every ready sound on this computer, sorted by kind then name (a kind's `first` ones leading): in the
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

    /** read()'s work on the program itself, as a file holds it: stand-ins chosen
        for effects whose plugin is missing (and those with none left out, their
        mappings with them), sampled instruments found from `here`, the file's folder.
        `dropped`, if given, gets the (chain address, index) of each effect left out,
        a chain's last first, for whatever else addressed them (a song's parts). */
    static void resolveProgram (const juce::var& asWritten, const juce::File& here, const juce::File& settingsFolder, PluginHost&,
                                ProgramDef& program, juce::StringArray& left,
                                juce::Array<juce::PluginDescription>* missing = nullptr, juce::StringArray* standIns = nullptr,
                                std::vector<std::pair<int, int>>* dropped = nullptr);

    /** Whether the plugin a description names is on this computer (a sampled
        instrument: or one that stands in for it, SfzSynth::find). */
    static bool pluginExists (const juce::PluginDescription&, const juce::File& settingsFolder, PluginHost&);

    /** The plugin a description names, or one to play in its place: a sampled
        instrument's stand-in (SfzSynth::standInFor); a plugin this computer
        knows under another path (a sound made elsewhere names that computer's
        paths), or failing that in another format. `d` becomes what was found.
        `standIn`, if given, gets a sentence when what plays is not quite what
        was named, else stays empty. False: nothing here fits. */
    static bool findPlugin (juce::PluginDescription& d, const juce::File& settingsFolder, PluginHost&, juce::String* standIn = nullptr, bool fromElsewhere = false);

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

/** Ready effects: a chain of effects in a file of its own -- the plugins in
    order, each as it was set, and the knobs and pedals that were on them -- to
    add to any chain: an instrument's, a sound's, an input's, a send's or an
    output's. A player keeps their own from any chain (into "My effects" beside
    the settings); the free-plugins pack may bring some.

    The file is JSON: { "stagerigEffects": 1, "name", "kind", "about",
    "effects": as a program holds them, "mappings": those on these effects,
    each one's "effect" its place in this file, "panel": the chain's own
    knobs and switches (PanelKnob) }. An effect may carry "orElse"
    as a sound's does. Its extension and its key are its own, so a StageRig
    from before these never takes one for a sound. */
struct EffectChains
{
    static constexpr const char* extension = ".stagerig-effects";

    struct Info
    {
        juce::File file;
        juce::String name, kind, about, library;
        /** The plugins it uses that this computer does not have, by name. */
        juce::StringArray needs;
    };

    /** What they are filed under, in menu order. */
    static const juce::StringArray& kinds();
    /** A guess at the kind from what the plugins call themselves. */
    static juce::String kindOf (const std::vector<EffectDef>&);

    static juce::File myEffectsFolder (const juce::File& settingsFolder);
    /** Every set of ready effects on this computer, by kind then name. */
    static juce::Array<Info> installed (const juce::File& settingsFolder, PluginHost&);

    /** Writes the plugin effects of a chain (MIDI blocks and sends are not
        kept) and the mappings on them; `mappings` are the chain's own, each
        one's `effect` an index into `effects`. */
    static bool write (const juce::File&, const juce::String& name, const juce::String& kind, const juce::String& about,
                       const std::vector<EffectDef>& effects, const std::vector<MappingDef>& mappings, juce::String& error,
                       const std::vector<PanelKnob>& panel = {});

    /** Reads one, ready to add: stand-ins chosen, what is missing left out and
        listed in `left`. Each mapping's `effect` is an index into `effects`;
        its slot is for the caller to set. False when nothing in it can play here. */
    static bool read (const juce::File&, const juce::File& settingsFolder, PluginHost&, juce::String& name,
                      std::vector<EffectDef>& effects, std::vector<MappingDef>& mappings, juce::StringArray& left, juce::String& error,
                      juce::Array<juce::PluginDescription>* missing = nullptr, juce::StringArray* standIns = nullptr,
                      std::vector<PanelKnob>* panel = nullptr);
};

} // namespace perf
