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
    A pack whose recordings have not changed keeps its zip from one release to
    the next and gets a small "<pack>.update" beside it, the files that changed
    since that zip, with a second stamp for the update unpacked over the pack.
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
        juce::String update() const { return folder.replace (" ", "-") + ".update"; }   // what changed since the zip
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
    /** Where the free-plugins pack is read from, "<base>/StageRig Plugins": this
        user's copy when there is one, else the one installed for everyone.
        Never both: the two can be of different versions, and both at once
        listed every ready sound twice and could load the older plugins. */
    juce::Array<juce::File> pluginRoots();
    /** A pack's folder installed for everyone while this user has a copy of
        their own: the user's is the one in use (it is the one StageRig
        updates), so this one is passed over wherever packs are listed. */
    bool shadowed (const juce::File& folder);

    /** The stamp of the installed copy -- the sha256 of the zip it came from --
        or empty when it is not installed. `where` is set to its folder. */
    juce::String installedStamp (const Pack&, juce::File* where = nullptr);
    /** Any pack at all, in either place. */
    bool anythingInstalled();
    /** The demo setup, which comes in the free-plugins pack ("StageRig Plugins/Demo"), or none. */
    juce::File demoFile();

    /** The sums, as "<zip> -> sha256", from a SHA256SUMS text. */
    std::map<juce::String, juce::String> parseSums (const juce::String& text);

    /** The stamp of the update unpacked over the installed copy, or empty. */
    juce::String installedUpdateStamp (const Pack&);

    enum class State { notInstalled, current, outOfDate, unknown };
    /** How a copy with these two stamps stands against the release's sums: out of
        date when its zip is another, or the zip's update is. `small` is set when
        only the update is needed, a download of a few megabytes at most. */
    State compare (const Pack&, const juce::String& haveZip, const juce::String& haveUpdate,
                   const std::map<juce::String, juce::String>& sums, bool* small = nullptr);
    /** An installed pack that needs only its update, not the whole zip. */
    bool needsOnlyUpdate (const Pack&, const std::map<juce::String, juce::String>& sums);
    /** What the player should see for a pack, given the release's sums (empty: not fetched). */
    State stateOf (const Pack&, const std::map<juce::String, juce::String>& sums);

    /** The command that installs `ids` for this user: install.sh fetched from
        the release and run with sh. `scriptDir` is where the script is kept. */
    juce::StringArray installCommand (const juce::File& script, const juce::StringArray& ids);
}

} // namespace perf
