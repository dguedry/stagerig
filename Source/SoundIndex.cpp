#include "SoundIndex.h"
#include "I18n.h"
#include "ControlMaps.h"
#include "PluginHost.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundFiles.h"
#include "GmSynth.h"
#include "GmMixer.h"
#include "RemotePlugin.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <deque>
#include <mutex>
#include <set>

namespace perf::SoundIndex
{
using namespace juce;

String kindFor (const String& name, const StringArray& hints, const String& pluginCategory)
{
    // A synth's name for a bass ("DX7 Bass", "Analog Bass") is a bass: what it plays, not how it is made.
    if (auto k = SfzSynth::categoryOf (name); k != "Other")
        return k == "Synths" && (" " + name.toLowerCase() + " ").contains (" bass ") ? String ("Bass") : k;
    for (int i = hints.size(); --i >= 0;)                   // the innermost group says most
        if (auto k = SfzSynth::categoryOf (hints[i]); k != "Other") return k;
    return pluginCategory.containsIgnoreCase ("synth") ? String ("Synths") : String ("Other");
}

void finish (FoundSound& s)
{
    if (s.kind.isEmpty()) s.kind = kindFor (s.name, StringArray::fromTokens (s.where, ",>", {}), s.desc.category);
    s.words = (s.name + " " + s.plugin + " " + s.kind + " " + s.where + " " + s.also + " " + s.desc.manufacturerName).toLowerCase();
    // The kind and what plays it are read in the language in use, so they are found by those words too.
    if (i18n::current() != "en") s.words << " " << (tr (s.kind) + " " + shownPlayer (s.plugin)).toLowerCase();
}

static int typeRank (FoundSound::Type t) { return t == FoundSound::Type::ready ? 2 : t == FoundSound::Type::sampled ? 1 : 0; }

std::vector<int> search (const std::vector<FoundSound>& all, const String& query, const String& kind, const String& plugin)
{
    const auto words = StringArray::fromTokens (query.toLowerCase(), " ", "\"");
    std::vector<std::pair<int, int>> hits;          // score, index
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& s = all[(size_t) i];
        if (kind.isNotEmpty() && s.kind != kind) continue;
        if (plugin.isNotEmpty() && s.plugin != plugin) continue;
        const auto name = " " + s.name.toLowerCase();
        int score = typeRank (s.type);
        bool every = true;
        for (const auto& w : words)
        {
            if (w.isEmpty()) continue;
            if (! s.words.contains (w)) { every = false; break; }
            score += name.contains (" " + w) ? 6 : name.contains (w) ? 3 : 0;
        }
        if (every) hits.push_back ({ score, i });
    }
    std::stable_sort (hits.begin(), hits.end(), [&all] (const auto& a, const auto& b)
    {
        if (a.first != b.first) return a.first > b.first;
        return all[(size_t) a.second].name.compareNatural (all[(size_t) b.second].name) < 0;
    });
    std::vector<int> out;
    out.reserve (hits.size());
    for (const auto& h : hits) out.push_back (h.second);
    return out;
}

static int formatRank (const String& f) { return f == "VST3" ? 0 : f == "CLAP" ? 1 : f == "LV2" ? 2 : 3; }

std::vector<PluginDescription> pluginsToIndex (const Array<PluginDescription>& known)
{
    std::map<String, PluginDescription> best;
    for (const auto& d : known)
    {
        if (! d.isInstrument || d.pluginFormatName == "SFZ") continue;
        const auto key = d.name.toLowerCase().trim();
        auto it = best.find (key);
        if (it == best.end() || formatRank (d.pluginFormatName) < formatRank (it->second.pluginFormatName)) best[key] = d;
    }
    std::vector<PluginDescription> out;
    for (auto& [k, d] : best) out.push_back (d);
    return out;
}

