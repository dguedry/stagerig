#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_data_structures/juce_data_structures.h>
#include "MappingSuggestions.h"
#include "PluginScanner.h"
#include "PluginIcons.h"
#include <functional>

namespace perf
{

/** Owns the plugin format manager and the list of known/scanned plugins. */
class PluginHost
{
public:
    explicit PluginHost (juce::PropertiesFile& settings);
    ~PluginHost();

    juce::AudioPluginFormatManager& getFormatManager()    { return formatManager; }
    juce::KnownPluginList& getKnownPlugins()              { return knownPlugins; }
    juce::File getDeadMansPedalFile() const               { return deadMansPedal; }
    juce::PropertiesFile& getSettings()                   { return settings; }
    MappingTemplates& getMappingTemplates()               { return *templates; }
    PluginScanner& getScanner()                           { return *scanner; }
    PluginIcons& getIcons()                               { return *icons; }

    /** Folders to scan for a format: StageRig Plugins (the free-plugins pack,
        first, so its copy of a plugin wins), its defaults, the distributions'
        own (distributionPluginFolders) and folders the user added. */
    juce::FileSearchPath getScanPaths (juce::AudioPluginFormat&) const;
    /** The free-plugins pack's folders for a format ("StageRig Plugins/vst3"), those that exist. */
    static juce::Array<juce::File> packPluginFolders (const juce::String& formatName);
    /** Is this plugin's file in the free-plugins pack? */
    static bool isPackPlugin (const juce::PluginDescription&);
    /** One listing per plugin: where the pack and the distribution both have
        it (the same VST3 class id), the pack's copy stays and the other goes,
        so saved setups and ready sounds get the pinned version. LV2s need
        none of this: lilv keeps the first copy on LV2_PATH, and the pack is
        first there. Returns how many were dropped. */
    int preferPackPlugins();
    /** Where distributions put a format's plugins beside the places the format
        names: Debian's and Ubuntu's multiarch folders (/usr/lib/x86_64-linux-gnu/lv2,
        where their Calf is), Fedora's /usr/lib64. `libRoots` are the library
        roots to look under (/usr/lib, /usr/local/lib); only folders that exist. */
    static juce::Array<juce::File> distributionPluginFolders (const juce::String& formatName, const juce::Array<juce::File>& libRoots);
    void addScanFolder (const juce::File&);

    /** Creates a plugin instance. Must be called on the message thread. */
    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&,
                                                               double sampleRate, int blockSize,
                                                               juce::String& errorMessage);

    void saveKnownPlugins();

    enum class HelperResult { finished, timedOut, stopped };

    /** Runs `exe args...`, collecting stdout, with a hard timeout and a stop check.
        Never blocks inside a read, so the calling thread can always be stopped cleanly.
        Once shouldStop() returns true the child is given `graceAfterStopMs` more to
        finish (JUCE's scan dialog asks in-flight probes to exit as soon as the first
        thread runs out of files); if it doesn't, it is killed and `stopped` is returned.
        `timedOut` means the child hung for the full timeout on its own. */
    static HelperResult runHelperWithTimeout (const juce::File& exe, const juce::StringArray& args, int timeoutMs,
                                              int graceAfterStopMs, const std::function<bool()>& shouldStop,
                                              juce::String& output, const std::function<bool()>& hardStop = {},
                                              const juce::String& endMarker = {});

    /** True for a plugin bundle that is a yabridge (Wine) bridge. Such probes are run one
        at a time: several Wine start-ups at once are what makes them hang. */
    static bool isWineBridged (const juce::String& fileOrIdentifier);

    /** For a yabridge bundle whose Windows plugin link is broken (plugin uninstalled or
        being updated), the missing target path; empty otherwise. */
    static juce::String brokenBridgeTarget (const juce::String& fileOrIdentifier);

    /** Scans a plugin file in a stagerig-plugin-host process so a crashing plugin
        can't take StageRig down. Falls back to in-process if the helper is missing. */
    struct OutOfProcessScanner : public juce::KnownPluginList::CustomScanner
    {
        bool findPluginTypesFor (juce::AudioPluginFormat&, juce::OwnedArray<juce::PluginDescription>&, const juce::String& fileOrIdentifier) override;
        void scanFinished() override {}
    };

private:
    juce::PropertiesFile& settings;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    juce::File deadMansPedal;

    struct ListListener;
    std::unique_ptr<ListListener> listListener;
    std::unique_ptr<MappingTemplates> templates;
    std::unique_ptr<PluginScanner> scanner;
    std::unique_ptr<PluginIcons> icons;
};

} // namespace perf
