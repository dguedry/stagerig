#include "PluginRatings.h"
#include "I18n.h"

namespace perf
{
using namespace juce;

namespace
{
constexpr int64 refetchMs = 6 * 3600 * 1000;      // everyone's ratings, again after this long
}

struct PluginRatings::State
{
    File file;
    std::map<String, Rating> all;
    std::map<String, int> mine;
    int64 fetchedAt = 0;
    bool fetching = false;
    bool alive = true;
};

PluginRatings::PluginRatings (File cacheFile) : state (std::make_shared<State>())
{
    state->file = cacheFile;
    const auto v = JSON::parse (cacheFile.loadFileAsString());
    setTable (v, (int64) v["at"]);
    if (auto* m = v["mine"].getDynamicObject())
        for (const auto& p : m->getProperties())
            if (const int n = (int) p.value; n >= 1 && n <= 5) state->mine[p.name.toString()] = n;
}

PluginRatings::~PluginRatings() { state->alive = false; }

String PluginRatings::formatOf (const PluginDescription& d)
{
    const auto f = d.pluginFormatName;
    if (f == "VST") return "VST2";
    if (f == "VST3" || f == "CLAP" || f == "LV2") return f;
    return {};
}

PluginRatings::Rating PluginRatings::of (const PluginDescription& d) const
{
    const auto f = formatOf (d);
    if (f.isEmpty()) return {};
    const auto it = state->all.find (keyOf (f, d.name));
    return it != state->all.end() ? it->second : Rating {};
}

double PluginRatings::score (Rating r, double mean)
{
    constexpr double weight = 3.0;      // ratings' worth of "average plugin" each one starts with
    return r.count > 0 ? (weight * mean + r.stars * r.count) / (weight + r.count) : mean;
}

double PluginRatings::mean() const
{
    double sum = 0.0; int n = 0;
    for (const auto& [k, r] : state->all) { sum += r.stars * r.count; n += r.count; }
    return n > 0 ? sum / n : 3.5;
}

double PluginRatings::score (const PluginDescription& d) const { return score (of (d), mean()); }

std::vector<int> PluginRatings::bestRated (const Array<PluginDescription>& types, int most) const
{
    constexpr double good = 3.5;
    const double m = mean();
    std::vector<int> out;
    for (int i : bestFirst (types))
    {
        const auto r = of (types[i]);
        if (r.count <= 0 || score (r, m) < good) break;        // best first: the rest are not better
        out.push_back (i);
        if ((int) out.size() >= most) break;
    }
    return out;
}

std::vector<int> PluginRatings::bestFirst (const Array<PluginDescription>& types) const
{
    const double m = mean();
    std::vector<std::pair<double, int>> place;
    for (const auto& d : types) { const auto r = of (d); place.push_back ({ score (r, m), r.count }); }
    std::vector<int> order;
    for (int i = 0; i < types.size(); ++i) order.push_back (i);
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b)
    {
        const auto& x = place[(size_t) a]; const auto& y = place[(size_t) b];
        return x.first != y.first ? x.first > y.first : x.second > y.second;
    });
    return order;
}

int PluginRatings::mine (const PluginDescription& d) const
{
    const auto it = state->mine.find (keyOf (formatOf (d), d.name));
    return it != state->mine.end() ? it->second : 0;
}

String PluginRatings::shortText (Rating r)
{
    return r.count > 0 ? String (r.stars, 1) + "/5" : String();
}

String PluginRatings::longText (Rating r)
{
    if (r.count <= 0) return tr ("Nobody has rated it yet");
    return trn (r.count, "Rated {stars} of 5 by {n} player", "Rated {stars} of 5 by {n} players", { { "stars", String (r.stars, 1) } });
}

void PluginRatings::setTable (const var& answer, int64 fetchedAt)
{
    if (const auto* rows = answer["ratings"].getArray())
    {
        state->all.clear();
        for (const auto& x : *rows)
        {
            const auto f = x["format"].toString(), n = x["name"].toString();
            const int count = (int) x["ratings"];
            if (f.isNotEmpty() && n.isNotEmpty() && count > 0) state->all[keyOf (f, n)] = { (double) x["stars"], count };
        }
        state->fetchedAt = fetchedAt;
    }
}