std::vector<FoundSound> readyAndSampled (const File& settingsFolder, PluginHost& host, const File& gmSoundfont)
{
    std::vector<FoundSound> out;
    for (const auto& r : SoundFiles::installed (settingsFolder, host))
    {
        if (! r.needs.isEmpty()) continue;                  // not playable here yet
        FoundSound s;
        s.type = FoundSound::Type::ready;
        s.name = r.name;
        s.plugin = "Ready sound";
        s.kind = r.kind;
        s.where = r.about;
        s.engine = r.engine;
        s.also = r.library + " " + r.engine;                // "surge pad" finds the ready sounds on Surge XT too
        s.file = r.file;
        finish (s);
        out.push_back (std::move (s));
    }
    for (const auto& i : SfzSynth::installedInstruments (settingsFolder))
    {
        FoundSound s;
        s.type = FoundSound::Type::sampled;
        s.name = i.name;
        s.plugin = "Sampled instrument";
        s.kind = i.category;
        s.where = i.library;
        s.also = i.path;                                    // the pack and library it is in: "StageRig Band/Black And Blue Basses/..."
        s.file = i.file;
        finish (s);
        out.push_back (std::move (s));
    }
    // The built-in General MIDI player's instruments and kits, where it can play
    if (GmSynth::isAvailable())
    {
        const auto font = GmSynth::findSoundfont (gmSoundfont);
        const auto sf = font.getFileNameWithoutExtension();
        for (const auto& g : gmSounds (font))
        {
            FoundSound s;
            s.type = FoundSound::Type::preset;
            s.name = g.name;
            s.plugin = "General MIDI player";
            s.kind = g.kind;
            s.choice.from = SoundChoice::From::gm;
            s.choice.group.add (g.isKit() ? String ("Drum kits") : gmFamilyName (g.program));
            s.where = shownGroups (s.choice)[0];
            if (sf.isNotEmpty()) s.where << ", " << sf;
            s.choice.name = g.name;
            s.choice.program = g.program;
            s.also = "general midi gm built in";
            finish (s);
            out.push_back (std::move (s));
        }
    }
    return out;
}

static FoundSound preset (const PluginDescription& d, const SoundChoice& c, const String& kind = {})
{
    FoundSound s;
    s.type = FoundSound::Type::preset;
    s.name = c.name;
    s.plugin = d.name;
    s.desc = d;
    s.choice = c;
    s.kind = kind;
    auto where = shownGroups (c).joinIntoString ("  >  ");
    if (c.detail.isNotEmpty()) where = where.isEmpty() ? c.detail : where + ", " + c.detail;
    s.where = where;
    if (s.kind.isEmpty()) s.kind = kindFor (c.name, c.group, d.category);
    finish (s);
    return s;
}

std::vector<FoundSound> nksSounds (const std::vector<PluginDescription>& plugins, const ControlMapLibrary& lib)
{
    std::vector<FoundSound> out;
    for (const auto& d : plugins)
    {
        auto makers = lib.soundsFor (d);
        if (makers.empty()) continue;
        const auto groups = nksGroupsFor (makers);
        for (size_t i = 0; i < makers.size(); ++i)
        {
            const auto& m = makers[i];
            // The maker's own type says the kind best; the tags are searched too.
            auto kind = m.kind.isNotEmpty() ? SfzSynth::categoryOf (m.kind) : String();
            if (kind == "Other") kind.clear();
            auto s = preset (d, { SoundChoice::From::nks, m.name, m.tags.joinIntoString (", "), m.file, -1, groups[i] }, kind);
            s.also = m.product + " " + m.vendor + " " + m.bank;   // the library it is from: "Scarbee Mark I", "Native Instruments"
            finish (s);
            out.push_back (std::move (s));
        }
    }
    return out;
}

// A DX7 voice's name is ten characters padded with spaces ("BASS    1"): one space between words reads and searches better.
static String oneSpaced (const String& name)
{
    return StringArray::fromTokens (name, " ", {}).joinIntoString (" ").trim();
}

File keptFolder (const File& keptRoot, const PluginDescription& d)
{
    return keptRoot.getChildFile (File::createLegalFileName (d.name + " (" + d.pluginFormatName + ")"));
}

std::vector<FoundSound> presetFiles (const std::vector<PluginDescription>& plugins, const File& keptRoot)
{
    std::vector<FoundSound> out;
    for (const auto& d : plugins)
    {
        for (const auto& f : keptFolder (keptRoot, d).findChildFiles (File::findFiles, false, "*.stagerig-sound"))
            out.push_back (preset (d, { SoundChoice::From::kept, f.getFileNameWithoutExtension(), {}, f, -1, { "Kept by you" } }));
        for (const auto& f : vst3PresetFilesFor (d))
        {
            const auto bank = f.getParentDirectory().getFileName();
            StringArray group { "VST3 presets" };
            if (! bank.equalsIgnoreCase (d.name)) group.add (bank);
            out.push_back (preset (d, { SoundChoice::From::vst3Preset, f.getFileNameWithoutExtension(), {}, f, -1, group }));
        }
        for (const auto& p : fxpPatchFilesFor (d))
            out.push_back (preset (d, { SoundChoice::From::fxp, p.file.getFileNameWithoutExtension(), {}, p.file, -1, p.group }));
        // The cartridge or bank is the last group already: the line says only which voice of it.
        for (const auto& v : dexedVoicesFor (d))
            if (! isBlankPresetName (v.name))
                out.push_back (preset (d, { SoundChoice::From::dexed, oneSpaced (v.name), tr ("voice {index}", { { "index", String (v.index + 1) } }), v.file, v.index, v.group }));
        for (const auto& v : dw8000PatchesFor (d))
            if (! isBlankPresetName (v.name))
                out.push_back (preset (d, { SoundChoice::From::dw8000, v.name, tr ("program {index}", { { "index", String (v.index / 8 + 1) + String (v.index % 8 + 1) } }),
                                            v.file, v.index, v.group }));
    }
    return out;
}

