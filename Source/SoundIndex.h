#pragma once

#include "SoundBrowser.h"
#include "ClapPluginFormat.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <atomic>
#include <functional>
#include <memory>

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
    juce::String engine;                   // ready: what makes it, shown after the name ("Surge XT", "sampled")
    bool favorite = false;                 // ready: starred, here or before
    juce::String words;                    // everything searched, in lower case
};

/** What plays a sound, as it is shown: StageRig's own ("Ready sound") in the language in use, a plugin by its name. */
inline juce::String shownPlayer (const juce::String& plugin)
{
    static const auto own = trNames ("Ready sound", "Sampled instrument", "General MIDI player");
    return own.contains (plugin) ? tr (plugin) : plugin;
}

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

    /** Ready sounds, sampled instruments and the General MIDI player's sounds
        (`gmSoundfont`: the rig's chosen one, if any, named beside them). Message thread. */
    std::vector<FoundSound> readyAndSampled (const juce::File& settingsFolder, PluginHost&, const juce::File& gmSoundfont = {});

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

    /** The sounds a CLAP plugin lists of its own (preset discovery), as sounds to give it. */
    std::vector<FoundSound> presetSounds (const juce::PluginDescription&, const std::vector<ClapPreset>&);

    /** The plugins to run for what only a running plugin can list: the ones of
        pluginsToIndex, and the CLAP version of any of them chosen in another
        format, since only a CLAP lists its sounds that way. */
    std::vector<juce::PluginDescription> pluginsToRead (const juce::Array<juce::PluginDescription>& known);

    /** What reading a plugin found, as sounds: its programs (only for the
        version pluginsToIndex chose, `programsToo`: another's are the same ones) and its presets. */
    std::vector<FoundSound> ownSounds (const juce::PluginDescription&, const juce::StringArray& names,
                                       const std::vector<ClapPreset>&, bool programsToo);

    /** Adds `more` to `all`, leaving out a sound twice over: a CLAP plugin's
        listed sound that a file of the same plugin already gives by the same
        name (Surge XT's patches, read from its files and listed by its CLAP). */
    void addWithoutTwins (std::vector<FoundSound>& all, std::vector<FoundSound> more);

    /** The plugins' own programs, which only the running plugin can list: read
        once per version of a plugin and kept in a file beside the settings
        ("Program names.json"), so only a new or updated plugin is run again. Any thread. */
    class ProgramNames
    {
    public:
        explicit ProgramNames (const juce::File& file);
        /** The names (and a CLAP's listed sounds) kept for this very version of the plugin; false if it was never read. */
        bool known (const juce::PluginDescription&, juce::StringArray& names, std::vector<ClapPreset>* presets = nullptr) const;
        void remember (const juce::PluginDescription&, const juce::StringArray& names, const std::vector<ClapPreset>& presets = {});
        /** What says a plugin is the version read: its version and its file's date. */
        static juce::String stampOf (const juce::PluginDescription&);
    private:
        juce::File file;
        juce::var data;
        juce::CriticalSection lock;
    };

    /** Runs the plugin in a host process of its own, long enough to ask its
        programs' names and, a CLAP, the sounds it lists. */
    bool readPluginSounds (const juce::PluginDescription&, juce::StringArray& names, std::vector<ClapPreset>& presets, juce::String& error);

    /** Reads, in the background and one plugin at a time, what only a running
        plugin can list, for every plugin never read or changed since, and keeps
        it (ProgramNames). Started as plugins become known -- installed, found by
        a scan, at start -- so Find a sound has them before it is opened; a
        window that wants them as they come sets the callbacks. Message thread,
        but for the reading itself. */
    class SoundReader
    {
    public:
        explicit SoundReader (const juce::File& keptIn);
        ~SoundReader();

        ProgramNames& names();
        /** Queues the plugins of `known` that need reading, Windows plugins
            last (each starts Wine, which is slow). True while there is reading to do. */
        bool read (const juce::Array<juce::PluginDescription>& known);
        bool isReading() const;
        /** While held (the rig loading its sounds), the next plugin waits. */
        void hold (bool);

        std::function<void (std::vector<FoundSound>)> found;    // a plugin's sounds, as it is read
        std::function<void (const juce::String&)> looking;      // what it is reading; empty once done
        std::function<void()> finished;                         // nothing left to read

        struct State;                                           // shared with the reading thread
    private:
        std::shared_ptr<State> state;
    };

    /** Puts the Windows plugins after the rest, in the order they came: each
        starts Wine and is slow, so every other plugin is read first. Returns
        how many of them there are. */
    int windowsLast (std::vector<juce::PluginDescription>& plugins);
}

} // namespace perf
