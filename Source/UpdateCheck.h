#pragma once

#include <juce_core/juce_core.h>
#include <functional>

namespace perf
{

/** Is there a newer StageRig? Asked once a day unless turned off under Options
    (on from the start; the status line says so once, before the first one).

    The question goes to the community library's server (library.stagerig.org,
    GET /v1/latest; the stagerig.org repository's library/worker), which
    answers with the newest version and counts the players: it is told this
    version, "linux", the distribution's name, which of StageRig's own sound
    packs are installed ("pianos,orchestra": the ids install.sh knows) and a
    random number made once for this computer -- nothing else, no names, no
    setups, no other plugins or sounds. It
    keeps a keyed hash of that number, not the number. When it cannot be
    reached, GitHub's latest release answers instead, and nothing is counted.

    Kept in the settings: "updateCheck" (0 no; 1 or absent yes: it is on until turned off under Options),
    "updateCheckSaid" (1 once the status line has said that it looks),
    "installId", "updateCheckedDay", "updateLatest", "updateUrl". */
namespace UpdateCheck
{
    /** On unless the player turned it off. */
    template <typename Settings> bool isOn (const Settings& settings) { return settings.getValue ("updateCheck") != "0"; }

    /** "0.1.101" is newer than "0.1.100" and "0.1.99"; anything unreadable is not. */
    bool isNewer (const juce::String& candidate, const juce::String& current);

    /** The answer, on a background thread: the newest version and where to
        download it, or empty strings when neither place answered. `server`
        empty: library.stagerig.org, or STAGERIG_UPDATE_URL when that is set (tests).
        `packs`: the sound packs installed, as installedPacks() gives them. */
    void fetchLatest (const juce::String& currentVersion, const juce::String& installId,
                      juce::String& latest, juce::String& url, const juce::String& server = {},
                      const juce::String& packs = {});

    /** StageRig's own sound packs installed here, for this user or for everyone:
        their ids, comma-separated, in the packs' order ("" for none). */
    juce::String installedPacks();

    /** The distribution, from /etc/os-release ("ubuntu", "fedora"), or "linux". */
    juce::String distribution();
}

} // namespace perf