/* A program's name as some plugins give it, file and all: ZynAddSubFX's
   "Arpeggios: 0001-Arpeggio1.xiz" is Arpeggio1, in the bank Arpeggios. */
static void tidyProgramName (String& name, StringArray& group)
{
    if (const int colon = name.indexOf (": "); colon > 0 && colon < 40)
    {
        group.add (name.substring (0, colon).trim());
        name = name.substring (colon + 2).trim();
    }
    for (const char* ext : { ".xiz", ".xmz", ".fxp", ".fxb", ".vstpreset", ".preset" })
        if (name.endsWithIgnoreCase (ext)) name = name.dropLastCharacters ((int) std::strlen (ext));
    int digits = 0;
    while (digits < name.length() && CharacterFunctions::isDigit (name[digits])) ++digits;
    if (digits >= 2 && digits < name.length() && (name[digits] == '-' || name[digits] == ' ' || name[digits] == '_'))
        name = name.substring (digits + 1).trim();
}

std::vector<FoundSound> programSounds (const PluginDescription& d, const StringArray& names)
{
    std::vector<FoundSound> out;
    for (int i = 0; i < names.size(); ++i)
    {
        if (names[i].isEmpty()) continue;
        auto name = names[i];
        StringArray group { "Built-in programs" };
        tidyProgramName (name, group);
        if (name.isEmpty()) name = names[i];
        out.push_back (preset (d, { SoundChoice::From::program, name, tr ("program {index}", { { "index", String (i + 1) } }), {}, i, group }));
    }
    return out;
}

ProgramNames::ProgramNames (const File& f) : file (f)
{
    data = JSON::parse (file);
    if (! data.isObject()) data = var (new DynamicObject());
}

String ProgramNames::stampOf (const PluginDescription& d)
{
    // A CLAP's are read again once for the sounds it lists, which the first reading did not ask.
    return d.version + "|" + String (d.lastFileModTime.toMilliseconds()) + (d.pluginFormatName == "CLAP" ? "|presets" : "");
}

bool ProgramNames::known (const PluginDescription& d, StringArray& names, std::vector<ClapPreset>* presets) const
{
    const ScopedLock sl (lock);
    const auto entry = data[Identifier (d.createIdentifierString())];
    if (! entry.isObject() || entry["stamp"].toString() != stampOf (d)) return false;
    names.clear();
    if (const auto* a = entry["names"].getArray()) for (const auto& n : *a) names.add (n.toString());
    if (presets != nullptr)
    {
        presets->clear();
        if (const auto* a = entry["presets"].getArray())
            for (const auto& v : *a)
            {
                ClapPreset p;
                p.name = v["name"].toString();
                p.kind = (int) v["kind"];
                p.location = v["location"].toString();
                p.loadKey = v["key"].toString();
                if (const auto* g = v["group"].getArray()) for (const auto& x : *g) p.group.add (x.toString());
                p.also = v["also"].toString();
                presets->push_back (std::move (p));
            }
    }
    return true;
}

void ProgramNames::remember (const PluginDescription& d, const StringArray& names, const std::vector<ClapPreset>& presets)
{
    const ScopedLock sl (lock);
    auto* entry = new DynamicObject();
    entry->setProperty ("plugin", d.name);
    entry->setProperty ("stamp", stampOf (d));
    Array<var> list;
    for (const auto& n : names) list.add (n);
    entry->setProperty ("names", list);
    if (! presets.empty())
    {
        Array<var> sounds;
        for (const auto& p : presets)
        {
            auto* o = new DynamicObject();
            o->setProperty ("name", p.name);
            if (p.kind != 0) o->setProperty ("kind", p.kind);
            if (p.location.isNotEmpty()) o->setProperty ("location", p.location);
            if (p.loadKey.isNotEmpty()) o->setProperty ("key", p.loadKey);
            if (! p.group.isEmpty()) { Array<var> g; for (const auto& x : p.group) g.add (x); o->setProperty ("group", g); }
            if (p.also.isNotEmpty()) o->setProperty ("also", p.also);
            sounds.add (var (o));
        }
        entry->setProperty ("presets", sounds);
    }
    if (auto* o = data.getDynamicObject()) o->setProperty (Identifier (d.createIdentifierString()), var (entry));
    file.replaceWithText (JSON::toString (data, false), false, false, "\n");
}

