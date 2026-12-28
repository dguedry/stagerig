#include "SongFiles.h"
#include "I18n.h"
#include "Charts.h"
#include "ClapPluginFormat.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundFiles.h"

#include <algorithm>
#include <map>
#include <set>

namespace perf
{
using namespace juce;

namespace
{
    constexpr int64 maxSongText = 256 * 1024 * 1024;     // plugin states, as text
    constexpr int64 maxChart    = 64 * 1024 * 1024;
    constexpr int   maxCharts   = 64, maxKeyboards = 16;

    /** The actions that name an input and one of its programs. */
    bool isOnProgram (const ActionDef& a)
    {
        return a.kind == ActionDef::Kind::program || a.kind == ActionDef::Kind::effect
            || a.kind == ActionDef::Kind::instrument || a.kind == ActionDef::Kind::preset;
    }

    //==============================================================================
    /** A plugin as another computer can look for it: never this one's folders. */
    void withoutPath (PluginDescription& d, const Array<SfzSynth::Instrument>& instruments)
    {
        const auto id = d.fileOrIdentifier;
        const auto path = ClapPluginFormat::pathFromIdentifier (id);      // a CLAP's carries its plugin id after the path
        if (! File::isAbsolutePath (path)) return;
        if (d.pluginFormatName == SamplerPluginFormat::getFormatName())
            for (const auto& i : instruments)
                if (i.file == File (path)) { d.fileOrIdentifier = SfzSynth::placeOf (i); return; }
        d.fileOrIdentifier = File (path).getFileName() + id.substring (path.length());
    }

    void withoutPaths (ProgramDef& p, const Array<SfzSynth::Instrument>& instruments)
    {
        auto chain = [&] (std::vector<EffectDef>& c)
        {
            for (auto& e : c) { if (e.isPlugin()) withoutPath (e.plugin, instruments); e.portIdentifier.clear(); }
        };
        for (auto& s : p.slots)
        {
            if (s.isPlugin()) withoutPath (s.plugin, instruments);
            for (auto* name : { &s.soundFile, &s.gmSoundfont })
                if (File::isAbsolutePath (*name)) *name = File (*name).getFileName();
            s.midiOutIdentifier.clear();                                   // found by its name there
            chain (s.midiEffects);
            chain (s.effects);
        }
        chain (p.effects);
        for (auto& m : p.messages) m.portIdentifier.clear();
    }

    /** Whatever else names the home folder, now or in a field added later: the folder's name is the player's. */
    void scrub (var& x, const String& home)
    {
        if (x.isString()) { if (home.length() > 1 && x.toString().contains (home)) x = x.toString().replace (home, "~"); }
        else if (auto* arr = x.getArray()) { for (auto& item : *arr) scrub (item, home); }
        else if (auto* o = x.getDynamicObject())
            for (auto& prop : o->getProperties()) { auto value = prop.value; scrub (value, home); o->setProperty (prop.name, value); }
    }

    /** A chart's name as a file here may have it: a name alone, of a kind a stand shows. */
    String safeChartName (const String& name)
    {
        if (name.isEmpty() || name.length() > 200 || name.startsWithChar ('.') || name.containsAnyOf ("/\\")) return {};
        for (auto c = name.getCharPointer(); ! c.isEmpty(); ++c) if (*c < 32 || *c == 127) return {};
        return isChartFile (File::getSpecialLocation (File::tempDirectory).getChildFile (name)) ? name : String();
    }

    bool readEntry (ZipFile& zip, int index, int64 most, MemoryBlock& out)
    {
        const auto* entry = zip.getEntry (index);
        if (entry == nullptr || entry->uncompressedSize > most) return false;
        std::unique_ptr<InputStream> in (zip.createStreamForEntry (index));
        if (in == nullptr) return false;
        out.reset();
        in->readIntoMemoryBlock (out, (ssize_t) most + 1);          // what the entry says of its size is only what it says
        return (int64) out.getSize() <= most;
    }

    //==============================================================================
    /** One of the song's keyboards as the parts go by: the sound it is on, and what the parts did to it since. */
    struct Follow
    {
        int program = -1;
        std::vector<ActionDef> live;        // each with its own program
        bool hears (const ActionDef& a, int keyboard)
        {
            if (! isOnProgram (a) || a.input != keyboard) return false;
            if (a.kind == ActionDef::Kind::program) { program = a.program; live.clear(); return true; }
            auto own = a;
            if (own.program < 0) own.program = program;
            if (own.program != program || program < 0) return true;      // on a sound that is not playing: nothing to hear
            live.erase (std::remove_if (live.begin(), live.end(), [&] (const ActionDef& b)
                { return b.kind == own.kind && b.slot == own.slot && b.chain == own.chain && b.effect == own.effect; }), live.end());
            live.push_back (own);
            return true;
        }
    };

