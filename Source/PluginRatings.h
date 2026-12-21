#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace perf
{

/** How good players find a plugin: 1 to 5, shared through the community library
    (library.stagerig.org, /v1/ratings; the stagerig.org repository's library/worker),
    together with the ratings given in VST Environment.

    One rating a computer and plugin, sent with the random number the update check
    uses ("installId") and nothing else: no names, no setups. The library takes it only
    from a computer whose update check reached it in the last 30 days, so with the
    update check off nothing can be rated. The average and how many rated each plugin
    are fetched every few hours and kept in a file beside the settings, with this
    computer's own ratings, so menus show them with no network.

    Plugins are told apart by format and name: "VST3" "Surge XT". StageRig's own
    players (sampler, General MIDI) are not rated.

    Everything here runs on the message thread; the network on a thread of its own. */
class PluginRatings
{
public:
    struct Rating { double stars = 0.0; int count = 0; };

    explicit PluginRatings (juce::File cacheFile);
    ~PluginRatings();

    /** "VST2", "VST3", "CLAP", "LV2"; "" for what is not rated. */
    static juce::String formatOf (const juce::PluginDescription&);
    static juce::String keyOf (const juce::String& format, const juce::String& name) { return format + ":" + name.toLowerCase(); }
    static bool canRate (const juce::PluginDescription& d) { return formatOf (d).isNotEmpty(); }

    Rating of (const juce::PluginDescription&) const;
    /** For "best rated first": the average pulled toward everyone's mean until enough players
        rated it, so one 5 does not outrank 4.8 from fifty; nobody rated it: the mean, so an
        unknown plugin sits above one many found poor. (VST Environment and the Works page
        sort the same way.) */
    double score (const juce::PluginDescription&) const;
    static double score (Rating, double mean);
    double mean() const;
    /** Indexes into `types`, best rated first (score, then how many rated it); equal ones keep their order. */
    std::vector<int> bestFirst (const juce::Array<juce::PluginDescription>& types) const;
    /** The Add menus' "Best rated": at most `most` of `types` that players rate well (3.5 of 5 or
        better once weighted by how many rated them), best first. Empty when none is. */
    std::vector<int> bestRated (const juce::Array<juce::PluginDescription>& types, int most = 8) const;

    /** This computer's own: 1 to 5, 0 for none. */
    int mine (const juce::PluginDescription&) const;

    /** "4.3/5" (for menus), "" when nobody rated it. */
    static juce::String shortText (Rating);
    /** "Rated 4.3 of 5 by 27 players", or "Nobody has rated it yet". */
    static juce::String longText (Rating);

    /** Fetches everyone's ratings when the copy here is older than a few hours (or `force`). */
    void refresh (const juce::String& appVersion, bool force = false);

    /** Sends 1 to 5 stars (0 takes them back). `done` gets "" or a sentence for the player. */
    void rate (const juce::PluginDescription&, int stars, const juce::String& installId, const juce::String& appVersion,
               std::function<void (const juce::String& error)> done);

    /** Called (on the message thread) after new ratings came in or one was given. */
    std::function<void()> onChange;

    /** The library's address for ratings: STAGERIG_RATINGS_URL, else library.stagerig.org. Tests set it. */
    juce::String server;

    /** For the tests: the table as the library sends it ({"ratings": [...]}). */
    void setTable (const juce::var& answer, juce::int64 fetchedAt);

private:
    struct State;
    std::shared_ptr<State> state;
    void save() const;
    juce::String base() const;
};

} // namespace perf
