#include "SoundIndex.h"
#include "ControlMaps.h"
#include "PluginHost.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundFiles.h"
#include <algorithm>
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
    s.words = (s.name + " " + s.plugin + " " + s.kind + " " + s.where).toLowerCase();
}

static int typeRank (FoundSound::Type t) { return t == FoundSound::Type::ready ? 2 : t == FoundSound::Type::sampled ? 1 : 0; }

std::vector<int> search (const std::vector<FoundSound>& all, const String& query, const String& kind)
{
    const auto words = StringArray::fromTokens (query.toLowerCase(), " ", "\"");
    std::vector<std::pair<int, int>> hits;          // score, index
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& s = all[(size_t) i];
        if (kind.isNotEmpty() && s.kind != kind) continue;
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
            out.push_back (preset (d, { SoundChoice::From::nks, m.name, m.tags.joinIntoString (", "), m.file, -1, groups[i] }, kind));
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

} // namespace perf::SoundIndex
