#include "SoundsPacks.h"
#include "I18n.h"

namespace perf::SoundsPacks
{
using namespace juce;

const std::vector<Pack>& packs()
{
    // The sizes are the zips as released (1.4; World and Percussion 1.11, Plugins 1.17, Organs 1.15, Orchestra 1.18); a little off is fine, they are for choosing.
    // Kept for each language used: a list handed out stays as it was, and other threads read it too.
    static CriticalSection lock;
    static std::map<String, std::vector<Pack>> byLanguage;
    const ScopedLock sl (lock);
    auto& all = byLanguage[i18n::current()];
    if (all.empty()) all = {
        { "pianos",             "StageRig Pianos",             tr ("Pianos"),             tr ("Grand and upright pianos, sampled"),                              992, false },
        { "electric-pianos",    "StageRig Electric Pianos",    tr ("Electric pianos"),    tr ("Rhodes, Wurlitzer and a clavinet"),                               120, false },
        { "band",               "StageRig Band",               tr ("Band"),               tr ("Basses, guitars, saxes, steel pan and more for a band"),         1361, false },
        { "drums",              "StageRig Drums",              tr ("Drums"),              tr ("Drum kits and percussion"),                                      1619, false },
        { "orchestra",          "StageRig Orchestra",          tr ("Orchestra"),          tr ("Strings, solo cello, winds, brass and a choir"),                 1143, false },
        { "organs-and-mallets", "StageRig Organs and Mallets", tr ("Organs and mallets"), tr ("Organs, vibes, marimba and bells"),                               318, false },
        { "world-and-percussion", "StageRig World and Percussion", tr ("World and percussion"), tr ("Hand percussion, ukulele, banjo, bagpipe, kalimba, folk harp and more"), 342, false },
        { "plugins",            "StageRig Plugins",            tr ("Free plugins"),       tr ("Surge XT, Dexed, a Juno, a pipe organ, modelled pianos, setBfree, Guitarix, Dragonfly and more synths and effects"), 651, true },
    };
    return all;
}

Pack packFromZip (const String& zip)
{
    for (const auto& p : packs()) if (p.zip() == zip) return p;
    Pack p;
    const auto stem = zip.upToLastOccurrenceOf (".zip", false, true);
    p.folder = stem.replace ("-", " ");
    p.name = p.folder.fromFirstOccurrenceOf ("StageRig ", false, false);
    if (p.name.isEmpty()) p.name = p.folder;
    p.id = stem.fromFirstOccurrenceOf ("StageRig-", false, false).toLowerCase();
    if (p.id.isEmpty()) p.id = stem.toLowerCase();
    p.about = tr ("New in StageRig Sounds");
    p.plugins = p.id == "plugins";
    return p;
}

News whatsNew (const std::map<String, String>& sums)
{
    News n;
    for (const auto& [zip, sum] : sums)
    {
        if (! zip.endsWithIgnoreCase (".zip")) continue;
        const auto p = packFromZip (zip);
        bool known = false;
        for (const auto& k : packs()) known = known || k.zip() == zip;
        File where;
        const auto have = installedStamp (p, &where);
        if (where == File())
        {
            if (! known) { n.toDownload.push_back (p); n.key << zip << '=' << sum << ';'; }    // a pack this StageRig never knew
            continue;
        }
        if (compare (p, have, installedUpdateStamp (p), sums) == State::current) continue;
        n.key << zip << '=' << sum << ';';
        if (const auto u = sums.find (p.update()); u != sums.end()) n.key << p.update() << '=' << u->second << ';';
        if (where == systemFolder (p)) n.bySystem.add (p.name);
        else n.toDownload.push_back (p);
    }
    return n;
}

String releaseUrl()
{
    const auto env = SystemStats::getEnvironmentVariable ("STAGERIG_SOUNDS_URL", {});
    return env.isNotEmpty() ? env.trimCharactersAtEnd ("/") : "https://github.com/dguedry/stagerig-sounds/releases/latest/download";
}

static File home() { return File::getSpecialLocation (File::userHomeDirectory); }

File userFolder (const Pack& p)
{
    return (p.plugins ? home().getChildFile (".local/share/stagerig") : home().getChildFile (".local/share/sounds/sfz")).getChildFile (p.folder);
}

File systemFolder (const Pack& p)
{
    return (p.plugins ? File ("/usr/lib/stagerig") : File ("/usr/share/stagerig/instruments")).getChildFile (p.folder);
}

Array<File> pluginRoots()
{
    const auto mine = home().getChildFile (".local/share/stagerig/StageRig Plugins");
    if (mine.isDirectory()) return { mine };
    return { File ("/usr/lib/stagerig/StageRig Plugins") };
}

bool shadowed (const File& folder)
{
    for (const auto& p : packs())
        if (folder == systemFolder (p)) return userFolder (p).isDirectory();
    return false;
}

String installedStamp (const Pack& p, File* where)
{
    for (const auto& f : { userFolder (p), systemFolder (p) })
        if (f.isDirectory())
        {
            if (where != nullptr) *where = f;
            return f.getChildFile (".stagerig-sounds.sha256").loadFileAsString().trim();
        }
    return {};
}

String installedUpdateStamp (const Pack& p)
{
    for (const auto& f : { userFolder (p), systemFolder (p) })
        if (f.isDirectory()) return f.getChildFile (".stagerig-update.sha256").loadFileAsString().trim();
    return {};
}

bool anythingInstalled()
{
    for (const auto& p : packs())
        if (userFolder (p).isDirectory() || systemFolder (p).isDirectory()) return true;
    return false;
}

File demoFile()
{
    for (const auto& r : pluginRoots())
        if (const auto f = r.getChildFile ("Demo/StageRig Demo.stagerig.json"); f.existsAsFile()) return f;
    return {};
}

std::map<String, String> parseSums (const String& text)
{
    std::map<String, String> out;
    for (const auto& line : StringArray::fromLines (text))
    {
        const auto sum = line.upToFirstOccurrenceOf (" ", false, false).trim();
        auto name = line.fromFirstOccurrenceOf (" ", false, false).trim().trimCharactersAtStart ("*");
        if (sum.length() == 64 && name.isNotEmpty()) out[name] = sum.toLowerCase();
    }
    return out;
}

State stateOf (const Pack& p, const std::map<String, String>& sums)
{
    File where;
    const auto have = installedStamp (p, &where);
    if (where == File()) return State::notInstalled;
    return compare (p, have, installedUpdateStamp (p), sums);
}

State compare (const Pack& p, const String& haveZip, const String& haveUpdate, const std::map<String, String>& sums, bool* small)
{
    if (small != nullptr) *small = false;
    const auto it = sums.find (p.zip());
    if (it == sums.end()) return State::unknown;
    if (haveZip != it->second) return State::outOfDate;
    const auto u = sums.find (p.update());
    if (u == sums.end() || haveUpdate == u->second) return State::current;
    if (small != nullptr) *small = true;
    return State::outOfDate;
}

bool needsOnlyUpdate (const Pack& p, const std::map<String, String>& sums)
{
    File where;
    const auto have = installedStamp (p, &where);
    bool small = false;
    return where != File() && compare (p, have, installedUpdateStamp (p), sums, &small) == State::outOfDate && small;
}

StringArray installCommand (const File& script, const StringArray& ids)
{
    StringArray cmd { "/bin/sh", script.getFullPathName() };
    cmd.addArray (ids);
    return cmd;
}

} // namespace perf::SoundsPacks