    /** Where half of a split sits in the program the two became. */
    struct Half
    {
        int base = 0;                       // its first slot there
        const ProgramDef* from = nullptr;
        /** An address in the sound's chains, moved. The whole sound's own chain
            is a copy at the end of each instrument's: address -1 gives the
            copy on `slot`. */
        void move (int& chain, int& effect, int slot) const
        {
            if (chain >= 0) { chain = ProgramDef::isMidiChain (chain) ? ProgramDef::midiChainOf (ProgramDef::slotOfChain (chain) + base) : chain + base; return; }
            if (effect >= 0) effect += (int) from->slots[(size_t) slot].effects.size();
            chain = slot + base;
        }
    };

    ActionDef programAction (int input, int program)
    {
        ActionDef a;
        a.kind = ActionDef::Kind::program; a.input = input; a.program = program;
        return a;
    }
}

String SongFiles::Keyboard::soundName() const
{
    const int i = start >= 0 ? start : 0;
    return i < (int) sounds.size() ? sounds[(size_t) i].name : String();
}

//==============================================================================
bool SongFiles::take (Engine& engine, int songIndex, const File& settingsFolder, Song& out, StringArray& notes, String& error)
{
    out = {};
    const auto& setup = engine.getSetup();
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) { error = tr ("There is no such song"); return false; }
    out.song = setup.songs[(size_t) songIndex];
    auto& song = out.song;

    /* The keyboards it uses, and of each the programs: what it starts on, and
       what its parts go to. */
    std::map<int, int> keyboardOf;                              // input -> index in the file
    std::vector<std::map<int, int>> soundOf;                    // program -> index in the file, per keyboard
    bool usesOthers = false, sends = false;
    auto use = [&] (int input, int program) -> bool
    {
        if (input < 0 || input >= (int) setup.inputs.size() || program < 0 || program >= InputDef::numPrograms) return false;
        const auto& in = setup.inputs[(size_t) input];
        if (in.kind != InputDef::Kind::midi) { usesOthers = usesOthers || in.isAudio(); return false; }
        if (keyboardOf.count (input) == 0)
        {
            keyboardOf[input] = (int) out.keyboards.size();
            out.keyboards.push_back ({ in.name, {}, -1 });
            soundOf.emplace_back();
        }
        auto& of = soundOf[(size_t) keyboardOf[input]];
        if (of.count (program) == 0)
        {
            auto& sounds = out.keyboards[(size_t) keyboardOf[input]].sounds;
            of[program] = (int) sounds.size();
            for (const auto& to : in.programs[(size_t) program].sends) sends = sends || (to.isUsed() && to.on);
            sounds.push_back (engine.captureProgram (input, program));
        }
        return true;
    };
    for (int i = 0; i < (int) setup.inputs.size(); ++i)         // in the setup's order
    {
        const int start = song.programFor (i);
        if (use (i, start))
        {
            const int k = keyboardOf[i];
            out.keyboards[(size_t) k].start = soundOf[(size_t) k][start];
        }
        for (const auto& m : song.markers)
            for (const auto& a : m.actions)
                if (a.input == i && isOnProgram (a)) use (i, a.program);
    }
    if (out.keyboards.empty()) { error = tr ("This song sets no keyboard's sound, so there is nothing to play. Select it, choose its sounds, and press Capture first."); return false; }

    bool cues = false, triggers = false;
    for (auto& m : song.markers)
    {
        triggers = triggers || m.trigger.kind != MarkerDef::Trigger::Kind::none;
        m.trigger = {};                                 // a key or a pedal of this rig's
        std::vector<ActionDef> kept;
        for (auto a : m.actions)
        {
            if (a.kind == ActionDef::Kind::tempo) { kept.push_back (a); continue; }
            if (! isOnProgram (a)) { cues = cues || a.kind == ActionDef::Kind::midi; continue; }      // a cue to this rig's lights, a mute of the file's
            const auto k = keyboardOf.find (a.input);
            if (k == keyboardOf.end()) continue;
            a.input = k->second;
            if (a.program >= 0)
            {
                const auto& of = soundOf[(size_t) k->second];
                const auto p = of.find (a.program);
                if (p == of.end()) continue;
                a.program = p->second;
            }
            kept.push_back (a);
        }
        m.actions = std::move (kept);
    }
    song.programs.clear();
    for (const auto& k : out.keyboards) song.programs.push_back (k.start);

