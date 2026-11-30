#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <map>
#include <vector>

namespace perf
{

/** StageRig Sounds: the sample packs and the free-plugins pack, from
    github.com/dguedry/stagerig-sounds. Its install.sh (also the
    stagerig-sounds package's /usr/bin/stagerig-sounds) puts each pack in a
    folder of its own and leaves a stamp file there with the sha256 of the
    zip it came from; the release's SHA256SUMS says what the current one is.
    This knows the same packs, folders and stamps, so the command, the
    package and StageRig agree on what is installed and what is out of date. */
namespace SoundsPacks
{
    struct Pack
    {
        juce::String id;       // "pianos": what install.sh is told
        juce::String folder;   // "StageRig Pianos": the folder it unpacks to
        juce::String name;     // for the player
        juce::String about;    // one line on what is in it
        int megabytes = 0;     // the download; 0 when not known (a pack newer than this StageRig)
        bool plugins = false;  // the free-plugins pack, which goes elsewhere
        juce::String zip() const { return folder.replace (" ", "-") + ".zip"; }
    };
    const std::vector<Pack>& packs();
    /** A pack from its zip's name, as install.sh names them ("StageRig-Strings.zip" is
        "strings", unpacking to "StageRig Strings"): for one newer than this StageRig. */
    Pack packFromZip (const juce::String& zip);

    /** What the release has that this computer should hear about: packs installed
        here whose release is newer, and packs this StageRig does not know at all.
        Those installed for everyone (the stagerig-sounds package) come with the
        system's updates instead, and are listed apart. */
    struct News
    {
        std::vector<Pack> toDownload;     // out of date in the home folder, or new
        juce::StringArray bySystem;       // out of date in the system folders: names
        juce::String key;                 // what was announced, to say it once
        bool empty() const { return toDownload.empty() && bySystem.isEmpty(); }
    };
    News whatsNew (const std::map<juce::String, juce::String>& sums);

    /** The release the packs come from (STAGERIG_SOUNDS_URL overrides it, as it does install.sh's). */
    juce::String releaseUrl();

    /** Where a pack is, or would be, for this user and for everyone. */
    juce::File userFolder (const Pack&);
    juce::File systemFolder (const Pack&);
    /** The two places a pack's plugins may be: "<base>/StageRig Plugins". */
    juce::Array<juce::File> pluginRoots();

    /** The stamp of the installed copy -- the sha256 of the zip it came from --
        or empty when it is not installed. `where` is set to its folder. */
    juce::String installedStamp (const Pack&, juce::File* where = nullptr);
    /** Any pack at all, in either place. */
    bool anythingInstalled();
    /** The demo setup, which comes in the free-plugins pack ("StageRig Plugins/Demo"), or none. */
    juce::File demoFile();

    /** The sums, as "<zip> -> sha256", from a SHA256SUMS text. */
    std::map<juce::String, juce::String> parseSums (const juce::String& text);

    enum class State { notInstalled, current, outOfDate, unknown };
    /** What the player should see for a pack, given the release's sums (empty: not fetched). */
    State stateOf (const Pack&, const std::map<juce::String, juce::String>& sums);

    /** The command that installs `ids` for this user: install.sh fetched from
        the release and run with sh. `scriptDir` is where the script is kept. */
    juce::StringArray installCommand (const juce::File& script, const juce::StringArray& ids);
}

} // namespace perf
