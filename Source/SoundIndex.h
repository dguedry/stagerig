#pragma once

#include "SoundBrowser.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace perf
{
class PluginHost;
class ControlMapLibrary;

/** One sound on this computer, wherever it comes from: a ready sound, a sampled
    instrument, or one of a plugin's sounds that can be read from files (VST3
    presets, its maker's patch files and NKS sounds, DX7 cartridges, DW-8000
    banks, the ones you kept). Find a sound lists them all together. */
struct FoundSound
{
    enum class Type { ready, sampled, preset };
    Type type = Type::preset;
    juce::String name;
    juce::String plugin;                   // what plays it: the plugin, "Sampled instrument" or "Ready sound"
    juce::String kind;                     // one of SfzSynth::categories()
    juce::String where;                    // the maker's groups or the library, for the second line
    juce::File file;                       // ready, sampled: the file to open or add
    juce::PluginDescription desc;          // preset: the plugin to add
    SoundChoice choice;                    // preset: the sound to give it, as the Sounds window does
    juce::String also;                     // searched but not shown: the library's folders, the maker, the product
    juce::String words;                    // everything searched, in lower case
};

namespace SoundIndex
{
    /** The kind of sound a name says, else the first hint that says one (its
        groups, the maker's tags), else Synths for a synth, else Other. */
    juce::String kindFor (const juce::String& name, const juce::StringArray& hints, const juce::String& pluginCategory = {});

    /** Fills in `words` (and the kind, if empty) once the rest is set. */
    void finish (FoundSound&);

    /** The sounds that have every word of `query` somewhere in them (name,
        plugin, kind, groups, tags), of `kind` and played by `plugin` (a
        FoundSound::plugin: "Dexed", "Sampled instrument") unless those are empty, best
        first: a word that starts a word of the name counts most, ready sounds
        come before sampled instruments and those before presets, then by name. */
    std::vector<int> search (const std::vector<FoundSound>&, const juce::String& query, const juce::String& kind = {},
                            const juce::String& plugin = {});

    /** The instruments to look through: one version of each plugin, its VST3
        first (the version the makers' sounds are made for), then CLAP, LV2, the rest. */
    std::vector<juce::PluginDescription> pluginsToIndex (const juce::Array<juce::PluginDescription>& known);

    /** Ready sounds and sampled instruments. Message thread. */
    std::vector<FoundSound> readyAndSampled (const juce::File& settingsFolder, PluginHost&);

    /** The makers' NKS sounds of each plugin (read already, in the background, by the library). Message thread. */
    std::vector<FoundSound> nksSounds (const std::vector<juce::PluginDescription>&, const ControlMapLibrary&);

    /** Every plugin's sounds in files: the ones you kept (in keptRoot, a folder
        a plugin), VST3 presets, patch files, cartridges and banks. Reads the
        disk: any thread but the audio one. */
    std::vector<FoundSound> presetFiles (const std::vector<juce::PluginDescription>&, const juce::File& keptRoot);

    /** Where kept sounds are, a folder a plugin: "<keptRoot>/Kontakt 8 (VST3)". */
    juce::File keptFolder (const juce::File& keptRoot, const juce::PluginDescription&);

    /** A plugin's own built-in programs (RemotePlugin::getProgramNames, blank
        for the generic ones) as sounds, each by its number. */
    std::vector<FoundSound> programSounds (const juce::PluginDescription&, const juce::StringArray& names);

    /** The plugins' own programs, which only the running plugin can list: read
        once per version of a plugin and kept in a file beside the settings
        ("Program names.json"), so only a new or updated plugin is run again. Any thread. */
    class ProgramNames
    {
    public:
        explicit ProgramNames (const juce::File& file);
        /** The names kept for this very version of the plugin (none, if it has none); false if it was never read. */
        bool known (const juce::PluginDescription&, juce::StringArray& names) const;
        void remember (const juce::PluginDescription&, const juce::StringArray& names);
        /** What says a plugin is the version read: its version and its file's date. */
        static juce::String stampOf (const juce::PluginDescription&);
    private:
        juce::File file;
        juce::var data;
        juce::CriticalSection lock;
    };

    /** Runs the plugin in a host process of its own, long enough to ask its programs' names. */
    bool readProgramNames (const juce::PluginDescription&, juce::StringArray& names, juce::String& error);

    /** Puts the Windows plugins after the rest, in the order they came: each
        starts Wine and is slow, so every other plugin is read first. Returns
        how many of them there are. */
    int windowsLast (std::vector<juce::PluginDescription>& plugins);
}

} // namespace perf