    // What belongs to this rig, not to the song.
    bool others = false;
    StringArray devices;
    const auto instruments = SfzSynth::installedInstruments (settingsFolder);
    for (auto& k : out.keyboards)
        for (auto& p : k.sounds)
        {
            p.sends.clear();
            p.mappings.erase (std::remove_if (p.mappings.begin(), p.mappings.end(), [] (const MappingDef& m) { return MappingDef::sendOf (m.slot) >= 0; }), p.mappings.end());
            for (auto& s : p.slots)
            {
                s.output = -1;
                s.returnLeft = s.returnRight = -1;
                if (s.isInput()) { others = true; s.targetInput = s.targetProgram = -1; }
                if (s.isExternal()) devices.addIfNotAlreadyThere (s.midiOutName);
            }
            withoutPaths (p, instruments);
        }
    if (sends) notes.add (tr ("The setup's send effects stay with the setup: a sound that goes to one is drier in the file."));
    if (others) notes.add (tr ("An instrument that plays another keyboard's sounds is in the file, but plays nothing until it is pointed at a keyboard there."));
    for (const auto& d : devices) notes.add (tr ("It plays \"{device}\", a MIDI device: whoever opens it needs the same one.", { { "device", d } }));
    if (cues) notes.add (tr ("Messages its parts send to MIDI devices are left out."));
    if (triggers) notes.add (tr ("The keys, buttons and pedals you gave its parts are left out: each player teaches their own."));
    if (usesOthers) notes.add (tr ("An audio input's sounds are left out: the file holds what the keyboards play."));

    if (! song.stems.empty())
    {
        notes.add (tr ("The backing track is left out: its recordings stay on this computer. The song's parts are in the file, stepped through by hand."));
        song.stems.clear();
        song.click = false;
        song.countInBeats = 0;
        song.startSeconds = song.trackBpm = song.firstBeat = 0.0;
        song.transposeTrack = false;
        for (auto& m : song.markers) m.vamp = false;
    }
    song.countInOutput = 0;

    // Every chart, as it is.
    const auto folder = engine.getChartsFolder();
    std::vector<ChartRef> listed;
    std::set<String> have;
    for (const auto& c : song.charts)
    {
        const auto file = folder.getChildFile (c.file);
        if (folder == File() || ! file.existsAsFile()) { notes.add (tr ("The chart \"{chart}\" is not where it was, so it is left out.", { { "chart", c.displayName() } })); continue; }
        if (file.getSize() > maxChart || (int) have.size() >= maxCharts) { notes.add (tr ("The chart \"{chart}\" is too large to send, so it is left out.", { { "chart", c.displayName() } })); continue; }
        if (safeChartName (c.file) != c.file) { notes.add (tr ("The chart \"{chart}\" has a name that cannot be sent, so it is left out.", { { "chart", c.displayName() } })); continue; }
        if (have.count (c.file) == 0)
        {
            Song::ChartFile f { c.file, {} };
            if (! file.loadFileAsData (f.data)) { notes.add (tr ("The chart \"{chart}\" could not be read, so it is left out.", { { "chart", c.displayName() } })); continue; }
            out.charts.push_back (std::move (f));
            have.insert (c.file);
        }
        listed.push_back (c);
    }
    song.charts = std::move (listed);
    return true;
}

