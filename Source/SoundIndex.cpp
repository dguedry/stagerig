#include "SoundIndex.h"
#include "ControlMaps.h"
#include "PluginHost.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundFiles.h"
#include "RemotePlugin.h"
#include <algorithm>
#include <cstring>
#include <map>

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

std::vector<FoundSound> readyAndSampled (const File& settingsFolder, PluginHost& host)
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
        s.also = r.library;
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
    auto where = c.group.joinIntoString ("  >  ");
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
                out.push_back (preset (d, { SoundChoice::From::dexed, oneSpaced (v.name), "voice " + String (v.index + 1), v.file, v.index, v.group }));
        for (const auto& v : dw8000PatchesFor (d))
            if (! isBlankPresetName (v.name))
                out.push_back (preset (d, { SoundChoice::From::dw8000, v.name, "program " + String (v.index / 8 + 1) + String (v.index % 8 + 1),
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
        out.push_back (preset (d, { SoundChoice::From::program, name, "program " + String (i + 1), {}, i, group }));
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
    return d.version + "|" + String (d.lastFileModTime.toMilliseconds());
}

bool ProgramNames::known (const PluginDescription& d, StringArray& names) const
{
    const ScopedLock sl (lock);
    const auto entry = data[Identifier (d.createIdentifierString())];
    if (! entry.isObject() || entry["stamp"].toString() != stampOf (d)) return false;
    names.clear();
    if (const auto* a = entry["names"].getArray()) for (const auto& n : *a) names.add (n.toString());
    return true;
}

void ProgramNames::remember (const PluginDescription& d, const StringArray& names)
{
    const ScopedLock sl (lock);
    auto* entry = new DynamicObject();
    entry->setProperty ("plugin", d.name);
    entry->setProperty ("stamp", stampOf (d));
    Array<var> list;
    for (const auto& n : names) list.add (n);
    entry->setProperty ("names", list);
    if (auto* o = data.getDynamicObject()) o->setProperty (Identifier (d.createIdentifierString()), var (entry));
    file.replaceWithText (JSON::toString (data, false), false, false, "\n");
}

bool readProgramNames (const PluginDescription& d, StringArray& names, String& error)
{
    RemotePlugin plugin;
    if (! plugin.load (d, 48000.0, 512, error)) return false;
    names = plugin.getProgramNames();
    return true;
}

int windowsLast (std::vector<PluginDescription>& plugins)
{
    const auto firstWindows = std::stable_partition (plugins.begin(), plugins.end(),
                                                     [] (const PluginDescription& d) { return ! PluginHost::isWineBridged (d.fileOrIdentifier); });
    return (int) std::distance (firstWindows, plugins.end());
}

} // namespace perf::SoundIndex