bool readPluginSounds (const PluginDescription& d, StringArray& names, std::vector<ClapPreset>& presets, String& error)
{
    RemotePlugin plugin;
    if (! plugin.load (d, 48000.0, 512, error)) return false;
    names = plugin.getProgramNames();
    presets.clear();
    if (d.pluginFormatName == "CLAP") presets = plugin.getPresets();
    return true;
}

std::vector<FoundSound> presetSounds (const PluginDescription& d, const std::vector<ClapPreset>& presets)
{
    std::vector<FoundSound> out;
    for (const auto& p : presets)
    {
        if (p.name.isEmpty() || isBlankPresetName (p.name)) continue;
        SoundChoice c { SoundChoice::From::clapPreset, p.name, {}, p.location.isNotEmpty() ? File (p.location) : File(), p.kind, p.group };
        c.key = p.loadKey;
        // Its features and description say what kind of sound it is, when its name and folders do not.
        auto hints = p.group;
        hints.addTokens (p.also, " ,;", "");
        auto s = preset (d, c, kindFor (p.name, hints, d.category));
        s.also = (s.also + " " + p.also).trim();
        finish (s);
        out.push_back (std::move (s));
    }
    return out;
}

std::vector<PluginDescription> pluginsToRead (const Array<PluginDescription>& known)
{
    auto out = pluginsToIndex (known);
    std::set<String> chosen;
    for (const auto& d : out) if (d.pluginFormatName != "CLAP") chosen.insert (d.name.toLowerCase().trim());
    std::set<String> added;
    for (const auto& d : known)
        if (d.isInstrument && d.pluginFormatName == "CLAP" && chosen.count (d.name.toLowerCase().trim()) != 0
            && added.insert (d.name.toLowerCase().trim()).second)
            out.push_back (d);
    return out;
}

std::vector<FoundSound> ownSounds (const PluginDescription& d, const StringArray& names, const std::vector<ClapPreset>& presets, bool programsToo)
{
    auto out = programsToo ? programSounds (d, names) : std::vector<FoundSound>();
    auto listed = presetSounds (d, presets);
    out.insert (out.end(), std::make_move_iterator (listed.begin()), std::make_move_iterator (listed.end()));
    return out;
}

static String twinKey (const FoundSound& s) { return s.plugin.toLowerCase() + "|" + s.name.toLowerCase().trim(); }
static bool listedByPlugin (const FoundSound& s) { return s.type == FoundSound::Type::preset && s.choice.from == SoundChoice::From::clapPreset; }
static bool fromFile (const FoundSound& s)
{
    using F = SoundChoice::From;
    return s.type == FoundSound::Type::preset && (s.choice.from == F::fxp || s.choice.from == F::vst3Preset || s.choice.from == F::nks);
}

/** What a running plugin listed, exactly: the same one read twice (as the window opened) is one. */
static String ownKey (const FoundSound& s)
{
    return twinKey (s) + "|" + s.desc.createIdentifierString() + "|" + String ((int) s.choice.from) + "|" + String (s.choice.program)
         + "|" + s.choice.key + "|" + s.choice.file.getFullPathName();
}
static bool readFromPlugin (const FoundSound& s)
{
    return s.type == FoundSound::Type::preset && (s.choice.from == SoundChoice::From::clapPreset || s.choice.from == SoundChoice::From::program);
}

void addWithoutTwins (std::vector<FoundSound>& all, std::vector<FoundSound> more)
{
    std::set<String> files, incomingFiles, own;
    for (const auto& s : all)  if (readFromPlugin (s)) own.insert (ownKey (s));
    for (const auto& s : all)  if (fromFile (s)) files.insert (twinKey (s));
    for (const auto& s : more) if (fromFile (s)) incomingFiles.insert (twinKey (s));
    if (! incomingFiles.empty())
        all.erase (std::remove_if (all.begin(), all.end(), [&] (const FoundSound& s) { return listedByPlugin (s) && incomingFiles.count (twinKey (s)) != 0; }),
                   all.end());
    for (auto& s : more)
    {
        if (listedByPlugin (s) && (files.count (twinKey (s)) != 0 || incomingFiles.count (twinKey (s)) != 0)) continue;
        if (readFromPlugin (s) && ! own.insert (ownKey (s)).second) continue;
        all.push_back (std::move (s));
    }
}

