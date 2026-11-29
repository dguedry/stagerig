#pragma once

#include <juce_core/juce_core.h>
#include <functional>

namespace perf
{

/** Is there a newer StageRig? Asked once a day, if the player said yes the
    first time StageRig started (Options has the switch).

    The question goes to stagerig.org (server/updates, a Cloudflare Worker),
    which answers with the newest version and counts the players: it is told
    this version, "linux", the distribution's name and a random number made
    once for this computer -- nothing else, no names, no setups, no plugins.
    When stagerig.org cannot be reached, GitHub's latest release answers
    instead, and nothing is counted.

    Kept in the settings: "updateCheck" (1 yes; 0 or absent no: it is off until turned on under Options),
    "installId", "updateCheckedDay", "updateLatest", "updateUrl". */
namespace UpdateCheck
{
    /** "0.1.101" is newer than "0.1.100" and "0.1.99"; anything unreadable is not. */
    bool isNewer (const juce::String& candidate, const juce::String& current);

    /** The answer, on a background thread: the newest version and where to
        download it, or empty strings when neither place answered. `server`
        empty: stagerig.org, or STAGERIG_UPDATE_URL when that is set (tests). */
    void fetchLatest (const juce::String& currentVersion, const juce::String& installId,
                      juce::String& latest, juce::String& url, const juce::String& server = {});

    /** The distribution, from /etc/os-release ("ubuntu", "fedora"), or "linux". */
    juce::String distribution();
}

} // namespace perf