void PluginRatings::save() const
{
    auto* o = new DynamicObject();
    o->setProperty ("at", state->fetchedAt);
    Array<var> rows;
    for (const auto& [k, r] : state->all)
    {
        auto* x = new DynamicObject();
        x->setProperty ("format", k.upToFirstOccurrenceOf (":", false, false));
        x->setProperty ("name", k.fromFirstOccurrenceOf (":", false, false));
        x->setProperty ("stars", r.stars);
        x->setProperty ("ratings", r.count);
        rows.add (var (x));
    }
    o->setProperty ("ratings", rows);
    auto* m = new DynamicObject();
    for (const auto& [k, n] : state->mine) m->setProperty (k, n);
    o->setProperty ("mine", var (m));
    state->file.getParentDirectory().createDirectory();
    state->file.replaceWithText (JSON::toString (var (o), true));
}

String PluginRatings::base() const
{
    if (server.isNotEmpty()) return server;
    return SystemStats::getEnvironmentVariable ("STAGERIG_RATINGS_URL", "https://library.stagerig.org/v1/ratings");
}

void PluginRatings::refresh (const String& appVersion, bool force)
{
    const auto now = Time::currentTimeMillis();
    if (state->fetching || (! force && now - state->fetchedAt < refetchMs && state->fetchedAt <= now)) return;
    state->fetching = true;
    Thread::launch ([st = state, url = base(), appVersion, self = this]
    {
        int status = 0;
        var answer;
        if (auto in = URL (url).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                     .withConnectionTimeoutMs (8000).withStatusCode (&status)
                                                     .withExtraHeaders ("User-Agent: StageRig/" + appVersion + "\r\nAccept: application/json")))
            if (status == 200) answer = JSON::parse (in->readEntireStreamAsString());
        MessageManager::callAsync ([st, answer, self]
        {
            st->fetching = false;
            // `self` is used only while it is alive: the destructor runs on this thread and marks it.
            if (! st->alive || answer["ratings"].getArray() == nullptr) return;
            self->setTable (answer, Time::currentTimeMillis());
            self->save();
            if (self->onChange) self->onChange();
        });
    });
}

void PluginRatings::rate (const PluginDescription& d, int stars, const String& installId, const String& appVersion,
                          std::function<void (const String&)> done)
{
    const auto format = formatOf (d);
    if (format.isEmpty() || stars < 0 || stars > 5) { if (done) done (tr ("StageRig's own players are not rated.")); return; }
    if (installId.length() != 32 || ! installId.containsOnly ("0123456789abcdef"))
    {
        if (done) done (tr ("Ratings go with the update check: turn it on under Options > StageRig, then rate again tomorrow."));
        return;
    }
    auto* o = new DynamicObject();
    o->setProperty ("app", "stagerig");
    o->setProperty ("id", installId);
    o->setProperty ("v", appVersion);
    o->setProperty ("format", format);
    o->setProperty ("name", d.name.substring (0, 80));
    o->setProperty ("vendor", d.manufacturerName.substring (0, 60));
    o->setProperty ("stars", stars);
    const auto body = JSON::toString (var (o), true);
    Thread::launch ([st = state, url = base(), body, appVersion, key = keyOf (format, d.name), stars, done, self = this]
    {
        int status = 0;
        var answer;
        if (auto in = URL (url).withPOSTData (body).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inPostData)
                                                     .withConnectionTimeoutMs (10000).withStatusCode (&status)
                                                     .withExtraHeaders ("User-Agent: StageRig/" + appVersion + "\r\nContent-Type: application/json\r\nAccept: application/json")))
            answer = JSON::parse (in->readEntireStreamAsString());
        MessageManager::callAsync ([st, answer, status, key, stars, done, self]
        {
            String error;
            if (status == 403) error = tr ("The library does not know this computer yet: ratings go with the update check (Options > StageRig). Try again once it has looked for a new version.");
            else if (status == 429) error = tr ("That is enough ratings for today. Try again tomorrow.");
            else if (status != 200 || ! (bool) answer["ok"])
                error = answer["error"].toString().isNotEmpty() ? answer["error"].toString() : tr ("Could not reach the library. Try again in a minute.");
            if (error.isEmpty() && st->alive)
            {
                if (stars > 0) st->mine[key] = stars; else st->mine.erase (key);
                const int count = (int) answer["ratings"];
                if (count > 0) st->all[key] = { (double) answer["stars"], count }; else st->all.erase (key);
                self->save();
                if (self->onChange) self->onChange();
            }
            if (done) done (error);
        });
    });
}

} // namespace perf
