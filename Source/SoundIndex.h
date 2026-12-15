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
        plugin, kind, groups, tags), of `kind` unless that is empty, best
        first: a word that starts a word of the name counts most, ready sounds
        come before sampled instruments and those before presets, then by name. */
    std::vector<int> search (const std::vector<FoundSound>&, const juce::String& query, const juce::String& kind = {});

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
}

} // namespace perf