//==============================================================================
struct SoundReader::State
{
    explicit State (const File& f) : names (f) {}
    ProgramNames names;
    SoundReader* owner = nullptr;                   // message thread; null once it is gone
    std::mutex lock;
    struct Item { PluginDescription desc; bool programsToo, windows; };
    std::deque<Item> queue;
    std::set<String> waiting;                       // queued or being read, by identifier
    bool running = false;
    std::atomic<bool> stop { false }, held { false };
};

namespace
{
    /** Runs `f` with the reader on the message thread, if it is still there. */
    void onReader (const std::weak_ptr<SoundReader::State>& w, std::function<void (SoundReader&)> f)
    {
        MessageManager::callAsync ([w, f = std::move (f)]
        {
            if (auto st = w.lock(); st != nullptr && st->owner != nullptr) f (*st->owner);
        });
    }
}

SoundReader::SoundReader (const File& keptIn) : state (std::make_shared<State> (keptIn))
{
    state->owner = this;
}

SoundReader::~SoundReader()
{
    state->owner = nullptr;
    state->stop.store (true);           // a plugin being read is let finish, and not kept
}

ProgramNames& SoundReader::names() { return state->names; }
void SoundReader::hold (bool h) { state->held.store (h); }

bool SoundReader::isReading() const
{
    const std::lock_guard<std::mutex> l (state->lock);
    return state->running;
}

bool SoundReader::read (const Array<PluginDescription>& known)
{
    std::set<String> main;
    for (const auto& d : pluginsToIndex (known)) main.insert (d.createIdentifierString());
    std::vector<State::Item> fresh;
    for (const auto& d : pluginsToRead (known))
    {
        StringArray n;
        if (state->names.known (d, n)) continue;
        fresh.push_back ({ d, main.count (d.createIdentifierString()) != 0, PluginHost::isWineBridged (d.fileOrIdentifier) });
    }

    const std::lock_guard<std::mutex> l (state->lock);
    for (auto& i : fresh)
        if (state->waiting.insert (i.desc.createIdentifierString()).second) state->queue.push_back (std::move (i));
    std::stable_partition (state->queue.begin(), state->queue.end(), [] (const State::Item& i) { return ! i.windows; });
    if (state->queue.empty() || state->running) return state->running;
    state->running = true;

    Thread::launch ([w = std::weak_ptr<State> (state)]
    {
        for (;;)
        {
            auto st = w.lock();
            if (st == nullptr) return;
            State::Item item;
            size_t after = 0;
            {
                const std::lock_guard<std::mutex> l2 (st->lock);
                if (st->stop.load() || st->queue.empty()) { st->running = false; break; }
                item = st->queue.front();
                st->queue.pop_front();
                after = st->queue.size();
            }
            while (st->held.load() && ! st->stop.load()) Thread::sleep (250);
            auto what = item.windows ? tr ("Reading {name}'s own sounds (a Windows plugin: slower)", { { "name", item.desc.name } })
                                     : tr ("Reading {name}'s own sounds", { { "name", item.desc.name } });
            if (after > 0) what = tr ("{reading}, {n} more after it", { { "reading", what }, { "n", String ((int) after) } });
            onReader (w, [what] (SoundReader& r) { if (r.looking) r.looking (what); });

            StringArray names;
            std::vector<ClapPreset> presets;
            String error;
            const bool stopped = st->stop.load();
            // One that will not load is kept as having none, so it is not run again until it changes.
            if (stopped || ! readPluginSounds (item.desc, names, presets, error)) { names.clear(); presets.clear(); }
            if (st->stop.load())
            {
                const std::lock_guard<std::mutex> l2 (st->lock);
                st->running = false;
                break;
            }
            st->names.remember (item.desc, names, presets);
            {
                const std::lock_guard<std::mutex> l2 (st->lock);
                st->waiting.erase (item.desc.createIdentifierString());
            }
            onReader (w, [sounds = ownSounds (item.desc, names, presets, item.programsToo)] (SoundReader& r) mutable
                      { if (r.found) r.found (std::move (sounds)); });
        }
        onReader (w, [] (SoundReader& r)
        {
            if (r.looking) r.looking ({});
            if (r.finished) r.finished();
        });
    });
    return true;
}

int windowsLast (std::vector<PluginDescription>& plugins)
{
    const auto firstWindows = std::stable_partition (plugins.begin(), plugins.end(),
                                                     [] (const PluginDescription& d) { return ! PluginHost::isWineBridged (d.fileOrIdentifier); });
    return (int) std::distance (firstWindows, plugins.end());
}

} // namespace perf::SoundIndex
