#include "UpdateCheck.h"
#include "SoundsPacks.h"

namespace perf::UpdateCheck
{
using namespace juce;

bool isNewer (const String& candidate, const String& current)
{
    const auto a = StringArray::fromTokens (candidate.trim().trimCharactersAtStart ("vV"), ".", {});
    const auto b = StringArray::fromTokens (current.trim().trimCharactersAtStart ("vV"), ".", {});
    if (a.isEmpty() || ! a[0].containsOnly ("0123456789")) return false;
    for (int i = 0; i < jmax (a.size(), b.size()); ++i)
    {
        const int x = a[i].getIntValue(), y = b[i].getIntValue();
        if (x != y) return x > y;
    }
    return false;
}

String distribution()
{
    for (const auto& line : StringArray::fromLines (File ("/etc/os-release").loadFileAsString()))
        if (line.startsWith ("ID="))
        {
            const auto id = line.fromFirstOccurrenceOf ("=", false, false).unquoted().toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789._-");
            if (id.isNotEmpty()) return id.substring (0, 32);
        }
    return "linux";
}

namespace
{
var getJson (const URL& u, const String& version)
{
    auto stream = u.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                           .withConnectionTimeoutMs (8000)
                                           .withExtraHeaders ("User-Agent: StageRig/" + version + "\r\nAccept: application/json"));
    if (stream == nullptr) return {};
    if (auto* web = dynamic_cast<WebInputStream*> (stream.get()); web != nullptr && web->getStatusCode() != 200) return {};
    return JSON::parse (stream->readEntireStreamAsString());
}
} // namespace

void fetchLatest (const String& currentVersion, const String& installId, String& latest, String& url, const String& server, const String& packs)
{
    latest = url = {};
    String base = server;
    if (base.isEmpty()) base = SystemStats::getEnvironmentVariable ("STAGERIG_UPDATE_URL", "https://library.stagerig.org/v1/latest");

    const auto answer = getJson (URL (base).withParameter ("v", currentVersion)
                                           .withParameter ("id", installId)
                                           .withParameter ("os", "linux")
                                           .withParameter ("distro", distribution())
                                           .withParameter ("packs", packs), currentVersion);
    if (const auto v = answer["version"].toString(); v.isNotEmpty())
    {
        latest = v;
        url = answer["url"].toString();
        return;
    }
    // The library did not answer: GitHub's latest release does, and nothing is counted.
    const auto gh = getJson (URL ("https://api.github.com/repos/dguedry/stagerig/releases/latest"), currentVersion);
    if (const auto tag = gh["tag_name"].toString(); tag.isNotEmpty())
    {
        latest = tag.trimCharactersAtStart ("vV");
        url = gh["html_url"].toString();
    }
}

String installedPacks()
{
    StringArray ids;
    for (const auto& p : SoundsPacks::packs())
        if (SoundsPacks::installedStamp (p).isNotEmpty()) ids.add (p.id);
    return ids.joinIntoString (",");
}

} // namespace perf::UpdateCheck
