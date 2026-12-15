#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

struct clap_event_transport;

namespace perf
{

/**
    CLAP hosting.

    JUCE has no CLAP implementation -- it ships AudioUnit, LADSPA, LV2, VST and
    VST3 and nothing else -- so this is a format written against the CLAP C API
    directly. It is deliberately shaped like JUCE's own formats so the rest of
    StageRig (scanning, the known-plugin list, the out-of-process host) does
    not have to know which format a plugin is.

    CLAP matters on Linux because it is where new plugins increasingly appear
    first, and because yabridge bridges Windows CLAP plugins the same way it
    bridges VST3 -- so a CLAP host gets both.

    On Linux a .clap bundle is a plain shared object exporting one symbol,
    `clap_entry`. Scanning is: load it, ask its plugin factory how many plugins
    it holds, and read each descriptor. A bundle can hold several (Surge XT
    ships the synth and its effects rack in one file), which is why a
    description's identifier has to carry the plugin id as well as the path.
*/
/** The host's tempo and position as CLAP wants them, for clap_process.transport:
    tempo, beats and seconds, time signature, the bar, and whether it is playing. */
void fillClapTransport (const juce::AudioPlayHead::PositionInfo&, clap_event_transport&);

class ClapPluginFormat : public juce::AudioPluginFormat
{
public:
    ClapPluginFormat();
    ~ClapPluginFormat() override;

    static juce::String getFormatName()                 { return "CLAP"; }
    juce::String getName() const override               { return getFormatName(); }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&,
                              const juce::String& fileOrIdentifier) override;

    bool fileMightContainThisPluginType (const juce::String& fileOrIdentifier) override;
    juce::String getNameOfPluginFromIdentifier (const juce::String& fileOrIdentifier) override;
    bool pluginNeedsRescanning (const juce::PluginDescription&) override;
    bool doesPluginStillExist (const juce::PluginDescription&) override;
    bool canScanForPlugins() const override             { return true; }
    bool isTrivialToScan() const override               { return false; }

    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool recursive, bool) override;
    juce::FileSearchPath getDefaultLocationsToSearch() override;

    /** False, and it matters: JUCE's synchronous createPluginInstance refuses
        outright for any format that claims otherwise, which is the call the
        out-of-process host makes. Creation here really is synchronous -- it
        dlopens the bundle and returns, never waiting on the message thread --
        so there is nothing to be unblocked for. */
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override
    {
        return false;
    }

    /** A description's fileOrIdentifier is "<path>|<clap plugin id>": a bundle
        can hold several plugins, so the path alone does not name one. These
        split and join that. */
    static juce::String makeIdentifier (const juce::String& path, const juce::String& pluginId);
    static juce::String pathFromIdentifier (const juce::String& identifier);
    static juce::String pluginIdFromIdentifier (const juce::String& identifier);

    /** Opens a bundle and instantiates one plugin from it, or returns null with
        `error` set. Public so the out-of-process host can use it directly. */
    static std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&,
                                                                      double sampleRate, int blockSize,
                                                                      juce::String& error);

private:
    void createPluginInstance (const juce::PluginDescription&, double initialSampleRate,
                               int initialBufferSize, PluginCreationCallback) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClapPluginFormat)
};

/** A sound a CLAP plugin lists through preset discovery: the standard way a
    CLAP plugin tells its host where its sounds are (clap.preset-discovery-factory)
    and lets the host give it any of them (clap.preset-load). */
struct ClapPreset
{
    juce::String name;
    int kind = 0;                    // where it is: 0 a file (CLAP_PRESET_DISCOVERY_LOCATION_FILE), 1 inside the plugin
    juce::String location;           // the file, for kind 0
    juce::String loadKey;            // which sound of the file (or of the plugin), when it holds several
    juce::StringArray group;         // where it sits: the location's name, then its folders, or its sound pack
    juce::String also;               // searched, not shown: who made it, its features, its description
};

/** Every sound the plugin's preset providers list for this plugin (a bundle
    can hold several: only the ones for this one), at most `limit`. Empty for a
    plugin of another format, or one that lists none. Any thread but the audio one. */
std::vector<ClapPreset> clapPresets (juce::AudioPluginInstance&, int limit = 20000);

/** Gives the plugin one of those sounds. False, with `error` set, when it is
    not a CLAP plugin, cannot load presets, or says it could not. The plugin's
    main thread: in the plugin host, its message thread. */
bool clapLoadPreset (juce::AudioPluginInstance&, int kind, const juce::String& location,
                     const juce::String& loadKey, juce::String& error);

/** Asks a CLAP plugin to stop processing at its next block, which is the only
    place CLAP lets that happen (stop_processing is the audio thread's call).
    For whoever is about to prepare it again while holding the audio back:
    ask, let the audio thread run one block, then prepare. False for a plugin
    of another format, where there is nothing to ask. */
bool clapAskToStopProcessing (juce::AudioPluginInstance&);

} // namespace perf
