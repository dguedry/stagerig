#include "SoundFiles.h"
#include "I18n.h"
#include "VoiceEffects.h"
#include "ClapPluginFormat.h"
#include "PluginId.h"
#include "PluginHost.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundsPacks.h"

#include <map>
#include <mutex>
#include <set>

namespace perf
{
using namespace juce;

namespace
{
    bool isSampler (const PluginDescription& d) { return d.pluginFormatName == SamplerPluginFormat::getFormatName(); }

    /** An effect as a setup holds it that is a plugin (not a send or a built-in MIDI effect). */
    bool isPluginEffect (const var& e) { return e.hasProperty ("plugin") && e.getProperty ("kind", var()).toString().isEmpty(); }

    struct Drop { int chain, index; };
}

File SoundFiles::mySoundsFolder (const File& settingsFolder)
{
    return settingsFolder.getChildFile ("My sounds");
}

bool SoundFiles::pluginExists (const PluginDescription& d, const File& settingsFolder, PluginHost& host)
{
    if (isSampler (d)) return SfzSynth::find (settingsFolder, d.name, d.fileOrIdentifier) != File();
    for (auto* f : host.getFormatManager().getFormats())
        if (f->getName() == d.pluginFormatName) return f->doesPluginStillExist (d);
    return false;
}

String SoundFiles::stableId (const PluginDescription& d)                   { return stablePluginId (d); }
void SoundFiles::applyStableId (PluginDescription& d, const String& id)    { applyStablePluginId (d, id); }

File SoundFiles::standInsFile (const File& settingsFolder) { return settingsFolder.getChildFile ("Stand-ins.json"); }

namespace
{
    String standInKey (const PluginDescription& d) { return (d.pluginFormatName + "|" + d.name).toLowerCase(); }
}

void SoundFiles::rememberStandIn (const File& settingsFolder, const PluginDescription& wanted, const PluginDescription& chosen)
{
    if (settingsFolder == File() || wanted.name.isEmpty()) return;
    auto v = JSON::parse (standInsFile (settingsFolder).loadFileAsString());
    if (! v.isObject()) v = var (new DynamicObject());
    auto xml = chosen.createXml();
    if (xml == nullptr) return;
    v.getDynamicObject()->setProperty (standInKey (wanted), xml->toString (XmlElement::TextFormat().singleLine()));
    standInsFile (settingsFolder).replaceWithText (JSON::toString (v));
}

bool SoundFiles::rememberedStandIn (const File& settingsFolder, const PluginDescription& wanted, PluginDescription& chosen)
{
    if (settingsFolder == File()) return false;
    const auto v = JSON::parse (standInsFile (settingsFolder).loadFileAsString());
    if (! v.isObject() || ! v.hasProperty (standInKey (wanted))) return false;
    const auto xml = parseXML (v.getProperty (standInKey (wanted), var()).toString());
    return xml != nullptr && chosen.loadFromXml (*xml);
}

/* In order, the strongest handle first: the file or identifier as given; the
   stable id (a VST3's class id, a CLAP's id, an LV2's URI: the same plugin
   wherever it is installed and whatever its file is called); the name, in
   the same format, then in any; what you chose once for this name
   (rememberedStandIn); and last, for a sampled instrument, the guess
   (SfzSynth::standInFor). */
bool SoundFiles::findPlugin (PluginDescription& d, const File& settingsFolder, PluginHost& host, String* standIn, bool fromElsewhere)
{
    if (standIn != nullptr) standIn->clear();
    const auto wanted = d.name;
    auto chosen = [&] (const PluginDescription& c) { if (standIn != nullptr) *standIn = tr ("{name} plays in place of {wanted}, as you chose", { { "name", c.name }, { "wanted", wanted } }); d = c; return true; };
    if (isSampler (d))
    {
        String s;
        const auto f = SfzSynth::find (settingsFolder, d.name, d.fileOrIdentifier, &s);
        if (f != File() && s.isEmpty()) { d.fileOrIdentifier = f.getFullPathName(); return true; }      // the instrument itself, where it is here
        PluginDescription remembered;
        if (rememberedStandIn (settingsFolder, d, remembered) && pluginExists (remembered, settingsFolder, host)) return chosen (remembered);
        if (f == File()) return false;
        d = SamplerPluginFormat::describe (f);
        if (standIn != nullptr) *standIn = tr ("{name} plays in place of {wanted}", { { "name", s }, { "wanted", wanted } });
        return true;
    }
    if (BuiltInEffectsFormat::isBuiltIn (d))
    {
        // Harmony, Vocoder: part of StageRig, on every computer
        const auto b = BuiltInEffectsFormat::describe (d.fileOrIdentifier.isNotEmpty() ? d.fileOrIdentifier : d.name);
        if (b.name.isEmpty()) return false;
        d = b;
        return true;
    }
    const auto types = host.getKnownPlugins().getTypes();
    /* A sound from somewhere else names its plugin's file as its maker's
       computer had it. That is taken as it stands only when it is a plugin
       this computer knows at that place: a file is code, and a sound must
       not be able to say "load the one in Downloads". Otherwise the plugin
       is found by what it is -- its id, its name -- among those known here. */
    auto knownHere = [&]
    {
        for (const auto& t : types)
            if (t.pluginFormatName == d.pluginFormatName && t.fileOrIdentifier == d.fileOrIdentifier) return true;
        return false;
    };
    if ((! fromElsewhere || knownHere()) && pluginExists (d, settingsFolder, host)) return true;
    if (const auto id = stableId (d); id.isNotEmpty())
        for (const auto& t : types)
            if (stableId (t) == id && pluginExists (t, settingsFolder, host)) { d = t; return true; }
    // The same plugin as this computer knows it: by name, in the same format, or failing that in another
    int same = -1, any = -1;
    for (int i = 0; i < types.size(); ++i)
    {
        if (! types[i].name.equalsIgnoreCase (d.name)) continue;
        if (types[i].pluginFormatName == d.pluginFormatName) { same = i; break; }
        if (any < 0) any = i;
    }
    const int at = same >= 0 ? same : any;
    if (at >= 0 && pluginExists (types[at], settingsFolder, host))
    {
        if (same < 0 && standIn != nullptr)
            *standIn = tr ("{name} plays as {format}, not {wantedFormat}: its sound is carried over when the plugin keeps it the same way in both",
                           { { "name", wanted }, { "format", types[at].pluginFormatName }, { "wantedFormat", d.pluginFormatName } });
        d = types[at];
        return true;
    }
    PluginDescription remembered;
    if (rememberedStandIn (settingsFolder, d, remembered) && pluginExists (remembered, settingsFolder, host)) return chosen (remembered);
    return false;
}

int SoundFiles::resolveSetup (Setup& setup, const File& settingsFolder, PluginHost& host, StringArray* changed, StringArray* missing)
{
    int repointed = 0;
    std::map<String, std::pair<bool, PluginDescription>> seen;     // each plugin looked up once
    auto resolve = [&] (PluginDescription& d, MemoryBlock& state, String& stateFormat)
    {
        if (d.name.isEmpty() && d.fileOrIdentifier.isEmpty()) return;
        // Here as named: nothing to look up (and no library search for a sampled instrument at every start).
        if (isSampler (d) ? (File::isAbsolutePath (d.fileOrIdentifier) && File (d.fileOrIdentifier).existsAsFile()) : pluginExists (d, settingsFolder, host)) return;
        const auto key = d.pluginFormatName + "|" + d.fileOrIdentifier + "|" + d.name;
        auto it = seen.find (key);
        String standIn;
        if (it == seen.end())
        {
            auto found = d;
            const bool ok = findPlugin (found, settingsFolder, host, &standIn);
            it = seen.emplace (key, std::make_pair (ok, found)).first;
            if (! ok && missing != nullptr) missing->addIfNotAlreadyThere (d.name);
            if (ok && standIn.isNotEmpty() && changed != nullptr) changed->addIfNotAlreadyThere (standIn);
        }
        if (! it->second.first) return;
        const auto was = d.pluginFormatName;
        d = it->second.second;
        if (d.pluginFormatName != was && state.getSize() > 0 && stateFormat.isEmpty()) stateFormat = was;
        ++repointed;
    };
    auto chain = [&] (std::vector<EffectDef>& effects)
    {
        for (auto& e : effects) if (e.isPlugin()) resolve (e.plugin, e.state, e.stateFormat);
    };
    auto sound = [&] (ProgramDef& p)
    {
        for (auto& s : p.slots)
        {
            if (s.kind == SlotDef::Kind::plugin) resolve (s.plugin, s.state, s.stateFormat);
            chain (s.effects);
            chain (s.midiEffects);
        }
        chain (p.effects);
    };
    for (auto& in : setup.inputs)
    {
        for (auto& p : in.programs) sound (p);
        sound (in.rack);                              // the input's own effects
    }
    for (auto& o : setup.outputs) chain (o.chain.effects);
    // And what was left out before: a setup moved to another computer found these as the old one had them, or not at all.
    for (auto& sh : setup.shared) sound (sh);         // shared instruments
    for (auto& sd : setup.sends) chain (sd.chain.effects);
    return repointed;
}

bool SoundFiles::write (const File& file, const ProgramDef& program, const String& kind, const String& about, String& error)
{
    auto p = program;
    const auto here = file.getParentDirectory();
    for (auto& s : p.slots)
        if (s.kind == SlotDef::Kind::plugin && isSampler (s.plugin))
            if (const File f (s.plugin.fileOrIdentifier); File::isAbsolutePath (s.plugin.fileOrIdentifier) && f.isAChildOf (here))
                s.plugin.fileOrIdentifier = f.getRelativePathFrom (here).replaceCharacter ('\\', '/');

    auto* o = new DynamicObject();
    o->setProperty ("stagerigSound", 1);
    o->setProperty ("name", p.name);
    o->setProperty ("kind", kind);
    if (about.isNotEmpty()) o->setProperty ("about", about);
    o->setProperty ("program", p.toVar());
    if (! here.createDirectory())
    {
        error = tr ("Could not make the folder {folder}", { { "folder", here.getFullPathName() } });
        return false;
    }
    if (! file.replaceWithText (JSON::toString (var (o))))
    {
        error = tr ("Could not write {file} (is the disk full?)", { { "file", file.getFullPathName() } });
        return false;
    }
    return true;
}

bool SoundFiles::read (const File& file, const File& settingsFolder, PluginHost& host,
                       ProgramDef& program, StringArray& left, String& error, Array<PluginDescription>* missing, StringArray* standIns)
{
    const auto v = JSON::parse (file.loadFileAsString());
    if (! v.isObject() || (int) v.getProperty ("stagerigSound", 0) < 1 || ! v.getProperty ("program", var()).isObject())
    {
        error = tr ("{file} is not a StageRig sound", { { "file", file.getFileName() } });
        return false;
    }
    if ((int) v.getProperty ("stagerigSound", 0) > 1)
    {
        error = tr ("{file} was made by a newer StageRig: update StageRig to open it", { { "file", file.getFileName() } });
        return false;
    }

    resolveProgram (v.getProperty ("program", var()), file.getParentDirectory(), settingsFolder, host, program, left, missing, standIns);
    if (program.name.isEmpty()) program.name = v.getProperty ("name", file.getFileNameWithoutExtension()).toString();
    return true;
}

void SoundFiles::resolveProgram (const var& asWritten, const File& here, const File& settingsFolder, PluginHost& host,
                                 ProgramDef& program, StringArray& left, Array<PluginDescription>* missing, StringArray* standIns,
                                 std::vector<std::pair<int, int>>* dropped)
{
    /* Each effect whose plugin is missing: its first stand-in that is here,
       else it is left out (and the mappings that pointed at it with it). */
    auto prog = JSON::parse (JSON::toString (asWritten));     // a copy to change
    std::vector<Drop> drops;
    auto choose = [&] (var chain, int address)
    {
        auto* arr = chain.getArray();
        if (arr == nullptr) return;
        for (int i = 0; i < arr->size(); ++i)
        {
            auto& e = arr->getReference (i);
            if (! isPluginEffect (e)) continue;
            // Here, or here as this computer has it (findPlugin): then `x` is re-pointed at what was found
            auto ok = [&] (var& x)
            {
                auto def = EffectDef::fromVar (x);
                const auto was = def.plugin.pluginFormatName;
                String s;
                if (! findPlugin (def.plugin, settingsFolder, host, &s, true)) return false;
                if (s.isNotEmpty() || def.plugin.fileOrIdentifier != EffectDef::fromVar (x).plugin.fileOrIdentifier)
                {
                    if (def.plugin.pluginFormatName != was && def.state.getSize() > 0 && def.stateFormat.isEmpty()) def.stateFormat = was;
                    x = def.toVar();
                    if (s.isNotEmpty() && standIns != nullptr) standIns->add (s);
                }
                return true;
            };
            if (ok (e)) continue;
            const auto wanted = EffectDef::fromVar (e).plugin.name;
            var standIn;            // a copy: the stand-ins live inside `e`, which it replaces
            if (auto* alts = e.getProperty ("orElse", var()).getArray())
                for (auto alt : *alts)
                    if (isPluginEffect (alt) && ok (alt)) { standIn = alt; break; }
            if (! standIn.isVoid())
                e = standIn;
            else
            {
                drops.push_back ({ address, i });
                left.add (tr ("{name} (an effect; left out)", { { "name", wanted } }));
                if (missing != nullptr) missing->add (EffectDef::fromVar (e).plugin);
            }
        }
    };
    choose (prog.getProperty ("effects", var()), -1);
    if (auto* slots = prog.getProperty ("slots", var()).getArray())
        for (int s = 0; s < slots->size(); ++s)
            choose (slots->getReference (s).getProperty ("effects", var()), s);

    program = ProgramDef::fromVar (prog);
    for (auto d = drops.rbegin(); d != drops.rend(); ++d)       // the last first, so earlier indexes hold
    {
        auto* chain = d->chain < 0 ? &program.effects : &program.slots[(size_t) d->chain].effects;
        if (d->index >= (int) chain->size()) continue;
        chain->erase (chain->begin() + d->index);
        if (dropped != nullptr) dropped->push_back ({ d->chain, d->index });
        auto& maps = program.mappings;
        maps.erase (std::remove_if (maps.begin(), maps.end(), [&] (const MappingDef& m) { return m.slot == d->chain && m.effect == d->index; }), maps.end());
        for (auto& m : maps)
            if (m.slot == d->chain && m.effect > d->index) --m.effect;
        for (auto& k : program.panel)       // a panel knob loses what it turned on the effect left out
            if (k.slot == d->chain)
            {
                auto& ts = k.targets;
                ts.erase (std::remove_if (ts.begin(), ts.end(), [&] (const PanelKnob::Target& t) { return t.effect == d->index; }), ts.end());
                for (auto& t : ts) if (t.effect > d->index) --t.effect;
            }
    }

    // Outputs are the setup's, not the sound's: in this one, each instrument plays on its keyboard's.
    for (auto& s : program.slots) s.output = -1;
    for (auto& s : program.slots)
    {
        if (s.kind != SlotDef::Kind::plugin) continue;
        if (isSampler (s.plugin) && ! File::isAbsolutePath (s.plugin.fileOrIdentifier))
            s.plugin.fileOrIdentifier = here.getChildFile (s.plugin.fileOrIdentifier).getFullPathName();
        String standIn;
        const auto was = s.plugin.pluginFormatName;
        // Its MIDI effects that are plugins (an arpeggiator): found the same way. One that is not here stays in its place, passed by, and is named.
        for (auto& e : s.midiEffects)
        {
            if (! e.isPlugin()) continue;
            String as;
            const auto fmt = e.plugin.pluginFormatName;
            if (! findPlugin (e.plugin, settingsFolder, host, &as, true))
            {
                left.add (tr ("{name} (a MIDI effect; not installed)", { { "name", e.plugin.name } }));
                if (missing != nullptr) missing->add (e.plugin);
                continue;
            }
            if (e.plugin.pluginFormatName != fmt && e.state.getSize() > 0 && e.stateFormat.isEmpty()) e.stateFormat = fmt;
            if (as.isNotEmpty() && standIns != nullptr) standIns->add (as);
        }
        if (! findPlugin (s.plugin, settingsFolder, host, &standIn, true))
        {
            left.add (tr (isSampler (s.plugin) ? "{name} (a sampled instrument that is not on this computer)" : "{name} (not installed)", { { "name", s.plugin.name } }));
            if (missing != nullptr) missing->add (s.plugin);
        }
        else
        {
            // Found as another version: its state is converted when it loads (Engine, convertPluginState)
            if (s.plugin.pluginFormatName != was && s.state.getSize() > 0 && s.stateFormat.isEmpty()) s.stateFormat = was;
            if (standIn.isNotEmpty() && standIns != nullptr) standIns->add (standIn);
        }
    }
}

/* Pianos & Keys is by far the longest kind (61 sounds in StageRig Sounds alone), and what
   it was sorted by, the first word of the name, hid the best piano from the others called
   "StageRig ...". It is laid out by instrument instead. */
StringArray SoundFiles::groupsOf (const String& kind)
{
    static const auto keys = trNames ("Acoustic pianos", "Electric pianos", "Clavinets and harpsichords");
    return kind == "Pianos & Keys" ? keys : StringArray();
}

String SoundFiles::groupOf (const String& kind, const String& name)
{
    const auto groups = groupsOf (kind);
    if (groups.isEmpty()) return {};
    const auto n = name.toLowerCase();
    auto has = [&n] (std::initializer_list<const char*> words) { for (auto* w : words) if (n.contains (w)) return true; return false; };
    if (has ({ "clav", "harpsichord" })) return groups[2];
    if (has ({ "rhodes", "electric", "wurli", "pianet", "suitcase", "cp-80", "keys", "tine", "reed" })) return groups[1];
    if (has ({ "piano", "grand", "upright" })) return groups[0];
    return {};
}

String SoundFiles::withEngine (const String& name, const String& engine)
{
    return engine.isEmpty() || name.containsIgnoreCase (engine) ? name : name + " (" + engine + ")";
}

String SoundFiles::engineOf (const std::vector<PluginDescription>& instruments)
{
    StringArray names;
    bool sampled = false;
    for (const auto& d : instruments)
        if (isSampler (d)) sampled = true;
        else names.addIfNotAlreadyThere (d.name.trim(), true);
    names.removeEmptyStrings();
    if (sampled) names.add (tr ("sampled"));
    if (names.size() > 3) { const int more = names.size() - 2; names.removeRange (2, more); names.add (tr ("{n} more", { { "n", String (more) } })); }
    return names.joinIntoString (" + ");
}

Array<SoundFiles::Info> SoundFiles::installed (const File& settingsFolder, PluginHost& host)
{
    Array<Info> found;
    std::map<String, bool> exists;        // each plugin asked about once
    auto here = [&] (const PluginDescription& d)
    {
        const auto key = d.pluginFormatName + "|" + d.fileOrIdentifier + "|" + d.name;
        auto it = exists.find (key);
        /* Found the way opening the sound finds it (findPlugin): a pack's sound
           names its plugin by file name alone, and a shared one by another
           computer's path, and both play here. A sampled instrument is asked
           for itself: a stand-in for it is offered when the sound is opened. */
        if (it == exists.end())
        {
            auto c = d;
            it = exists.emplace (key, isSampler (d) ? pluginExists (d, settingsFolder, host) : findPlugin (c, settingsFolder, host, nullptr)).first;
        }
        return it->second;
    };

    auto roots = SfzSynth::searchRoots (settingsFolder);
    roots.push_back ({ mySoundsFolder (settingsFolder), true });
    // The free-plugins pack's own ready sounds, made with the plugins in it, travel with them.
    for (const auto& r : SoundsPacks::pluginRoots()) roots.push_back ({ r, true });
    /* What each file says is kept between calls, read again only when the file
       changes: the Add menu asks every time it opens, and the free-plugins pack
       alone brings hundreds of sounds, each mostly a plugin's state. Whether
       its plugins are here is asked every time, so one installed since shows. */
    struct Parsed { Time modified; int64 size = 0; bool ok = false; Info info; std::vector<PluginDescription> plugins; };
    static std::map<String, Parsed> cache;
    static std::mutex cacheLock;
    const std::lock_guard<std::mutex> hold (cacheLock);
    std::set<String> seenPaths;

    std::function<void (const File&, int, const String&)> look = [&] (const File& d, int depth, const String& library)
    {
        if (SoundsPacks::shadowed (d)) return;      // the user's own copy of this pack is the one listed
        for (const auto& f : d.findChildFiles (File::findFiles, false, String ("*") + extension))
        {
            if (! seenPaths.insert (f.getFullPathName()).second) continue;
            auto& c = cache[f.getFullPathName()];
            if (c.modified != f.getLastModificationTime() || c.size != f.getSize())
            {
                c = {};
                c.modified = f.getLastModificationTime();
                c.size = f.getSize();
                const auto v = JSON::parse (f.loadFileAsString());
                if (v.isObject() && (int) v.getProperty ("stagerigSound", 0) == 1)
                {
                    c.ok = true;
                    c.info.file = f;
                    c.info.name = v.getProperty ("name", f.getFileNameWithoutExtension()).toString();
                    c.info.about = v.getProperty ("about", var()).toString();
                    c.info.kind = v.getProperty ("kind", var()).toString();
                    c.info.first = (bool) v.getProperty ("first", false);
                    if (! SfzSynth::categories().contains (c.info.kind)) c.info.kind = SfzSynth::categoryOf (c.info.name);
                    c.info.group = v.getProperty ("group", var()).toString().trim();
                    if (c.info.group.isEmpty()) c.info.group = groupOf (c.info.kind, c.info.name);
                    if (auto* panel = v.getProperty ("program", var()).getProperty ("panel", var()).getArray()) c.info.knobs = ! panel->isEmpty();
                    const auto here_ = f.getParentDirectory();
                    if (auto* slots = v.getProperty ("program", var()).getProperty ("slots", var()).getArray())
                        for (const auto& sv : *slots)
                        {
                            auto sd = SlotDef::fromVar (sv);
                            if (sd.kind != SlotDef::Kind::plugin) continue;
                            if (isSampler (sd.plugin) && ! File::isAbsolutePath (sd.plugin.fileOrIdentifier))
                                sd.plugin.fileOrIdentifier = here_.getChildFile (sd.plugin.fileOrIdentifier).getFullPathName();
                            c.plugins.push_back (sd.plugin);
                        }
                    c.info.engine = engineOf (c.plugins);
                }
            }
            if (! c.ok) continue;
            Info i = c.info;
            i.library = library.isNotEmpty() ? library : d.getFileName();
            for (const auto& pd : c.plugins)
                if (! here (pd)) i.needs.addIfNotAlreadyThere (pd.name);
            found.add (i);
        }
        if (depth > 0)
            for (const auto& sub : d.findChildFiles (File::findDirectories, false))
                look (sub, depth - 1, library.isNotEmpty() ? library : sub.getFileName());
    };
    for (const auto& root : roots)
        if (root.dir.isDirectory())
            look (root.dir, 3, root.isLibrary ? root.dir.getFileName() : String());

    const auto kinds = SfzSynth::categories();
    std::sort (found.begin(), found.end(), [&] (const Info& a, const Info& b)
    {
        if (a.kind != b.kind) return kinds.indexOf (a.kind) < kinds.indexOf (b.kind);
        if (a.first != b.first) return a.first;
        return a.name.compareNatural (b.name, false) < 0;
    });
    return found;
}

//==============================================================================
const StringArray& EffectChains::kinds()
{
    static const auto k = trNames ("EQ and tone", "Dynamics", "Reverb and delay", "Chorus and movement", "Guitar and bass", "Vocal", "Other");
    return k;
}

String EffectChains::kindOf (const std::vector<EffectDef>& effects)
{
    /* What its plugins say they are, the last word going to the first that says
       anything: an EQ into an exciter is tone, a compressor into a reverb is
       filed under the compressor. */
    for (const auto& e : effects)
    {
        const auto c = (e.plugin.category + " " + e.plugin.name).toLowerCase();
        if (c.contains ("amp") || c.contains ("distort") || c.contains ("cabinet") || c.contains ("overdrive")) return "Guitar and bass";
        if (c.contains ("eq") || c.contains ("filter") || c.contains ("excit") || c.contains ("saturat")) return "EQ and tone";
        if (c.contains ("compress") || c.contains ("dynamic") || c.contains ("limit") || c.contains ("gate")) return "Dynamics";
        if (c.contains ("reverb") || c.contains ("delay") || c.contains ("echo")) return "Reverb and delay";
        if (c.contains ("chorus") || c.contains ("phaser") || c.contains ("flang") || c.contains ("modulat") || c.contains ("tremolo") || c.contains ("rotary")) return "Chorus and movement";
    }
    return "Other";
}

File EffectChains::myEffectsFolder (const File& settingsFolder)
{
    return settingsFolder.getChildFile ("My effects");
}

bool EffectChains::write (const File& file, const String& name, const String& kind, const String& about,
                          const std::vector<EffectDef>& effects, const std::vector<MappingDef>& mappings, String& error,
                          const std::vector<PanelKnob>& panel)
{
    /* Written as a program with no instruments holds its effects, so the two
       files are read by the same code; under a key of its own, so a StageRig
       from before effects could be kept says "not a StageRig sound" and no more. */
    ProgramDef p;
    p.name = name;
    for (const auto& e : effects)
        if (e.kind == EffectDef::Kind::plugin) p.effects.push_back (e);
    if (p.effects.empty())
    {
        error = tr ("There are no effects here to keep");
        return false;
    }
    // an effect's place among the plugin effects kept, or -1
    auto keptAt = [&effects] (int effect)
    {
        if (effect < 0 || effect >= (int) effects.size() || effects[(size_t) effect].kind != EffectDef::Kind::plugin) return -1;
        int kept = -1;
        for (int i = 0; i <= effect; ++i)
            if (effects[(size_t) i].kind == EffectDef::Kind::plugin) ++kept;
        return kept;
    };
    for (auto m : mappings)
        if (const int at = keptAt (m.effect); at >= 0)
        {
            m.slot = -1;
            m.effect = at;
            p.mappings.push_back (m);
        }
    for (auto k : panel)
    {
        k.slot = -1;
        std::vector<PanelKnob::Target> ts;
        for (auto t : k.targets)
            if (const int at = keptAt (t.effect); at >= 0) { t.effect = at; ts.push_back (t); }
        k.targets = std::move (ts);
        p.panel.push_back (k);
    }
    const auto asProgram = p.toVar();

    auto* o = new DynamicObject();
    o->setProperty ("stagerigEffects", 1);
    o->setProperty ("name", name);
    o->setProperty ("kind", kind);
    if (about.isNotEmpty()) o->setProperty ("about", about);
    o->setProperty ("effects", asProgram.getProperty ("effects", var()));
    o->setProperty ("mappings", asProgram.getProperty ("mappings", var()));
    if (! p.panel.empty()) o->setProperty ("panel", asProgram.getProperty ("panel", var()));
    if (! file.getParentDirectory().createDirectory())
    {
        error = tr ("Could not make the folder {folder}", { { "folder", file.getParentDirectory().getFullPathName() } });
        return false;
    }
    if (! file.replaceWithText (JSON::toString (var (o))))
    {
        error = tr ("Could not write {file} (is the disk full?)", { { "file", file.getFullPathName() } });
        return false;
    }
    return true;
}

bool EffectChains::read (const File& file, const File& settingsFolder, PluginHost& host, String& name,
                         std::vector<EffectDef>& effects, std::vector<MappingDef>& mappings, StringArray& left, String& error,
                         Array<PluginDescription>* missing, StringArray* standIns, std::vector<PanelKnob>* panel)
{
    const auto v = JSON::parse (file.loadFileAsString());
    if (! v.isObject() || (int) v.getProperty ("stagerigEffects", 0) < 1 || ! v.getProperty ("effects", var()).isArray())
    {
        error = tr ("{file} is not a set of StageRig effects", { { "file", file.getFileName() } });
        return false;
    }
    if ((int) v.getProperty ("stagerigEffects", 0) > 1)
    {
        error = tr ("{file} was made by a newer StageRig: update StageRig to open it", { { "file", file.getFileName() } });
        return false;
    }
    auto* asProgram = new DynamicObject();
    asProgram->setProperty ("effects", v.getProperty ("effects", var()));
    asProgram->setProperty ("mappings", v.getProperty ("mappings", var()));
    asProgram->setProperty ("panel", v.getProperty ("panel", var()));
    ProgramDef p;
    SoundFiles::resolveProgram (var (asProgram), file.getParentDirectory(), settingsFolder, host, p, left, missing, standIns);
    name = v.getProperty ("name", file.getFileNameWithoutExtension()).toString();
    effects.clear();
    for (const auto& e : p.effects)
        if (e.kind == EffectDef::Kind::plugin) effects.push_back (e);
    mappings.clear();
    if (effects.size() == p.effects.size())
        for (const auto& m : p.mappings)
            if (m.slot == -1 && m.effect >= 0 && m.effect < (int) effects.size()) mappings.push_back (m);
    if (panel != nullptr)
    {
        panel->clear();
        if (effects.size() == p.effects.size())
            for (const auto& k : p.panel)
                if (k.slot == -1) panel->push_back (k);
    }
    if (effects.empty())
    {
        error = left.isEmpty() ? tr ("{file} has no effects in it", { { "file", file.getFileName() } })
                               : tr ("None of the plugins {name} uses are on this computer: {missing}", { { "name", name }, { "missing", left.joinIntoString (", ") } });
        return false;
    }
    return true;
}

Array<EffectChains::Info> EffectChains::installed (const File& settingsFolder, PluginHost& host)
{
    Array<Info> found;
    std::vector<std::pair<File, String>> roots { { myEffectsFolder (settingsFolder), String() } };
    for (const auto& r : SoundsPacks::pluginRoots()) roots.push_back ({ r, "StageRig Plugins" });

    /* What each file says is kept between calls, as SoundFiles::installed keeps
       it: the Add menu asks every time it opens. */
    struct Parsed { Time modified; int64 size = 0; bool ok = false; Info info; std::vector<std::vector<PluginDescription>> plugins; };
    static std::map<String, Parsed> cache;
    static std::mutex cacheLock;
    const std::lock_guard<std::mutex> hold (cacheLock);
    std::set<String> seen;

    for (const auto& [root, library] : roots)
        for (const auto& f : root.findChildFiles (File::findFiles, true, String ("*") + extension))
        {
            if (! seen.insert (f.getFullPathName()).second) continue;
            auto& c = cache[f.getFullPathName()];
            if (c.modified != f.getLastModificationTime() || c.size != f.getSize())
            {
                c = {};
                c.modified = f.getLastModificationTime();
                c.size = f.getSize();
                const auto v = JSON::parse (f.loadFileAsString());
                auto* arr = v.getProperty ("effects", var()).getArray();
                c.ok = v.isObject() && (int) v.getProperty ("stagerigEffects", 0) == 1 && arr != nullptr;
                if (c.ok)
                {
                    c.info.file = f;
                    c.info.name = v.getProperty ("name", f.getFileNameWithoutExtension()).toString();
                    c.info.kind = v.getProperty ("kind", "Other").toString();
                    if (! kinds().contains (c.info.kind)) c.info.kind = "Other";
                    c.info.about = v.getProperty ("about", var()).toString();
                    c.info.library = library;
                    for (const auto& e : *arr)
                    {
                        if (! isPluginEffect (e)) continue;
                        std::vector<PluginDescription> choices { EffectDef::fromVar (e).plugin };      // itself, then its stand-ins
                        if (auto* alts = e.getProperty ("orElse", var()).getArray())
                            for (const auto& alt : *alts)
                                if (isPluginEffect (alt)) choices.push_back (EffectDef::fromVar (alt).plugin);
                        c.plugins.push_back (std::move (choices));
                    }
                }
            }
            if (! c.ok) continue;
            auto info = c.info;
            for (const auto& choices : c.plugins)
            {
                bool here = false;
                for (auto d : choices)
                    if (SoundFiles::findPlugin (d, settingsFolder, host, nullptr)) { here = true; break; }
                if (! here) info.needs.addIfNotAlreadyThere (choices.front().name);
            }
            found.add (info);
        }

    std::sort (found.begin(), found.end(), [] (const Info& a, const Info& b)
    {
        const int ka = kinds().indexOf (a.kind), kb = kinds().indexOf (b.kind);
        return ka != kb ? ka < kb : a.name.compareIgnoreCase (b.name) < 0;
    });
    return found;
}

} // namespace perf