bool SongFiles::write (const File& file, const Song& s, String& error)
{
    auto* o = new DynamicObject();
    var v (o);
    o->setProperty ("stagerigSong", 1);
    o->setProperty ("name", s.song.name);
    if (s.about.isNotEmpty()) o->setProperty ("about", s.about);
    o->setProperty ("main", s.main);
    Array<var> keyboards;
    for (const auto& k : s.keyboards)
    {
        auto* ko = new DynamicObject();
        ko->setProperty ("name", k.name);
        ko->setProperty ("start", k.start);
        Array<var> sounds;
        for (const auto& p : k.sounds) sounds.add (p.toVar());
        ko->setProperty ("sounds", sounds);
        keyboards.add (var (ko));
    }
    o->setProperty ("keyboards", keyboards);
    {
        // Its own mix names this setup's inputs and groups by place: it stays here.
        auto song = s.song;
        song.ownMix = false;
        o->setProperty ("song", song.toVar());
    }
    scrub (v, File::getSpecialLocation (File::userHomeDirectory).getFullPathName());

    const auto text = JSON::toString (v);
    ZipFile::Builder zip;
    zip.addEntry (std::make_unique<MemoryInputStream> (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 6, "song.json", Time::getCurrentTime());
    for (const auto& c : s.charts)
        zip.addEntry (std::make_unique<MemoryInputStream> (c.data, false), 6, "charts/" + c.name, Time::getCurrentTime());

    if (! file.getParentDirectory().createDirectory()) { error = tr ("Could not make the folder {folder}", { { "folder", file.getParentDirectory().getFullPathName() } }); return false; }
    TemporaryFile temp (file);                   // whole, or not at all: a file already there is only replaced by a good one
    bool ok = false;
    {
        FileOutputStream out (temp.getFile());
        ok = out.openedOk() && zip.writeToStream (out, nullptr);
        out.flush();
        ok = ok && out.getStatus().wasOk();
    }
    if (! ok || ! temp.overwriteTargetFileWithTemporary())
    {
        error = tr ("Could not write {file} (is the disk full?)", { { "file", file.getFullPathName() } });
        return false;
    }
    return true;
}

bool SongFiles::read (const File& file, const File& settingsFolder, PluginHost& host, Song& out, StringArray& left, String& error, StringArray* standIns)
{
    out = {};
    const String notOne = tr ("{file} is not a StageRig song", { { "file", file.getFileName() } });
    ZipFile zip (file);
    const int at = zip.getIndexOfFileName ("song.json");
    MemoryBlock text;
    if (at < 0 || ! readEntry (zip, at, maxSongText, text)) { error = notOne; return false; }
    const auto v = JSON::parse (text.toString());
    const int made = (int) v.getProperty ("stagerigSong", 0);
    if (! v.isObject() || made < 1) { error = notOne; return false; }
    if (made > 1) { error = tr ("{file} was made by a newer StageRig: update StageRig to open it", { { "file", file.getFileName() } }); return false; }

    auto* keyboards = v.getProperty ("keyboards", var()).getArray();
    if (keyboards == nullptr || keyboards->isEmpty() || keyboards->size() > maxKeyboards || ! v.getProperty ("song", var()).isObject()) { error = notOne; return false; }

    out.song = SongDef::fromVar (v.getProperty ("song", var()));
    out.song.name = v.getProperty ("name", out.song.name).toString();
    if (out.song.name.isEmpty()) out.song.name = file.getFileNameWithoutExtension();
    out.about = v.getProperty ("about", var()).toString();
    out.main = jlimit (0, keyboards->size() - 1, (int) v.getProperty ("main", 0));
    out.song.stems.clear();

    for (int k = 0; k < keyboards->size(); ++k)
    {
        const auto& kv = keyboards->getReference (k);
        Keyboard kb;
        kb.name = kv.getProperty ("name", var()).toString();
        if (kb.name.isEmpty()) kb.name = tr ("Keyboard {n}", { { "n", String (k + 1) } });
        auto* sounds = kv.getProperty ("sounds", var()).getArray();
        kb.start = (int) kv.getProperty ("start", -1);
        if (kb.start < -1 || sounds == nullptr || kb.start >= jmin (sounds->size(), InputDef::numPrograms)) kb.start = -1;
        if (sounds != nullptr)
            for (int p = 0; p < sounds->size() && p < InputDef::numPrograms; ++p)
            {
                ProgramDef def;
                std::vector<std::pair<int, int>> dropped;
                SoundFiles::resolveProgram (sounds->getReference (p), file.getParentDirectory(), settingsFolder, host, def, left, nullptr, standIns, &dropped);
                def.sends.clear();
                // An effect left out: what the parts did to it goes, and those after it move up.
                for (const auto& d : dropped)
                {
                    int playing = kb.start;                     // an action on "whichever is current" is on the sound the parts went to last
                    for (auto& m : out.song.markers)
                    {
                        for (int i = 0; i < (int) m.actions.size();)
                        {
                            auto& a = m.actions[(size_t) i];
                            if (a.input == k && a.kind == ActionDef::Kind::program) playing = a.program;
                            if (a.input == k && a.kind == ActionDef::Kind::effect && a.chain == d.first && (a.program >= 0 ? a.program : playing) == p)
                            {
                                if (a.effect == d.second) { m.actions.erase (m.actions.begin() + i); continue; }
                                if (a.effect > d.second) --a.effect;
                            }
                            ++i;
                        }
                    }
                }
                kb.sounds.push_back (std::move (def));
            }
        out.keyboards.push_back (std::move (kb));
    }
    left.removeDuplicates (false);
    if (standIns != nullptr) standIns->removeDuplicates (false);

    // Only what it has: an action on a keyboard or a sound that is not in the file does nothing.
    for (auto& m : out.song.markers) m.trigger = {};
    for (auto& m : out.song.markers)
        m.actions.erase (std::remove_if (m.actions.begin(), m.actions.end(), [&out] (const ActionDef& a)
        {
            if (a.kind == ActionDef::Kind::tempo) return false;
            return ! isOnProgram (a) || a.input >= (int) out.keyboards.size() || a.program >= (int) out.keyboards[(size_t) a.input].sounds.size();
        }), m.actions.end());
    out.song.programs.clear();
    for (const auto& k : out.keyboards) out.song.programs.push_back (k.start);

    std::vector<ChartRef> listed;
    std::set<String> have, gone;
    for (auto c : out.song.charts)
    {
        const auto name = safeChartName (c.file);
        if (name.isEmpty() || name != c.file || gone.count (name) != 0 || (int) have.size() >= maxCharts) continue;
        if (have.count (name) == 0)
        {
            Song::ChartFile f { name, {} };
            const int entry = zip.getIndexOfFileName ("charts/" + name);
            if (entry < 0 || ! readEntry (zip, entry, maxChart, f.data))
            {
                left.add (tr ("The chart \"{chart}\" (it could not be read)", { { "chart", c.displayName() } }));
                gone.insert (name);
                continue;
            }
            out.charts.push_back (std::move (f));
            have.insert (name);
        }
        listed.push_back (c);
    }
    out.song.charts = std::move (listed);
    return true;
}

//==============================================================================
std::pair<int, int> SongFiles::sharing (const Fit& f)
{
    for (int a = 0; a < (int) f.to.size(); ++a)
        for (int b = a + 1; b < (int) f.to.size(); ++b)
            if (f.to[(size_t) a] >= 0 && f.to[(size_t) a] == f.to[(size_t) b]) return { a, b };
    return { -1, -1 };
}

int SongFiles::lowerOf (const Song& s, int a, int b)
{
    auto named = [&s] (int k, std::initializer_list<const char*> words)
    {
        for (const char* w : words) if (s.keyboards[(size_t) k].name.containsIgnoreCase (w)) return true;
        return false;
    };
    for (const auto& [one, other] : { std::make_pair (a, b), std::make_pair (b, a) })
        if (named (one, { "lower", "bottom", "left" }) || named (other, { "upper", "top", "right" })) return one;
    return b;
}

SongFiles::Fit SongFiles::suggest (const Song& s, const std::vector<InputDef>& inputs)
{
    Fit f;
    f.keep = s.main;
    f.to.assign (s.keyboards.size(), -1);
    std::set<int> taken;
    for (size_t k = 0; k < s.keyboards.size(); ++k)
        for (int i = 0; i < (int) inputs.size(); ++i)
            if (f.to[k] < 0 && inputs[(size_t) i].kind == InputDef::Kind::midi && taken.count (i) == 0 && inputs[(size_t) i].name.equalsIgnoreCase (s.keyboards[k].name))
            {
                f.to[k] = i;
                taken.insert (i);
            }
    std::vector<size_t> order;                                  // the main one first: it gets a keyboard if any does
    order.push_back ((size_t) s.main);
    for (size_t k = 0; k < s.keyboards.size(); ++k) if ((int) k != s.main) order.push_back (k);
    for (auto k : order)
        for (int i = 0; i < (int) inputs.size() && f.to[k] < 0; ++i)
            if (inputs[(size_t) i].kind == InputDef::Kind::midi && taken.count (i) == 0)
            {
                f.to[k] = i;
                taken.insert (i);
            }
    // More keyboards than inputs: the rest share with the main one -- or, where it is the main one that found none, with the first that did.
    int shared = f.to[(size_t) s.main];
    for (const int t : f.to) if (shared < 0) shared = t;
    for (auto& t : f.to) if (t < 0) t = shared;
    return f;
}

//==============================================================================
ProgramDef SongFiles::splitSounds (const ProgramDef* lower, const ProgramDef* upper, const Fit& fit)
{
    ProgramDef both;
    auto add = [&] (const ProgramDef& p, int lo, int hi, int octave, bool pedal)
    {
        const Half half { (int) both.slots.size(), &p };
        const int up = octave * 12;
        for (auto s : p.slots)
        {
            // Zones are of the key played: a side that sounds an octave up is played an octave lower than it was.
            const int low = jmax (lo, s.lowKey - up), high = jmin (hi, s.highKey - up);
            s.lowKey = low <= high ? low : 0;
            s.highKey = low <= high ? high : 0;
            s.transpose += up;
            s.hearsPedal = s.hearsPedal && pedal;
            for (const auto& e : p.effects) s.effects.push_back (e);      // the whole sound's, on this half alone
            both.slots.push_back (std::move (s));
        }
        for (const auto& m : p.mappings)
            for (int s = 0; s < (m.slot < 0 ? (int) p.slots.size() : 1); ++s)
            {
                auto moved = m;
                half.move (moved.slot, moved.effect, s);
                both.mappings.push_back (moved);
            }
        for (const auto& k : p.panel)
            for (int s = 0; s < (k.slot < 0 ? (int) p.slots.size() : 1); ++s)
            {
                auto moved = k;
                int none = -1;
                half.move (moved.slot, none, s);
                moved.targets.clear();
                for (auto t : k.targets)
                {
                    if (t.instrument() >= 0)
                    {
                        if (s > 0) continue;                              // the first copy turns the instruments
                        t.effect = PanelKnob::Target::instrumentTarget (t.instrument() + half.base);
                    }
                    else if (k.slot < 0) t.effect += (int) p.slots[(size_t) s].effects.size();
                    moved.targets.push_back (t);
                }
                both.panel.push_back (std::move (moved));
            }
        for (auto m : p.messages)
        {
            if (m.ownDevice()) m.slot += half.base;
            both.messages.push_back (m);
        }
        if (p.name.isNotEmpty()) both.name = both.name.isEmpty() ? p.name : both.name + " / " + p.name;
        if (both.group.isEmpty()) both.group = p.group;
    };
    if (lower != nullptr) add (*lower, 0, fit.splitKey - 1, fit.lowerOctave, fit.pedal != Fit::Pedal::upper);
    if (upper != nullptr) add (*upper, fit.splitKey, 127, fit.upperOctave, fit.pedal != Fit::Pedal::lower);
    return both;
}

namespace
{
    /** Two of the song's keyboards as one: each pair of sounds that play together is a program. */
    void splitTwo (const SongFiles::Song& s, const SongFiles::Fit& fit, int lower, int upper, int out, SongFiles::Keyboard& kb, std::vector<MarkerDef>& markers)
    {
        std::map<std::pair<int, int>, int> made;
        auto soundOf = [&s] (int k, int p) -> const ProgramDef*
        {
            const auto& sounds = s.keyboards[(size_t) k].sounds;
            return p >= 0 && p < (int) sounds.size() ? &sounds[(size_t) p] : nullptr;
        };
        auto programFor = [&] (int l, int u)
        {
            const std::pair<int, int> pair { l, u };
            if (auto it = made.find (pair); it != made.end()) return it->second;
            kb.sounds.push_back (SongFiles::splitSounds (soundOf (lower, l), soundOf (upper, u), fit));
            return made[pair] = (int) kb.sounds.size() - 1;
        };

        Follow low, high;
        low.program = s.keyboards[(size_t) lower].start;
        high.program = s.keyboards[(size_t) upper].start;
        kb.start = low.program >= 0 || high.program >= 0 ? programFor (low.program, high.program) : -1;

        for (size_t i = 0; i < markers.size(); ++i)
        {
            bool touched = false;
            for (const auto& a : s.song.markers[i].actions)
            {
                touched = low.hears (a, lower) || touched;
                touched = high.hears (a, upper) || touched;
            }
            if (! touched || (low.program < 0 && high.program < 0)) continue;
            /* The whole of both sides each time: a part can be gone to from
               anywhere, and changing one side's sound loads the pair anew. */
            auto& actions = markers[i].actions;
            const int program = programFor (low.program, high.program);
            actions.push_back (programAction (out, program));
            int base = 0;
            for (const auto* side : { &low, &high })
            {
                const auto* sound = soundOf (side == &low ? lower : upper, side->program);
                if (sound == nullptr) continue;
                const Half half { base, sound };
                base += (int) sound->slots.size();
                for (const auto& a : side->live)
                    for (int c = 0; c < (a.kind == ActionDef::Kind::effect && a.chain < 0 ? (int) sound->slots.size() : 1); ++c)
                    {
                        auto moved = a;
                        moved.input = out;
                        moved.program = program;
                        if (a.kind == ActionDef::Kind::effect) half.move (moved.chain, moved.effect, c);
                        else moved.slot += half.base;
                        actions.push_back (moved);
                    }
            }
        }
    }
}

bool SongFiles::fit (const Song& s, const Fit& asked, Fitted& out, String& error)
{
    out = {};
    auto f = asked;
    f.to.resize (s.keyboards.size(), -1);
    f.splitKey = jlimit (1, 127, f.splitKey);

    std::map<int, std::vector<int>> on;                         // input -> the song's keyboards that land there
    for (int k = 0; k < (int) f.to.size(); ++k) if (f.to[(size_t) k] >= 0) on[f.to[(size_t) k]].push_back (k);
    for (auto& [input, ks] : on)
    {
        ignoreUnused (input);
        if (ks.size() < 2 || f.share != Share::onePart) continue;
        const int keep = std::find (ks.begin(), ks.end(), f.keep) != ks.end() ? f.keep : ks.front();
        ks = { keep };
    }
    if (on.empty()) { error = tr ("Choose a keyboard to play the song on."); return false; }
    for (const auto& [input, ks] : on)
        if (ignoreUnused (input), f.share == Share::split && ks.size() > 2) { error = tr ("A keyboard can be split between two of the song's, not {n}.", { { "n", String ((int) ks.size()) } }); return false; }

    out.song = s.song;
    out.song.programs.clear();

    const bool takingTurns = f.share == Share::turns && std::any_of (on.begin(), on.end(), [] (const auto& e) { return e.second.size() > 1; });
    if (takingTurns)
    {
        /* Every part once for each keyboard that shares, in their order, the
           main one's first: Next part goes from one to the other. The other
           inputs do what the part said each time. */
        std::vector<int> order;
        for (const auto& [input, ks] : on)
        {
            ignoreUnused (input);
            if (ks.size() < 2) continue;
            if (! order.empty()) { error = tr ("Only one keyboard can take turns between the song's parts."); return false; }
            order = ks;
        }
        if (auto it = std::find (order.begin(), order.end(), s.main); it != order.end()) std::rotate (order.begin(), it, it + 1);

        std::map<int, std::pair<int, int>> at;                  // the song's keyboard -> its place in `out`, and where its sounds begin there
        for (const auto& [input, ks] : on)
        {
            Keyboard kb;
            for (int k : ks)
            {
                at[k] = { (int) out.keyboards.size(), (int) kb.sounds.size() };
                if (kb.name.isEmpty()) kb.name = s.keyboards[(size_t) k].name;
                for (const auto& p : s.keyboards[(size_t) k].sounds) kb.sounds.push_back (p);
            }
            out.inputs.push_back (input);
            out.keyboards.push_back (std::move (kb));
        }

        std::map<int, Follow> follow;
        for (const auto& [k, where] : at) { ignoreUnused (where); follow[k].program = s.keyboards[(size_t) k].start; }
        auto soundAt = [&] (int k, std::vector<ActionDef>& actions)
        {
            const auto& fw = follow[k];
            if (fw.program < 0) return;
            const auto [where, base] = at[k];
            actions.push_back (programAction (where, base + fw.program));
            for (auto a : fw.live) { a.input = where; a.program += base; actions.push_back (a); }
        };
        auto isSharing = [&] (int k) { return std::find (order.begin(), order.end(), k) != order.end(); };

        std::vector<MarkerDef> markers, from = s.song.markers;
        const bool noParts = from.empty();
        if (noParts) from.emplace_back();
        for (const auto& m : from)
        {
            for (const auto& a : m.actions) for (auto& [k, fw] : follow) fw.hears (a, k);
            for (int turn : order)
            {
                if (follow[turn].program < 0) continue;
                MarkerDef part;
                part.name = noParts ? s.keyboards[(size_t) turn].name : m.name + " - " + s.keyboards[(size_t) turn].name;
                part.fadeSeconds = m.fadeSeconds;
                for (const auto& [k, fw] : follow) { ignoreUnused (fw); if (k == turn || ! isSharing (k)) soundAt (k, part.actions); }
                for (const auto& a : m.actions) if (a.kind == ActionDef::Kind::tempo) part.actions.push_back (a);
                markers.push_back (std::move (part));
            }
        }
        out.song.markers = std::move (markers);
        // Stepped by hand: nothing to count the parts against.
        out.song.click = false;
        out.song.countInBeats = 0;

        for (const auto& [k, where] : at)
        {
            auto& kb = out.keyboards[(size_t) where.first];
            if (const int start = s.keyboards[(size_t) k].start; start >= 0 && (kb.start < 0 || (! order.empty() && k == order.front()))) kb.start = where.second + start;
        }
    }
    else
    {
        for (auto& m : out.song.markers)
            m.actions.erase (std::remove_if (m.actions.begin(), m.actions.end(), isOnProgram), m.actions.end());
        // A part's tempo is said after its sounds, as the parts window lists them.
        std::vector<std::vector<ActionDef>> rest;
        for (auto& m : out.song.markers) { rest.push_back (std::move (m.actions)); m.actions.clear(); }

        for (const auto& [input, ks] : on)
        {
            const int where = (int) out.keyboards.size();
            Keyboard kb;
            if (ks.size() == 1)
            {
                kb = s.keyboards[(size_t) ks.front()];
                for (size_t i = 0; i < out.song.markers.size(); ++i)
                    for (auto a : s.song.markers[i].actions)
                        if (isOnProgram (a) && a.input == ks.front()) { a.input = where; out.song.markers[i].actions.push_back (a); }
            }
            else
            {
                const int lower = f.lower == ks[0] || f.lower == ks[1] ? f.lower : lowerOf (s, ks[0], ks[1]);
                const int upper = lower == ks[0] ? ks[1] : ks[0];
                kb.name = s.keyboards[(size_t) lower].name + " / " + s.keyboards[(size_t) upper].name;
                splitTwo (s, f, lower, upper, where, kb, out.song.markers);
            }
            out.inputs.push_back (input);
            out.keyboards.push_back (std::move (kb));
        }
        for (size_t i = 0; i < out.song.markers.size(); ++i)
            for (const auto& a : rest[i]) out.song.markers[i].actions.push_back (a);
    }
    for (const auto& k : out.keyboards) out.song.programs.push_back (k.start);
    return true;
}

//==============================================================================
int SongFiles::place (Engine& engine, const Song& s, const Fitted& fitted, String& error)
{
    const auto& setup = engine.getSetup();

    // Somewhere empty for every sound, before anything is put anywhere.
    std::vector<std::vector<int>> numbers;
    for (size_t k = 0; k < fitted.keyboards.size(); ++k)
    {
        const int input = fitted.inputs[k];
        if (input < 0 || input >= (int) setup.inputs.size()) { error = tr ("That keyboard is not in the setup any more."); return -1; }
        const auto& in = setup.inputs[(size_t) input];
        std::vector<int> found;
        for (int p = 0; p < InputDef::numPrograms && found.size() < fitted.keyboards[k].sounds.size(); ++p)
            if (in.programs[(size_t) p].isEmpty() && in.programs[(size_t) p].name.isEmpty() && p != in.currentProgram) found.push_back (p);
        if (found.size() < fitted.keyboards[k].sounds.size())
        {
            error = tr ("{keyboard} has too few empty sounds left for this song: it needs {n}.", { { "keyboard", in.name }, { "n", String ((int) fitted.keyboards[k].sounds.size()) } });
            return -1;
        }
        numbers.push_back (std::move (found));
    }

    auto song = fitted.song;

    // The charts, beside the setup's own; a name in use gets a number, unless it is the same chart again.
    std::map<String, String> chartAs;
    const auto folder = engine.getChartsFolder();
    if (! s.charts.empty())
    {
        if (folder == File() || ! folder.createDirectory()) { error = tr ("Could not make the folder for the song's charts."); return -1; }
        std::vector<File> made;
        for (const auto& c : s.charts)
        {
            const auto name = safeChartName (c.name);
            if (name.isEmpty()) continue;
            auto dest = folder.getChildFile (name);
            MemoryBlock there;
            const bool same = dest.existsAsFile() && dest.getSize() == (int64) c.data.getSize() && dest.loadFileAsData (there) && there == c.data;
            if (! same)
            {
                if (dest.exists()) dest = folder.getNonexistentChildFile (dest.getFileNameWithoutExtension(), dest.getFileExtension(), true);
                if (! dest.replaceWithData (c.data.getData(), c.data.getSize()))
                {
                    for (const auto& f : made) f.deleteFile();
                    error = tr ("Could not write the chart {file} (is the disk full?)", { { "file", dest.getFullPathName() } });
                    return -1;
                }
                made.push_back (dest);
            }
            chartAs[c.name] = dest.getFileName();
        }
    }
    song.charts.erase (std::remove_if (song.charts.begin(), song.charts.end(), [&] (ChartRef& c)
    {
        const auto it = chartAs.find (c.file);
        if (it == chartAs.end()) return true;
        if (c.title.isEmpty() && it->second != c.file) c.title = c.file;
        c.file = it->second;
        return false;
    }), song.charts.end());

    for (size_t k = 0; k < fitted.keyboards.size(); ++k)
        for (size_t p = 0; p < fitted.keyboards[k].sounds.size(); ++p)
        {
            auto def = fitted.keyboards[k].sounds[p];
            if (def.name.isEmpty()) def.name = song.name;
            engine.replaceProgram (fitted.inputs[k], numbers[k][p], def);
        }

    song.programs.assign (setup.inputs.size(), -1);
    for (size_t k = 0; k < fitted.keyboards.size(); ++k)
        if (const int start = fitted.keyboards[k].start; start >= 0) song.programs[(size_t) fitted.inputs[k]] = numbers[k][(size_t) start];
    for (auto& m : song.markers)
        for (auto& a : m.actions)
            if (isOnProgram (a))
            {
                const auto k = (size_t) a.input;
                a.input = fitted.inputs[k];
                if (a.program >= 0) a.program = numbers[k][(size_t) a.program];
            }
    return engine.addSong (song);
}

} // namespace perf
