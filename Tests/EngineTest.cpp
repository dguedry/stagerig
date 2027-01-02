// Headless integration test: loads a real LV2 instrument, routes MIDI through the
// engine and checks audio, program changes, mappings and learn.
#include <cstring>
#include "../Source/Loudness.h"
#include "Engine.h"
#include "OscControl.h"
#include "TempoDetect.h"
#include "Stretch.h"
#include "MidiFx.h"
#include "Charts.h"
#include <ableton/Link.hpp>
#include "PluginIcons.h"
#include "MappingSuggestions.h"
#include "ClapPluginFormat.h"
#include "RemotePlugin.h"
#include "GmSynth.h"
#include "GmMixer.h"
#include "SamplerPluginFormat.h"
#include "SoundFiles.h"
#include "SongFiles.h"
#include "SongFileWindows.h"
#include "Theme.h"
#include "SfzSynth.h"
#include "DecentSampler.h"
#include "MidiEditor.h"
#include "StagePanel.h"
#include "SoundBrowser.h"
#include "SoundFinder.h"
#include "PluginFinder.h"
#include "SoundIndex.h"
#include "SoundsPacks.h"
#include "PanelParams.h"
#include "PropertyExchange.h"
#include "PluginWatch.h"
#include "VoiceEffects.h"
#include "ChordFollow.h"
#include <juce_events/juce_events.h>
#include <cstdio>
#include <map>
#include <thread>
#include <chrono>
#include <cmath>
#include <set>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#if defined (SYS_pidfd_open) && defined (SYS_pidfd_getfd)
 #define HAVE_PIDFD 1
#endif

#include "Surfaces.h"
#include "ControlMaps.h"
#include "PluginId.h"
#include "LowLatency.h"

using namespace perf;
using namespace juce;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } else std::printf ("ok   %s\n", #cond); } while (0)

namespace
{
    constexpr int kBlock = 512;

    void pump (int ms)
    {
        MessageManager::getInstance()->runDispatchLoopUntil (ms);
    }

    /** Renders `blocks` blocks and returns the peak RMS across them. */
    float render (Engine& e, int blocks)
    {
        AudioBuffer<float> buf (2, kBlock);
        float peakRms = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            e.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, kBlock);
            peakRms = jmax (peakRms, buf.getRMSLevel (0, 0, kBlock), buf.getRMSLevel (1, 0, kBlock));
        }
        return peakRms;
    }

    struct TestListener : public Engine::Listener
    {
        int learnInput = -1, learnNumber = -1; MappingDef::Source learnSource = MappingDef::Source::CC;
        int programChangedInput = -1, programChangedTo = -1;
        void learnReceived (int i, MappingDef::Source s, int n) override { learnInput = i; learnSource = s; learnNumber = n; }
        void programChanged (int i, int p) override { programChangedInput = i; programChangedTo = p; }
        void statusMessage (const String& s) override { std::printf ("     [status] %s\n", s.toRawUTF8()); }
        int knobTurned = -1, knobValue = -1;
        float knobExact = -2.0f;
        void surfaceKnob (int, int knob, int value, bool, float exact) override { knobTurned = knob; knobValue = value; knobExact = exact; }
    };
}

/** STAGERIG_TEST_KONTROL_SECONDS=n: drives a real Komplete Kontrol MK1 for n
    seconds instead of the tests -- the lights in moving colours, a program
    and eight knobs on its screens, every knob (moving its screen's bars),
    touch and button printed as it comes, and unplugging and plugging in again
    followed -- to try the driver on the keyboard itself. */
static int probeKompleteKontrol (int seconds)
{
    std::unique_ptr<KompleteKontrolMk1> kk;
    String said;
    const auto end = Time::getMillisecondCounter() + (uint32) seconds * 1000;
    uint32 nextLook = 0, nextColours = 0;
    int phase = 0;
    std::vector<ControlSurface::Touch> touches;
    // What its screens show: a program, and eight knobs to turn.
    SurfaceView view;
    view.program = 12; view.programName = "Grand Piano Ballad";
    const char* names[] = { "Filter Cutoff", "Resonance", "Attack", "Release", "Reverb Mix", "Chorus", "Volume", "Pan" };
    for (int k = 0; k < SurfaceView::numKnobs; ++k)
    {
        view.knobNames[(size_t) k] = names[k];
        view.knobLevels[(size_t) k] = 0.5f;
        view.knobValues[(size_t) k] = "50 %";
    }
    while (Time::getMillisecondCounter() < end)
    {
        const auto now = Time::getMillisecondCounter();
        if (kk != nullptr && ! kk->isConnected()) { std::printf ("kontrol: gone\n"); kk.reset(); }
        if (kk == nullptr && now >= nextLook)
        {
            nextLook = now + 1000;
            for (const auto& d : KompleteKontrolMk1::find())
            {
                String error;
                auto k = std::make_unique<KompleteKontrolMk1> (d, error);
                if (k->opened()) { std::printf ("kontrol: opened %s at %s\n", k->getName().toRawUTF8(), d.path.toRawUTF8()); kk = std::move (k); nextColours = 0; break; }
                if (error != said) std::printf ("kontrol: %s\n", error.toRawUTF8());
                said = error;
            }
        }
        if (kk != nullptr)
        {
            if (now >= nextColours)
            {
                // Every C red, the rest in a colour that changes every three seconds.
                static const uint32 others[] = { 0x0000ff, 0x00ff00, 0xffff00, 0xff00ff };
                for (int n = 0; n < 128; ++n) view.keyColours[(size_t) n] = n % 12 == 0 ? 0xff0000 : others[phase % 4];
                ++phase;
                nextColours = now + 3000;
            }
            touches.clear();
            kk->takeTouches (touches);
            for (const auto& t : touches)
            {
                if (t.type == ControlSurface::Touch::knob)
                {
                    // Each knob moves its screen's bars and value.
                    auto& level = view.knobLevels[(size_t) t.index];
                    level = jlimit (0.0f, 1.0f, level + t.amount);
                    view.knobValues[(size_t) t.index] = String (roundToInt (level * 100.0f)) + " %";
                }
                if (t.type == ControlSurface::Touch::knob)            std::printf ("kontrol: knob %d turned %+.3f\n", t.index + 1, t.amount);
                else if (t.type == ControlSurface::Touch::knobTouch)  std::printf ("kontrol: knob %d %s\n", t.index + 1, t.down ? "touched" : "let go");
                else                                                  std::printf ("kontrol: %s %s\n", SurfaceHub::describeControl (t.id).toRawUTF8(), t.down ? "pressed" : "released");
            }
            kk->show (view);
            if (const auto p = kk->getProblem(); p != said && p.isNotEmpty()) { std::printf ("kontrol: PROBLEM %s\n", p.toRawUTF8()); said = p; }
        }
        std::fflush (stdout);
        Thread::sleep (20);
    }
    std::printf ("kontrol: done\n");
    return 0;
}

/* STAGERIG_TEST_CROSS=<from plugin file>,<to plugin file>[,<program>]: a sound made
   with one version of a plugin, opened where only another is installed, the
   way a shared sound is. The first is loaded and put on a program of its own
   (the 6th unless given), saved as a sound file, and read back with a host that
   knows only the second; then the second plays it, and both plugins' own state
   is printed side by side (a JUCE plugin's attributes), with whether the
   program carried over. Run by hand with plugins of this computer's. */
static int probeCrossVersion (const String& list)
{
    const auto parts = StringArray::fromTokens (list, ",", {});
    if (parts.size() < 2) { std::printf ("cross: give two plugin files\n"); return 1; }
    const int programIndex = parts.size() > 2 ? parts[2].getIntValue() : 5;
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigCross-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts; opts.applicationName = "StageRigCross"; opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0;) pump (20); };
    auto describe = [&] (const String& path) -> std::unique_ptr<PluginDescription>
    {
        OwnedArray<PluginDescription> found;
        for (auto* fmt : host.getFormatManager().getFormats())
            if (fmt->fileMightContainThisPluginType (path)) fmt->findAllTypesForFile (found, path);
        for (auto* d : found) if (d->isInstrument) return std::make_unique<PluginDescription> (*d);
        return {};
    };
    const auto from = describe (parts[0].trim()), to = describe (parts[1].trim());
    if (from == nullptr || to == nullptr) { std::printf ("cross: could not describe both plugins\n"); return 1; }
    std::printf ("cross: %s (%s) -> %s (%s)\n", from->name.toRawUTF8(), from->pluginFormatName.toRawUTF8(), to->name.toRawUTF8(), to->pluginFormatName.toRawUTF8());
    auto attributes = [] (const MemoryBlock& raw)
    {
        auto xml = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize());
        if (xml == nullptr) return String ("(not a JUCE XML state: ") + String (raw.getSize()) + " bytes, begins " + String::toHexString (raw.getData(), jmin (8, (int) raw.getSize())) + ")";
        String out = "<" + xml->getTagName();
        for (int i = 0; i < xml->getNumAttributes() && i < 12; ++i) out << " " << xml->getAttributeName (i) << "=" << xml->getAttributeValue (i).substring (0, 24);
        return out + ">";
    };

    String err;
    engine.clearProgram (0, 0); engine.selectProgram (0, 0); settle();
    if (! engine.addSlot (0, 0, *from, err)) { std::printf ("cross: %s did not load: %s\n", from->name.toRawUTF8(), err.toRawUTF8()); return 1; }
    settle();
    auto* src = engine.getPlugin (0, 0, 0);
    const auto names = src != nullptr ? src->getProgramNames() : StringArray();
    std::printf ("cross: the first has %d programs; choosing %d, \"%s\"\n", names.size(), programIndex, names[programIndex].toRawUTF8());
    CHECK (src != nullptr && engine.setPluginProgram (0, 0, 0, -1, programIndex, names[programIndex]).isEmpty());
    settle();
    auto made = engine.captureProgram (0, 0);
    MemoryBlock rawFrom;
    const bool gotFrom = made.slots.size() == 1 && rawSoundFromState (made.slots[0].state, from->pluginFormatName, rawFrom);
    std::printf ("cross: the first's sound: %s\n", gotFrom ? attributes (rawFrom).toRawUTF8() : "(could not be read out of its state)");
    made.name = "Cross";
    made.slots[0].plugin.fileOrIdentifier = "/nowhere/" + File (made.slots[0].plugin.fileOrIdentifier).getFileName();
    made.slots[0].plugin.uniqueId = 0;            // the other computer knows it by name only
    const auto file = scratch.getChildFile (String ("Cross") + SoundFiles::extension);
    CHECK (SoundFiles::write (file, made, "Synths", "", err));
    engine.clearProgram (0, 0);

    PluginHost other (settings);
    other.getKnownPlugins().clear();
    other.getKnownPlugins().addType (*to);
    ProgramDef got; StringArray left, standIns;
    CHECK (SoundFiles::read (file, File(), other, got, left, err, nullptr, &standIns));
    std::printf ("cross: read back: %s; %s\n", left.isEmpty() ? "nothing left out" : left.joinIntoString ("; ").toRawUTF8(), standIns.joinIntoString ("; ").toRawUTF8());
    if (got.slots.empty()) return 1;
    engine.clearProgram (0, 1); engine.selectProgram (0, 1); settle();
    engine.replaceProgram (0, 1, got);
    settle();
    const auto note = engine.getPluginLoadError (0, 1, 0);
    auto* dst = engine.getPlugin (0, 1, 0);
    MemoryBlock after, rawTo;
    const bool gotTo = dst != nullptr && dst->getState (after, 10000) && rawSoundFromState (after, to->pluginFormatName, rawTo);
    std::printf ("cross: the second's sound: %s\n", gotTo ? attributes (rawTo).toRawUTF8() : "(could not be read out of its state)");
    if (note.isNotEmpty()) std::printf ("cross: the second said: %s\n", note.toRawUTF8());
    auto program = [] (const MemoryBlock& raw) { auto x = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize()); return x != nullptr ? x->getStringAttribute ("currentProgram", "?") : String ("?"); };
    const bool same = gotFrom && gotTo && program (rawFrom) == program (rawTo) && program (rawTo) != "?";
    std::printf ("cross: %s\n", same ? "the program carried over" : "the program did NOT carry over");
    engine.clearProgram (0, 1);
    return same ? 0 : 1;
}

/* STAGERIG_TEST_BENCH=<file>[,<file>...]: where a block's time goes. Each file
   (an .sfz for the built-in sampler, a .clap, a .vst3 -- a bridged one too) is
   loaded alone into a program, given a held chord, and rendered for a while at
   64 and at 128 samples, paced in real time as a device would call; then all
   of them together in one program. Printed per case: the block period, the
   render time's median, 90th and 99th percentiles and worst, and how many
   blocks the engine counted late (a plugin past 85 % of the period). Nothing
   is opened on the audio device. */
static int benchBlocks (const String& list)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigBench-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigBench";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0;) pump (20); };

    // What to load, each as a description
    std::vector<std::pair<String, PluginDescription>> items;
    for (auto path : StringArray::fromTokens (list, ",", {}))
    {
        const File f (path.trim());
        if (! f.exists()) { std::printf ("bench: no such file: %s\n", f.getFullPathName().toRawUTF8()); continue; }
        if (f.hasFileExtension ("sfz") || f.hasFileExtension ("dspreset")) { items.push_back ({ f.getFileNameWithoutExtension() + " (built-in sampler)", SamplerPluginFormat::describe (f) }); continue; }
        OwnedArray<PluginDescription> found;
        for (auto* fmt : host.getFormatManager().getFormats())
            if (fmt->fileMightContainThisPluginType (f.getFullPathName())) fmt->findAllTypesForFile (found, f.getFullPathName());
        const PluginDescription* pick = nullptr;
        for (auto* d : found) if (d->isInstrument && (pick == nullptr || d->name.length() < pick->name.length())) pick = d;
        if (pick == nullptr) { std::printf ("bench: no instrument in %s\n", f.getFullPathName().toRawUTF8()); continue; }
        const bool bridged = f.getFullPathName().containsIgnoreCase ("yabridge");
        items.push_back ({ pick->name + " (" + pick->pluginFormatName + (bridged ? ", Windows, through Wine" : "") + ")", *pick });
    }
    if (items.empty()) { std::printf ("bench: nothing to load\n"); return 1; }

    std::vector<int> benchInputs { 0 };
    auto run = [&] (const String& label, int block, int blocks)
    {
        const double period = block / 48000.0;
        AudioBuffer<float> buf (2, block);
        // Playing: a chord held throughout
        for (const int i : benchInputs) for (const int n : { 48, 55, 64 }) engine.injectMidi (i, MidiMessage::noteOn (1, n, (uint8) 100));
        for (int b = 0; b < 50; ++b) { buf.clear(); engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, block); std::this_thread::sleep_for (std::chrono::duration<double> (period)); }
        const int lateBefore = engine.getLateBlockCount();
        std::vector<double> us; us.reserve ((size_t) blocks);
        auto next = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            next += std::chrono::duration_cast<std::chrono::steady_clock::duration> (std::chrono::duration<double> (period));
            buf.clear();
            const auto t0 = std::chrono::steady_clock::now();
            engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, block);
            us.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count());
            std::this_thread::sleep_until (next);
        }
        for (const int i : benchInputs) for (const int n : { 48, 55, 64 }) engine.injectMidi (i, MidiMessage::noteOff (1, n));
        for (int b = 0; b < 20; ++b) { buf.clear(); engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, block); }
        std::sort (us.begin(), us.end());
        auto at = [&] (double q) { return us[(size_t) jlimit (0, (int) us.size() - 1, (int) (q * (double) us.size()))]; };
        std::printf ("  %-44s %4d smp (%6.0f us)  median %6.0f  p90 %6.0f  p99 %6.0f  worst %7.0f us  late %d of %d\n",
                     label.toRawUTF8(), block, period * 1e6, at (0.5), at (0.9), at (0.99), us.back(), engine.getLateBlockCount() - lateBefore, blocks);
    };

    std::printf ("bench: %d instrument(s); the render thread is %s\n", (int) items.size(), LowLatency::currentThreadIsRealtime() || LowLatency::makeCurrentThreadRealtime (85) ? "realtime" : "not realtime");
    for (const int block : { 64, 128 })
    {
        engine.clearProgram (0, 0); engine.selectProgram (0, 0); settle();
        run ("(no plugin: the engine alone)", block, 1500);
    }
    for (const auto& item : items)
    {
        engine.clearProgram (0, 0); engine.selectProgram (0, 0); settle();
        String err;
        if (! engine.addSlot (0, 0, item.second, err)) { std::printf ("  %s: could not load: %s\n", item.first.toRawUTF8(), err.toRawUTF8()); continue; }
        settle();
        if (! engine.isPluginAlive (0, 0, 0)) { std::printf ("  %s: not alive after loading\n", item.first.toRawUTF8()); continue; }
        for (const int block : { 64, 128 }) run (item.first, block, 1500);
    }
    if (items.size() > 1)
    {
        engine.clearProgram (0, 0); engine.selectProgram (0, 0); settle();
        String err;
        for (const auto& item : items) engine.addSlot (0, 0, item.second, err);
        settle();
        for (const int block : { 64, 128 }) run ("all of them, one program, layered", block, 1500);

        // The same instruments, one to an input: three keyboards, each with its own sound
        engine.clearProgram (0, 0); engine.selectProgram (0, 0); settle();
        std::vector<int> ins { 0 };
        while (ins.size() < items.size()) ins.push_back (engine.addInput ("Bench " + String ((int) ins.size() + 1)));
        for (size_t i = 0; i < items.size(); ++i) { engine.selectProgram (ins[i], 0); engine.addSlot (ins[i], 0, items[i].second, err); }
        settle();
        benchInputs = ins;
        for (const int block : { 64, 128 }) run ("all of them, one input each", block, 1500);
        benchInputs = { 0 };
    }
    engine.clearProgram (0, 0);
    return 0;
}

/* STAGERIG_TEST_GROUPS=1: finds this computer's NKS sounds and prints, for
   each plugin in the rig's plugin list that has any, the groups Sounds...
   shows them in. Only reads files; starts no plugin. */
static int probeGroups()
{
    ControlMapLibrary library (File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-nks-probe"));
    library.startNksSearch (ControlMapLibrary::defaultNksFolders());
    if (! library.waitForNks (600000)) { std::printf ("groups: the search did not finish\n"); return 1; }
    KnownPluginList list;
    if (auto xml = parseXML (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* kp = v->getChildByName ("KNOWNPLUGINS")) list.recreateFromXml (*kp);
    for (const auto& d : list.getTypes())
    {
        auto sounds = library.soundsFor (d);
        if (sounds.empty()) continue;
        const auto groups = nksGroupsFor (sounds);
        std::printf ("%s (%s): %d sounds\n", d.name.toRawUTF8(), d.pluginFormatName.toRawUTF8(), (int) sounds.size());
        StringArray order; std::map<String, int> count;
        for (const auto& g : groups) { const auto k = g.joinIntoString (" > "); if (count[k]++ == 0) order.add (k); }
        for (const auto& k : order) std::printf ("    %5d  %s\n", count[k], k.isEmpty() ? "(no group)" : k.toRawUTF8());
    }
    return 0;
}

/* STAGERIG_TEST_NKS=<part of a plugin's name>: finds this computer's NKS
   presets, then loads each plugin of that name from the rig's plugin list and
   prints how its maker's knobs were found among its parameters. */
static int probeNks (const String& wanted)
{
    const auto t0 = Time::getMillisecondCounterHiRes();
    ControlMapLibrary library (File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-nks-probe"));
    const auto folders = ControlMapLibrary::defaultNksFolders();
    for (const auto& f : folders) std::printf ("nks: looking in %s\n", f.getFullPathName().toRawUTF8());
    library.startNksSearch (folders);
    if (! library.waitForNks (600000)) { std::printf ("nks: the search did not finish\n"); return 1; }
    std::printf ("nks: search done in %.1f s\n", (Time::getMillisecondCounterHiRes() - t0) / 1000.0);

    KnownPluginList list;
    File settingsFile = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings");
    if (auto xml = parseXML (settingsFile))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* kp = v->getChildByName ("KNOWNPLUGINS")) list.recreateFromXml (*kp);
    for (const auto& d : list.getTypes())
    {
        if (! d.name.containsIgnoreCase (wanted)) continue;
        const auto* nks = library.findNks (d);
        if (nks == nullptr) { std::printf ("nks: %s (%s): no NKS presets\n", d.name.toRawUTF8(), d.pluginFormatName.toRawUTF8()); continue; }
        std::printf ("nks: %s (%s %s): pages of \"%s\" from %s, %s ids, matched %d\n", d.name.toRawUTF8(), d.pluginFormatName.toRawUTF8(),
                     d.manufacturerName.toRawUTF8(), nks->name.toRawUTF8(), nks->product.toRawUTF8(), nks->vst3Ids ? "VST3" : "VST2", nks->matches (d));
        RemotePlugin plugin;
        String error;
        if (! plugin.load (d, 48000.0, 256, error)) { std::printf ("nks:   could not load it: %s\n", error.toRawUTF8()); continue; }
        const auto& params = plugin.getParameters();
        const auto map = controlMapFromNks (*nks, d, params);
        int asked = 0, got = 0;
        for (const auto& np : nks->pages) for (const auto& k : np.knobs) if (k.paramId.isNotEmpty()) ++asked;
        for (const auto& mp : map.pages) for (const auto& k : mp.knobs) if (! k.isEmpty()) ++got;
        std::printf ("nks:   %d parameters; %d of %d knobs found\n", (int) params.size(), got, asked);
        const bool aligned = map.pages.size() == nks->pages.size();
        for (size_t pi = 0; pi < nks->pages.size(); ++pi)
        {
            std::printf ("nks:   page \"%s\"\n", nks->pages[pi].name.toRawUTF8());
            for (size_t ki = 0; ki < nks->pages[pi].knobs.size(); ++ki)
            {
                const auto& k = nks->pages[pi].knobs[ki];
                if (k.paramId.isEmpty()) continue;
                const ControlKnob* hit = aligned && ki < map.pages[pi].knobs.size() && ! map.pages[pi].knobs[ki].isEmpty() ? &map.pages[pi].knobs[ki] : nullptr;
                std::printf ("nks:     %-12s %-12s id %-11s -> %s\n", k.paramName.toRawUTF8(), k.label.toRawUTF8(), k.paramId.toRawUTF8(),
                             hit != nullptr ? ("\"" + hit->paramName + "\" (" + hit->paramId + ")").toRawUTF8() : aligned ? "NOT FOUND" : "(pages dropped)");
            }
        }
    }
    return 0;
}

/** STAGERIG_TEST_PLUGINS_PACK=<a "StageRig Plugins" folder>: the free-plugins pack
    as built, before it is installed. Called before the host starts (LV2_PATH is
    read then); empty = not asked for. */
static String builtPluginsPack()
{
    const String packDir (std::getenv ("STAGERIG_TEST_PLUGINS_PACK") != nullptr ? std::getenv ("STAGERIG_TEST_PLUGINS_PACK") : "");
    if (packDir.isNotEmpty())
    {
        const auto was = SystemStats::getEnvironmentVariable ("LV2_PATH", "~/.lv2:/usr/lib/lv2:/usr/local/lib/lv2");
        ::setenv ("LV2_PATH", (File (packDir).getChildFile ("lv2").getFullPathName() + ":" + was).toRawUTF8(), 1);
    }
    return packDir;
}

/** The free-plugins pack's plugins into the host's list, the built pack's (above) first. */
static void knowPackPlugins (PluginHost& host, const String& packDir)
{
    for (auto* f : host.getFormatManager().getFormats())
    {
        auto folders = PluginHost::packPluginFolders (f->getName());
        if (packDir.isNotEmpty() && (f->getName() == "VST3" || f->getName() == "LV2" || f->getName() == "CLAP"))
            folders.insert (0, File (packDir).getChildFile (f->getName().toLowerCase()));
        for (const auto& folder : folders)
            for (const auto& bundle : folder.findChildFiles (File::findFilesAndDirectories, false))
            {
                OwnedArray<PluginDescription> types;
                f->findAllTypesForFile (types, bundle.getFullPathName());
                for (auto* t : types) host.getKnownPlugins().addType (*t);
            }
    }
    // The pack as built counts as the pack: its copy of a plugin wins, as it does installed.
    if (packDir.isNotEmpty())
        for (const auto& d : host.getKnownPlugins().getTypes())
            if (! d.fileOrIdentifier.startsWith (packDir) && (d.pluginFormatName == "VST3" || d.pluginFormatName == "CLAP"))
                for (const auto& o : host.getKnownPlugins().getTypes())
                    if (o.fileOrIdentifier.startsWith (packDir) && stablePluginId (o) == stablePluginId (d)) { host.getKnownPlugins().removeType (d); break; }
    host.preferPackPlugins();
}

/** setBfree publishes no parameters: the plugin process makes its controllers into some
    (MidiControls.h). Turned, they must be heard, be saved, and be read back when the organ
    is moved by something else -- and a panel knob must turn an instrument and an effect
    together. Skipped where the organ is not installed. STAGERIG_TEST_ORGAN=1 runs only this. */
static void checkOrganControls()
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigOrganTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigOrganTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    builtPluginsPack();
    PluginHost host (settings);
    auto find = [&host] (const String& uri)
    {
        OwnedArray<PluginDescription> types;
        for (auto* f : host.getFormatManager().getFormats())
            if (f->getName() == "LV2") f->findAllTypesForFile (types, uri);
        return types.isEmpty() ? PluginDescription() : *types[0];
    };
    const auto organ = find ("http://gareus.org/oss/lv2/b_synth"), whirl = find ("http://gareus.org/oss/lv2/b_whirl#extended");
    if (organ.name.isEmpty() || whirl.name.isEmpty()) { std::printf ("     (setBfree or x42 Whirl not installed: organ controls not checked)\n"); return; }

    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
    ProgramDef def;
    def.name = "Organ";
    SlotDef sd; sd.plugin = organ; def.slots.push_back (sd);
    EffectDef ed; ed.plugin = whirl; def.effects.push_back (ed);
    engine.replaceProgram (0, 0, def);
    engine.selectProgram (0, 0);
    settle();
    auto* o = engine.getPlugin (0, 0, 0);
    auto* w = engine.getPlugin (0, 0, -1, 0);
    CHECK (o != nullptr && w != nullptr);
    if (o == nullptr || w == nullptr) return;
    std::printf ("     organ: %d controls; Whirl: %d\n", (int) o->getParameters().size(), (int) w->getParameters().size());
    CHECK (o->getParameters().size() == 34 && w->getParameters().size() > 30);
    auto at = [&] (RemotePlugin* p, const String& id) { float v = -1.0f; p->fetchParameterValue (p->findParameterIndex (id), v); return v; };
    auto named = [] (RemotePlugin* p, const String& n) { for (const auto& i : p->getParameters()) if (i.name == n) return i; return ParamInfo(); };
    CHECK (o->parameterText (o->findParameterIndex ("upper.drawbar16"), 1.0f) == "8");
    CHECK (o->parameterText (o->findParameterIndex ("vibrato.knob"), 1.0f) == "C3");
    CHECK (std::abs (at (o, "reverb.mix") - 0.1f) < 0.02f);        // read from the organ: its own default
    auto level = [&]
    {
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        render (engine, 20);
        const float peak = render (engine, 20);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        render (engine, 40);
        return peak;
    };
    const char* bars[] = { "16", "513", "8", "4", "223", "2", "135", "113", "1" };
    auto all = [&] (float v) { for (const char* b : bars) CHECK (o->setParameterValue (o->findParameterIndex (String ("upper.drawbar") + b), v)); render (engine, 4); pump (50); render (engine, 8); };
    level(); pump (300); level();       // it goes on setting itself up for its first moments, its default drawbars with it
    all (0.0f);
    const float shut = level();
    all (1.0f);
    const float out = level();
    std::printf ("     organ: peak %.4f with the drawbars in, %.4f with them out\n", shut, out);
    CHECK (out > 0.02f && shut < out * 0.1f);
    CHECK (at (o, "upper.drawbar8") > 0.99f);

    // Saved, and back where it was
    MemoryBlock state;
    CHECK (o->setParameterValue (o->findParameterIndex ("upper.drawbar8"), 0.5f));
    CHECK (o->setParameterValue (o->findParameterIndex ("rotary.speed-preset"), 1.0f));
    render (engine, 4);
    CHECK (o->getState (state, 5000));
    all (0.0f);
    CHECK (o->setParameterValue (o->findParameterIndex ("rotary.speed-preset"), 0.0f));
    render (engine, 4);
    CHECK (at (o, "upper.drawbar8") < 0.01f && at (o, "rotary.speed-preset") < 0.01f);
    CHECK (o->setState (state));
    render (engine, 10); pump (300); render (engine, 10);
    std::printf ("     organ: drawbar 8' kept at 0.5 came back as %.3f, Leslie %.1f\n", at (o, "upper.drawbar8"), at (o, "rotary.speed-preset"));
    CHECK (std::abs (at (o, "upper.drawbar8") - 0.5f) < 0.01f && at (o, "rotary.speed-preset") > 0.99f);
    // Moved by a controller of its own, as its window would: known all the same
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 72, 0));
    render (engine, 4);
    CHECK (at (o, "upper.drawbar8") > 0.99f);

    // The two it never writes down itself: kept, changed and kept again
    {
        const int drive = o->findParameterIndex ("overdrive.inputgain"), outGain = o->findParameterIndex ("overdrive.outputgain");
        MemoryBlock driven, again;
        for (const float v : { 0.2f, 0.6f })
        {
            CHECK (o->setParameterValue (drive, v) && o->setParameterValue (outGain, 0.1f));
            render (engine, 8); pump (600);      // long enough for the organ to have been read again
            CHECK (std::abs (at (o, "overdrive.inputgain") - v) < 0.01f);
            CHECK (o->getState (driven, 5000) && driven.toString().contains ("M overdrive.inputgain=" + String (roundToInt (v * 127.0f))) && driven.toString().contains ("M overdrive.outputgain=13"));
            CHECK (o->setParameterValue (drive, 0.0f));
            render (engine, 8);
            CHECK (o->setState (driven));
            render (engine, 10); pump (300); render (engine, 10);
            std::printf ("     organ: overdrive input kept at %.1f came back as %.3f\n", v, at (o, "overdrive.inputgain"));
            CHECK (std::abs (at (o, "overdrive.inputgain") - v) < 0.01f);
            CHECK (o->getState (again, 5000) && again.toString() == driven.toString());
        }
        CHECK (o->setState (state));
        render (engine, 10); pump (300); render (engine, 10);
    }

    // A saved organ comes back as it was saved when its sound is loaded again, before any of it has been played
    {
        auto again = engine.getSetup().inputs[0].programs[0];
        again.slots[0].state = state;
        again.panel.clear();
        engine.replaceProgram (0, 2, again);
        engine.selectProgram (0, 2);
        settle();
        auto* loaded = engine.getPlugin (0, 2, 0);
        CHECK (loaded != nullptr);
        if (loaded != nullptr)
        {
            std::printf ("     organ: loaded again, drawbar 8' at %.3f, Leslie %.1f\n", at (loaded, "upper.drawbar8"), at (loaded, "rotary.speed-preset"));
            MemoryBlock now;
            CHECK (loaded->getState (now, 5000) && now.toString().contains ("M rotary.speed-preset=1"));
            CHECK (std::abs (at (loaded, "upper.drawbar8") - 0.5f) < 0.01f && at (loaded, "upper.drawbar1") > 0.99f);
        }
        engine.selectProgram (0, 0);
        settle();
    }

    // STAGERIG_TEST_ORGAN_SOUND=/a/file: a ready organ sound through the Whirl, whose speed the wheel and the pedal turn
    if (const char* f = std::getenv ("STAGERIG_TEST_ORGAN_SOUND"); f != nullptr && *f != 0)
    {
        host.getKnownPlugins().addType (organ);
        host.getKnownPlugins().addType (whirl);
        if (const auto room = find ("urn:dragonfly:room"); room.name.isNotEmpty()) host.getKnownPlugins().addType (room);      // some have one behind the Leslie
        ProgramDef ready; StringArray left; String wrong;
        CHECK (SoundFiles::read (File (f), scratch, host, ready, left, wrong) && left.isEmpty());
        engine.replaceProgram (0, 1, ready);
        engine.selectProgram (0, 1);
        settle(); pump (300); render (engine, 40);
        auto* organ2 = engine.getPlugin (0, 1, 0); auto* whirl2 = engine.getPlugin (0, 1, -1, 0);
        CHECK (organ2 != nullptr && whirl2 != nullptr);
        if (organ2 != nullptr && whirl2 != nullptr)
        {
            auto cc = [&] (int n, int v) { engine.injectMidi (0, MidiMessage::controllerEvent (1, n, v)); render (engine, 4); pump (50); render (engine, 4); return at (whirl2, "sym:rt_speed"); };
            // Everything its panel turns is there to be turned
            for (const auto& pk : engine.getPanel (0, 1, -1))
                for (const auto& t : pk.targets)
                    if (! t.isOnOff() && engine.panelTargetParam (0, 1, -1, t) < 0) { std::printf ("     %s turns nothing: %s\n", pk.name.toRawUTF8(), t.paramId.toRawUTF8()); CHECK (false); }
            const bool pressed = std::any_of (ready.panel.begin(), ready.panel.end(), [] (const PanelKnob& pk) { return pk.latch && pk.cc == 64; });
            const float rest = at (whirl2, "sym:rt_speed"), wheel0 = cc (1, 0), wheel = cc (1, 127), back = cc (1, 0);
            float pedal = 1.0f, up = 0.5f;
            if (! pressed) { pedal = cc (64, 127); up = cc (64, 0); }
            else
            {
                // Its pedal switches the Leslie itself, one press off and the next on, and neither is much louder
                const float with = level();
                cc (64, 127); cc (64, 0);
                CHECK (engine.effectBypassedNow (0, 1, -1, 0));
                const float without = level();
                cc (64, 127); cc (64, 0);
                CHECK (! engine.effectBypassedNow (0, 1, -1, 0));
                std::printf ("     a note with the Leslie %.4f, without %.4f\n", with, without);
                CHECK (with < without * 2.0f && without < with * 2.0f);
                for (const auto& pk : engine.getPanel (0, 1, -1)) std::printf ("       %s = %s\n", pk.name.toRawUTF8(), (engine.panelTextNow (0, 1, pk) + " (" + String (pk.value, 2) + ")").toRawUTF8());
                // Sounding: each switch of the organ's own, and the drive
                auto turn = [&] (const String& n, float v) { const auto all = engine.getPanel (0, 1, -1); for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].name == n) engine.setPanelKnob (0, 1, -1, i, v); render (engine, 8); pump (100); render (engine, 8); };
                for (const char* n : { "Vibrato", "Percussion", "Overdrive" }) { turn (n, 1.0f); std::printf ("       %s on: %.4f\n", n, level()); }
                for (const float v : { 0.0f, 0.5f, 1.0f }) { turn ("Drive", v); const float p = level(); std::printf ("       Drive %.1f: %.4f\n", v, p); CHECK (p > with * 0.3f && p < with * 3.0f); }
                for (const char* n : { "Vibrato", "Percussion", "Overdrive" }) turn (n, 0.0f);
            }
            std::printf ("     %s: Whirl speed %.2f; wheel down %.2f, up %.2f, down %.2f; pedal %.2f, let go %.2f; 4' at %.2f; panel of %d, its first knob's targets %d %d\n", ready.name.toRawUTF8(), rest, wheel0, wheel, back, pedal, up,
                         at (organ2, "upper.drawbar4"), (int) ready.panel.size(), (int) engine.getPanel (0, 1, -1)[0].targets.size(), (int) engine.getPanel (0, 1, -1)[1].targets.size());
            CHECK (std::abs (rest - 0.5f) < 0.01f && wheel > 0.99f && std::abs (back - 0.5f) < 0.01f && pedal > 0.99f && std::abs (up - 0.5f) < 0.01f);
            const float peak = level();
            std::printf ("     a note of it: %.4f\n", peak);
            CHECK (peak > 0.01f);
            /* Its Drive is heard while it plays, not only when the sound is opened: setBfree listens
               for its amplifier's gain on no controller of its own, so a sound's state has to say
               which (C midi.controller.upper.21=overdrive.inputgain), or the knob turned nothing. */
            {
                const auto all = engine.getPanel (0, 1, -1);
                auto turn = [&] (const String& n, float v) { for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].name == n) engine.setPanelKnob (0, 1, -1, i, v); render (engine, 8); pump (100); render (engine, 8); };
                if (std::any_of (all.begin(), all.end(), [] (const PanelKnob& pk) { return pk.name == "Drive"; }))
                {
                    turn ("Overdrive", 1.0f);       // where the amplifier is on a switch
                    turn ("Drive", 0.0f); const float low = level();
                    turn ("Drive", 1.0f); const float high = level();
                    std::printf ("     Drive down %.4f, up %.4f\n", low, high);
                    // One that turns the gain going in alone is far louder turned up; one that takes the
                    // gain coming out down to match stays about as loud, and proves nothing by its level.
                    for (const auto& pk : all)
                        if (pk.name == "Drive" && pk.targets.size() == 1) CHECK (high > low * 1.5f || low > high * 1.5f);
                }
            }
        }
        engine.selectProgram (0, 0);
        settle();
    }

    /* One knob of the player's, on CC 22: the organ's drawbar and the Whirl's horn together. */
    const auto horn = named (w, "Horn Level");
    CHECK (horn.id.isNotEmpty());
    PanelKnob k;
    k.name = "Bright"; k.cc = 23;
    PanelKnob::Target a, b;
    a.effect = PanelKnob::Target::instrumentTarget (0); a.paramId = "upper.drawbar1"; a.paramName = "Upper drawbar 1'"; a.minValue = 0.0f; a.maxValue = 1.0f;
    b.effect = 0; b.paramId = horn.id; b.paramName = horn.name; b.minValue = 0.2f; b.maxValue = 0.8f;
    k.targets = { a, b };
    engine.setPanel (0, 0, -1, { k });
    CHECK (engine.getPanel (0, 0, -1).size() == 1 && engine.getPanel (0, 0, -1)[0].targets.size() == 2);
    engine.setPanelKnob (0, 0, -1, 0, 1.0f);
    render (engine, 4);
    CHECK (at (o, "upper.drawbar1") > 0.99f && std::abs (at (w, horn.id) - 0.8f) < 0.02f);
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 23, 127));       // picked up where it stands, as a real knob is
    render (engine, 4);
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 23, 0));
    render (engine, 4);
    std::printf ("     one knob from CC 23: drawbar %.2f, horn %.2f\n", at (o, "upper.drawbar1"), at (w, horn.id));
    CHECK (at (o, "upper.drawbar1") < 0.01f && std::abs (at (w, horn.id) - 0.2f) < 0.02f);
    const auto round = ProgramDef::fromVar (engine.getSetup().inputs[0].programs[0].toVar());
    CHECK (round.panel.size() == 1 && round.panel[0].targets.size() == 2 && round.panel[0].targets[0].instrument() == 0);
    /* A switch on a footswitch that comes up again by itself: one press on, the next off,
       and it stands where the effect does, whatever else switched that. */
    {
        PanelKnob rotary, type;
        rotary.name = "Leslie"; rotary.isSwitch = true; rotary.latch = true; rotary.cc = 64; rotary.value = 1.0f;
        PanelKnob::Target on; on.effect = 0; on.paramId = "#on";
        rotary.targets = { on };
        type.name = "Vibrato"; type.value = 1.0f;
        PanelKnob::Target vib; vib.effect = PanelKnob::Target::instrumentTarget (0); vib.paramId = "vibrato.knob";
        type.targets = { vib };
        engine.setPanel (0, 0, -1, { rotary, type });
        auto press = [&] (int v) { engine.injectMidi (0, MidiMessage::controllerEvent (1, 64, v)); render (engine, 4); pump (120); render (engine, 4); };
        auto isOn = [&] { return ! engine.effectBypassedNow (0, 0, -1, 0); };
        auto shown = [&] { return engine.getPanel (0, 0, -1)[0].value >= 0.5f; };
        CHECK (isOn() && shown());
        press (127); CHECK (! isOn() && ! shown());
        press (0);   CHECK (! isOn() && ! shown());
        press (127); CHECK (isOn() && shown());
        press (0);   CHECK (isOn() && shown());
        engine.setEffectBypassed (0, 0, -1, 0, true);       // its own row
        CHECK (! shown());
        press (127); press (0); CHECK (isOn() && shown());
        CHECK (ProgramDef::fromVar (engine.getSetup().inputs[0].programs[0].toVar()).panel[0].latch);
        const char* const places[] = { "V1", "C1", "V2", "C2", "V3", "C3" };
        for (int i = 0; i < 6; ++i)
        {
            engine.setPanelKnob (0, 0, -1, 1, (float) i / 5.0f);
            CHECK (engine.panelTextNow (0, 0, engine.getPanel (0, 0, -1)[1]) == places[i]);
        }
        CHECK (engine.panelTextNow (0, 0, engine.getPanel (0, 0, -1)[0]) == "On");
        /* Learn: the next controller moved is told, once, and is given to the knob unless it is busy. */
        {
            struct Hear : public Engine::Listener
            {
                int input = -1, number = -1, times = 0;
                void learnReceived (int i, MappingDef::Source, int n) override { input = i; number = n; ++times; }
            } hear;
            engine.addListener (&hear);
            engine.setLearnArmed (true);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 27, 40));
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 28, 40));
            render (engine, 4); pump (120);
            engine.removeListener (&hear);
            CHECK (hear.times == 1 && hear.input == 0 && hear.number == 27 && ! engine.isLearnArmed());
            CHECK (engine.givePanelController (0, 0, -1, 1, hear.number).isEmpty() && engine.getPanel (0, 0, -1)[1].cc == 27);
            CHECK (engine.givePanelController (0, 0, -1, 1, 64).contains ("Leslie") && engine.getPanel (0, 0, -1)[1].cc == 27);   // the switch's: kept
            CHECK (engine.givePanelController (0, 0, -1, 5, 30).isNotEmpty());
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 27, 127)); render (engine, 4);      // picked up at the top, where it stands
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 27, 0));   render (engine, 4); pump (120);
            CHECK (engine.getPanel (0, 0, -1)[1].value < 0.05f);
            // Forgotten, then a sustain pedal learned again: a switch each press switches
            CHECK (engine.givePanelController (0, 0, -1, 0, 0).isEmpty() && engine.getPanel (0, 0, -1)[0].cc == 0);
            auto plain = engine.getPanel (0, 0, -1); plain[0].latch = false; engine.setPanel (0, 0, -1, plain);
            CHECK (engine.givePanelController (0, 0, -1, 0, 64).isEmpty() && engine.getPanel (0, 0, -1)[0].latch);
        }
        /* The Learn window's side of it: a control caught is told once and does nothing else; what every control does is
           listed; and what a new job means for the others is said as the engine will play it. */
        {
            using Job = Engine::ControlJob;
            struct Hear : public Engine::Listener
            {
                std::vector<std::tuple<int, Job::By, int, bool>> heard;
                void controlHeard (int i, Job::By by, int n, bool on) override { heard.push_back ({ i, by, n, on }); }
            } hear;
            engine.addListener (&hear);
            auto send = [&] (const MidiMessage& m) { engine.injectMidi (0, m); render (engine, 2); };
            CHECK (engine.givePanelController (0, 0, -1, 1, 27).isEmpty() && engine.givePanelController (0, 0, -1, 0, 0).isEmpty());
            engine.setPanelKnob (0, 0, -1, 1, 0.0f);
            engine.setPedalCC (Engine::Pedal::tapTempo, 85);
            engine.catchControls (Engine::Catching::controls);
            for (int v = 10; v < 120; v += 10) send (MidiMessage::controllerEvent (1, 27, v));      // a knob being turned: said once, and it turns nothing
            for (int n : { 0, 32, 6, 38, 100, 101, 123 }) send (MidiMessage::controllerEvent (1, n, 100));
            send (MidiMessage::controllerEvent (1, 85, 127));                                        // the tap pedal: heard, not tapped
            send (MidiMessage::controllerEvent (1, 64, 0));                                          // a pedal let go is no move
            send (MidiMessage::noteOn (1, 40, (uint8) 90)); send (MidiMessage::noteOff (1, 40));
            send (MidiMessage::pitchWheel (1, 16000));
            pump (120);
            using T4 = std::tuple<int, Job::By, int, bool>;
            CHECK ((hear.heard == std::vector<T4> { { 0, Job::By::controller, 27, true }, { 0, Job::By::controller, 85, true }, { 0, Job::By::none, 0, true } }));
            CHECK (engine.getPanel (0, 0, -1)[1].value < 0.05f);
            hear.heard.clear();
            engine.catchControls (Engine::Catching::pedals);
            send (MidiMessage::controllerEvent (1, 20, 30)); send (MidiMessage::controllerEvent (1, 20, 100));
            engine.catchControls (Engine::Catching::presses);
            send (MidiMessage::noteOn (1, 40, (uint8) 90)); send (MidiMessage::noteOff (1, 40)); send (MidiMessage::programChange (1, 5));
            pump (120);
            CHECK ((hear.heard == std::vector<T4> { { 0, Job::By::controller, 20, true }, { 0, Job::By::key, 40, true }, { 0, Job::By::program, 5, true } }));
            CHECK (engine.getSetup().inputs[0].currentProgram == 0);
            engine.catchControls (Engine::Catching::none);
            hear.heard.clear();
            send (MidiMessage::controllerEvent (1, 27, 127)); pump (60);
            CHECK (hear.heard.empty());
            engine.removeListener (&hear);

            auto find = [&] (Job::Kind kind, int d = 0) { for (const auto& j : engine.controlJobs()) if (j.kind == kind && j.d == d) return j; return Job(); };
            const auto turned = find (Job::Kind::panelKnob, 1), tap = find (Job::Kind::pedal);
            CHECK (turned.number == 27 && turned.input == 0 && turned.c == -1 && tap.number == 85 && tap.a == (int) Engine::Pedal::tapTempo);
            Job leslie = turned; leslie.d = 0; leslie.by = Job::By::none;
            Job volume; volume.kind = Job::Kind::outputVolume;
            Job elsewhere = turned; elsewhere.b = 3;
            using Meets = Engine::Meets;
            const auto by = Job::By::controller;
            CHECK (engine.howTheyMeet (leslie, 0, by, 27, turned) == Meets::together && engine.howTheyMeet (leslie, 0, by, 28, turned) == Meets::no);
            CHECK (engine.howTheyMeet (turned, 0, by, 27, turned) == Meets::no && engine.howTheyMeet (elsewhere, 0, by, 27, turned) == Meets::no);
            CHECK (engine.howTheyMeet (leslie, 0, by, 85, tap) == Meets::takes && engine.howTheyMeet (tap, 0, by, 27, turned) == Meets::otherWaits);
            CHECK (engine.howTheyMeet (volume, 0, by, 85, tap) == Meets::takes && engine.howTheyMeet (volume, 0, by, 27, turned) == Meets::otherWaits);
            // Both at once, as the window's "Do both" asks: refused unless told, and then each follows
            CHECK (engine.givePanelController (0, 0, -1, 0, 27).isNotEmpty());
            CHECK (engine.givePanelController (0, 0, -1, 0, 27, true).isEmpty() && engine.getPanel (0, 0, -1)[0].cc == 27 && engine.getPanel (0, 0, -1)[1].cc == 27);
            engine.forgetControlJob (find (Job::Kind::panelKnob, 0));
            engine.forgetControlJob (tap);
            CHECK (engine.getPanel (0, 0, -1)[0].cc == 0 && engine.getPanel (0, 0, -1)[1].cc == 27 && engine.getPedalCC (Engine::Pedal::tapTempo) == 0);
        }
        engine.setPanel (0, 0, -1, { k });
    }

    // Kept as a set of effects it keeps its effect; an instrument in front goes, and the knob follows its own down
    std::vector<EffectDef> fx; std::vector<MappingDef> maps; std::vector<PanelKnob> kept;
    CHECK (engine.captureEffects (0, 0, -1, fx, maps, &kept) && kept.size() == 1);
    String err;
    CHECK (engine.addSlot (0, 0, organ, err));
    settle();
    k.targets[0].effect = PanelKnob::Target::instrumentTarget (1);
    engine.setPanel (0, 0, -1, { k });
    engine.removeSlot (0, 0, 0);
    CHECK (engine.getPanel (0, 0, -1)[0].targets.size() == 2 && engine.getPanel (0, 0, -1)[0].targets[0].instrument() == 0);
    engine.removeSlot (0, 0, 0);
    CHECK (engine.getPanel (0, 0, -1)[0].targets.size() == 1 && engine.getPanel (0, 0, -1)[0].targets[0].instrument() < 0);
}

/** Loudness.h: a known tone measures what the standard says, a quiet and a loud sampled
    instrument both come to the target, and one added to a sound is matched by itself. */
static void checkLoudness()
{
    auto tone = [] (double rate, double hz, float amp)
    {
        Loudness m;
        m.prepare (rate);
        std::vector<float> s ((size_t) rate);
        for (size_t i = 0; i < s.size(); ++i) s[i] = amp * (float) std::sin (2.0 * MathConstants<double>::pi * hz * (double) i / rate);
        m.add (s.data(), s.data(), (int) s.size());
        return m.loudest();
    };
    CHECK (std::abs (tone (48000.0, 997.0, 0.1f) + 20.0f) < 0.1f);          // -20 dB in both sides: -20 LUFS
    CHECK (std::abs (tone (44100.0, 997.0, 0.1f) + 20.0f) < 0.1f);
    CHECK (tone (48000.0, 40.0, 0.1f) < -22.0f && tone (48000.0, 5000.0, 0.1f) > -18.0f);
    CHECK (Loudness::matchDb (-50.0f, -29.0f, -40.0f, -6.0f) == 21.0f);
    CHECK (Loudness::matchDb (-50.0f, -29.0f, -10.0f, -6.0f) == 4.0f);      // its peaks come first
    CHECK (Loudness::matchDb (-10.0f, -29.0f, 0.0f, -6.0f) == -19.0f);
    CHECK (Loudness::matchDb (Loudness::silent, -29.0f, -100.0f, -6.0f) == 0.0f);

    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigLoudnessTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    auto instrument = [&scratch] (const String& name, float amp)
    {
        AudioBuffer<float> b (1, 48000);
        for (int i = 0; i < 48000; ++i) b.setSample (0, i, amp * (float) std::sin (2.0 * MathConstants<double>::pi * 440.0 * i / 48000.0));
        const auto wav = scratch.getChildFile (name + ".wav");
        {
            WavAudioFormat f;
            std::unique_ptr<AudioFormatWriter> w (f.createWriterFor (new FileOutputStream (wav), 48000.0, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, 48000);
        }
        const auto sfz = scratch.getChildFile (name + ".sfz");
        sfz.replaceWithText ("<region> sample=" + name + ".wav lokey=0 hikey=127 pitch_keycenter=69 amp_veltrack=0\n");
        return sfz;
    };
    const auto quiet = instrument ("Quiet", 0.01f), loud = instrument ("Loud", 0.8f);
    float q = 0.0f, l = 0.0f;
    const float qDb = matchForInstrument (quiet, &q), lDb = matchForInstrument (loud, &l);
    std::printf ("     sampled instruments: quiet %.1f LUFS, turned %+.1f dB; loud %.1f LUFS, turned %+.1f dB\n", q, qDb, l, lDb);
    CHECK (std::abs ((l - q) - 38.06f) < 0.5f);
    CHECK (qDb > 12.0f && std::abs (l + lDb - Loudness::noteTarget) < 0.2f);
    CHECK (matchForInstrument (scratch.getChildFile ("Not there.sfz")) == 0.0f);

    PropertiesFile::Options opts;
    opts.applicationName = "StageRigLoudnessTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    String error;
    CHECK (engine.addSlot (0, 0, SamplerPluginFormat::describe (loud), error));
    auto matched = [&] { return engine.getSetup().inputs[0].programs[0].slots[0].matchDb; };
    for (int i = 0; i < 1200 && matched() == 0.0f; ++i) pump (50);        // measured in the background: a busy build machine takes its time
    CHECK (std::abs (matched() - lDb) < 0.05f);
    CHECK (std::abs (SlotDef::fromVar (engine.getSetup().inputs[0].programs[0].slots[0].toVar()).matchDb - lDb) < 0.05f);
    CHECK (scratch.getChildFile ("Instrument levels.json").existsAsFile());

    // Played and listened to: it comes to the playing target, whatever it was matched by before
    engine.selectProgram (0, 0);
    pump (50);
    for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 30000.0;) pump (20);
    auto hold = [&] (int blocks, Loudness* meter)
    {
        AudioBuffer<float> buf (2, kBlock);
        for (int b = 0; b < blocks; ++b)
        {
            if (b % 60 == 0) engine.injectMidi (0, MidiMessage::noteOn (1, 69, (uint8) 90));
            buf.clear();
            engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, kBlock);
            if (meter != nullptr) meter->add (buf.getReadPointer (0), buf.getReadPointer (1), kBlock);
            if (b % 60 == 55) engine.injectMidi (0, MidiMessage::noteOff (1, 69));
        }
    };
    CHECK (engine.startLevelMatch (0, 0, 0));
    Engine::LevelMatch m;
    for (int i = 0; i < 40 && ! m.done; ++i) { hold (60, nullptr); m = engine.levelMatch(); if (m.input < 0) break; }
    std::printf ("     listened: %.0f %%, to be turned %+.1f dB\n", m.heard * 100.0f, m.matchDb);
    CHECK (m.done && engine.levelMatch().input == -1);
    engine.setSlotMatchDb (0, 0, 0, m.matchDb);
    hold (60, nullptr);
    Loudness after;
    after.prepare (engine.getSampleRate());
    hold (300, &after);
    std::printf ("     then it plays at %.1f LUFS\n", after.playing());
    CHECK (std::abs (after.playing() - Loudness::playingTarget) < 1.5f);
    CHECK (engine.startLevelMatch (0, 0, 0));
    engine.cancelLevelMatch();
    CHECK (engine.levelMatch().input == -1);
}

/** STAGERIG_TEST_LEVELS=/folder: every ready sound in it opened into a
    program and played the same way -- a chord (the kick, snare and hi-hat
    for drums) held for a second and a half, in time -- and how loud it is:
    "LEVEL <dB> <file>", its loudest 0.4 s, so sounds can be set to one
    loudness. What did not come with a sound is said as "LEFT". Run by
    hand, on this computer's plugins.
    STAGERIG_TEST_LEVELS_AUDIO=/folder also keeps what each sound played, as
    "<sound>.f32" (stereo float samples), to compare a sound with a
    reference; STAGERIG_TEST_LEVELS_NOTES="60 64" plays those keys instead,
    for three seconds, with three seconds after. STAGERIG_TEST_PLUGINS_PACK
    (above) for sounds made with the free-plugins pack as built. */
static int probeLevels (const String& path)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigLevelsTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigLevelsTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    const String packDir = builtPluginsPack();
    PluginHost host (settings);
    if (packDir.isNotEmpty()) knowPackPlugins (host, packDir);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);   // Free up memory, as these checks were written for; preloading has its own
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0;) pump (20); };
    const double blockMs = 1000.0 * kBlock / engine.getSampleRate();
    AudioBuffer<float> buf (2, kBlock);
    /* In time, as a device would: the sampler streams from disk. The level
       is the loudest 0.4 s (a meter's "momentary"): fair to a held organ
       and to a drum hit that dies away alike. */
    std::vector<float> kept;
    const char* audioDir = std::getenv ("STAGERIG_TEST_LEVELS_AUDIO");
    const bool keep = audioDir != nullptr && *audioDir != 0;
    std::vector<int> asked;
    if (const char* k = std::getenv ("STAGERIG_TEST_LEVELS_NOTES"); k != nullptr)
        for (const auto& s : StringArray::fromTokens (String (k), " ,", {})) if (s.isNotEmpty()) asked.push_back (jlimit (0, 127, s.getIntValue()));
    auto play = [&] (int blocks)
    {
        std::vector<double> powers;
        for (int b = 0; b < blocks; ++b)
        {
            const auto t = Time::getMillisecondCounterHiRes();
            buf.clear();
            engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, kBlock);
            if (keep)
                for (int i = 0; i < kBlock; ++i) { kept.push_back (buf.getSample (0, i)); kept.push_back (buf.getSample (1, i)); }
            double pw = 0.0;
            for (int c = 0; c < 2; ++c) pw += std::pow ((double) buf.getRMSLevel (c, 0, kBlock), 2.0) / 2.0;
            powers.push_back (pw);
            const auto took = Time::getMillisecondCounterHiRes() - t;
            if (took < blockMs) Thread::sleep ((int) (blockMs - took));
        }
        const int window = jmax (1, (int) std::lround (400.0 / blockMs));
        double best = 0.0, sum = 0.0;
        for (int b = 0; b < (int) powers.size(); ++b)
        {
            sum += powers[(size_t) b];
            if (b >= window) sum -= powers[(size_t) (b - window)];
            if (b >= window - 1 || b == (int) powers.size() - 1) best = jmax (best, sum / jmin (window, b + 1));
        }
        return best;
    };

    Array<File> files;
    for (const auto& f : File (path).findChildFiles (File::findFiles, true, String ("*") + SoundFiles::extension)) files.add (f);
    files.sort();
    // STAGERIG_TEST_LEVELS_PART=2/4: the second quarter of them, so four can run at once
    int part = 0, parts = 1;
    if (const char* w = std::getenv ("STAGERIG_TEST_LEVELS_PART"); w != nullptr) { part = String (w).getIntValue() - 1; parts = jmax (1, String (w).fromFirstOccurrenceOf ("/", false, false).getIntValue()); }
    // STAGERIG_TEST_LEVELS_SKIP=/a/log: those it measured already are left out, so a run cut short goes on
    StringArray skip;
    if (const char* w = std::getenv ("STAGERIG_TEST_LEVELS_SKIP"); w != nullptr)
        for (const auto& l : StringArray::fromLines (File (w).loadFileAsString()))
            if (l.startsWith ("MATCH ")) skip.add (l.fromFirstOccurrenceOf ("MATCH ", false, false).fromFirstOccurrenceOf (" ", false, false));
    int program = 0, nth = 0;
    for (const auto& f : files)
    {
        if (nth++ % parts != part) continue;
        if (skip.contains (f.getFullPathName())) continue;
        ProgramDef def;
        StringArray left;
        String err;
        if (! SoundFiles::read (f, scratch, host, def, left, err)) { std::printf ("ERROR %s: %s\n", f.getFullPathName().toRawUTF8(), err.toRawUTF8()); continue; }
        for (const auto& l : left) std::printf ("LEFT %s: %s\n", f.getFileName().toRawUTF8(), l.toRawUTF8());
        const int p = program++ % 128;
        engine.replaceProgram (0, p, def);
        engine.selectProgram (0, p);
        settle();
        bool alive = true;
        for (int s = 0; s < (int) def.slots.size(); ++s)
            if (! engine.isPluginAlive (0, p, s))
            {
                alive = false;
                std::printf ("ERROR %s: slot %d: %s\n", f.getFileName().toRawUTF8(), s, engine.getPluginLoadError (0, p, s).toRawUTF8());
            }
        if (! alive) continue;
        // STAGERIG_TEST_LEVELS_WAIT=<ms>: for a plugin that goes on loading after it opened (a modelled piano).
        if (const char* w = std::getenv ("STAGERIG_TEST_LEVELS_WAIT"); w != nullptr)
            for (const auto t0 = Time::getMillisecondCounterHiRes(); Time::getMillisecondCounterHiRes() - t0 < String (w).getDoubleValue();) { pump (10); play (1); }
        play (20);
        /* STAGERIG_TEST_LEVELS_EACH="36 96": instead, every key of that span by itself, held: how loud
           it is at its best, how long until it is heard (12 dB below that), and what is left of it at the end. */
        if (const char* w = std::getenv ("STAGERIG_TEST_LEVELS_EACH"); w != nullptr)
        {
            const char* v = std::getenv ("STAGERIG_TEST_LEVELS_VEL");
            for (int n = jlimit (0, 127, String (w).getIntValue()); n <= jlimit (0, 127, String (w).fromFirstOccurrenceOf (" ", false, false).getIntValue()); ++n)
            {
                engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) (v != nullptr ? jlimit (1, 127, String (v).getIntValue()) : 90)));
                std::vector<double> db;
                for (int b = 0; b < (int) (1500.0 / blockMs); ++b) db.push_back (10.0 * std::log10 (play (1) + 1e-12));
                const double best = *std::max_element (db.begin(), db.end());
                size_t heard = 0;
                while (heard < db.size() && db[heard] < best - 12.0) ++heard;
                std::printf ("KEY %d %.1f dB, heard after %.0f ms, %.1f dB at the end  %s\n", n, best, (double) heard * blockMs, db.back(), f.getFileNameWithoutExtension().toRawUTF8());
                std::fflush (stdout);
                engine.injectMidi (0, MidiMessage::noteOff (1, n));
                play ((int) (400.0 / blockMs));
            }
            engine.clearProgram (0, p);
            continue;
        }
        /* STAGERIG_TEST_LEVELS_MATCH=1: instead, as the ear has it -- one note after another
           over the sound's keys (Loudness.h), and "MATCH <dB> <file>", how far to turn it. */
        if (std::getenv ("STAGERIG_TEST_LEVELS_MATCH") != nullptr)
        {
            Loudness meter;
            meter.prepare (engine.getSampleRate());
            double sum = 0.0; int sounded = 0; float peak = -100.0f;
            auto note = [&] (int n)
            {
                meter.reset();
                engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) 90));
                for (int b = 0; b < (int) (1700.0 / blockMs); ++b)
                {
                    const auto t = Time::getMillisecondCounterHiRes();
                    if (b == (int) (1500.0 / blockMs)) engine.injectMidi (0, MidiMessage::noteOff (1, n));
                    buf.clear();
                    engine.renderBlockForTesting (buf.getArrayOfWritePointers(), 2, kBlock);
                    meter.add (buf.getReadPointer (0), buf.getReadPointer (1), kBlock);
                    if (const auto took = Time::getMillisecondCounterHiRes() - t; took < blockMs) Thread::sleep ((int) (blockMs - took));
                }
                if (meter.loudest() < -60.0f) return;
                sum += std::pow (10.0, meter.loudest() / 10.0); ++sounded; peak = jmax (peak, meter.peakDb());
            };
            const auto name = f.getFileNameWithoutExtension();
            if (name.containsIgnoreCase ("drum kit") || name.containsIgnoreCase ("drums") || name.containsIgnoreCase ("percussion kit")) for (int n : { 36, 38, 42, 45, 46, 49, 51, 54, 60, 63 }) note (n);
            else for (int n : { 60, 65, 71, 77, 84, 53, 47, 41, 36 }) note (n);
            if (sounded == 0) for (int n = 37; n <= 96; n += 3) note (n);
            const float lufs = sounded > 0 ? (float) (10.0 * std::log10 (sum / sounded)) : Loudness::silent;
            engine.clearProgram (0, p);
            std::printf ("MATCH %.1f %s\nLUFS %.1f peak %.1f notes %d %s\n", Loudness::matchDb (lufs, Loudness::noteTarget, peak, -6.0f), f.getFullPathName().toRawUTF8(),
                         lufs, peak, sounded, f.getFileName().toRawUTF8());
            std::fflush (stdout);
            continue;
        }
        const bool drums = f.getFileNameWithoutExtension().containsIgnoreCase ("drum");
        const std::vector<int> notes = ! asked.empty() ? asked : drums ? std::vector<int> { 36, 38, 42 } : std::vector<int> { 48, 60, 64, 67 };
        const int longer = asked.empty() ? 0 : (int) std::lround (3000.0 / blockMs);
        kept.clear();
        // STAGERIG_TEST_LEVELS_CC="1:127": that controller at that value first (the mod wheel up, say)
        if (const char* k = std::getenv ("STAGERIG_TEST_LEVELS_CC"); k != nullptr && *k != 0)
        {
            engine.injectMidi (0, MidiMessage::controllerEvent (1, jlimit (0, 127, String (k).upToFirstOccurrenceOf (":", false, false).getIntValue()),
                                                                jlimit (0, 127, String (k).fromFirstOccurrenceOf (":", false, false).getIntValue())));
            play (8);
            kept.clear();
        }
        /* STAGERIG_TEST_LEVELS_KNOBS="Sparkle=1,Bass=0": the sound's own knobs turned there first, by
           name, as the player would, then twenty seconds for a modelled instrument to rebuild itself. */
        if (const char* k = std::getenv ("STAGERIG_TEST_LEVELS_KNOBS"); k != nullptr && *k != 0)
        {
            const auto all = engine.getPanel (0, p, -1);
            for (const auto& kv : StringArray::fromTokens (String (k), ",", {}))
            {
                bool found = false;
                for (int i = 0; i < (int) all.size(); ++i)
                    if (all[(size_t) i].name == kv.upToFirstOccurrenceOf ("=", false, false).trim())
                    { engine.setPanelKnob (0, p, -1, i, kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()); found = true; }
                std::printf ("KNOB %s %s\n", kv.toRawUTF8(), found ? "turned" : "NOT FOUND");
            }
            for (const auto t0 = Time::getMillisecondCounterHiRes(); Time::getMillisecondCounterHiRes() - t0 < 20000.0;) { play (8); pump (100); }
            kept.clear();
        }
        const char* vel = std::getenv ("STAGERIG_TEST_LEVELS_VEL");      // how hard, in place of 90
        /* STAGERIG_TEST_LEVELS_PHRASE="0 72 450, 400 75 450": a phrase instead, each note as when it
           starts, its key and how long it is held, in milliseconds (kept with LEVELS_AUDIO).
           "1200 cc 1 127" among them moves a controller: when, cc, its number, its value. */
        if (const char* phrase = std::getenv ("STAGERIG_TEST_LEVELS_PHRASE"); phrase != nullptr && *phrase != 0)
        {
            struct Move { double ms; bool on; int key; int vel; bool cc = false; };
            std::vector<Move> moves;
            for (const auto& n : StringArray::fromTokens (String (phrase), ",", {}))
                if (const auto w = StringArray::fromTokens (n.trim(), " ", {}); w.size() == 4 && w[1] == "cc")
                    moves.push_back ({ w[0].getDoubleValue(), true, jlimit (0, 127, w[2].getIntValue()), jlimit (0, 127, w[3].getIntValue()), true });
                else if (w.size() == 3 && w[1] == "wheel")    // "1200 wheel 0": the pitch wheel, 0 to 16383
                    moves.push_back ({ w[0].getDoubleValue(), true, -1, jlimit (0, 16383, w[2].getIntValue()), true });
                else if (w.size() == 3 || w.size() == 4)      // a fourth: how hard
                {
                    moves.push_back ({ w[0].getDoubleValue(), true, jlimit (0, 127, w[1].getIntValue()), w.size() == 4 ? jlimit (1, 127, w[3].getIntValue()) : 0 });
                    moves.push_back ({ w[0].getDoubleValue() + w[2].getDoubleValue(), false, jlimit (0, 127, w[1].getIntValue()), 0 });
                }
            std::stable_sort (moves.begin(), moves.end(), [] (const Move& x, const Move& y) { return x.ms < y.ms; });
            double now = 0.0;
            for (const auto& m : moves)
            {
                if (const int wait = (int) std::lround ((m.ms - now) / blockMs); wait > 0) { play (wait); now += wait * blockMs; }
                if (m.cc && m.key < 0) { engine.injectMidi (0, MidiMessage::pitchWheel (1, m.vel)); continue; }
                if (m.cc) { engine.injectMidi (0, MidiMessage::controllerEvent (1, m.key, m.vel)); continue; }
                engine.injectMidi (0, m.on ? MidiMessage::noteOn (1, m.key, (uint8) (m.vel > 0 ? m.vel : vel != nullptr && *vel != 0 ? jlimit (1, 127, String (vel).getIntValue()) : 90)) : MidiMessage::noteOff (1, m.key));
            }
            play ((int) (1500.0 / blockMs));
            if (keep)
            {
                const File out = File (String (audioDir)).getChildFile (f.getFileNameWithoutExtension() + ".f32");
                out.getParentDirectory().createDirectory();
                out.replaceWithData (kept.data(), kept.size() * sizeof (float));
            }
            engine.clearProgram (0, p);
            std::printf ("PHRASE %d notes %s\n", (int) moves.size() / 2, f.getFullPathName().toRawUTF8());
            std::fflush (stdout);
            continue;
        }
        for (int n : notes) engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) (vel != nullptr && *vel != 0 ? jlimit (1, 127, String (vel).getIntValue()) : 90)));
        const double power = play (longer > 0 ? longer : 128);         // about a second and a half
        for (int n : notes) engine.injectMidi (0, MidiMessage::noteOff (1, n));
        play (longer > 0 ? longer : 120);
        if (keep)
        {
            const File out = File (String (audioDir)).getChildFile (f.getFileNameWithoutExtension() + ".f32");
            out.getParentDirectory().createDirectory();
            out.replaceWithData (kept.data(), kept.size() * sizeof (float));
        }
        engine.clearProgram (0, p);
        std::printf ("LEVEL %.1f %s\n", power > 0.0 ? 10.0 * std::log10 (power) : -200.0, f.getFullPathName().toRawUTF8());
        std::fflush (stdout);
    }
    std::_Exit (0);
}

/** STAGERIG_TEST_READY_NEEDS=/folder holding a StageRig.settings (a copy of
    the real one): the ready sounds as the Add menu lists them, with this
    computer's plugin list, and which of them it would grey out:
    "NEEDS <sound> (<library>): <plugins>", then a count. Run by hand. */
static int probeReadyNeeds (const String& path)
{
    PropertiesFile::Options opts;
    opts.applicationName = "StageRig";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (File (path).getChildFile ("StageRig.settings"), opts);
    PluginHost host (settings);
    const auto found = SoundFiles::installed (File (path), host);
    int grey = 0;
    for (const auto& f : found)
        if (! f.needs.isEmpty()) { ++grey; std::printf ("NEEDS %s (%s): %s\n", f.name.toRawUTF8(), f.library.toRawUTF8(), f.needs.joinIntoString (", ").toRawUTF8()); }
    std::printf ("READY %d sounds, %d greyed out, %d plugins known\n", found.size(), grey, host.getKnownPlugins().getNumTypes());
    std::fflush (stdout);
    std::_Exit (0);
}

/** STAGERIG_TEST_SAMPLER=/path/Instrument.sfz: a real sampled instrument in
    the built-in sampler, through the engine: how long it takes to be ready,
    what it costs in memory, how long a block takes to render with many notes
    held, and that nothing goes on sounding after the pedal and the keys are
    let go. Run by hand, with an instrument of this computer's. */
static int probeSampler (const String& path)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigSamplerTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigSamplerTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);   // Free up memory, as these checks were written for; preloading has its own
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0;) pump (20); };

    const File sfz (path);
    String err;
    const auto t0 = Time::getMillisecondCounterHiRes();
    CHECK (engine.addSlot (0, 0, SamplerPluginFormat::describe (sfz), err));
    settle();
    const auto readyMs = Time::getMillisecondCounterHiRes() - t0;
    CHECK (engine.isPluginAlive (0, 0, 0));
    if (! engine.isPluginAlive (0, 0, 0)) { std::printf ("     %s\n", engine.getPluginLoadError (0, 0, 0).toRawUTF8()); return 1; }
    auto* plugin = engine.getPlugin (0, 0, 0);
    /* It runs in its own process: that process's memory is what it costs. */
    auto rss = [] { int kb = 0; for (DirectoryEntry e : RangedDirectoryIterator (File ("/proc"), false, "*", File::findDirectories))
                        if (e.getFile().getChildFile ("comm").loadFileAsString().startsWith ("stagerig-plugin"))
                            for (const auto& l : StringArray::fromLines (e.getFile().getChildFile ("status").loadFileAsString()))
                                if (l.startsWith ("PPid:") && l.fromFirstOccurrenceOf (":", false, false).getIntValue() == (int) ::getpid())
                                    for (const auto& m : StringArray::fromLines (e.getFile().getChildFile ("status").loadFileAsString()))
                                        if (m.startsWith ("VmRSS:")) kb = m.fromFirstOccurrenceOf (":", false, false).getIntValue();
                    return kb / 1024; };
    const int before = 0;
    std::printf ("     %s: ready in %.0f ms, its process holds %d MB\n", sfz.getFileName().toRawUTF8(), readyMs, rss());
    std::printf ("     %d named control(s)%s\n", (int) plugin->getParameters().size(), plugin->getParameters().empty() ? "" : (": " + plugin->getParameters()[0].name + "...").toRawUTF8());

    /* Played at the speed of a real device, a block every block's length:
       the sampler reads the rest of each recording from disk while the start
       of it plays, and a test that renders faster than time gives the disk no
       time at all. `cost` is what the rendering itself took. */
    const double blockMs = 1000.0 * kBlock / engine.getSampleRate();
    double cost = 0.0;
    auto play = [&] (int blocks)
    {
        float peak = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            const auto t = Time::getMillisecondCounterHiRes();
            peak = jmax (peak, render (engine, 1));
            const auto took = Time::getMillisecondCounterHiRes() - t;
            cost += took;
            if (took < blockMs) Thread::sleep ((int) (blockMs - took));
        }
        return peak;
    };

    // One note, as it is first hit: how soon it is heard, and that it rings on while held.
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    int blocksToSound = -1;
    for (int b = 0; b < 20 && blocksToSound < 0; ++b) if (play (1) > 0.001f) blocksToSound = b;
    std::printf ("     first note heard in block %d\n", blocksToSound);
    CHECK (blocksToSound >= 0 && blocksToSound <= 2);
    play (170);                                                  // two seconds held: far past what is kept in memory
    const float ringing = play (4);
    std::printf ("     still ringing after two seconds held: %.4f\n", ringing);
    CHECK (ringing > 0.001f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    play (200);

    // The pedal down, eighty notes up the keyboard, each key let go at once; the pedal holds them.
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 64, 127));
    float peak = 0.0f;
    for (int n = 24; n < 104; ++n)
    {
        engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) (50 + (n * 7) % 70)));
        peak = jmax (peak, play (4));
        engine.injectMidi (0, MidiMessage::noteOff (1, n));
    }
    cost = 0.0;
    const int timed = 200;
    const float held = play (timed);
    const auto perBlockMs = cost / timed;
    std::printf ("     eighty notes on the pedal: peak %.3f while played, %.4f held after; %.3f ms to render a block of %.2f ms (%.0f%% of one core), its process holds %d MB\n",
                 peak, held, perBlockMs, blockMs, 100.0 * perBlockMs / blockMs, rss() - before);
    CHECK (peak > 0.01f);
    CHECK (held > 0.005f);                                       // the pedal holds them: the keys were let go
    CHECK (perBlockMs < blockMs * 0.5);

    // Pedal up, every key already up: it must fall silent, and soon.
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 64, 0));
    double silentAfter = -1.0;
    for (int b = 0; b < 1200 && silentAfter < 0.0; b += 10)
        if (play (10) < 1e-4f) silentAfter = (b + 10) * blockMs / 1000.0;
    std::printf ("     silent %.1f s after the pedal is lifted\n", silentAfter);
    CHECK (silentAfter >= 0.0);

    // Started again (a change of sample rate, a reload): it comes back.
    engine.reloadPlugin (0, 0, 0);
    settle();
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    CHECK (render (engine, 20) > 0.001f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    std::printf ("SAMPLER %s: %d failure(s)\n", sfz.getFileName().toRawUTF8(), failures);
    std::fflush (stdout);
    std::_Exit (failures == 0 ? 0 : 1);
}

/** STAGERIG_TEST_SOUNDS=<plugin name>: the maker's sounds through the engine,
    on a real plugin from this computer's plugin list, in its own process as
    on stage: two sounds chosen, each kept in the program under its name;
    the sound before put back; and the plugin started again from what the
    program kept is the sound chosen. Starts Wine; run by hand. */
static int probeSounds (const String& wanted)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigSoundsTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigSoundsTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);

    ControlMapLibrary library (scratch.getChildFile ("maps"));
    auto nksFolders = ControlMapLibrary::defaultNksFolders();
    // The libraries people share, where StageRig keeps them.
    if (const auto own = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/Sounds"); own.isDirectory()) nksFolders.add (own);
    library.startNksSearch (nksFolders);
    CHECK (library.waitForNks (600000));

    // STAGERIG_TEST_SOUNDS_FORMAT=CLAP (or LV2): that version of the plugin, not its VST3.
    const String wantedFormat (std::getenv ("STAGERIG_TEST_SOUNDS_FORMAT") != nullptr ? std::getenv ("STAGERIG_TEST_SOUNDS_FORMAT") : "VST3");
    PluginDescription desc;
    bool found = false;
    if (auto xml = parseXML (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* kp = v->getChildByName ("KNOWNPLUGINS"))
                {
                    KnownPluginList list;
                    list.recreateFromXml (*kp);
                    for (const auto& d : list.getTypes())
                        if (d.name.equalsIgnoreCase (wanted) && (! found || d.pluginFormatName == wantedFormat)) { desc = d; found = true; }
                }
    // STAGERIG_TEST_SOUNDS_BUNDLE=/path/Plugin.vst3: a plugin not in the list yet, straight from its file.
    if (const char* bundle = std::getenv ("STAGERIG_TEST_SOUNDS_BUNDLE"))
        for (auto* f : host.getFormatManager().getFormats())
            if (f->getName() == wantedFormat)
            {
                OwnedArray<PluginDescription> types;
                f->findAllTypesForFile (types, bundle);
                if (! types.isEmpty()) { desc = *types[0]; found = true; }
            }
    if (! found) { std::printf ("SKIP: no plugin called %s in StageRig's plugin list\n", wanted.toRawUTF8()); return 77; }
    std::printf ("     %s (%s)\n", desc.name.toRawUTF8(), desc.pluginFormatName.toRawUTF8());
    const auto sounds = library.soundsFor (desc);
    std::printf ("     %d NKS sounds, %d VST3 presets\n", (int) sounds.size(), (int) vst3PresetFilesFor (desc).size());

    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);   // Free up memory, as these checks were written for; preloading has its own
    auto settle = [&engine] { const auto t0 = Time::getMillisecondCounterHiRes(); pump (30);
                              while (engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0) pump (50); };
    String err;
    CHECK (engine.addSlot (0, 0, desc, err));
    settle();
    CHECK (engine.isPluginAlive (0, 0, 0));
    auto* plugin = engine.getPlugin (0, 0, 0);
    if (plugin == nullptr || ! plugin->isAlive()) { std::printf ("     could not start %s: %s\n", wanted.toRawUTF8(), engine.getPluginLoadError (0, 0, 0).toRawUTF8()); return 1; }
    MemoryBlock before;
    CHECK (plugin->getState (before));

    const auto& slot = [&engine]() -> const SlotDef& { return engine.getSetup().inputs[0].programs[0].slots[0]; };

    // Its own programs, where it has a list of them.
    const auto programs = plugin->getProgramNames();
    std::printf ("     %d programs of its own%s\n", programs.size(), programs.isEmpty() ? "" : (": " + programs[0] + ", " + programs[1] + "...").toRawUTF8());
    if (programs.size() >= 2)
    {
        CHECK (engine.setPluginProgram (0, 0, 0, -1, 1, programs[1]).isEmpty());
        CHECK (slot().soundName == programs[1]);
        CHECK (slot().state != before);
        const auto atOne = slot().state;
        CHECK (engine.setPluginProgram (0, 0, 0, -1, 0, programs[0]).isEmpty());
        CHECK (slot().state != atOne);
    }

    // Kept: the state as the plugin gives it, given back.
    {
        MemoryBlock now;
        CHECK (plugin->getState (now));
        const auto file = scratch.getChildFile ("kept.stagerig-sound");
        CHECK (file.replaceWithData (now.getData(), now.getSize()));
        CHECK (engine.setPluginState (0, 0, 0, -1, before, {}).isEmpty());
        MemoryBlock fromFile;
        CHECK (file.loadFileAsData (fromFile));
        CHECK (engine.setPluginState (0, 0, 0, -1, fromFile, "Kept").isEmpty());
        CHECK (slot().soundName == "Kept");
    }
    // And it plays: a chord held, heard, started afresh or not.
    auto heard = [&engine]
    {
        for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) 110));
        float peak = 0.0f;
        for (int i = 0; i < 40; ++i) { peak = jmax (peak, render (engine, 8)); pump (20); }
        for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOff (1, n));
        render (engine, 20);
        return peak;
    };
    auto heardInTime = [&heard] { float peak = 0.0f; for (int t = 0; t < 20 && peak <= 0.001f; ++t) peak = heard(); return peak; };

    /* The sounds kept on this computer for this plugin (Sounds/<plugin> (<format>)): each
       chosen, heard; then the plugin started afresh from what the program kept, heard again. */
    {
        auto keptFolder = File::getSpecialLocation (File::userApplicationDataDirectory)
                                    .getChildFile ("StageRig/Sounds").getChildFile (File::createLegalFileName (desc.name + " (" + desc.pluginFormatName + ")"));
        /* STAGERIG_TEST_SOUNDS_SFZ=a.sfz;b.sf2: for a sampler made with JUCE that keeps the
           instrument's path in its state as "sfzPath" (DSK SFz player): a sound made for each
           file, from the state the plugin gave, as if kept. */
        if (const char* list = std::getenv ("STAGERIG_TEST_SOUNDS_SFZ"))
        {
            keptFolder = scratch.getChildFile ("kept");
            keptFolder.createDirectory();
            int n = 0;
            for (const auto& path : StringArray::fromTokens (list, ";", ""))
            {
                auto outer = AudioProcessor::getXmlFromBinary (before.getData(), (int) before.getSize());
                auto* comp = outer != nullptr ? outer->getChildByName ("IComponent") : nullptr;
                MemoryBlock inner;
                if (comp != nullptr) inner.fromBase64Encoding (comp->getAllSubText());
                auto tree = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
                CHECK (tree != nullptr);
                if (tree == nullptr) break;
                std::printf ("     its state: <%s> with %d attributes%s\n", tree->getTagName().toRawUTF8(), tree->getNumAttributes(),
                             tree->hasAttribute ("sfzPath") ? (", sfzPath \"" + tree->getStringAttribute ("sfzPath") + "\"").toRawUTF8() : "");
                tree->setAttribute ("sfzPath", path);
                MemoryBlock made;
                AudioProcessor::copyXmlToBinary (*tree, made);
                comp->deleteAllTextElements();
                comp->addTextElement (made.toBase64Encoding());
                MemoryBlock state;
                AudioProcessor::copyXmlToBinary (*outer, state);
                CHECK (keptFolder.getChildFile (String (++n) + " " + File (path).getFileNameWithoutExtension() + ".stagerig-sound").replaceWithData (state.getData(), state.getSize()));
            }
        }
        auto files = keptFolder.findChildFiles (File::findFiles, false, "*.stagerig-sound");
        files.sort();
        for (int i = 0; i < jmin (3, files.size()); ++i)
        {
            MemoryBlock fromFile;
            CHECK (files[i].loadFileAsData (fromFile));
            const auto name = files[i].getFileNameWithoutExtension();
            /* How long the change takes, which is what decides whether a sound can be changed
               while playing: the plugin taking the state, then a held chord being heard. */
            for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOff (1, n));
            const auto t0 = Time::getMillisecondCounterHiRes();
            /* The audio goes on while the sound is taken, as it does on stage: a device
               asks for blocks whatever the message thread is doing. (Kontakt waits for it.) */
            std::atomic<bool> taking { true };
            std::thread audio ([&] { while (taking.load()) { render (engine, 1); Thread::sleep (5); } });
            const auto wrong = engine.setPluginState (0, 0, 0, -1, fromFile, name);
            taking.store (false);
            audio.join();
            const auto tookMs = Time::getMillisecondCounterHiRes() - t0;
            if (wrong.isNotEmpty()) std::printf ("     \"%s\" was not taken: %s (%s)\n", name.toRawUTF8(), wrong.toRawUTF8(), plugin->getLastError().toRawUTF8());
            CHECK (wrong.isEmpty());
            double heardMs = -1.0;
            for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) 110));
            for (const auto t1 = Time::getMillisecondCounterHiRes(); Time::getMillisecondCounterHiRes() - t1 < 30000.0;)
            {
                if (render (engine, 2) > 0.001f) { heardMs = Time::getMillisecondCounterHiRes() - t1; break; }
                pump (5);
                if ((int) (Time::getMillisecondCounterHiRes() - t1) % 500 < 12)     // a sampler may have missed the notes while loading
                    for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) 110));
            }
            for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOff (1, n));
            render (engine, 20);
            std::printf ("     \"%s\": taken in %.0f ms, heard %.0f ms after that\n", name.toRawUTF8(), tookMs, heardMs);
            const float chosen = heardInTime();
            const auto keptSize = slot().state.getSize();
            // STAGERIG_TEST_SOUNDS_NORELOAD=1: one sound after another into the same running plugin.
            float afresh = chosen;
            if (std::getenv ("STAGERIG_TEST_SOUNDS_NORELOAD") == nullptr)
            {
                engine.reloadPlugin (0, 0, 0);
                settle();
                plugin = engine.getPlugin (0, 0, 0);
                afresh = heardInTime();
                // STAGERIG_TEST_SOUNDS_WAIT=<ms>: that long left alone before the next sound.
                if (const char* w = std::getenv ("STAGERIG_TEST_SOUNDS_WAIT")) pump (String (w).getIntValue());
            }
            std::printf ("     kept \"%s\" (file %d bytes, program keeps %d): chosen %.4f, started afresh %.4f\n",
                         name.toRawUTF8(), (int) fromFile.getSize(), (int) keptSize, chosen, afresh);
            CHECK (chosen > 0.001f);
            CHECK (afresh > 0.001f);
        }
    }
    /* DX7 cartridges in Dexed's folder: a voice chosen by name, heard, and what the
       plugin then keeps names that voice (Dexed 1.1 writes its name; 1.0 its number). */
    if (const auto voices = dexedVoicesFor (desc); ! voices.empty())
    {
        const auto& v = voices[jmin ((size_t) 1, voices.size() - 1)];
        MemoryBlock now, made;
        CHECK (plugin->getState (now) && dexedVoiceState (v.file, v.index, now, made).wasOk());
        CHECK (engine.setPluginState (0, 0, 0, -1, made, v.name).isEmpty());
        CHECK (slot().soundName == v.name);
        const float peak = heardInTime();
        CHECK (peak > 0.001f);
        MemoryBlock kept, raw;
        bool named = false;
        String saw;
        if (plugin->getState (kept) && rawSoundFromState (kept, desc.pluginFormatName, raw))
            if (auto xml = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize()))
            {
                if (auto* cart = xml->getChildByName ("cartridge"))
                {
                    saw = cart->getStringAttribute ("voiceName").trim() + " (voice " + String (cart->getIntAttribute ("program") + 1) + ")";
                    named = cart->getStringAttribute ("voiceName").trim() == v.name && cart->getIntAttribute ("program") == v.index;
                }
                else if (xml->hasTagName ("dexedState"))
                {
                    saw = "voice " + String (xml->getIntAttribute ("currentProgram") + 1);
                    named = xml->getIntAttribute ("currentProgram") == v.index;
                }
            }
        CHECK (named);
        std::printf ("     DX7 cartridge %s, voice %d \"%s\": a chord peaks at %.4f; the plugin now keeps %s\n",
                     v.file.getFileName().toRawUTF8(), v.index + 1, v.name.toRawUTF8(), peak, saw.isEmpty() ? "(no cartridge in its state)" : saw.toRawUTF8());
    }

    /* DW-8000 banks for WJ-8000: a patch chosen by bank and slot, heard, and the
       plugin then keeps that bank with that slot playing. */
    if (const auto patches = dw8000PatchesFor (desc); ! patches.empty())
    {
        const auto it = std::find_if (patches.begin() + 1, patches.end(), [] (const DexedVoice& v) { return v.name != "INIT"; });
        const auto& v = it != patches.end() ? *it : patches.front();
        MemoryBlock now, made;
        CHECK (plugin->getState (now) && dw8000PatchState (v.file, v.index, now, made).wasOk());
        CHECK (engine.setPluginState (0, 0, 0, -1, made, v.name).isEmpty());
        CHECK (slot().soundName == v.name);
        const float peak = heardInTime();
        CHECK (peak > 0.001f);
        MemoryBlock kept, raw;
        int playing = -1;
        if (plugin->getState (kept) && rawSoundFromState (kept, desc.pluginFormatName, raw))
            if (auto xml = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize()))
                if (auto* bank = xml->getChildByName ("PresetBank"))
                    playing = bank->getIntAttribute ("currentPreset", -1);
        CHECK (playing == v.index);
        std::printf ("     DW-8000 bank %s, \"%s\" (slot %d of %d patches listed): a chord peaks at %.4f; the plugin now plays slot %d\n",
                     v.file.getFileName().toRawUTF8(), v.name.toRawUTF8(), v.index, (int) patches.size(), peak, playing);
    }

    if (sounds.size() < 2) { std::printf ("SOUNDS %s: %d failure(s)\n", wanted.toRawUTF8(), failures); std::fflush (stdout); std::_Exit (failures == 0 ? 0 : 1); }

    const auto& a = sounds.front();
    const auto& b = sounds[sounds.size() / 2];
    CHECK (engine.setPluginSound (0, 0, 0, -1, a.file, a.name).isEmpty());
    CHECK (slot().soundName == a.name);
    const auto keptA = slot().state;
    CHECK (keptA != before);
    CHECK (engine.setPluginSound (0, 0, 0, -1, b.file, b.name).isEmpty());
    CHECK (slot().soundName == b.name);
    const auto keptB = slot().state;
    CHECK (keptB != keptA);

    // Saved and read again: the name goes with the program.
    CHECK (SlotDef::fromVar (slot().toVar()).soundName == b.name);

    // Started afresh from the program: the sound chosen.
    engine.reloadPlugin (0, 0, 0);
    settle();
    MemoryBlock reloaded;
    if (auto* p = engine.getPlugin (0, 0, 0); p != nullptr && p->isAlive()) p->getState (reloaded);
    CHECK (reloaded.getSize() > 0);
    CHECK (reloaded == keptB || reloaded != keptA);
    std::printf ("     reloaded %s: %s\n", b.name.toRawUTF8(), reloaded == keptB ? "the same state" : "a state of its own (not the other sound)");

    // A sampler goes on loading after it has said it is ready: asked again for a while.
    float afterReload = 0.0f;
    int tries = 0;
    for (; tries < 20 && afterReload <= 0.001f; ++tries) afterReload = heard();
    std::printf ("     after starting afresh, a chord peaks at %.4f (try %d)\n", afterReload, tries);
    CHECK (engine.setPluginSound (0, 0, 0, -1, b.file, b.name).isEmpty());
    const float afterChoosing = heard();
    std::printf ("     after choosing the sound again, %.4f\n", afterChoosing);
    CHECK (afterChoosing > 0.001f);
    CHECK (afterReload > 0.001f);

    // The sound before, put back.
    CHECK (engine.setPluginState (0, 0, 0, -1, before, {}).isEmpty());
    CHECK (slot().soundName.isEmpty());
    std::printf ("SOUNDS %s: %d failure(s)\n", wanted.toRawUTF8(), failures);
    std::fflush (stdout);
    std::_Exit (failures == 0 ? 0 : 1);
}

/** STAGERIG_TEST_EXPORT_SOUND=<spec file, or one spec line>: a plugin's sound as a
    .stagerig-sound slot, made headless the way Sounds... makes it, for the
    ready sounds in stagerig-sounds. Each line:
        <format>|<bundle path, or LV2 URI>|<sound>|<out file>
    `sound` is a program of the plugin's own by name (or "#<n>", 1-based), a
    preset file (.fxp for Surge XT, .nksf, a DX7 .syx for Dexed with ":<voice>"
    after it, 1-based), "set:<parameter name>=<0..1>;..." for the default with
    those parameters moved, or empty for the plugin's default. The out file gets
    JSON: { "slot": <SlotDef as a setup writes it>, "stableId", "plugin",
    "format", "soundName", "peak" } -- `peak` is what a held chord came to,
    so a sound that is silent is caught. Prints a line per sound; the exit
    code is the number that failed. Starts Wine for a bridged plugin. */
static int exportSounds (const String& spec)
{
    StringArray lines;
    if (const File f (spec); f.existsAsFile()) lines.addLines (f.loadFileAsString()); else lines.add (spec);
    lines.removeEmptyStrings();
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigExportTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigExportTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    int failed = 0;
    for (const auto& line : lines)
    {
        if (line.trim().startsWith ("#")) continue;
        auto parts = StringArray::fromTokens (line, "|", {});
        while (parts.size() < 4) parts.add ({});
        const auto format = parts[0].trim(), where = parts[1].trim(), sound = parts[2].trim();
        const File out (parts[3].trim());
        auto fail = [&] (const String& why) { std::printf ("EXPORT %s: FAILED: %s\n", out.getFileName().toRawUTF8(), why.toRawUTF8()); ++failed; };

        PluginDescription desc;
        bool found = false;
        for (auto* f : host.getFormatManager().getFormats())
            if (f->getName().equalsIgnoreCase (format))
            {
                OwnedArray<PluginDescription> types;
                f->findAllTypesForFile (types, where);
                for (auto* t : types) if (! found || t->isInstrument) { desc = *t; found = true; }
            }
        if (! found) { fail ("no " + format + " plugin at " + where); continue; }

        Engine engine (host, settings, /*startAudioDevice*/ false);
        auto settle = [&engine] { const auto t0 = Time::getMillisecondCounterHiRes(); pump (30);
                                  while (engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0) pump (50); };
        String err;
        if (! engine.addSlot (0, 0, desc, err)) { fail ("could not add " + desc.name + ": " + err); continue; }
        settle();
        auto* plugin = engine.getPlugin (0, 0, 0);
        if (plugin == nullptr || ! plugin->isAlive()) { fail ("could not start " + desc.name + ": " + engine.getPluginLoadError (0, 0, 0)); continue; }

        String problem, soundName;
        const File presetFile (sound.upToLastOccurrenceOf (":", false, false).isNotEmpty() && File (sound.upToLastOccurrenceOf (":", false, false)).existsAsFile()
                                   ? sound.upToLastOccurrenceOf (":", false, false) : sound);
        if (sound.isEmpty()) {}
        else if (sound.startsWith ("set:"))
        {
            // set:<parameter name>=<0..1>;<name>=<0..1>: the plugin's default with these parameters moved (an effect's settings)
            for (const auto& pair : StringArray::fromTokens (sound.substring (4), ";", {}))
            {
                const auto name = pair.upToFirstOccurrenceOf ("=", false, false).trim();
                int index = -1;
                for (const auto& p : plugin->getParameters()) if (index < 0 && (p.name.trim().equalsIgnoreCase (name) || p.id == name)) index = p.index;
                if (index < 0) { problem = "no parameter called " + name; break; }
                if (! plugin->setParameterValue (index, jlimit (0.0f, 1.0f, pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue()))) { problem = "could not set " + name; break; }
            }
            pump (200);
        }
        else if (presetFile.existsAsFile() && presetFile.hasFileExtension (".fxp;.odin"))
        {
            MemoryBlock now, made;
            if (! plugin->getState (now, 10000)) problem = "the plugin did not answer";
            else if (const auto r = fxpState (presetFile, now, made); r.failed()) problem = r.getErrorMessage();
            else { soundName = presetFile.getFileNameWithoutExtension(); problem = engine.setPluginState (0, 0, 0, -1, made, soundName); }
        }
        else if (presetFile.existsAsFile() && presetFile.hasFileExtension (".syx"))
        {
            const int voice = sound.fromLastOccurrenceOf (":", false, false).getIntValue();
            StringArray names;
            MemoryBlock now, made;
            if (! dexedCartridgeNames (presetFile, names)) problem = presetFile.getFileName() + " is not a DX7 cartridge";
            else if (! plugin->getState (now, 10000)) problem = "the plugin did not answer";
            else if (const auto r = dexedVoiceState (presetFile, jlimit (1, 32, voice) - 1, now, made); r.failed()) problem = r.getErrorMessage();
            else { soundName = names[jlimit (1, 32, voice) - 1]; problem = engine.setPluginState (0, 0, 0, -1, made, soundName); }
        }
        else if (presetFile.existsAsFile() && presetFile.hasFileExtension (".nksf"))
        {
            soundName = presetFile.getFileNameWithoutExtension();
            problem = engine.setPluginSound (0, 0, 0, -1, presetFile, soundName);
        }
        else
        {
            const auto programs = plugin->getProgramNames();
            int index = -1;
            if (sound.startsWith ("#")) index = sound.substring (1).getIntValue() - 1;
            else for (int i = 0; i < programs.size() && index < 0; ++i) if (programs[i].trim().equalsIgnoreCase (sound)) index = i;
            if (index < 0 || index >= programs.size()) problem = "no program called " + sound + " (" + String (programs.size()) + " programs)";
            else { soundName = programs[index].trim().isNotEmpty() ? programs[index].trim() : "Program " + String (index + 1); problem = engine.setPluginProgram (0, 0, 0, -1, index, soundName); }
        }
        if (problem.isNotEmpty()) { fail (problem); continue; }

        // Heard: a chord held, so a sound that is silent is caught. A sampler loads on after it says it is ready.
        float peak = 0.0f;
        for (int t = 0; t < 20 && peak <= 0.001f; ++t)
        {
            for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOn (1, n, (uint8) 110));
            for (int i = 0; i < 40; ++i) { peak = jmax (peak, render (engine, 8)); pump (20); }
            for (int n : { 48, 60, 64, 67 }) engine.injectMidi (0, MidiMessage::noteOff (1, n));
            render (engine, 20);
        }
        const auto captured = engine.captureProgram (0, 0);
        if (captured.slots.empty() || captured.slots[0].state.getSize() == 0) { fail ("the plugin gave no state"); continue; }
        auto* o = new DynamicObject();
        o->setProperty ("slot", captured.slots[0].toVar());
        o->setProperty ("stableId", stablePluginId (desc));
        o->setProperty ("plugin", desc.name);
        o->setProperty ("format", desc.pluginFormatName);
        o->setProperty ("soundName", soundName);
        o->setProperty ("peak", peak);
        out.getParentDirectory().createDirectory();
        if (! out.replaceWithText (JSON::toString (var (o)))) { fail ("could not write " + out.getFullPathName()); continue; }
        std::printf ("EXPORT %s: %s (%s) \"%s\", %d bytes of state, a chord peaks at %.4f%s\n", out.getFileName().toRawUTF8(), desc.name.toRawUTF8(),
                     desc.pluginFormatName.toRawUTF8(), soundName.toRawUTF8(), (int) captured.slots[0].state.getSize(), peak, peak > 0.001f ? "" : "  (SILENT)");
        if (peak <= 0.001f) ++failed;
    }
    std::fflush (stdout);
    std::_Exit (failed);
}

/** STAGERIG_TEST_OPEN_SETUP=<setup file>: a setup opened the way StageRig opens
    it (its plugins and sampled instruments looked up here: SoundFiles::resolveSetup,
    with this computer's plugin list and the free-plugins pack), then every sound
    on every keyboard chosen and played, and every song with each of its parts.
    For the demo in stagerig-sounds. Prints what is missing, what fails to load
    and what is silent; the exit code counts them. Starts Wine for a bridged plugin. */
static int openSetup (const String& path)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigOpenSetup-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigOpenSetup";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    /* STAGERIG_TEST_PLUGINS_PACK=<a "StageRig Plugins" folder> and STAGERIG_TEST_LIBRARIES=<folders, colon-separated>:
       the packs as built, before they are installed (LV2_PATH is read when the host starts). */
    const String packDir = builtPluginsPack();
    File soundsSettings = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig");
    if (const char* libs = std::getenv ("STAGERIG_TEST_LIBRARIES"); libs != nullptr && *libs != 0)
    {
        soundsSettings = scratch;
        scratch.getChildFile ("Sample libraries.txt").replaceWithText (StringArray::fromTokens (libs, ":", {}).joinIntoString ("\n") + "\n");
    }
    PluginHost host (settings);
    // This computer's plugin list, as StageRig has it, and the free-plugins pack's.
    if (auto xml = parseXML (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* kp = v->getChildByName ("KNOWNPLUGINS")) host.getKnownPlugins().recreateFromXml (*kp);
    knowPackPlugins (host, packDir);

    Setup setup;
    if (const auto r = Setup::loadFromFile (File (path), setup); r.failed()) { std::printf ("OPEN: could not read %s: %s\n", path.toRawUTF8(), r.getErrorMessage().toRawUTF8()); return 1; }
    int problems = 0;
    StringArray changed, missing;
    // Sampled instruments are looked for where StageRig on this computer looks, its sample libraries too.
    const int repointed = SoundFiles::resolveSetup (setup, soundsSettings, host, &changed, &missing);
    std::printf ("OPEN %s: %d inputs, %d songs, %d sets; %d plugins or instruments found where this computer keeps them\n", File (path).getFileName().toRawUTF8(),
                 (int) setup.inputs.size(), (int) setup.songs.size(), (int) setup.sets.size(), repointed);
    for (const auto& c : changed) std::printf ("  stand-in: %s\n", c.toRawUTF8());
    for (const auto& m : missing) { std::printf ("  MISSING: %s\n", m.toRawUTF8()); ++problems; }

    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);
    auto settle = [&engine] { const auto t0 = Time::getMillisecondCounterHiRes(); pump (30);
                              while (engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 180000.0) pump (50); };
    engine.loadSetup (setup);
    settle();
    auto chord = [&engine] (int input)
    {
        float peak = 0.0f;
        for (int t = 0; t < 10 && peak <= 0.001f; ++t)
        {
            // A chord, and every other try a drum kit's kick, snare and hi-hat (a chord falls past most kits' keys).
            const std::vector<int> notes = (t % 2 == 0) ? std::vector<int> { 48, 60, 64, 67 } : std::vector<int> { 36, 38, 42 };
            for (int n : notes) engine.injectMidi (input, MidiMessage::noteOn (1, n, (uint8) 100));
            for (int i = 0; i < 30; ++i) { peak = jmax (peak, render (engine, 8)); pump (15); }
            for (int n : notes) engine.injectMidi (input, MidiMessage::noteOff (1, n));
            render (engine, 40);
        }
        return peak;
    };
    const auto& inputs = engine.getSetup().inputs;
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        if (inputs[(size_t) i].isTrack() || inputs[(size_t) i].isAudio()) continue;
        for (int p = 0; p < InputDef::numPrograms; ++p)
        {
            const auto& prog = inputs[(size_t) i].programs[(size_t) p];
            if (prog.slots.empty()) continue;
            engine.selectProgram (i, p);
            settle();
            String errors;
            for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
                if (const auto e = engine.getPluginLoadError (i, p, sl); e.isNotEmpty()) errors << "  " << e;
            const float peak = chord (i);
            const bool bad = errors.isNotEmpty() || peak <= 0.001f;
            std::printf ("  %s %s %03d %-28s %s peak %.3f%s\n", bad ? "FAIL" : "ok  ", inputs[(size_t) i].name.toRawUTF8(), p,
                         (prog.name + (prog.group.isNotEmpty() ? " [" + prog.group + "]" : String())).toRawUTF8(),
                         String ((int) prog.slots.size()).toRawUTF8(), peak, errors.toRawUTF8());
            if (bad) ++problems;
        }
    }
    const auto songs = engine.getSongs();
    for (int s = 0; s < (int) songs.size(); ++s)
    {
        engine.selectSong (s);
        settle();
        const int parts = engine.getSceneCount();
        for (int part = 0; part < jmax (1, parts); ++part)
        {
            if (parts > 0) { engine.selectScene (part); settle(); }
            float peak = 0.0f;
            for (int i = 0; i < (int) inputs.size(); ++i)
                if (! inputs[(size_t) i].isTrack() && ! inputs[(size_t) i].isAudio() && ! inputs[(size_t) i].programs[(size_t) inputs[(size_t) i].currentProgram].slots.empty())
                    peak = jmax (peak, chord (i));
            const bool bad = peak <= 0.001f;
            std::printf ("  %s song %-24s %s peak %.3f\n", bad ? "FAIL" : "ok  ", songs[(size_t) s].name.toRawUTF8(),
                         parts > 0 ? ("part " + String (part + 1) + "/" + String (parts) + " " + songs[(size_t) s].markers[(size_t) part].name).toRawUTF8() : "(no parts)", peak);
            if (bad) ++problems;
        }
    }
    for (const auto& set : engine.getSets()) std::printf ("  set list %s: %d songs\n", set.name.toRawUTF8(), (int) set.songs.size());
    std::printf ("OPEN: %d problem(s)\n", problems);
    std::fflush (stdout);
    std::_Exit (problems);
}

/* A keyboard speaking MIDI-CI Property Exchange, played by JUCE's own
   MIDI-CI: it finds StageRig, reads the program in play, the programs and the
   knobs, and is told when the program changes. Each answer is checked against
   what the specifications say -- M2-101 MIDI-CI 1.2, M2-103 Common Rules for
   Property Exchange 1.2, M2-105 Foundational Resources, M2-107 ProgramList,
   and Korg's Keystage Property Exchange Resource List 1.0.
   STAGERIG_TEST_MIDICI=1 runs only this. Returns the failures. */
static int checkMidiCi()
{
    const int before = failures;
    {
        namespace ci = juce::midi_ci;
        std::deque<std::vector<std::byte>> toKeyboard, toRig;
        struct Out : ci::DeviceMessageHandler
        {
            std::deque<std::vector<std::byte>>& q;
            explicit Out (std::deque<std::vector<std::byte>>& d) : q (d) {}
            void processMessage (ump::BytesOnGroup m) override { q.emplace_back (m.bytes.begin(), m.bytes.end()); }
        } keyboardOut (toRig);
        struct Heard : ci::DeviceListener
        {
            struct Update { String command, subscribeId; var body; };
            std::vector<Update> updates;
            void propertySubscriptionDataReceived (ci::MUID, const ci::PropertySubscriptionData& d) override
            {
                updates.push_back ({ ci::PropertySubscriptionCommandUtils::toString (d.header.command), d.header.subscribeId,
                                     d.body.empty() ? var() : ci::Encodings::jsonFrom7BitText (d.body) });
            }
        } heard;
        Random random;
        // A keyboard whose SysEx messages hold 1024 bytes (one that asks must take 512 at least, M2-101 5.5.3).
        auto keyboard = std::make_unique<ci::Device> (ci::DeviceOptions().withOutputs ({ &keyboardOut })
                                 .withDeviceInfo ({ { std::byte { 0x42 }, std::byte {}, std::byte {} }, {}, {}, {} })
                                 .withFeatures (ci::DeviceFeatures().withPropertyExchangeSupported())
                                 .withMaxSysExSize (1024)
                                 .withProductInstanceId (ci::DeviceOptions::makeProductInstanceId (random)));
        keyboard->addListener (heard);
        PropertyResponder rig ([&toKeyboard] (Span<const std::byte> b) { toKeyboard.emplace_back (b.begin(), b.end()); });
        auto settleCi = [&]
        {
            for (int i = 0; i < 1000 && (! toKeyboard.empty() || ! toRig.empty()); ++i)
            {
                if (! toRig.empty())      { auto m = std::move (toRig.front()); toRig.pop_front(); rig.receive (Span<const std::byte> (m.data(), m.size())); }
                if (! toKeyboard.empty()) { auto m = std::move (toKeyboard.front()); toKeyboard.pop_front(); if (keyboard != nullptr) keyboard->processMessage ({ 0, m }); }
            }
        };
        auto entry = [] (const var& list, const String& resource) -> var
        {
            if (const auto* a = list.getArray())
                for (const auto& e : *a)
                    if (e.getProperty ("resource", {}) == var (resource)) return e;
            return {};
        };

        // The keyboard finds StageRig before StageRig has shown it anything, as one found at start-up does.
        CHECK (! rig.isAskedFor());
        keyboard->sendDiscovery();
        settleCi();
        const auto muids = keyboard->getDiscoveredMuids();
        CHECK (muids.size() == 1);
        if (muids.size() != 1) return failures - before;
        const auto m = muids[0];
        // As a keyboard does next: what can you tell me? Then JUCE reads ResourceList, DeviceInfo and ChannelList.
        keyboard->sendPropertyCapabilitiesInquiry (m);
        settleCi();
        const auto resources = keyboard->getResourceListForMuid (m);
        const auto info = keyboard->getDeviceInfoForMuid (m);
        std::printf ("     MIDI-CI: resources %s, device %s\n", JSON::toString (resources, true).toRawUTF8(), JSON::toString (info, true).toRawUTF8());
        CHECK (rig.isAskedFor());

        // ResourceList (M2-103 14): every resource but itself; a maker's resource with its schema's title, type and where to ask for the rest (14.4).
        CHECK (resources.size() == 6 && entry (resources, "ResourceList").isVoid());
        CHECK (entry (resources, "DeviceInfo").isObject() && entry (resources, "JSONSchema").isObject());
        CHECK (entry (resources, "ChannelList").getProperty ("canSubscribe", {}) == var (true));
        CHECK (entry (resources, "ProgramList").getProperty ("canSubscribe", {}) == var (true) && entry (resources, "ProgramList").getProperty ("canPaginate", {}) == var (true));
        for (const auto* x : { "X-ParameterList", "X-ProgramEdit" })
        {
            const auto schema = entry (resources, x).getProperty ("schema", {});
            CHECK (entry (resources, x).getProperty ("canSubscribe", {}) == var (true) && schema.hasProperty ("title") && schema.hasProperty ("type")
                   && schema.getProperty ("$ref", {}).toString().startsWith ("midi+jsonschema://"));
        }
        CHECK (entry (resources, "X-ParameterList").getProperty ("schema", {}).getProperty ("type", {}) == var ("array"));
        CHECK (entry (resources, "X-ProgramEdit").getProperty ("schema", {}).getProperty ("type", {}) == var ("object"));

        // DeviceInfo (M2-105 3.2): the ids as in the Discovery reply, 7D (125) being MIDI's non-commercial maker, and every required name.
        const auto discovery = keyboard->getDiscoveryInfoForMuid (m);
        CHECK (discovery.has_value() && discovery->maximumSysexSize >= 512);
        auto ids = [] (const var& a) { StringArray s; for (int i = 0; i < a.size(); ++i) s.add (a[i].toString()); return s.joinIntoString (","); };
        auto bytes = [] (const auto& arr) { StringArray s; for (auto b : arr) s.add (String ((int) b)); return s.joinIntoString (","); };
        CHECK (ids (info.getProperty ("manufacturerId", {})) == "125,0,0" && discovery.has_value() && ids (info.getProperty ("manufacturerId", {})) == bytes (discovery->device.manufacturer));
        CHECK (discovery.has_value() && ids (info.getProperty ("familyId", {})) == bytes (discovery->device.family) && ids (info.getProperty ("modelId", {})) == bytes (discovery->device.modelNumber)
               && ids (info.getProperty ("versionId", {})) == bytes (discovery->device.revision));
        for (const auto* field : { "manufacturer", "family", "model", "version" })
            CHECK (info.getProperty (field, {}).toString().isNotEmpty());
        CHECK (info.getProperty ("model", {}) == var ("StageRig"));

        // Asked before StageRig has anything to show: the resources are there, empty, not missing (404).
        const auto channelsBefore = keyboard->getChannelListForMuid (m);
        CHECK (channelsBefore.isArray() && channelsBefore.size() == 0);

        int status = 0; String message; var body; int total = 0;
        auto get = [&] (const String& resource, const String& resId, std::optional<ci::Pagination> page)
        {
            ci::PropertyRequestHeader h;
            h.resource = resource;
            h.resId = resId;
            h.pagination = page;
            status = 0; message.clear(); body = var(); total = -1;
            keyboard->sendPropertyGetInquiry (m, h, [&] (const ci::PropertyExchangeResult& r)
            {
                if (r.getError().has_value()) return;
                const auto reply = r.getHeaderAsReplyHeader();
                status = reply.status;
                message = reply.message;
                body = ci::Encodings::jsonFrom7BitText (r.getBody());
                const auto it = reply.extended.find (Identifier ("totalCount"));
                total = it != reply.extended.end() ? (int) it->second : -1;
            });
            settleCi();
            return status == 200;
        };
        CHECK (get ("X-ProgramEdit", {}, std::nullopt) && body.getProperty ("currentValues", {}).isArray() && body.getProperty ("currentValues", {}).size() == 0);
        CHECK (get ("ProgramList", {}, std::nullopt) && body.isArray() && body.size() == 0 && total == 0);

        // Now StageRig shows it something.
        SurfaceView pv;
        pv.inputName = "Upper"; pv.channel = 2; pv.program = 3; pv.programName = "Grand Piano";
        pv.programs = { { 0, "Organ" }, { 3, "Grand Piano" }, { 9, "Strings" } };
        pv.knobNames[0] = "Cutoff"; pv.knobValues[0] = "40%"; pv.knobLevels[0] = 0.4f;
        for (int k = 0; k < SurfaceView::numKnobs; ++k) pv.knobControllers[(size_t) k] = SurfaceControls::autoKnobCC + k;
        rig.show (pv);
        settleCi();

        // ChannelList (M2-105 4.3): the input, its channel (from 1), the program's name and [bank MSB, bank LSB, program], and links to the programs and to Korg's knobs.
        CHECK (get ("ChannelList", {}, std::nullopt) && body.size() == 1 && total == -1);
        std::printf ("     MIDI-CI: a keyboard found StageRig, read %s\n", JSON::toString (body, true).toRawUTF8());
        const auto ch = body[0];
        CHECK (ch.getProperty ("title", {}) == var ("Upper") && ch.getProperty ("channel", {}) == var (2) && ch.getProperty ("programTitle", {}) == var ("Grand Piano"));
        CHECK (ch.getProperty ("bankPC", {}).size() == 3 && ch.getProperty ("bankPC", {})[0] == var (0) && ch.getProperty ("bankPC", {})[2] == var (3));
        CHECK (entry (ch.getProperty ("links", {}), "ProgramList").getProperty ("resId", {}).toString().isNotEmpty()
               && entry (ch.getProperty ("links", {}), "X-ParameterList").isObject() && entry (ch.getProperty ("links", {}), "X-ProgramEdit").isObject());
        {
            // No program in play: the entry is still there, without one.
            SurfaceView none = pv; none.program = -1; none.programName.clear();
            const auto c = PropertyResponder::channelList (none);
            CHECK (c.size() == 1 && c[0].getProperty ("title", {}) == var ("Upper") && c[0].getProperty ("channel", {}) == var (2)
                   && ! c[0].hasProperty ("programTitle") && ! c[0].hasProperty ("bankPC") && c[0].hasProperty ("links"));
        }

        // ProgramList (M2-107; M2-103 8.6.2): every program with something in it; totalCount in every reply; a page from a 0-based offset; with or without a resId (a Keystage sends none).
        CHECK (get ("ProgramList", {}, std::nullopt) && body.size() == 3 && total == 3 && body[0].getProperty ("title", {}) == var ("Organ"));
        CHECK (get ("ProgramList", "all", ci::Pagination { 1, 5 }) && total == 3 && body.size() == 2
               && body[0].getProperty ("title", {}) == var ("Grand Piano") && body[1].getProperty ("bankPC", {})[2] == var (9));
        CHECK (get ("ProgramList", {}, ci::Pagination { 0, 1 }) && total == 3 && body.size() == 1 && body[0].getProperty ("title", {}) == var ("Organ"));
        CHECK (get ("ProgramList", {}, ci::Pagination { 5, 2 }) && total == 3 && body.size() == 0);

        // Korg's resources, as the Keystage Property Exchange Resource List has them: name, controlcc, default; currentValues of name, value, displayValue, displayUnit.
        CHECK (get ("X-ParameterList", {}, std::nullopt) && body.size() == 8 && total == -1
               && body[0].getProperty ("name", {}) == var ("Cutoff") && body[0].getProperty ("controlcc", {}) == var (102) && body[0].getProperty ("default", {}) == var (0)
               && body[7].getProperty ("controlcc", {}) == var (109));
        CHECK (get ("X-ProgramEdit", {}, std::nullopt) && body.getProperty ("currentValues", {}).size() == 8);
        {
            const auto v0 = body.getProperty ("currentValues", {})[0];
            CHECK (v0.getProperty ("name", {}) == var ("Cutoff") && v0.getProperty ("value", {}) == var (51)
                   && v0.getProperty ("displayValue", {}) == var ("40%") && v0.hasProperty ("displayUnit"));
        }
        // JSONSchema (M2-105 5): the schemas the ResourceList refers to, by resId.
        CHECK (get ("JSONSchema", "parameterListSchema", std::nullopt) && body.getProperty ("type", {}) == var ("array")
               && body.getProperty ("items", {}).getProperty ("properties", {}).hasProperty ("controlcc"));
        CHECK (get ("JSONSchema", "programEditSchema", std::nullopt) && body.getProperty ("properties", {}).hasProperty ("currentValues"));
        // Not there: 404, with a word of why (M2-103 7.4).
        CHECK (! get ("JSONSchema", "nothing", std::nullopt) && status == 404 && message.isNotEmpty());
        CHECK (! get ("X-Nothing", {}, std::nullopt) && status == 404 && message.isNotEmpty());
        {
            // StageRig's properties are not the keyboard's to set.
            ci::PropertyRequestHeader h;
            h.resource = "ChannelList";
            const auto text = ci::Encodings::jsonTo7BitText (PropertyResponder::channelList (pv));
            int setStatus = 0;
            keyboard->sendPropertySetInquiry (m, h, text, [&] (const ci::PropertyExchangeResult& r) { if (! r.getError().has_value()) setStatus = r.getHeaderAsReplyHeader().status; });
            settleCi();
            CHECK (setStatus == 405);
        }

        // Subscriptions (M2-103 11): each gets its subscribeId (8 characters at most), which names it in every update.
        std::map<String, ci::SubscriptionKey> keys;
        std::map<String, String> subIds;
        for (const auto* resource : { "ChannelList", "ProgramList", "X-ParameterList", "X-ProgramEdit" })
        {
            ci::PropertySubscriptionHeader h;
            h.resource = resource;
            h.command = ci::PropertySubscriptionCommand::start;
            keys.emplace (resource, keyboard->beginSubscription (m, h));
            settleCi();
            const auto id = keyboard->getSubscribeIdForKey (keys.at (resource));
            CHECK (id.has_value() && id->isNotEmpty() && id->length() <= 8);
            subIds[resource] = id.value_or (String());
        }
        CHECK (subIds["ChannelList"] != subIds["X-ProgramEdit"]);
        {
            // One not said to be subscribable is refused: no subscribeId.
            ci::PropertySubscriptionHeader h;
            h.resource = "DeviceInfo";
            h.command = ci::PropertySubscriptionCommand::start;
            const auto key = keyboard->beginSubscription (m, h);
            settleCi();
            CHECK (keyboard->getSubscribeIdForKey (key).value_or (String()).isEmpty());
        }
        auto updatesOf = [&] (const String& command, const String& id)
        {
            std::vector<var> bodies;
            for (const auto& u : heard.updates)
                if (u.command == command && u.subscribeId == id) bodies.push_back (u.body);
            return bodies;
        };
        auto countOf = [&] (const String& id) { int n = 0; for (const auto& u : heard.updates) n += u.subscribeId == id; return n; };

        // A program change goes whole (full) to the ChannelList's subscriber; the program list, read a page at a time, is only said to have changed (notify); the knobs, unchanged, are not mentioned.
        heard.updates.clear();
        pv.program = 9; pv.programName = "Strings";
        pv.programs = { { 0, "Organ" }, { 9, "Strings" } };
        rig.show (pv);
        settleCi();
        std::printf ("     MIDI-CI: %d updates after a program change\n", (int) heard.updates.size());
        {
            const auto full = updatesOf ("full", subIds["ChannelList"]);
            CHECK (full.size() == 1 && countOf (subIds["ChannelList"]) == 1
                   && full[0][0].getProperty ("programTitle", {}) == var ("Strings") && full[0][0].getProperty ("bankPC", {})[2] == var (9));
            CHECK (updatesOf ("notify", subIds["ProgramList"]).size() == 1 && countOf (subIds["ProgramList"]) == 1);
            CHECK (countOf (subIds["X-ParameterList"]) == 0 && countOf (subIds["X-ProgramEdit"]) == 0);
        }

        // A knob the keyboard itself turned is not echoed (its screen shows it already) ...
        heard.updates.clear();
        rig.knobTurnedOnKeyboard (0);
        pv.knobValues[0] = "45%"; pv.knobLevels[0] = 0.45f;
        rig.show (pv);
        settleCi();
        CHECK (heard.updates.empty());
        // ... one moved elsewhere is told, whole, since the eight knobs fit the keyboard's SysEx ...
        pv.knobValues[1] = "70%"; pv.knobLevels[1] = 0.7f;
        rig.show (pv);
        settleCi();
        {
            const auto full = updatesOf ("full", subIds["X-ProgramEdit"]);
            CHECK (full.size() == 1 && heard.updates.size() == 1 && full[0].getProperty ("currentValues", {})[1].getProperty ("value", {}) == var (89));
        }
        // ... a new knob name tells the knobs again, whole ...
        heard.updates.clear();
        pv.knobNames[1] = "Res";
        rig.show (pv);
        settleCi();
        {
            const auto full = updatesOf ("full", subIds["X-ParameterList"]);
            CHECK (full.size() == 1 && full[0][1].getProperty ("name", {}) == var ("Res") && full[0][1].getProperty ("controlcc", {}) == var (103));
            CHECK (updatesOf ("full", subIds["X-ProgramEdit"]).size() == 1 && countOf (subIds["ChannelList"]) == 0 && countOf (subIds["ProgramList"]) == 0);
        }
        // ... and names too long for one SysEx message are only said to have changed (notify), for the keyboard to ask again (M2-103 11.1.1).
        heard.updates.clear();
        for (int k = 0; k < SurfaceView::numKnobs; ++k) pv.knobNames[(size_t) k] = String::repeatedString ("Resonance ", 12).trim() + String (k);
        rig.show (pv);
        settleCi();
        CHECK (updatesOf ("notify", subIds["X-ParameterList"]).size() == 1 && updatesOf ("full", subIds["X-ParameterList"]).empty());
        CHECK (updatesOf ("notify", subIds["X-ProgramEdit"]).size() == 1 && updatesOf ("full", subIds["X-ProgramEdit"]).empty());
        CHECK (get ("X-ParameterList", {}, std::nullopt) && body[7].getProperty ("name", {}).toString().endsWith ("Resonance7"));

        // The keyboard ends one subscription (M2-103 11.5): that resource is no longer told, the others still are.
        keyboard->endSubscription (keys.at ("X-ProgramEdit"));
        settleCi();
        heard.updates.clear();
        pv.knobValues[2] = "10%"; pv.knobLevels[2] = 0.1f;
        rig.show (pv);
        settleCi();
        CHECK (heard.updates.empty());
        pv.program = 0; pv.programName = "Organ";
        rig.show (pv);
        settleCi();
        CHECK (countOf (subIds["ChannelList"]) == 1 && countOf (subIds["X-ProgramEdit"]) == 0);
        CHECK (rig.getLog().joinIntoString ("\n").contains ("no longer told of X-ProgramEdit"));

        // The keyboard goes away (Invalidate MUID): every subscription ends with it, and nothing more is sent its way.
        keyboard.reset();
        settleCi();
        CHECK (rig.getLog().joinIntoString ("\n").contains ("the keyboard left"));
        pv.program = 9; pv.programName = "Strings";
        rig.show (pv);
        CHECK (toKeyboard.empty());
    }
    return failures - before;
}

/* STAGERIG_TEST_MIDI2=1: what this computer offers for MIDI 2.0 -- every
   MIDI endpoint, the protocol it speaks and its MIDI inputs -- and whether a
   MIDI 2.0 keyboard can be made in software, as the tests make one. */
static int probeMidi2()
{
    namespace ump = juce::universal_midi_packets;
    auto* endpoints = ump::Endpoints::getInstance();
    const auto backend = endpoints->getBackend();
    std::printf ("midi2: backend %d, virtual MIDI 2.0 service %d\n", backend.has_value() ? (int) *backend : -1,
                 (int) endpoints->isVirtualMidiUmpServiceActive());
    auto list = [endpoints]
    {
        for (const auto& id : endpoints->getEndpoints())
        {
            const auto ep = endpoints->getEndpoint (id);
            const auto info = endpoints->getStaticDeviceInfo (id);
            const auto protocol = ep.has_value() ? ep->getProtocol() : std::nullopt;
            std::printf ("midi2: %-40s protocol %s, MIDI 2.0 support %d\n",
                         (ep.has_value() ? ep->getName() : info.has_value() ? info->getName() : String ("?")).toRawUTF8(),
                         ! protocol.has_value() ? "?" : *protocol == ump::PacketProtocol::MIDI_2_0 ? "2.0" : "1.0",
                         ep.has_value() ? (int) ep->hasMidi2Support() : -1);
            if (info.has_value())
                for (const auto& legacy : info->getLegacyIdentifiersSrc())
                    if (legacy.isNotEmpty())
                        std::printf ("midi2:     input %s, heard as MIDI 2.0: %d\n", legacy.toRawUTF8(), (int) Midi2Inputs::isMidi2 (legacy));
        }
    };
    list();
    auto session = endpoints->makeSession ("StageRig MIDI 2 probe");
    std::printf ("midi2: session %d\n", (int) session.isAlive());
    const auto block = ump::Block{}.withName ("Keys").withFirstGroup (0).withNumGroups (1).withEnabled (true)
                                   .withDirection (ump::BlockDirection::bidirectional);
    auto keys = session.createVirtualEndpoint ("StageRig MIDI 2 probe keys", ump::DeviceInfo{}, "stagerig-probe-1",
                                               ump::PacketProtocol::MIDI_2_0, Span<const ump::Block> (&block, 1), ump::BlocksAreStatic::yes);
    std::printf ("midi2: virtual MIDI 2.0 keyboard %d\n", (int) keys.isAlive());
    if (keys.isAlive())
    {
        MessageManager::getInstance()->runDispatchLoopUntil (500);
        list();
    }
    return 0;
}

/* DW-8000 banks: found in any layout, each patch named by bank and slot, a
   blank one INIT, only for WJ-8000. */
static void testDw8000Banks (const File& scratch)
{
    const auto data = scratch.getChildFile ("xdg");
    const auto folder = data.getChildFile ("stagerig/DW-8000 banks/Mine");
    CHECK (folder.createDirectory());
    static const uint8 init[51] = { 0x01, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0x00,
                             0x00, 0x00, 0x14, 0x05, 0x0f, 0x14, 0x0a, 0x0f, 0x0a, 0x03, 0x03, 0x0f, 0x19, 0x0a, 0x14, 0x0c, 0x03,
                             0x00, 0x0a, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    auto bankFile = [] (bool hardware, int blankSlot)
    {
        MemoryOutputStream out;
        for (int p = 0; p < 64; ++p)
        {
            if (hardware) { out.writeByte ((char) 0xc0); out.writeByte ((char) p); }
            for (int b : { 0xf0, 0x42, 0x30, 0x03, 0x40 }) out.writeByte ((char) b);
            for (int i = 0; i < 51; ++i) out.writeByte ((char) (p == blankSlot ? init[i] : (p + i) % 32));
            out.writeByte ((char) 0xf7);
            if (hardware) for (int b : { 0xf0, 0x42, 0x30, 0x03, 0x11, p, 0xf7 }) out.writeByte ((char) b);
        }
        return out.getMemoryBlock();
    };
    CHECK (folder.getChildFile ("Bank A.syx").replaceWithData (bankFile (true, 2).getData(), 64 * 66));
    CHECK (folder.getChildFile ("Raw.SYX").replaceWithData (bankFile (false, -1).getData(), 64 * 57));
    CHECK (folder.getChildFile ("Short.syx").replaceWithData (bankFile (false, -1).getData(), 63 * 57));    // no bank
    const auto oldData = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    ::setenv ("XDG_DATA_HOME", data.getFullPathName().toRawUTF8(), 1);
    PluginDescription wj, other;
    wj.name = "WJ-8000";
    other.name = "Dexed";
    const auto patches = dw8000PatchesFor (wj);
    CHECK (dw8000PatchesFor (other).empty());
    CHECK (patches.size() == 128);
    if (patches.size() == 128)
    {
        CHECK (patches[0].name == "Bank A 11" && patches[1].name == "Bank A 12" && patches[2].name == "INIT");
        CHECK (patches[63].name == "Bank A 88" && patches[64].name == "Raw 11");
        CHECK (patches[0].group == StringArray ({ "DW-8000 banks", "Mine", "Bank A" }));
        CHECK (patches[2].index == 2 && patches[2].file.getFileName() == "Bank A.syx");
    }
    MemoryBlock out;
    CHECK (dw8000PatchState (folder.getChildFile ("Short.syx"), 0, {}, out).failed());
    if (oldData.isEmpty()) ::unsetenv ("XDG_DATA_HOME"); else ::setenv ("XDG_DATA_HOME", oldData.toRawUTF8(), 1);
}

/* Find a sound: kinds from names and groups, one version of each plugin, and
   the search -- every word somewhere, the name's words first, ready sounds before presets. */
static void testSoundIndex()
{
    using SoundIndex::kindFor;
    CHECK (kindFor ("E.PIANO 1", {}) == "Pianos & Keys");
    CHECK (kindFor ("Zork", { "Factory patches", "Keys" }) == "Pianos & Keys");
    CHECK (kindFor ("Zork", { "Pads", "Factory" }) == "Synths");                 // the innermost group first: "Factory" says nothing, "Pads" does
    CHECK (kindFor ("Zork", {}, "Instrument|Synth") == "Synths");
    CHECK (kindFor ("Zork", {}) == "Other");
    CHECK (kindFor ("DX7 Bass", {}) == "Bass" && kindFor ("DX7 Brass", {}) == "Brass" && kindFor ("DX7 Lead", {}) == "Synths");

    PluginDescription lv2, vst3, fx;
    lv2.name = vst3.name = "Dexed"; lv2.pluginFormatName = "LV2"; vst3.pluginFormatName = "VST3";
    lv2.isInstrument = vst3.isInstrument = true;
    fx.name = "Reverb"; fx.pluginFormatName = "VST3"; fx.isInstrument = false;
    Array<PluginDescription> known; known.add (lv2, fx, vst3);
    const auto chosen = SoundIndex::pluginsToIndex (known);
    CHECK (chosen.size() == 1 && chosen[0].pluginFormatName == "VST3");

    std::vector<FoundSound> all;
    auto add = [&all] (FoundSound::Type t, const String& name, const String& plugin, const String& where)
    {
        FoundSound s; s.type = t; s.name = name; s.plugin = plugin; s.where = where;
        SoundIndex::finish (s);
        all.push_back (s);
    };
    add (FoundSound::Type::preset, "Pad Warm Strings", "Surge XT", "Factory patches  >  Pads");
    add (FoundSound::Type::ready,  "Warm Pad", "Ready sound", "A soft synth pad");
    add (FoundSound::Type::preset, "Analog Bass", "Surge XT", "Factory patches  >  Basses");
    add (FoundSound::Type::preset, "BASS 1", "Dexed", "DX7 cartridges  >  rom1a");
    add (FoundSound::Type::sampled, "Electric Bass", "Sampled instrument", "StageRig Band");
    auto names = [&all] (const String& q, const String& kind = {})
    {
        StringArray out;
        for (int i : SoundIndex::search (all, q, kind)) out.add (all[(size_t) i].name);
        return out.joinIntoString ("|");
    };
    CHECK (names ("warm pad") == "Warm Pad|Pad Warm Strings");                  // both name words: the ready sound first
    CHECK (names ("dexed bass") == "BASS 1");                                   // the plugin's name is searched
    CHECK (names ("bass") == "Electric Bass|Analog Bass|BASS 1");               // sampled before presets, then by name
    CHECK (names ("", "Bass") == "Electric Bass|Analog Bass|BASS 1");
    CHECK (names ("basses") == "Analog Bass");                                  // the maker's group
    CHECK (names ("organ").isEmpty());

    // Built-in programs: blank ones (generic names) are left out; kept by plugin version.
    PluginDescription odin; odin.name = "Odin2"; odin.pluginFormatName = "VST3"; odin.fileOrIdentifier = "/x/Odin2.vst3";
    odin.uniqueId = 7; odin.version = "2.4"; odin.manufacturerName = "TheWaveWarden";
    const auto progs = SoundIndex::programSounds (odin, { "Warm Pad", "", "Fat Bass" });
    CHECK (progs.size() == 2 && progs[1].choice.from == SoundChoice::From::program && progs[1].choice.program == 2 && progs[1].kind == "Bass");
    CHECK (progs[0].words.contains ("wavewarden") && progs[0].words.contains ("built-in programs"));   // the maker is searched too
    const auto zyn = SoundIndex::programSounds (odin, { "Arpeggios: 0001-Arpeggio1.xiz", "Strings: 0033-Slow Strings.xiz" });
    CHECK (zyn.size() == 2 && zyn[1].name == "Slow Strings" && zyn[1].choice.group.joinIntoString ("|") == "Built-in programs|Strings"
           && zyn[1].kind == "Strings" && zyn[0].words.contains ("arpeggios"));
    {
        const File kept = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigProgramNames-" + String (Time::currentTimeMillis()) + ".json");
        StringArray got;
        {
            SoundIndex::ProgramNames n (kept);
            CHECK (! n.known (odin, got));
            n.remember (odin, { "Warm Pad", "", "Fat Bass" });
        }
        SoundIndex::ProgramNames again (kept);
        CHECK (again.known (odin, got) && got.size() == 3 && got[2] == "Fat Bass");
        auto newer = odin; newer.version = "2.5";
        CHECK (! again.known (newer, got));                                      // updated: read again
        kept.deleteFile();
    }
    {
        // Windows plugins (yabridge's) are read after the rest, each group in its own order.
        const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigWindowsLast-" + String (Time::currentTimeMillis()));
        const File bridged = dir.getChildFile ("yabridge").getChildFile ("Win Synth.vst3");
        bridged.createDirectory();
        auto plugin = [] (const String& name, const String& file) { PluginDescription d; d.name = name; d.fileOrIdentifier = file; return d; };
        std::vector<PluginDescription> order { plugin ("Win Synth", bridged.getFullPathName()), plugin ("Dexed", "/x/Dexed.vst3"),
                                               plugin ("Win Synth 2", bridged.getFullPathName()), plugin ("Odin2", "/x/Odin2.vst3") };
        CHECK (SoundIndex::windowsLast (order) == 2);
        StringArray got;
        for (const auto& d : order) got.add (d.name);
        CHECK (got.joinIntoString ("|") == "Dexed|Odin2|Win Synth|Win Synth 2");
        dir.deleteRecursively();
    }

    {   // A ready sound says what makes it
        PluginDescription surge, kr, sfz;
        surge.name = "Surge XT"; kr.name = "Ultramaster KR-106"; surge.pluginFormatName = kr.pluginFormatName = "VST3";
        sfz.name = "Grand Piano"; sfz.pluginFormatName = "SFZ";
        CHECK (SoundFiles::engineOf ({ surge, surge }) == "Surge XT");
        CHECK (SoundFiles::engineOf ({ sfz, surge, sfz }) == "Surge XT + sampled");
        CHECK (SoundFiles::engineOf ({}).isEmpty());
        auto b = surge, c = surge, e = surge;
        b.name = "B"; c.name = "C"; e.name = "E";
        CHECK (SoundFiles::engineOf ({ surge, b, c, e }) == "Surge XT + B + 2 more");
        CHECK (SoundFiles::withEngine ("Juno Strings", SoundFiles::engineOf ({ kr })) == "Juno Strings (Ultramaster KR-106)");
        CHECK (SoundFiles::withEngine ("Six Sines Bass", "Six Sines") == "Six Sines Bass");
        CHECK (SoundFiles::withEngine ("Old Sound", {}) == "Old Sound");
    }

    SoundFinder finder;
    finder.setSize (640, 640);
    finder.expect (1);
    finder.addSounds (all, true);
    finder.setSearch ("pad");
    CHECK (finder.lines().joinIntoString ("|") == "Warm Pad|Pad Warm Strings");
    finder.setPlugin ("Surge XT");
    CHECK (finder.lines().joinIntoString ("|") == "Pad Warm Strings");           // one plugin's
    finder.setSearch ({});
    CHECK (finder.lines().joinIntoString ("|") == "Analog Bass|Pad Warm Strings");
    finder.setPlugin ({});
    CHECK (SoundIndex::search (all, "bass", {}, "Dexed").size() == 1);
    String added;
    finder.add = [&added] (const FoundSound& f) { added = f.name; };
    finder.setSearch ("analog");
    finder.navigate (KeyPress (KeyPress::returnKey));                           // Return after typing: the best one
    CHECK (added == "Analog Bass");

    // Favorites: a ready sound's star, by Ctrl+D or a click on it, which adds nothing; only ready sounds have one.
    {
        std::vector<std::pair<String, bool>> stars;
        finder.favorite = [&stars] (const FoundSound& f, bool on) { stars.push_back ({ f.name, on }); };
        FoundSound mine; mine.type = FoundSound::Type::ready; mine.name = "My Lead"; mine.plugin = "Ready sound"; mine.favorite = true;
        SoundIndex::finish (mine);
        finder.addSounds ({ mine }, true);
        added.clear();
        finder.setSearch ("warm");                                               // Warm Pad, then the preset
        finder.navigate (KeyPress (KeyPress::downKey));
        CHECK (finder.navigate (KeyPress ('D', ModifierKeys::commandModifier, 0)));
        CHECK (stars.size() == 1 && stars[0] == std::make_pair (String ("Warm Pad"), true) && finder.starred (0));
        finder.toggleFavorite (1);                                               // a plugin's preset: no star here
        CHECK (stars.size() == 1 && ! finder.starred (1));
        finder.setSearch ({});
        finder.showFavoritesOnly (true);
        CHECK (finder.lines().joinIntoString ("|") == "My Lead|Warm Pad");
        finder.setSearch ("lead");
        CHECK (finder.lines().joinIntoString ("|") == "My Lead");                // a search keeps to them
        finder.setSearch ({});
        ListBox* list = nullptr;
        for (auto* c : finder.getChildren()) if (auto* l = dynamic_cast<ListBox*> (c)) list = l;
        auto* row = list != nullptr ? list->getViewport()->getViewedComponent()->getComponentAt (5, 5) : nullptr;
        CHECK (row != nullptr);
        if (row != nullptr)
        {
            const Point<float> at ((float) list->getVisibleRowWidth() - 10.0f, 10.0f);
            const auto now = Time::getCurrentTime();
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (ModifierKeys::leftButtonModifier),
                                0.0f, 0.0f, 0.0f, 0.0f, 0.0f, row, row, now, at, now, 1, false);
            row->mouseDown (e);
            row->mouseUp (e);
            CHECK (stars.size() == 2 && stars[1] == std::make_pair (String ("My Lead"), false));
            CHECK (finder.lines().joinIntoString ("|") == "Warm Pad");
            row->mouseDoubleClick (e);                                           // quick clicks on a star are not "add it"
        }
        CHECK (added.isEmpty());
        finder.showFavoritesOnly (false);
        CHECK (finder.lines().size() == (int) all.size() + 1);
    }

    // Find a plugin: typed to narrow across every maker, a star on every line
    {
        auto plug = [] (const char* name, const char* maker, const char* format, const char* category)
        {
            PluginDescription d;
            d.name = name; d.manufacturerName = maker; d.pluginFormatName = format; d.category = category;
            return d;
        };
        Array<PluginDescription> fx;
        fx.add (plug ("Calf Reverb", "Calf Studio Gear", "LV2", "Reverb"));
        fx.add (plug ("Dragonfly Hall Reverb", "Michael Willis", "VST3", "Fx|Reverb"));
        fx.add (plug ("Reverb Deluxe", "Acme", "VST3", "Fx"));
        fx.add (plug ("Calf Compressor", "Calf Studio Gear", "LV2", "Dynamics"));
        fx.add (plug ("TAL Chorus", "TAL", "VST3", "Fx|Modulation"));
        auto names = [&fx] (const std::vector<int>& found) { StringArray n; for (int i : found) n.add (fx[i].name); return n.joinIntoString ("|"); };
        // What starts with it first, then a word of the name, then the ones that only have it elsewhere
        CHECK (names (searchPlugins (fx, "reverb")) == "Reverb Deluxe|Calf Reverb|Dragonfly Hall Reverb");
        CHECK (names (searchPlugins (fx, "calf comp")) == "Calf Compressor");       // every word, in any of name, maker, format, kind
        CHECK (names (searchPlugins (fx, "TAL")) == "TAL Chorus");
        CHECK (names (searchPlugins (fx, "lv2")) == "Calf Compressor|Calf Reverb");
        CHECK (names (searchPlugins (fx, "dynamics")) == "Calf Compressor");
        CHECK (searchPlugins (fx, {}).size() == 5 && searchPlugins (fx, "zzz").empty());

        PluginFinder pf (fx, { "TAL Chorus (VST3)" }, nullptr, false);
        pf.setSize (640, 600);
        CHECK (pf.lines().size() == 5);
        String chosen;
        std::vector<std::pair<String, bool>> stars;
        pf.add = [&chosen] (const PluginDescription& d) { chosen = d.name; };
        pf.favorite = [&stars] (const PluginDescription& d, bool on) { stars.push_back ({ pluginFavoriteKey (d), on }); };
        pf.setSearch ("hall");
        pf.navigate (KeyPress (KeyPress::returnKey));                               // Return after typing: the best one
        CHECK (chosen == "Dragonfly Hall Reverb");
        pf.setSearch ("calf");
        pf.navigate (KeyPress (KeyPress::downKey));
        CHECK (pf.navigate (KeyPress ('D', ModifierKeys::commandModifier, 0)));
        CHECK (stars.size() == 1 && stars[0] == std::make_pair (String ("Calf Compressor (LV2)"), true) && pf.starred (0));
        pf.setSearch ({});
        pf.showFavoritesOnly (true);
        CHECK (pf.lines().joinIntoString ("|") == "Calf Compressor|TAL Chorus");     // the one starred before, and the new one
        pf.toggleFavorite (1);
        CHECK (stars.size() == 2 && stars[1] == std::make_pair (String ("TAL Chorus (VST3)"), false));
        CHECK (pf.lines().joinIntoString ("|") == "Calf Compressor");
    }
}

/* A CLAP plugin's own sounds (preset discovery): kept with its programs, not
   listed twice beside the same sound from a file, read by itself in the
   background; and, with Surge XT's CLAP, listed and given for real. */
static void testClapPresets()
{
    PluginDescription vst3, clap, other;
    vst3.name = clap.name = "Surge XT"; vst3.pluginFormatName = "VST3"; clap.pluginFormatName = "CLAP";
    vst3.fileOrIdentifier = "/x/Surge XT.vst3"; clap.fileOrIdentifier = "/x/Surge XT.clap|org.surge-synth-team.surge-xt";
    other.name = "Odin2"; other.pluginFormatName = "CLAP"; other.fileOrIdentifier = "/x/Odin2.clap|odin";
    vst3.isInstrument = clap.isInstrument = other.isInstrument = true;
    Array<PluginDescription> known; known.add (vst3, clap, other);
    // The VST3 is the version indexed; its CLAP is read too, for the sounds only a CLAP lists.
    StringArray read;
    for (const auto& d : SoundIndex::pluginsToRead (known)) read.add (d.name + " " + d.pluginFormatName);
    read.sort (true);
    CHECK (read.joinIntoString ("|") == "Odin2 CLAP|Surge XT CLAP|Surge XT VST3");

    ClapPreset a; a.name = "Warm Pad"; a.location = "/p/Pads/Warm Pad.fxp"; a.group = { "Factory", "Pads" }; a.also = "pad soft";
    ClapPreset b; b.name = "Deep Bass"; b.kind = 1; b.loadKey = "7"; b.group = { "Built in" };
    {
        const File kept = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigPresets-" + String (Time::currentTimeMillis()) + ".json");
        {
            SoundIndex::ProgramNames n (kept);
            n.remember (clap, { "Init" }, { a, b });
        }
        SoundIndex::ProgramNames again (kept);
        StringArray names;
        std::vector<ClapPreset> presets;
        CHECK (again.known (clap, names, &presets) && presets.size() == 2);
        CHECK (presets[1].kind == 1 && presets[1].loadKey == "7" && presets[0].group.joinIntoString ("|") == "Factory|Pads" && presets[0].also == "pad soft");
        kept.deleteFile();
    }
    const auto own = SoundIndex::ownSounds (clap, { "Init Program" }, { a, b }, false);
    CHECK (own.size() == 2 && own[0].choice.from == SoundChoice::From::clapPreset && own[0].kind == "Synths" && own[1].kind == "Bass");
    CHECK (own[1].choice.key == "7" && own[1].choice.program == 1 && own[1].choice.file == File());
    CHECK (own[0].words.contains ("soft"));                                        // its features are searched

    // Not twice: the same sound from a file of the plugin is the one kept, whichever comes first.
    FoundSound fromFile; fromFile.type = FoundSound::Type::preset; fromFile.name = "Warm Pad"; fromFile.plugin = "Surge XT";
    fromFile.choice.from = SoundChoice::From::fxp; fromFile.desc = vst3;
    std::vector<FoundSound> all { fromFile };
    SoundIndex::addWithoutTwins (all, own);
    CHECK (all.size() == 2 && all[0].choice.from == SoundChoice::From::fxp && all[1].name == "Deep Bass");
    SoundIndex::addWithoutTwins (all, own);                                        // the same reading come twice
    CHECK (all.size() == 2);
    std::vector<FoundSound> later (own.begin(), own.end());
    SoundIndex::addWithoutTwins (later, { fromFile });
    CHECK (later.size() == 2 && later[1].choice.from == SoundChoice::From::fxp);

    // For real, with Surge XT's CLAP when it is here.
    const File surge ("/usr/lib/clap/Surge XT.clap");
    if (! surge.existsAsFile()) { std::printf ("skip Surge XT CLAP presets: not installed\n"); return; }
    ClapPluginFormat format;
    OwnedArray<PluginDescription> types;
    format.findAllTypesForFile (types, surge.getFullPathName());
    const PluginDescription* synth = nullptr;
    for (auto* t : types) if (t->isInstrument) synth = t;
    CHECK (synth != nullptr);
    if (synth == nullptr) return;
    {
        RemotePlugin plugin;
        String error;
        CHECK (plugin.load (*synth, 48000.0, 512, error));
        const auto presets = plugin.getPresets();
        std::printf ("Surge XT CLAP lists %d sounds\n", (int) presets.size());
        CHECK (presets.size() > 100);
        const ClapPreset* pick = nullptr;
        for (const auto& p : presets) if (pick == nullptr && p.name.containsIgnoreCase ("bass") && p.kind == 0) pick = &p;
        CHECK (pick != nullptr && File (pick->location).existsAsFile() && ! pick->group.isEmpty());
        if (pick != nullptr)
        {
            MemoryBlock before, after;
            CHECK (plugin.getState (before, 10000));
            CHECK (plugin.loadPreset (*pick));
            CHECK (plugin.getState (after, 10000) && after != before);           // it plays that sound now
            ClapPreset nothing; nothing.location = "/no/such/patch.fxp";
            CHECK (! plugin.loadPreset (nothing));
        }
    }
    // The reader by itself: reads it once, keeps it, says so as it goes, and not again.
    {
        const File kept = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigReader-" + String (Time::currentTimeMillis()) + ".json");
        SoundIndex::SoundReader reader (kept);
        size_t got = 0;
        bool done = false;
        StringArray looked;
        reader.found = [&got] (std::vector<FoundSound> more) { got += more.size(); };
        reader.looking = [&looked] (const String& w) { looked.add (w); };
        reader.finished = [&done] { done = true; };
        Array<PluginDescription> list; list.add (*synth);
        CHECK (reader.read (list) && reader.isReading());
        for (int i = 0; i < 600 && ! done; ++i) MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (done && ! reader.isReading() && got > 100);
        CHECK (looked.size() == 2 && looked[0].startsWith ("Reading Surge XT's own sounds") && looked[1].isEmpty());
        CHECK (! reader.read (list));                                              // known now: nothing to do
        kept.deleteFile();
    }
}

/* Presets...: blank presets (INIT) are hidden when asked, everywhere but a kept
   one; the keys move through the groups from wherever the focus is. */
static void testSoundBrowser()
{
    CHECK (isBlankPresetName ("INIT") && isBlankPresetName (" init voice ") && isBlankPresetName ("Init"));
    CHECK (! isBlankPresetName ("Init Saw") && ! isBlankPresetName ("INITIAL") && ! isBlankPresetName (""));

    std::vector<SoundChoice> all;
    auto voice = [&all] (const String& bank, const String& name)
    { all.push_back ({ SoundChoice::From::dexed, name, {}, {}, -1, { "DX7 cartridges", bank } }); };
    for (int i = 0; i < 20; ++i) voice ("Alpha", "A" + String (i));
    voice ("Alpha", "INIT");
    voice ("Alpha", "INIT VOICE");
    for (int i = 0; i < 10; ++i) voice ("Beta", "B" + String (i));
    for (int i = 0; i < 5; ++i) voice ("Blank", "INIT");
    auto withKept = all;
    withKept.push_back ({ SoundChoice::From::kept, "INIT", {}, {}, -1, { "Kept by you" } });
    const auto slim = withoutBlankPresets (withKept);
    CHECK (slim.size() == 31 && slim.back().from == SoundChoice::From::kept);     // 20 + 10 + the kept INIT

    StringArray played;
    SoundBrowser::Callbacks cb;
    cb.choose = [&played] (const SoundChoice& c) { played.add (c.name); };
    bool saved = false;
    cb.hideBlanks = [&saved] (bool on) { saved = on; };

    SoundBrowser shownAll (all, {}, "Dexed", cb, false);
    shownAll.setSize (480, 600);
    // DX7 cartridges' banks, in the order they come.
    auto groups = shownAll.lines();
    CHECK (groups.contains ("Blank"));

    SoundBrowser hidden (all, {}, "Dexed", cb, true);
    hidden.setSize (480, 600);
    auto top = hidden.lines();
    CHECK (! top.contains ("Blank"));                    // a bank of nothing but INIT is gone
    // Down to the first group, Right into it, and on through its sounds.
    const int alpha = top.indexOf ("Alpha");
    CHECK (alpha > 0);
    while (hidden.selectedLine() < alpha) hidden.navigate (KeyPress (KeyPress::downKey));
    CHECK (hidden.selectedLine() == alpha);
    CHECK (hidden.navigate (KeyPress (KeyPress::rightKey)));
    auto inside = hidden.lines();
    CHECK (inside.contains ("A0") && inside.contains ("A19") && ! inside.contains ("INIT") && ! inside.contains ("INIT VOICE"));
    CHECK (inside.size() == 2 + 20);                     // the sound before, the way out, its 20 voices
    played.clear();
    hidden.navigate (KeyPress (KeyPress::downKey));
    hidden.navigate (KeyPress (KeyPress::downKey));
    CHECK (played == StringArray ({ "A0", "A1" }));
    hidden.navigate (KeyPress (KeyPress::endKey));
    CHECK (played[played.size() - 1] == "A19");
    // Left comes back out, resting on the group it left.
    CHECK (hidden.navigate (KeyPress (KeyPress::leftKey)));
    CHECK (hidden.lines() == top && hidden.selectedLine() == alpha);
    // Return goes in too; Backspace comes out.
    CHECK (hidden.navigate (KeyPress (KeyPress::returnKey)) && hidden.lines() == inside);
    CHECK (hidden.navigate (KeyPress (KeyPress::backspaceKey)) && hidden.lines() == top);
    CHECK (! hidden.navigate (KeyPress ('a')));          // typing is the search box's
    CHECK (! saved);

    // Favorites: a star in one cartridge, one in another, both lit where they are
    // and together in Favorites; one starred before comes in lit.
    auto withStar = all;
    withStar[25].favorite = true;                        // B3
    CHECK (withStar[25].name == "B3");
    std::vector<std::pair<String, bool>> starredNow;
    cb.favorite = [&starredNow] (const SoundChoice& c, bool on) { starredNow.push_back ({ c.name, on }); };
    SoundBrowser fav (withStar, {}, "Dexed", cb, true);
    fav.setSize (480, 600);
    const auto favTop = fav.lines();
    while (fav.selectedLine() < favTop.indexOf ("Alpha")) fav.navigate (KeyPress (KeyPress::downKey));
    fav.navigate (KeyPress (KeyPress::rightKey));
    const int a5 = fav.lines().indexOf ("A5");
    CHECK (a5 > 0 && ! fav.starred (a5));
    fav.toggleFavorite (a5);
    CHECK (fav.starred (a5) && starredNow.size() == 1 && starredNow[0] == std::make_pair (String ("A5"), true));
    fav.toggleFavorite (1);                              // the way out: no star there
    CHECK (starredNow.size() == 1);
    fav.navigate (KeyPress (KeyPress::leftKey));
    while (fav.selectedLine() < favTop.indexOf ("Beta")) fav.navigate (KeyPress (KeyPress::downKey));
    fav.navigate (KeyPress (KeyPress::rightKey));
    const int b3 = fav.lines().indexOf ("B3");
    CHECK (b3 > 0 && fav.starred (b3));
    fav.showFavoritesOnly (true);
    CHECK (fav.lines() == StringArray ({ "The preset before", "A5", "B3" }));
    // Ctrl+D on a favorite there takes it out of the list.
    played.clear();
    fav.navigate (KeyPress (KeyPress::downKey));         // the sound before
    fav.navigate (KeyPress (KeyPress::downKey));
    CHECK (fav.selectedLine() == 1 && played[played.size() - 1] == "A5");
    CHECK (fav.navigate (KeyPress ('D', ModifierKeys::commandModifier, 0)));
    CHECK (fav.lines() == StringArray ({ "The preset before", "B3" }));
    CHECK (starredNow.back() == std::make_pair (String ("A5"), false));
    fav.showFavoritesOnly (false);
    CHECK (fav.lines().contains ("B0") && fav.lines().contains ("B3"));   // back in the group it was in

    // A click on a star is the star's alone: the sound playing stays. One on the name plays it.
    auto clickB3 = [&] (bool onStar)
    {
        SoundBrowser clicked (withStar, {}, "Dexed", cb, true);
        clicked.setSize (480, 600);
        clicked.showFavoritesOnly (true);
        played.clear();
        starredNow.clear();
        ListBox* list = nullptr;
        for (auto* c : clicked.getChildren()) if (auto* l = dynamic_cast<ListBox*> (c)) list = l;
        if (list != nullptr) list->updateContent();      // its rows, without a window: the build servers have no window manager
        auto* row = list != nullptr ? list->getViewport()->getViewedComponent()->getComponentAt (5, list->getRowHeight() * clicked.lines().indexOf ("B3") + 5) : nullptr;
        CHECK (row != nullptr);
        if (row == nullptr) return;
        const Point<float> at (onStar ? (float) list->getVisibleRowWidth() - 10.0f : 20.0f, 10.0f);
        const auto now = Time::getCurrentTime();
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (ModifierKeys::leftButtonModifier),
                            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, row, row, now, at, now, 1, false);
        row->mouseDown (e);
        row->mouseUp (e);
    };
    clickB3 (true);
    CHECK (played.isEmpty() && starredNow.size() == 1 && starredNow[0] == std::make_pair (String ("B3"), false));
    clickB3 (false);
    CHECK (played == StringArray ("B3") && starredNow.empty());

    // The key a favorite is kept by: a cartridge's voice by its file and place.
    SoundChoice v1 { SoundChoice::From::dexed, "BRASS 1", {}, File ("/c/rom1a.syx"), 0, {} };
    auto v2 = v1; v2.program = 1;
    auto v3 = v1; v3.file = File ("/c/rom1b.syx");
    CHECK (favoriteKey (v1) == favoriteKey (SoundChoice (v1)));
    CHECK (favoriteKey (v1) != favoriteKey (v2) && favoriteKey (v1) != favoriteKey (v3));
}

/* A song in a file of its own: what goes in, what comes out on a setup like
   the one it was made on, and the three ways one keyboard plays a song made
   for two. */
static void testSongFiles (PluginHost& host, PropertiesFile& settings, const File& scratch, const PluginDescription& fallback)
{
    auto synth = fallback;
    for (auto& d : host.getKnownPlugins().getTypes()) if (d.isInstrument && d.name.containsIgnoreCase ("Calf Organ")) synth = d;
    const auto here = scratch.getChildFile ("songs");
    here.createDirectory();
    auto settle = [] (Engine& e)
    {
        const auto t0 = Time::getMillisecondCounterHiRes();
        pump (30);
        while (e.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0) pump (30);
    };
    auto slot = [&synth] { SlotDef s; s.plugin = synth; return s; };
    auto builtIn = [] { EffectDef e; e.kind = EffectDef::Kind::scale; return e; };

    // --- the song, on two keyboards -----------------------------------------------
    Engine from (host, settings, false);
    from.setPreloadAllPrograms (false);
    from.setSetupFile (here.getChildFile ("From.stagerig.json"));
    const auto charts = from.getChartsFolder();
    charts.createDirectory();
    charts.getChildFile ("Song, the chart.cho").replaceWithText ("{key: G}\n[G]La");
    charts.getChildFile ("Words.txt").replaceWithText ("la la");

    ProgramDef strings; strings.name = "Strings";
    strings.slots = { slot(), slot() };
    strings.slots[1].lowKey = 60;
    strings.slots[1].soundFile = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("secret/place.fxp").getFullPathName();
    strings.slots[0].effects = { builtIn() };
    strings.effects = { builtIn() };
    strings.sends = { { -6.0f, true } };
    { MappingDef m; m.slot = -1; m.effect = 0; m.number = 11; m.paramId = "#on"; strings.mappings.push_back (m);
      m.slot = 1; m.effect = -1; m.number = 12; strings.mappings.push_back (m);
      m.slot = MappingDef::sendTarget (0); strings.mappings.push_back (m); }
    { PanelKnob k; k.name = "Both"; k.slot = -1; k.cc = 20;
      PanelKnob::Target t; t.effect = 0; t.paramId = "#on"; k.targets.push_back (t);
      t.effect = PanelKnob::Target::instrumentTarget (1); k.targets.push_back (t); strings.panel.push_back (k); }
    ProgramDef lead; lead.name = "Lead"; lead.slots = { slot() };
    ProgramDef bass; bass.name = "Bass"; bass.slots = { slot() };
    from.replaceProgram (0, 5, strings);
    from.replaceProgram (0, 9, lead);
    from.replaceProgram (1, 7, bass);

    SongDef sd; sd.name = "Two Hands"; sd.tempoBpm = 96.0; sd.notes = "from the top"; sd.keyRoot = 7;
    sd.programs = { 5, 7 };
    { ChartRef c; c.file = "Song, the chart.cho"; c.title = "Lead sheet"; c.stand = "Guitar"; sd.charts.push_back (c);
      c = {}; c.file = "Words.txt"; sd.charts.push_back (c); c.file = "Gone.pdf"; sd.charts.push_back (c); }
    auto act = [] (ActionDef::Kind k, int input, int program) { ActionDef a; a.kind = k; a.input = input; a.program = program; return a; };
    MarkerDef verse; verse.name = "Verse";
    verse.actions = { act (ActionDef::Kind::program, 0, 5), act (ActionDef::Kind::program, 1, 7) };
    { auto a = act (ActionDef::Kind::effect, 0, 5); a.chain = -1; a.effect = 0; a.on = false; verse.actions.push_back (a);
      a = act (ActionDef::Kind::instrument, 1, 7); a.slot = 0; a.gainDb = -4.0f; verse.actions.push_back (a); }
    MarkerDef solo; solo.name = "Solo";
    solo.actions = { act (ActionDef::Kind::program, 0, 9) };
    { ActionDef t; t.kind = ActionDef::Kind::tempo; t.bpm = 120.0; solo.actions.push_back (t);
      ActionDef cue; cue.kind = ActionDef::Kind::midi; cue.portName = "Lights"; solo.actions.push_back (cue); }
    verse.trigger.kind = MarkerDef::Trigger::Kind::key; verse.trigger.number = 36;      // this rig's: stays behind
    sd.markers = { verse, solo };
    const int song = from.addSong (sd);
    settle (from);

    SongFiles::Song taken;
    StringArray notes;
    String error;
    CHECK (SongFiles::take (from, song, here, taken, notes, error));
    CHECK (taken.keyboards.size() == 2 && taken.keyboards[0].sounds.size() == 2 && taken.keyboards[1].sounds.size() == 1);
    CHECK (taken.keyboards[0].soundName() == "Strings" && taken.charts.size() == 2 && taken.song.charts.size() == 2);
    CHECK (notes.joinIntoString ("|").contains ("Gone.pdf") && notes.joinIntoString ("|").contains ("shared effects") && notes.joinIntoString ("|").contains ("MIDI devices"));
    CHECK (taken.song.markers[0].trigger.kind == MarkerDef::Trigger::Kind::none && notes.joinIntoString ("|").contains ("teaches their own"));
    CHECK (taken.keyboards[0].sounds[0].mappings.size() == 2);        // the one on a send stays behind
    taken.about = "For the duo";
    taken.main = 1;

    const auto file = here.getChildFile ("Two Hands" + String (SongFiles::extension));
    CHECK (SongFiles::write (file, taken, error));
    {
        ZipFile zip (file);
        CHECK (zip.getIndexOfFileName ("song.json") >= 0 && zip.getIndexOfFileName ("charts/Song, the chart.cho") >= 0);
        std::unique_ptr<InputStream> in (zip.createStreamForEntry (zip.getIndexOfFileName ("song.json")));
        CHECK (in != nullptr && ! in->readEntireStreamAsString().contains (File::getSpecialLocation (File::userHomeDirectory).getFullPathName()));
    }

    // --- read again --------------------------------------------------------------
    SongFiles::Song got;
    StringArray left;
    CHECK (SongFiles::read (file, here, host, got, left, error));
    if (! left.isEmpty()) std::printf ("     left: %s\n", left.joinIntoString ("; ").toRawUTF8());
    CHECK (left.isEmpty() && got.song.name == "Two Hands" && got.about == "For the duo" && got.main == 1);
    CHECK (got.keyboards.size() == 2 && got.keyboards[0].start == 0 && got.song.tempoBpm == 96.0 && got.song.keyRoot == 7);
    CHECK (got.song.markers.size() == 2 && got.song.markers[0].actions.size() == 4 && got.song.markers[1].actions.size() == 2);
    CHECK (got.charts.size() == 2 && got.song.charts[0].title == "Lead sheet" && got.song.charts[0].stand == "Guitar");
    {
        const auto junk = here.getChildFile ("junk.stagerig-song");
        junk.replaceWithText ("not a song");
        SongFiles::Song none; String why;
        CHECK (! SongFiles::read (junk, here, host, none, left, why) && why.contains ("is not a StageRig song"));
        // A name that would climb out of the charts folder is not a chart.
        auto bad = taken;
        bad.charts[0].name = "../climb.cho"; bad.song.charts[0].file = "../climb.cho";
        CHECK (SongFiles::write (junk, bad, why) && SongFiles::read (junk, here, host, none, left, why) && none.charts.size() == 1 && none.charts[0].name == "Words.txt");
        // An effect that is not here: what the parts did to it goes, and those after it move up.
        auto lacking = taken;
        EffectDef gone; gone.plugin.name = "No Such Effect"; gone.plugin.pluginFormatName = "LV2"; gone.plugin.fileOrIdentifier = "urn:none:such";
        auto& chain = lacking.keyboards[0].sounds[0].effects;
        chain.insert (chain.begin(), gone);
        for (auto& a : lacking.song.markers[0].actions) if (a.kind == ActionDef::Kind::effect) a.effect = 1;
        { ActionDef a; a.kind = ActionDef::Kind::effect; a.input = 0; a.program = 0; a.chain = -1; a.effect = 0; lacking.song.markers[0].actions.push_back (a); }
        left.clear();
        CHECK (SongFiles::write (junk, lacking, why) && SongFiles::read (junk, here, host, none, left, why) && left.size() == 1);
        int effects = 0, at = -1;
        for (const auto& a : none.song.markers[0].actions) if (a.kind == ActionDef::Kind::effect) { ++effects; at = a.effect; }
        CHECK (effects == 1 && at == 0);
    }

    // --- on a setup like its own: nothing there already is touched ------------------
    Engine to (host, settings, false);
    to.setPreloadAllPrograms (false);
    to.setSetupFile (here.getChildFile ("To.stagerig.json"));
    to.replaceProgram (0, 1, lead);
    to.getChartsFolder().createDirectory();
    to.getChartsFolder().getChildFile ("Words.txt").replaceWithText ("somebody else's words");
    auto fit = SongFiles::suggest (got, to.getSetup().inputs);
    CHECK (fit.to == std::vector<int> ({ 0, 1 }) && SongFiles::sharing (fit).first < 0);
    SongFiles::Fitted fitted;
    CHECK (SongFiles::fit (got, fit, fitted, error));
    const int placed = SongFiles::place (to, got, fitted, error);
    CHECK (placed == (int) to.getSongs().size() - 1);
    {
        const auto& s = to.getSongs()[(size_t) placed];
        const auto& in = to.getSetup().inputs;
        CHECK (in[0].programs[1].name == "Lead" && s.programs[0] != 1);
        CHECK (in[0].programs[(size_t) s.programs[0]].name == "Strings" && in[1].programs[(size_t) s.programs[1]].name == "Bass");
        CHECK (s.markers[1].actions[0].kind == ActionDef::Kind::program && in[0].programs[(size_t) s.markers[1].actions[0].program].name == "Lead");
        CHECK (s.charts.size() == 2 && s.charts[0].file == "Song, the chart.cho" && s.charts[1].file != "Words.txt" && s.charts[1].title == "Words.txt");
        CHECK (to.getChartsFolder().getChildFile (s.charts[1].file).loadFileAsString() == "la la");
        CHECK (to.getChartsFolder().getChildFile ("Words.txt").loadFileAsString() == "somebody else's words");
    }

    // --- one keyboard for the two ------------------------------------------------------
    std::vector<InputDef> one (1);
    one[0].name = "Piano";
    fit = SongFiles::suggest (got, one);
    CHECK (fit.to == std::vector<int> ({ 0, 0 }) && SongFiles::sharing (fit) == std::make_pair (0, 1));
    CHECK (SongFiles::lowerOf (got, 0, 1) == 1 && SongFiles::lowerOf (got, 1, 0) == 1);      // the one called Lower

    // Split: both at once, every part's pair of sounds a program of its own.
    fit.upperOctave = -1;
    fit.pedal = SongFiles::Fit::Pedal::upper;
    CHECK (SongFiles::fit (got, fit, fitted, error));
    CHECK (fitted.keyboards.size() == 1 && fitted.keyboards[0].sounds.size() == 2);
    {
        const auto& p = fitted.keyboards[0].sounds[0];
        CHECK (p.name == "Bass / Strings" && p.slots.size() == 3 && p.effects.empty());
        CHECK (p.slots[0].lowKey == 0 && p.slots[0].highKey == 59 && ! p.slots[0].hearsPedal);
        CHECK (p.slots[1].lowKey == 60 && p.slots[1].highKey == 127 && p.slots[1].transpose == -12 && p.slots[1].hearsPedal);
        CHECK (p.slots[2].lowKey == 72);                               // played an octave up, it starts an octave up
        CHECK (p.slots[1].effects.size() == 2 && p.slots[2].effects.size() == 1);
        // The whole sound's effect is on each instrument now, and what turned it turns both.
        CHECK (p.mappings.size() == 3 && p.mappings[0].slot == 1 && p.mappings[0].effect == 1 && p.mappings[1].slot == 2 && p.mappings[1].effect == 0 && p.mappings[2].slot == 2 && p.mappings[2].effect == -1);
        CHECK (p.panel.size() == 2 && p.panel[0].slot == 1 && p.panel[0].targets.size() == 2 && p.panel[0].targets[1].instrument() == 2 && p.panel[1].slot == 2 && p.panel[1].targets.size() == 1);
        const auto& v = fitted.song.markers[0].actions;
        CHECK (v.size() == 4 && v[0].kind == ActionDef::Kind::program && v[0].program == 0);
        CHECK (v[1].kind == ActionDef::Kind::instrument && v[1].slot == 0 && v[1].gainDb == -4.0f);
        CHECK (v[2].kind == ActionDef::Kind::effect && v[2].chain == 1 && v[2].effect == 1 && ! v[2].on && v[3].chain == 2 && v[3].effect == 0);
        const auto& s = fitted.song.markers[1].actions;                // the solo changes one side: the bass stays as the verse had it
        CHECK (s.size() == 3 && s[0].program == 1 && s[1].slot == 0 && s[1].gainDb == -4.0f && s[2].kind == ActionDef::Kind::tempo);
        CHECK (SlotDef::fromVar (p.slots[0].toVar()).hearsPedal == false && SlotDef::fromVar (p.slots[1].toVar()).hearsPedal);
    }
    // One part alone.
    {
        auto f = fit; f.share = SongFiles::Share::onePart; f.keep = 0;
        SongFiles::Fitted a;
        CHECK (SongFiles::fit (got, f, a, error) && a.keyboards.size() == 1 && a.keyboards[0].sounds.size() == 2 && a.song.markers[0].actions.size() == 2);
    }
    // Each in turn.
    {
        auto f = fit; f.share = SongFiles::Share::turns;
        SongFiles::Fitted a;
        CHECK (SongFiles::fit (got, f, a, error) && a.keyboards.size() == 1 && a.keyboards[0].sounds.size() == 3 && a.song.markers.size() == 4);
        CHECK (a.song.markers[0].name == "Verse - " + got.keyboards[1].name && a.song.markers[1].name == "Verse - " + got.keyboards[0].name);
        auto sound = [&a] (size_t m) { return a.keyboards[0].sounds[(size_t) a.song.markers[m].actions[0].program].name; };
        CHECK (sound (0) == "Bass" && sound (1) == "Strings" && sound (2) == "Bass" && sound (3) == "Lead");
        CHECK (a.song.markers[2].actions[1].kind == ActionDef::Kind::instrument && a.song.markers[2].actions.back().kind == ActionDef::Kind::tempo);
        CHECK (a.song.programs[0] == a.song.markers[0].actions[0].program);
        auto plain = got; plain.song.markers.clear();
        CHECK (SongFiles::fit (plain, f, a, error) && a.song.markers.size() == 2 && a.song.markers[0].name == got.keyboards[1].name);
    }

    // The dialog: what a player with one keyboard is asked. STAGERIG_TEST_SHOTS=<folder> keeps pictures of it.
    {
        Engine small (host, settings, false);
        while (small.getSetup().inputs.size() > 1) small.removeInput ((int) small.getSetup().inputs.size() - 1);
        small.setSetupFile (here.getChildFile ("Small.stagerig.json"));
        int added = -1;
        auto box = SongFileWindows::openContent (small, got, { "Some Synth (not installed)" }, {}, [&added] (int i) { added = i; });
        auto find = [&box] (const String& text) -> ComboBox*
        {
            for (auto* c : box->getChildren())
                if (auto* b = dynamic_cast<ComboBox*> (c)) for (int i = 0; i < b->getNumItems(); ++i) if (b->getItemText (i).startsWith (text)) return b;
            return nullptr;
        };
        auto button = [&box] (const String& text) -> TextButton*
        {
            for (auto* c : box->getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == text) return b;
            return nullptr;
        };
        auto shot = [&box] (const String& name)
        {
            if (const char* dir = std::getenv ("STAGERIG_TEST_SHOTS"); dir != nullptr && *dir != 0)
            {
                const auto f = File (dir).getChildFile (name + ".png");
                f.deleteFile();
                FileOutputStream out (f);
                Image whole (Image::RGB, box->getWidth(), box->getHeight(), true);
                { Graphics g (whole); g.fillAll (perf::theme::bgPanel); box->paintEntireComponent (g, true); }
                PNGImageFormat().writeImageToStream (whole, out);
            }
        };
        auto* how = find ("Split the keyboard");
        auto* splitAt = find ("C4 (middle C)");
        CHECK (how != nullptr && how->isVisible() && splitAt != nullptr && splitAt->isVisible());
        shot ("split");
        const int tall = box->getHeight();
        how->setSelectedId (2, sendNotificationSync);
        CHECK (! splitAt->isVisible() && box->getHeight() < tall);
        shot ("one part");
        how->setSelectedId (3, sendNotificationSync);
        shot ("turns");
        auto* ok = button ("Add the song");
        CHECK (ok != nullptr && ok->isEnabled());
        // Both left out: nothing to add.
        std::vector<ComboBox*> where;
        for (auto* c : box->getChildren()) if (auto* b = dynamic_cast<ComboBox*> (c); b != nullptr && b->indexOfItemId (1) == b->getNumItems() - 1 && b->getItemText (b->getNumItems() - 1) == "Leave it out") where.push_back (b);
        CHECK (where.size() == 2);
        for (auto* b : where) b->setSelectedId (1, sendNotificationSync);
        CHECK (! ok->isEnabled() && ! how->isVisible());
        for (auto* b : where) b->setSelectedId (2, sendNotificationSync);
        CHECK (ok->isEnabled() && how->isVisible());
        ok->onClick();
        CHECK (added >= 0 && small.getSongs()[(size_t) added].markers.size() == 4);
    }

    // A key, a pad, a program button for a part: straight to it, in this song only.
    {
        Engine e (host, settings, false);
        e.setPreloadAllPrograms (false);
        e.setSetupFile (here.getChildFile ("Parts.stagerig.json"));
        ProgramDef keys; keys.name = "Keys"; keys.slots = { slot() };
        e.replaceProgram (0, 0, keys);
        SongDef sg; sg.name = "Parts"; sg.programs = { 0, -1 };
        for (const char* n : { "Marimba", "Flute", "Harmonica" }) { MarkerDef m; m.name = n; m.actions = { act (ActionDef::Kind::program, 0, 0) }; sg.markers.push_back (m); }
        const int parts = e.addSong (sg);
        SongDef other; other.name = "Other"; other.programs = { 0, -1 };
        const int plain = e.addSong (other);
        e.selectSong (parts);
        settle (e);
        auto send = [&] (const MidiMessage& m) { e.injectMidi (0, m); const float r = render (e, 12); pump (120); return r; };
        auto trigger = [&] (int p) { return e.getSongs()[(size_t) parts].markers[(size_t) p].trigger; };
        using Kind = MarkerDef::Trigger::Kind;

        e.armPartLearn (parts, 2);
        CHECK (e.isPartLearnArmed (parts, 2) && ! e.isPartLearnArmed (parts, 1));
        const float learning = send (MidiMessage::noteOn (1, 36, (uint8) 100));
        CHECK (learning < 1e-4f && ! e.isPartLearnArmed (parts, 2) && trigger (2).kind == Kind::key && trigger (2).number == 36 && trigger (2).text() == "C2");
        CHECK (e.getScene() == 0);                                      // learning it does not go there
        send (MidiMessage::noteOff (1, 36));
        CHECK (send (MidiMessage::noteOn (1, 36, (uint8) 100)) < 1e-4f && e.getScene() == 2);      // straight there, and silent
        send (MidiMessage::noteOff (1, 36));
        CHECK (send (MidiMessage::noteOn (1, 37, (uint8) 100)) > 1e-3f && e.getScene() == 2);      // its neighbour plays
        send (MidiMessage::noteOff (1, 37));
        render (e, 300);

        e.armPartLearn (parts, 1);
        send (MidiMessage::controllerEvent (1, 20, 127));
        send (MidiMessage::controllerEvent (1, 20, 0));
        e.armPartLearn (parts, 0);
        send (MidiMessage::programChange (1, 5));
        CHECK (trigger (1).text() == "CC 20" && trigger (0).text() == "PC 6" && e.getSetup().inputs[0].currentProgram == 0);
        send (MidiMessage::controllerEvent (1, 20, 127));
        CHECK (e.getScene() == 1);
        send (MidiMessage::programChange (1, 5));
        CHECK (e.getScene() == 0 && e.getSetup().inputs[0].currentProgram == 0);
        // Still held past half way: not another press.
        send (MidiMessage::controllerEvent (1, 20, 120));
        CHECK (e.getScene() == 0);
        send (MidiMessage::controllerEvent (1, 20, 0));
        // One control, one part; and it is kept in the file.
        e.armPartLearn (parts, 0);
        send (MidiMessage::noteOn (1, 36, (uint8) 100)); send (MidiMessage::noteOff (1, 36));
        CHECK (trigger (0).kind == Kind::key && trigger (2).kind == Kind::none);
        CHECK (MarkerDef::fromVar (e.getSongs()[(size_t) parts].markers[0].toVar()).trigger == trigger (0));
        // Held as the song changes: its release is the part's too. In another song the key plays.
        send (MidiMessage::noteOn (1, 36, (uint8) 100));
        e.selectSong (plain);
        send (MidiMessage::noteOff (1, 36));
        CHECK (send (MidiMessage::noteOn (1, 36, (uint8) 100)) > 1e-3f);
        send (MidiMessage::noteOff (1, 36));
        e.removeInput (0);
        CHECK (trigger (0).kind == Kind::none);
    }

    // --- and it plays: the split in the engine, the pedal on one side only ----------------
    Engine solo1 (host, settings, false);
    solo1.setPreloadAllPrograms (false);
    solo1.setReleaseTailSeconds (0.1);
    solo1.setSetupFile (here.getChildFile ("One.stagerig.json"));
    fit.pedal = SongFiles::Fit::Pedal::upper; fit.upperOctave = 0;
    CHECK (SongFiles::fit (got, fit, fitted, error));
    const int alone = SongFiles::place (solo1, got, fitted, error);
    CHECK (alone >= 0);
    solo1.selectSong (alone);
    settle (solo1);
    CHECK (solo1.getSetup().inputs[0].programs[(size_t) solo1.getSetup().inputs[0].currentProgram].name == "Bass / Strings");
    auto ringsOn = [&] (int note)
    {
        solo1.injectMidi (0, MidiMessage::controllerEvent (1, 64, 127));
        solo1.injectMidi (0, MidiMessage::noteOn (1, note, (uint8) 100));
        const float played = render (solo1, 20);
        solo1.injectMidi (0, MidiMessage::noteOff (1, note));
        render (solo1, 200);
        const float after = render (solo1, 20);
        solo1.injectMidi (0, MidiMessage::controllerEvent (1, 64, 0));
        render (solo1, 200);
        std::printf ("     note %d: %.4f played, %.4f with the pedal down after it is let go\n", note, played, after);
        return std::make_pair (played > 1e-3f, after > 1e-3f);
    };
    CHECK (ringsOn (40) == std::make_pair (true, false));
    CHECK (ringsOn (67) == std::make_pair (true, true));
    CHECK (render (solo1, 20) < 1e-3f);
}

/** Voice: a chord shared out among instruments, a note apiece; ranges and lip trills.
    STAGERIG_TEST_VOICE=1 runs this alone. */
static void testVoice()
{
    struct Ev { double ms; bool on; int note; };
    struct Out { int at; bool on; int note; int vel; };
    // Plays `evs` through one Voice (which note, what when fewer are held, gather ms) in 256-sample blocks at 48 kHz.
    auto play = [] (int pick, int whenShort, int gatherMs, const std::vector<Ev>& evs, double lengthMs)
    {
        EffectDef d; d.kind = EffectDef::Kind::voice; d.voicePick = pick; d.voiceShort = whenShort; d.voiceGatherMs = gatherMs;
        auto fx = MidiFx::create (d);
        std::vector<Out> got;
        const int total = (int) (lengthMs * 48.0);
        for (int start = 0; start < total; start += 256)
        {
            MidiBuffer in, out;
            for (const auto& e : evs)
                if (const int at = (int) (e.ms * 48.0); at >= start && at < start + 256)
                    in.addEvent (e.on ? MidiMessage::noteOn (1, e.note, (uint8) (e.note + 20)) : MidiMessage::noteOff (1, e.note), at - start);
            fx->process (in, out, 256, 48000.0, 120.0);
            for (const auto meta : out)
                if (const auto m = meta.getMessage(); m.isNoteOn() || m.isNoteOff())
                    got.push_back ({ start + meta.samplePosition, m.isNoteOn(), m.getNoteNumber(), m.isNoteOn() ? (int) m.getVelocity() : 0 });
        }
        return got;
    };
    auto notesOn = [] (const std::vector<Out>& got) { std::vector<int> n; for (auto& o : got) if (o.on) n.push_back (o.note); return n; };
    auto letGo = [] (const std::vector<Out>& got) { int depth = 0; for (auto& o : got) depth += o.on ? 1 : -1; return depth == 0; };

    // Four keys not quite together, let go a finger at a time: each horn one note, one attack, and its key's velocity.
    const std::vector<Ev> chord { { 0, true, 60 }, { 2, true, 64 }, { 4, true, 67 }, { 6, true, 71 }, { 500, false, 71 }, { 503, false, 67 }, { 506, false, 64 }, { 509, false, 60 } };
    const int expect[] = { 71, 67, 64, 60 };
    for (int v = 1; v <= 4; ++v)
    {
        const auto got = play (v, 0, 10, chord, 800);
        CHECK (notesOn (got) == std::vector<int> { expect[v - 1] } && got.size() == 2 && letGo (got));
        CHECK (got.size() == 2 && got[0].at == 576 && got[0].vel == expect[v - 1] + 20);        // 6 ms after the last finger landed: the 10 ms are stretched while keys are still coming
    }
    CHECK (notesOn (play (0, 0, 10, chord, 800)) == std::vector<int> { 60 });                      // the lowest held

    // Three keys: the 4th horn doubles the lowest, or the top an octave down, or sits out.
    const std::vector<Ev> three { { 0, true, 60 }, { 1, true, 64 }, { 2, true, 67 }, { 400, false, 60 }, { 401, false, 64 }, { 402, false, 67 } };
    CHECK (notesOn (play (4, 0, 10, three, 700)) == std::vector<int> { 60 } && letGo (play (4, 0, 10, three, 700)));
    CHECK (notesOn (play (4, 1, 10, three, 700)) == std::vector<int> { 55 } && letGo (play (4, 1, 10, three, 700)));
    CHECK (play (4, 2, 10, three, 700).empty());
    CHECK (notesOn (play (3, 2, 10, three, 700)) == std::vector<int> { 60 });

    // A line played with the fingers overlapping: the lead moves with it, and a horn that was doubling follows a moment after.
    const std::vector<Ev> line { { 0, true, 60 }, { 300, true, 62 }, { 330, false, 60 }, { 600, false, 62 } };
    CHECK (notesOn (play (1, 0, 10, line, 900)) == (std::vector<int> { 60, 62 }) && letGo (play (1, 0, 10, line, 900)));
    const auto third = play (3, 0, 10, line, 900);
    CHECK (notesOn (third) == (std::vector<int> { 60, 62 }) && letGo (third) && third.size() == 4 && third[1].at == (int) (330 * 48.0));      // with the key that lets go, and the old note ends after the new one starts: no gap

    // One chord to the next with the fingers overlapping: the new chord at once, no horn on a note of neither, none left behind.
    const std::vector<Ev> change { { 0, true, 60 }, { 2, true, 64 }, { 4, true, 67 }, { 500, true, 62 }, { 502, true, 65 }, { 505, true, 69 }, { 530, false, 60 }, { 535, false, 64 }, { 545, false, 67 },
                                   { 1000, false, 62 }, { 1000, false, 65 }, { 1000, false, 69 } };
    const int before[] = { 67, 64, 60, 60 }, after[] = { 69, 65, 62, 62 };
    for (int v = 1; v <= 4; ++v)
    {
        const auto got = play (v, 0, 10, change, 1300);
        CHECK (notesOn (got) == (std::vector<int> { before[v - 1], after[v - 1] }) && letGo (got));
        int sounding = 0; bool gap = false;
        for (const auto& o : got) { sounding += o.on ? 1 : -1; if (sounding == 0 && o.at < 990 * 48) gap = true; }
        CHECK (! gap);
    }
    // Keys added to a chord that is held on: the horns go to their note of all of them.
    const std::vector<Ev> added { { 0, true, 60 }, { 0, true, 64 }, { 500, true, 67 }, { 502, true, 71 }, { 1000, false, 60 }, { 1000, false, 64 }, { 1000, false, 67 }, { 1000, false, 71 } };
    CHECK (notesOn (play (1, 0, 10, added, 1300)) == (std::vector<int> { 64, 71 }) && notesOn (play (4, 0, 10, added, 1300)) == std::vector<int> { 60 });

    // A range: what is outside it is played in it, by octaves; and lip trills, between the two notes held.
    auto playWith = [] (EffectDef d, const std::vector<Ev>& evs, double lengthMs, std::vector<std::pair<double, int>> wheel = {})
    {
        d.kind = EffectDef::Kind::voice;
        auto fx = MidiFx::create (d);
        std::vector<Out> got;
        for (int start = 0; start < (int) (lengthMs * 48.0); start += 256)
        {
            MidiBuffer in, out;
            for (const auto& w : wheel) if (const int at = (int) (w.first * 48.0); at >= start && at < start + 256) in.addEvent (MidiMessage::controllerEvent (1, 1, w.second), at - start);
            for (const auto& e : evs) if (const int at = (int) (e.ms * 48.0); at >= start && at < start + 256) in.addEvent (e.on ? MidiMessage::noteOn (1, e.note, (uint8) 90) : MidiMessage::noteOff (1, e.note), at - start);
            fx->process (in, out, 256, 48000.0, 120.0);
            for (const auto meta : out) { const auto m = meta.getMessage(); if (m.isNoteOnOrOff()) got.push_back ({ start + meta.samplePosition, m.isNoteOn(), m.getNoteNumber(), 0 }); else got.push_back ({ start + meta.samplePosition, true, -1, 0 }); }
        }
        return got;
    };
    EffectDef bone; bone.voiceLow = 40; bone.voiceHigh = 65;
    for (int n = 0; n < 128; ++n)
    {
        const auto got = playWith (bone, { { 0, true, n }, { 100, false, n } }, 200);
        CHECK (got.size() == 2 && got[0].note >= 40 && got[0].note <= 65 && (got[0].note - n) % 12 == 0 && (n < 40 || n > 65 || got[0].note == n) && ! got[1].on);
    }
    EffectDef lip; lip.voiceTrill = 1;
    const auto shake = playWith (lip, { { 0, true, 72 }, { 1, true, 75 }, { 2000, false, 72 }, { 2500, false, 75 } }, 2800);
    auto ons = notesOn (shake);
    bool turns = ons.size() > 18 && ons.size() < 30 && ons.front() == 75 && ons.back() == 75, overlaps = true;
    for (size_t i = 1; i < ons.size(); ++i) turns = turns && ons[i] != ons[i - 1] && (ons[i] == 72 || ons[i] == 75);
    { int n = 0; for (const auto& o : shake) { n += o.on ? 1 : -1; if (n == 0 && o.at < 2490 * 48) overlaps = false; if (n > 2) overlaps = false; } }
    CHECK (turns && overlaps && letGo (shake));
    std::printf ("     lip trill: %d notes in two seconds, slurred, ending on the key still held\n", (int) ons.size());
    CHECK (notesOn (playWith (lip, { { 0, true, 60 }, { 300, true, 62 }, { 350, false, 60 }, { 600, false, 62 } }, 900)) == (std::vector<int> { 60, 62 }));      // a line is not a trill
    // On the wheel: a chord held is a chord until the wheel comes up; only the top moves, and the wheel goes no further.
    lip.voiceTrill = 2;
    const std::vector<Ev> four { { 0, true, 60 }, { 0, true, 64 }, { 0, true, 67 }, { 0, true, 70 }, { 3000, false, 60 }, { 3000, false, 64 }, { 3000, false, 67 }, { 3000, false, 70 } };
    CHECK (notesOn (playWith (lip, four, 3300)) == std::vector<int> { 70 });
    const auto wheeled = playWith (lip, four, 3300, { { 1000, 127 }, { 2000, 0 } });
    ons = notesOn (wheeled);
    turns = ons.size() > 12 && ons.back() == 70;
    for (int n : ons) turns = turns && (n == 70 || n == 67);
    CHECK (turns && letGo (wheeled));
    for (const auto& o : wheeled) CHECK (o.at < 48 * 1000 || o.at > 48 * 2005 || o.note == 70 || o.note == 67);
    lip.voicePick = 2;                                    // the second horn would go to the note under its own
    ons = notesOn (playWith (lip, four, 3300, { { 1000, 127 }, { 2000, 0 } }));
    CHECK (ons.size() > 12 && ons[0] == 67 && ons[1] == 64);

    // By hand: one key held, a higher one tapped over it. Up and back with every tap, no gap, and only as fast as the finger.
    lip = {}; lip.voiceTrill = 4;
    for (const double held : { 8.0, 40.0, 70.0, 95.0, 300.0 })        // how long each tap is down
    {
        std::vector<Ev> taps { { 0, true, 72 } };
        std::vector<int> want { 72 };
        const double every = held + 60.0;
        for (int i = 0; i < 6; ++i) { taps.push_back ({ 500 + i * every, true, 74 }); taps.push_back ({ 500 + i * every + held, false, 74 }); want.push_back (74); want.push_back (72); }
        const double end = 500 + 6 * every + 400;
        taps.push_back ({ end, false, 72 });
        const auto got = playWith (lip, taps, end + 400);
        CHECK (notesOn (got) == want && letGo (got));
        int n = 0; bool whole = true;
        for (const auto& o : got) { n += o.on ? 1 : -1; if (n > 2 || (n == 0 && o.at < (int) (end * 48.0))) whole = false; }
        CHECK (whole);
        int i = 0;
        for (const auto& o : got) if (o.on && i++ > 0)
        {
            const int tapNo = (i - 2) / 2; const bool up = i % 2 == 0;
            CHECK (std::abs (o.at - (int) ((500 + tapNo * every + (up ? jmin (10.0, held) : held + 10.0)) * 48.0)) <= 2);      // 10 ms after the finger, both ways
        }
    }
    // Over a chord: the top horn trills and the others hold, each with one attack.
    const std::vector<Ev> tapped { { 0, true, 60 }, { 0, true, 64 }, { 0, true, 67 }, { 0, true, 70 }, { 500, true, 72 }, { 580, false, 72 }, { 660, true, 72 }, { 800, false, 72 }, { 900, true, 72 }, { 960, false, 72 },
                                   { 2000, false, 60 }, { 2000, false, 64 }, { 2000, false, 67 }, { 2000, false, 70 } };
    for (int v = 1; v <= 4; ++v)
    {
        lip.voicePick = v;
        const auto got = playWith (lip, tapped, 2400);
        const int holds[] = { 70, 67, 64, 60 };
        CHECK (notesOn (got) == (v == 1 ? std::vector<int> { 70, 72, 70, 72, 70, 72, 70 } : std::vector<int> { holds[v - 1] }) && letGo (got));
        CHECK (notesOn (playWith (lip, line, 900)) == (std::vector<int> { 60, 62 }));         // a line is still a line, for all of them
        CHECK (notesOn (playWith (lip, change, 1300)) == (std::vector<int> { before[v - 1], after[v - 1] }));
        CHECK (notesOn (playWith (lip, chord, 800)) == std::vector<int> { expect[v - 1] });
    }
    // One key held, a higher one tapped: every horn is on that note, so every horn trills -- not the top alone, a second against the rest.
    {
        std::vector<Ev> taps { { 0, true, 72 } };
        for (int i = 0; i < 4; ++i) { taps.push_back ({ 500 + i * 180.0, true, 74 }); taps.push_back ({ 500 + i * 180.0 + 90, false, 74 }); }
        taps.push_back ({ 1500, false, 72 });
        for (int v = 1; v <= 4; ++v)
        {
            lip.voicePick = v;
            const auto got = playWith (lip, taps, 1900);
            CHECK (notesOn (got) == (std::vector<int> { 72, 74, 72, 74, 72, 74, 72, 74, 72 }) && letGo (got));
        }
    }
    lip.voicePick = 1;
    // Two keys tapped in turn over one held, and the whole hand off at once: no blip of the lower note.
    CHECK (notesOn (playWith (lip, { { 0, true, 60 }, { 300, true, 62 }, { 400, true, 64 }, { 450, false, 64 }, { 600, false, 62 }, { 900, false, 60 } }, 1200)) == (std::vector<int> { 60, 62, 64, 62, 60 }));
    CHECK (notesOn (playWith (lip, { { 0, true, 60 }, { 300, true, 62 }, { 600, false, 62 }, { 606, false, 60 } }, 900)) == (std::vector<int> { 60, 62 }));

    // The top of a held chord let go: only its horn stops; the rest play on without a new attack.
    const std::vector<Ev> topOff { { 0, true, 60 }, { 0, true, 64 }, { 0, true, 67 }, { 200, false, 67 }, { 220, true, 67 }, { 600, false, 60 }, { 600, false, 64 }, { 600, false, 67 } };
    CHECK (notesOn (play (2, 0, 10, topOff, 900)) == std::vector<int> { 64 });
    CHECK (notesOn (play (1, 0, 10, topOff, 900)) == (std::vector<int> { 67, 67 }) && letGo (play (1, 0, 10, topOff, 900)));

    // A key tapped shorter than the gather time still plays; a note given twice (a chord effect ahead) holds until both let go.
    const auto tap = play (1, 0, 25, { { 0, true, 60 }, { 3, false, 60 } }, 300);
    CHECK (tap.size() == 2 && tap[0].on && tap[0].note == 60 && ! tap[1].on && tap[1].at - tap[0].at == 480);     // and lasts 10 ms, never no time at all
    const auto twice = play (1, 0, 10, { { 0, true, 60 }, { 50, true, 60 }, { 100, false, 60 }, { 300, false, 60 } }, 600);
    CHECK (twice.size() == 2 && ! twice[1].on && twice[1].at == (int) (300 * 48.0));

    // No wait: notes that arrive together (from Big band) are shared out on the spot.
    const auto together = play (2, 0, 0, { { 5, true, 60 }, { 5, true, 64 }, { 5, true, 67 }, { 5, true, 71 }, { 200, false, 60 }, { 200, false, 64 }, { 200, false, 67 }, { 200, false, 71 } }, 400);
    CHECK (together.size() == 2 && together[0].at == 240 && together[0].note == 67 && letGo (together));

    // A hand coming off a chord slowly, a finger every 50 ms: no horn chases the keys still down. One attack each.
    const std::vector<Ev> slowLift { { 0, true, 60 }, { 2, true, 64 }, { 4, true, 67 }, { 6, true, 71 }, { 500, false, 71 }, { 550, false, 67 }, { 600, false, 64 }, { 650, false, 60 } };
    for (int v = 0; v <= 5; ++v)
        for (int s = 0; s <= 1; ++s)
            CHECK (notesOn (play (v, s, 10, slowLift, 1100)).size() == 1 && letGo (play (v, s, 10, slowLift, 1100)));

    // Played at random, every setting: never two notes at once from one horn, every note let go by its own
    // note-off, and silence once the hands are off.
    {
        Random rnd (20261205);
        bool sound = true;
        for (int round = 0; round < 4000 && sound; ++round)
        {
            std::vector<Ev> evs;
            bool down[8] = {};
            const int keys[8] = { 48, 52, 55, 60, 62, 64, 67, 72 };
            double ms = 0;
            for (int i = 0; i < 60; ++i)
            {
                const int k = rnd.nextInt (8);
                down[k] = ! down[k];
                evs.push_back ({ ms, down[k], keys[k] });
                const int gaps[] = { 0, 0, 1, 3, 9, 11, 24, 26, 59, 61, 150, 199, 201, 400 };
                ms += gaps[rnd.nextInt (14)];
            }
            for (int k = 0; k < 8; ++k) if (down[k]) { evs.push_back ({ ms, false, keys[k] }); ms += rnd.nextInt (3); }
            const int gathers[] = { 0, 10, 25 };
            const int fp = rnd.nextInt (9), fs = rnd.nextInt (3), fg = gathers[rnd.nextInt (3)];
            EffectDef fd; fd.voicePick = fp; fd.voiceShort = fs; fd.voiceGatherMs = fg;
            if (round % 2 == 1) { fd.voiceTrill = 1; fd.voiceTrillRate = 12.0f; fd.voiceLow = 50; fd.voiceHigh = 66; }
            if (round % 4 == 2) fd.voiceTrill = 4;
            const auto got = playWith (fd, evs, ms + 600);
            // (A tapped note finishing its 10 ms may overlap the next: two at most, never the same note twice.)
            int startedAt[128]; for (auto& s : startedAt) s = -1;
            int playing = 0;
            for (const auto& o : got)
            {
                if (o.on) { if (startedAt[o.note] >= 0 || ++playing > 2) sound = false; startedAt[o.note] = o.at; }
                else      { if (startedAt[o.note] < 0 || o.at <= startedAt[o.note]) sound = false; startedAt[o.note] = -1; --playing; }
            }
            if (playing != 0) sound = false;
            if (! sound)
            {
                std::printf ("     round %d: voice %d, short %d, gather %d, trill %d\n", round, fp, fs, fg, fd.voiceTrill);
                for (const auto& e : evs) std::printf ("       key %d %s %d\n", (int) (e.ms * 48.0), e.on ? "down" : "up", e.note);
                    int on = 0;
                for (const auto& o : got) { on += o.on ? 1 : -1; std::printf ("       %d %s %d (%d)\n", o.at, o.on ? "on " : "off", o.note, on); }
            }
        }
        CHECK (sound);
    }

    // The pedal down: what a horn let go rings on in the instrument, so it is not sent to a key still held as well.
    {
        EffectDef d; d.kind = EffectDef::Kind::voice; d.voicePick = 1;
        auto fx = MidiFx::create (d);
        int ons = 0, pedals = 0;
        for (int block = 0; block < 200; ++block)
        {
            MidiBuffer in, out;
            if (block == 0)  { in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 90), 0); in.addEvent (MidiMessage::noteOn (1, 67, (uint8) 90), 0); }
            if (block == 20) in.addEvent (MidiMessage::controllerEvent (1, 64, 127), 0);
            if (block == 30) in.addEvent (MidiMessage::noteOff (1, 67), 0);
            if (block == 150) { in.addEvent (MidiMessage::noteOff (1, 60), 0); in.addEvent (MidiMessage::controllerEvent (1, 64, 0), 5); }
            fx->process (in, out, 256, 48000.0, 120.0);
            for (const auto meta : out)
            {
                if (meta.getMessage().isNoteOn()) ++ons;
                if (meta.getMessage().isController()) ++pedals;
            }
        }
        CHECK (ons == 1 && pedals == 2);      // the pedal itself goes through to the instrument
    }

    // Controller: the mod wheel arrives as CC 70, 0..127 as 1..100; the wheel itself does not go on; everything else does.
    {
        EffectDef d; d.kind = EffectDef::Kind::controller; d.ctrlFrom = 1; d.ctrlTo = 70; d.ctrlLow = 1; d.ctrlHigh = 100;
        auto fx = MidiFx::create (d);
        CHECK (fx != nullptr);
        MidiBuffer in, out;
        in.addEvent (MidiMessage::noteOn (2, 60, (uint8) 90), 0);
        in.addEvent (MidiMessage::controllerEvent (2, 1, 0), 3);
        in.addEvent (MidiMessage::controllerEvent (2, 1, 127), 7);
        in.addEvent (MidiMessage::controllerEvent (2, 64, 127), 9);
        in.addEvent (MidiMessage::pitchWheel (2, 9000), 11);
        if (fx != nullptr) fx->process (in, out, 256, 48000.0, 120.0);
        int notes = 0, wheels = 0, pedals = 0, bends = 0, atRest = -1, up = -1;
        for (const auto meta : out)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn() && m.getChannel() == 2) ++notes;
            if (m.isPitchWheel()) ++bends;
            if (m.isController() && m.getControllerNumber() == 1) ++wheels;
            if (m.isController() && m.getControllerNumber() == 64) ++pedals;
            if (m.isController() && m.getControllerNumber() == 70 && m.getChannel() == 2) (meta.samplePosition == 3 ? atRest : up) = m.getControllerValue();
        }
        CHECK (notes == 1 && bends == 1 && pedals == 1 && wheels == 0 && atRest == 1 && up == 100);
        CHECK (MidiFx::describe (d) == "The mod wheel plays CC 70  (sound variation; vibrato on the modelled brass), 1 to 100");
        // turned round: up is less
        d.ctrlLow = 127; d.ctrlHigh = 0;
        fx->configure (d);
        MidiBuffer back;
        fx->process (in, back, 256, 48000.0, 120.0);
        int first = -1;
        for (const auto meta : back) if (meta.getMessage().isController() && meta.getMessage().getControllerNumber() == 70 && first < 0) first = meta.getMessage().getControllerValue();
        CHECK (first == 127);
    }

    // Falls and shakes, on the pitch wheel.
    {
        struct Msg { double ms; MidiMessage m; };
        struct Got { int at; MidiMessage m; };
        auto on = [] (int n) { return MidiMessage::noteOn (1, n, (uint8) 100); };
        auto off = [] (int n) { return MidiMessage::noteOff (1, n); };
        auto wheel = [] (int v) { return MidiMessage::pitchWheel (1, v); };
        auto perform = [] (EffectDef d, const std::vector<Msg>& msgs, double lengthMs)
        {
            d.kind = EffectDef::Kind::falls;
            auto fx = MidiFx::create (d);
            std::vector<Got> got;
            for (int start = 0; start < (int) (lengthMs * 48.0); start += 256)
            {
                MidiBuffer in, out;
                for (const auto& e : msgs) if (const int at = (int) (e.ms * 48.0); at >= start && at < start + 256) in.addEvent (e.m, at - start);
                fx->process (in, out, 256, 48000.0, 120.0);
                for (const auto meta : out) { CHECK (meta.samplePosition >= 0 && meta.samplePosition < 256); got.push_back ({ start + meta.samplePosition, meta.getMessage() }); }
            }
            return got;
        };
        auto starts = [] (const std::vector<Got>& got) { std::vector<int> n; for (auto& g : got) if (g.m.isNoteOn()) n.push_back (g.m.getNoteNumber()); return n; };
        // Every note started is stopped once, none on the sample it began, and no wheel gets through.
        auto clean = [] (const std::vector<Got>& got)
        {
            int began[128]; for (auto& b : began) b = -1;
            for (auto& g : got)
            {
                if (g.m.isPitchWheel()) return false;
                if (g.m.isNoteOn())  { if (began[g.m.getNoteNumber()] >= 0) return false; began[g.m.getNoteNumber()] = g.at; }
                if (g.m.isNoteOff()) { if (began[g.m.getNoteNumber()] < 0 || began[g.m.getNoteNumber()] >= g.at) return false; began[g.m.getNoteNumber()] = -1; }
            }
            for (auto b : began) if (b >= 0) return false;
            return true;
        };
        auto lastAt = [] (const std::vector<Got>& got) { return got.empty() ? 0.0 : got.back().at / 48.0; };
        auto gapBefore = [] (const std::vector<Got>& got, double ms) { int n = 0; for (auto& g : got) { n += g.m.isNoteOn() ? 1 : g.m.isNoteOff() ? -1 : 0; if (n == 0 && g.at < ms * 48.0) return true; } return false; };

        const auto fell = perform ({}, { { 0, on (72) }, { 500, wheel (6000) }, { 510, wheel (0) }, { 700, wheel (8192) }, { 3000, off (72) } }, 3300);
        CHECK (starts (fell) == (std::vector<int> { 72, 71, 70, 69, 68, 67, 66, 65, 64 }) && clean (fell));
        CHECK (lastAt (fell) > 850.0 && lastAt (fell) < 1000.0 && ! gapBefore (fell, 850.0));      // over by itself, the key still down
        int loud = 127; bool fades = true;
        for (auto& g : fell) if (g.m.isNoteOn()) { fades = fades && g.m.getVelocity() < loud; loud = g.m.getVelocity(); }
        CHECK (fades && loud == 20);
        // The key let go as the wheel is pulled: it still falls all the way. Another key in the middle: the fall gives way.
        CHECK (starts (perform ({}, { { 0, on (72) }, { 500, wheel (0) }, { 520, off (72) } }, 1500)).size() == 9);
        const auto next = perform ({}, { { 0, on (72) }, { 500, wheel (0) }, { 640, on (60) }, { 660, off (72) }, { 1500, off (60) } }, 2000);
        CHECK (starts (next).back() == 60 && starts (next).size() < 6 && clean (next) && std::abs (lastAt (next) - 1500.0) < 1.0);
        // One pull is one fall; let up and pulled again, another. With nothing held, none.
        CHECK (starts (perform ({}, { { 0, on (72) }, { 300, wheel (0) }, { 310, wheel (100) }, { 1200, off (72) }, { 1210, on (74) }, { 1300, wheel (50) }, { 2000, off (74) } }, 2300)).size() == 10);
        CHECK (starts (perform ({}, { { 0, on (72) }, { 300, wheel (0) }, { 900, wheel (8192) }, { 1200, off (72) }, { 1210, on (74) }, { 1500, wheel (0) }, { 3000, off (74) } }, 3300)).size() == 18);
        CHECK (perform ({}, { { 100, wheel (0) }, { 200, wheel (16383) }, { 400, wheel (8192) } }, 800).empty());
        EffectDef low; low.voiceLow = 52; low.voiceHigh = 86; low.fallSteps = 12;
        CHECK (starts (perform (low, { { 0, on (55) }, { 300, wheel (0) }, { 1500, off (55) } }, 1800)) == (std::vector<int> { 55, 54, 53, 52 }));

        // A shake: up a minor third and back, slurred, while the wheel is up; it ends on the note played.
        const auto shook = perform ({}, { { 0, on (72) }, { 500, wheel (16383) }, { 1500, wheel (8192) }, { 2000, off (72) } }, 2300);
        auto turns = starts (shook);
        bool to = turns.size() >= 14 && turns.size() <= 20 && turns.back() == 72;
        for (size_t i = 0; i < turns.size(); ++i) to = to && turns[i] == (i % 2 == 0 ? 72 : 75);
        CHECK (to && clean (shook) && ! gapBefore (shook, 1999.0) && std::abs (lastAt (shook) - 2000.0) < 1.0);
        CHECK (starts (perform ({}, { { 0, on (72) }, { 500, wheel (12000) }, { 1500, wheel (8192) }, { 2000, off (72) } }, 2300)).size() < turns.size());      // less far up, slower
        for (double end = 500.0; end < 700.0; end += 3.7)      // the key, or the wheel, let go at any point of a turn
        {
            CHECK (clean (perform ({}, { { 0, on (72) }, { 500, wheel (16383) }, { end, off (72) } }, 1000)));
            const auto back = perform ({}, { { 0, on (72) }, { 500, wheel (16383) }, { end, wheel (8192) }, { 900, off (72) } }, 1200);
            CHECK (clean (back) && ! gapBefore (back, 899.0));
            CHECK (clean (perform ({}, { { 0, on (72) }, { 500, wheel (16383) }, { end, wheel (0) }, { 900, off (72) } }, 1800)));
        }
        // The line moves on under a shake, and the shake goes with it; the new note may be the one it was shaking to.
        for (int n : { 74, 75, 69 })
        {
            const auto moved = perform ({}, { { 0, on (72) }, { 300, wheel (16383) }, { 800, on (n) }, { 800, off (72) }, { 1500, off (n) } }, 1800);
            bool after = true;
            for (auto& g : moved) if (g.m.isNoteOn() && g.at > 801 * 48) after = after && (g.m.getNoteNumber() == n || g.m.getNoteNumber() == n + 3);
            CHECK (after && clean (moved) && ! gapBefore (moved, 1499.0) && std::abs (lastAt (moved) - 1500.0) < 11.0);
        }
        turns = starts (perform (low, { { 0, on (85) }, { 300, wheel (16383) }, { 900, off (85) } }, 1200));
        CHECK (turns.size() > 4 && turns[1] == 82);                                               // at the top of its range, the note below
        // A panic ends it all; the pedal is up during a fall and back after it.
        CHECK (std::abs (lastAt (perform ({}, { { 0, on (72) }, { 300, wheel (16383) }, { 600, MidiMessage::allNotesOff (1) } }, 1500)) - 600.0) < 1.0);
        std::vector<int> pedal;
        for (auto& g : perform ({}, { { 0, MidiMessage::controllerEvent (1, 64, 127) }, { 10, on (72) }, { 300, wheel (0) }, { 2000, off (72) } }, 2300)) if (g.m.isController()) pedal.push_back (g.m.getControllerValue());
        CHECK (pedal == (std::vector<int> { 127, 0, 127 }));
        // Nothing touched, everything passes.
        const auto as = perform ({}, { { 0, on (60) }, { 0, on (64) }, { 400, off (60) }, { 500, off (64) }, { 600, MidiMessage::controllerEvent (1, 1, 50) } }, 900);
        CHECK (as.size() == 5 && clean (as));
        EffectDef words; words.kind = EffectDef::Kind::falls;
        CHECK (MidiFx::describe (words) == "wheel down falls 8 semitones, wheel up shakes 3 semitones");
        std::printf ("     falls and shakes: a fall of %d notes over in %.0f ms\n", (int) starts (fell).size() - 1, lastAt (fell) - 510.0);
    }

    // The trill as one note, bent: no second note starts; the wheel goes to the other note and back, quickly but not at a jump.
    {
        struct Bend { int at; double semitones; };
        auto run = [] (EffectDef d, const std::vector<Ev>& evs, double lengthMs, std::vector<Bend>& bends, std::vector<std::pair<double, int>> wheel = {})
        {
            d.kind = EffectDef::Kind::voice;
            auto fx = MidiFx::create (d);
            std::vector<int> ons;
            for (int start = 0; start < (int) (lengthMs * 48.0); start += 256)
            {
                MidiBuffer in, out;
                for (const auto& w : wheel) if (const int at = (int) (w.first * 48.0); at >= start && at < start + 256) in.addEvent (MidiMessage::pitchWheel (1, w.second), at - start);
                for (const auto& e : evs) if (const int at = (int) (e.ms * 48.0); at >= start && at < start + 256) in.addEvent (e.on ? MidiMessage::noteOn (1, e.note, (uint8) 90) : MidiMessage::noteOff (1, e.note), at - start);
                fx->process (in, out, 256, 48000.0, 120.0);
                for (const auto meta : out)
                {
                    const auto m = meta.getMessage();
                    if (m.isNoteOn()) ons.push_back (m.getNoteNumber());
                    if (m.isPitchWheel()) bends.push_back ({ start + meta.samplePosition, (m.getPitchWheelValue() - 8192) / 8192.0 * d.voiceBend });
                }
            }
            return ons;
        };
        auto bendAt = [] (const std::vector<Bend>& b, double ms) { double v = 0; for (const auto& x : b) if (x.at <= (int) (ms * 48.0)) v = x.semitones; return v; };
        EffectDef tapped; tapped.voiceTrill = 4; tapped.voiceBend = 12;
        std::vector<Bend> bends;
        // C held, D tapped twice, then E flat once
        auto ons = run (tapped, { { 0, true, 72 }, { 300, true, 74 }, { 380, false, 74 }, { 460, true, 74 }, { 540, false, 74 }, { 700, true, 75 }, { 780, false, 75 }, { 1000, false, 72 } }, 1300, bends);
        CHECK (ons == std::vector<int> { 72 });
        CHECK (std::abs (bendAt (bends, 290)) < 0.01 && std::abs (bendAt (bends, 370) - 2.0) < 0.01 && std::abs (bendAt (bends, 450)) < 0.01 && std::abs (bendAt (bends, 530) - 2.0) < 0.01
               && std::abs (bendAt (bends, 770) - 3.0) < 0.01 && std::abs (bendAt (bends, 900)) < 0.01);
        const double mid = bendAt (bends, 300 + 10 + 9);      // half way through the flip (the tap is heard 10 ms after the finger)
        CHECK (mid > 0.5 && mid < 1.5);
        std::printf ("     lip trill on one note: 1 note started, %d wheel messages, half way up %.2f of 2 semitones 9 ms into the flip\n", (int) bends.size(), mid);
        // More than the wheel reaches, or than lips flip: two notes as before
        bends.clear();
        ons = run (tapped, { { 0, true, 60 }, { 300, true, 72 }, { 380, false, 72 }, { 700, false, 60 } }, 1000, bends);
        CHECK (ons == (std::vector<int> { 60, 72, 60 }));
        tapped.voiceBend = 2; bends.clear();
        ons = run (tapped, { { 0, true, 72 }, { 300, true, 75 }, { 380, false, 75 }, { 700, false, 72 } }, 1000, bends);
        CHECK (ons == (std::vector<int> { 72, 75, 72 }));
        // The player's wheel still bends a whole step, and the next note starts unbent
        tapped.voiceBend = 12; bends.clear();
        ons = run (tapped, { { 0, true, 72 }, { 300, true, 74 }, { 600, false, 72 }, { 700, false, 74 }, { 900, true, 65 }, { 1100, false, 65 } }, 1400, bends, { { 100, 16383 }, { 200, 8192 } });
        CHECK (std::abs (bendAt (bends, 150) - 2.0) < 0.01 && std::abs (bendAt (bends, 250)) < 0.01 && std::abs (bendAt (bends, 650) - 2.0) < 0.01 && std::abs (bendAt (bends, 950)) < 0.01);
        CHECK (ons == (std::vector<int> { 72, 65 }));
        // By the instrument's own controls (StageRig Sounds' Trumpet - Slurred): CC 117 up, ten steps a semitone; the wheel is not touched
        {
            EffectDef own; own.kind = EffectDef::Kind::voice; own.voiceTrill = 4; own.voiceBend = 100;
            auto fx = MidiFx::create (own);
            int notes = 0, wheels = 0, top = 0, last = -1, lastDown = 0;
            const std::vector<Ev> evs { { 0, true, 72 }, { 300, true, 75 }, { 380, false, 75 }, { 700, false, 72 } };
            for (int start = 0; start < 48 * 1000; start += 256)
            {
                MidiBuffer in, out;
                if (start == 256 * 40) in.addEvent (MidiMessage::pitchWheel (1, 12000), 0);
                for (const auto& e : evs) if (const int at = (int) (e.ms * 48.0); at >= start && at < start + 256) in.addEvent (e.on ? MidiMessage::noteOn (1, e.note, (uint8) 90) : MidiMessage::noteOff (1, e.note), at - start);
                fx->process (in, out, 256, 48000.0, 120.0);
                for (const auto meta : out)
                {
                    const auto m = meta.getMessage();
                    if (m.isNoteOn()) ++notes;
                    if (m.isPitchWheel()) { ++wheels; CHECK (m.getPitchWheelValue() == 12000); }
                    if (m.isController() && m.getControllerNumber() == 117) { last = m.getControllerValue(); top = jmax (top, last); }
                    if (m.isController() && m.getControllerNumber() == 118) lastDown = jmax (lastDown, m.getControllerValue());
                }
            }
            CHECK (notes == 1 && wheels == 1 && top == 30 && last == 0 && lastDown == 0);
        }
        // By itself, between two keys held: one note, the wheel down to the lower and back
        EffectDef self; self.voiceTrill = 1; self.voiceBend = 12; bends.clear();
        ons = run (self, { { 0, true, 72 }, { 1, true, 75 }, { 2000, false, 72 }, { 2001, false, 75 } }, 2300, bends);
        int flips = 0; double was = 0, lowest = 0;
        for (const auto& b : bends) { if ((b.semitones < -1.5) != (was < -1.5)) ++flips; was = b.semitones; lowest = jmin (lowest, b.semitones); }
        CHECK (ons == std::vector<int> { 75 } && flips > 18 && flips < 30 && std::abs (lowest + 3.0) < 0.01);
    }

    EffectDef dv; dv.kind = EffectDef::Kind::voice; dv.voicePick = 4; dv.voiceShort = 1;
    CHECK (MidiFx::describe (dv) == "the 4th from the top, or the top note an octave down when fewer are held" && dv.displayName() == "Voice");
    std::printf ("     voice: a chord shared out a note apiece, one attack each; fewer keys, overlaps, taps, slow lifts, the pedal and random playing handled\n");
}

/** Four horns on one hand's chords, the way a hand plays them: what each horn is on once
    the hand has settled, how long any of them was silent with its key down, and how many
    times each one struck. */
namespace section
{
    struct Ev { double ms; bool on; int note; };
    struct Report { std::vector<int> sounding[5]; double silentMs[5] {}; int attacks[5] {}; bool stuck = false; };

    /** `at`: the times (ms) to note what each horn is on. */
    static Report play (const std::vector<Ev>& evs, const std::vector<double>& at, double lengthMs, int gatherMs = 10, bool print = false, int trill = 0)
    {
        Report r;
        for (int v = 1; v <= 4; ++v)
        {
            EffectDef d; d.kind = EffectDef::Kind::voice; d.voicePick = v; d.voiceGatherMs = gatherMs; d.voiceTrill = trill;
            auto fx = MidiFx::create (d);
            int held = 0, on[128] {}, count = 0; size_t next = 0;
            int quietFrom = -1;
            const int total = (int) (lengthMs * 48.0);
            for (int start = 0; start < total; start += 256)
            {
                MidiBuffer in, out;
                for (const auto& e : evs)
                    if (const int t = (int) (e.ms * 48.0); t >= start && t < start + 256)
                    {
                        in.addEvent (e.on ? MidiMessage::noteOn (1, e.note, (uint8) 90) : MidiMessage::noteOff (1, e.note), t - start);
                        held += e.on ? 1 : -1;
                    }
                fx->process (in, out, 256, 48000.0, 120.0);
                for (const auto meta : out)
                {
                    const auto m = meta.getMessage();
                    if (! m.isNoteOnOrOff()) continue;
                    if (m.isNoteOn()) { ++on[m.getNoteNumber()]; ++count; ++r.attacks[v]; } else { --on[m.getNoteNumber()]; --count; }
                    if (print) std::printf ("       horn %d  %7.1f ms  %s %d\n", v, (start + meta.samplePosition) / 48.0, m.isNoteOn() ? "on " : "off", m.getNoteNumber());
                }
                // silent at the end of a block with keys down
                if (count == 0 && held > 0) r.silentMs[v] += 256 / 48.0;
                while (next < at.size() && at[next] * 48.0 < start + 256)
                {
                    int n = -1; for (int k = 0; k < 128; ++k) if (on[k] > 0) n = k;
                    r.sounding[v].push_back (count == 1 ? n : (count == 0 ? -1 : -2));
                    ++next;
                }
                juce::ignoreUnused (quietFrom);
            }
            if (count != 0) r.stuck = true;
        }
        return r;
    }
}

static void testVoiceSection()
{
    using section::Ev;
    struct Scene { const char* name; std::vector<Ev> evs; std::vector<double> at; std::vector<std::vector<int>> want; double length; double silence = 25.0; int attacks = 0; };
    auto chordOn = [] (std::vector<Ev>& e, double ms, std::initializer_list<int> notes, double spread) { double t = ms; for (int n : notes) { e.push_back ({ t, true, n }); t += spread; } };
    auto chordOff = [] (std::vector<Ev>& e, double ms, std::initializer_list<int> notes, double spread) { double t = ms; for (int n : notes) { e.push_back ({ t, false, n }); t += spread; } };
    std::vector<Scene> scenes;
    {   // Cmaj7 -> Am7 with the top finger moving and the fingers overlapping: B down to A, the rest held
        Scene s { "one finger moves down, legato, the rest held", {}, { 400, 700, 1200 }, { { 71, 67, 64, 60 }, { 69, 67, 64, 60 }, { 69, 67, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 69 }); s.evs.push_back ({ 540, false, 71 }); chordOff (s.evs, 1400, { 60, 64, 67, 69 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "one finger moves up, legato, the rest held", {}, { 400, 700, 1200 }, { { 71, 67, 64, 60 }, { 72, 67, 64, 60 }, { 72, 67, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 72 }); s.evs.push_back ({ 540, false, 71 }); chordOff (s.evs, 1400, { 60, 64, 67, 72 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "an inner finger moves, legato", {}, { 400, 700, 1200 }, { { 71, 67, 64, 60 }, { 71, 67, 65, 60 }, { 71, 67, 65, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 65 }); s.evs.push_back ({ 545, false, 64 }); chordOff (s.evs, 1400, { 60, 65, 67, 71 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "the bottom finger moves, legato", {}, { 400, 700, 1200 }, { { 71, 67, 64, 60 }, { 71, 67, 64, 59 }, { 71, 67, 64, 59 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 59 }); s.evs.push_back ({ 560, false, 60 }); chordOff (s.evs, 1400, { 59, 64, 67, 71 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "two fingers move, two held, legato", {}, { 400, 750, 1200 }, { { 71, 67, 64, 60 }, { 72, 69, 64, 60 }, { 72, 69, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); chordOn (s.evs, 500, { 69, 72 }, 6); s.evs.push_back ({ 530, false, 67 }); s.evs.push_back ({ 610, false, 71 }); chordOff (s.evs, 1400, { 60, 64, 69, 72 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "one finger moves, not legato", {}, { 400, 700, 1200 }, { { 71, 67, 64, 60 }, { 69, 67, 64, 60 }, { 69, 67, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 480, false, 71 }); s.evs.push_back ({ 520, true, 69 }); chordOff (s.evs, 1400, { 60, 64, 67, 69 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "whole chord to the next, legato", {}, { 400, 800, 1200 }, { { 71, 67, 64, 60 }, { 72, 69, 65, 62 }, { 72, 69, 65, 62 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); chordOn (s.evs, 500, { 62, 65, 69, 72 }, 5); chordOff (s.evs, 525, { 60, 64, 67, 71 }, 9); chordOff (s.evs, 1400, { 62, 65, 69, 72 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "whole chord to the next, lifted first", {}, { 400, 800, 1200 }, { { 71, 67, 64, 60 }, { 72, 69, 65, 62 }, { 72, 69, 65, 62 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); chordOff (s.evs, 450, { 60, 64, 67, 71 }, 9); chordOn (s.evs, 500, { 62, 65, 69, 72 }, 5); chordOff (s.evs, 1400, { 62, 65, 69, 72 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "a chord rolled over 60 ms", {}, { 400, 1200 }, { { 71, 67, 64, 60 }, { 71, 67, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 20); chordOff (s.evs, 1400, { 60, 64, 67, 71 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "a chord not quite together (25 ms)", {}, { 400, 1200 }, { { 71, 67, 64, 60 }, { 71, 67, 64, 60 } }, 1700 };
        chordOn (s.evs, 0, { 67, 60, 71, 64 }, 8); chordOff (s.evs, 1400, { 60, 64, 67, 71 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "three common tones, new chord shape, legato", {}, { 400, 800, 1200 }, { { 67, 64, 60, 55 }, { 69, 64, 60, 53 }, { 69, 64, 60, 53 } }, 1700 };
        chordOn (s.evs, 0, { 55, 60, 64, 67 }, 3); s.evs.push_back ({ 500, true, 53 }); s.evs.push_back ({ 506, true, 69 }); s.evs.push_back ({ 535, false, 67 }); s.evs.push_back ({ 560, false, 55 }); chordOff (s.evs, 1400, { 53, 60, 64, 69 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "a note added well above the chord, and held", {}, { 400, 800 }, { { 71, 67, 64, 60 }, { 76, 71, 67, 64 } }, 1300 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 76 }); chordOff (s.evs, 1000, { 60, 64, 67, 71, 76 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "one finger moves, 200 ms slow to lift", {}, { 400, 900, 1200 }, { { 71, 67, 64, 60 }, { 69, 67, 64, 60 }, { 69, 67, 64, 60 } }, 1700, 45.0 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 69 }); s.evs.push_back ({ 700, false, 71 }); chordOff (s.evs, 1400, { 60, 64, 67, 69 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "a line, legato, by step and by leap", {}, { 200, 450, 750, 1050 }, { { 60, 60, 60, 60 }, { 62, 62, 62, 62 }, { 69, 69, 69, 69 }, { 64, 64, 64, 64 } }, 1500 };
        s.evs = { { 0, true, 60 }, { 300, true, 62 }, { 340, false, 60 }, { 600, true, 69 }, { 640, false, 62 }, { 900, true, 64 }, { 940, false, 69 }, { 1200, false, 64 } };
        scenes.push_back (s);
    }
    {
        Scene s { "whole chord to the next, legato, a finger every 10 ms", {}, { 400, 800, 1200 }, { { 71, 67, 64, 60 }, { 72, 69, 65, 62 }, { 72, 69, 65, 62 } }, 1700 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); chordOn (s.evs, 500, { 72, 69, 65, 62 }, 10); chordOff (s.evs, 545, { 71, 67, 64, 60 }, 8); chordOff (s.evs, 1400, { 62, 65, 69, 72 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "three notes to three, legato: the 4th doubles the lowest", {}, { 400, 800 }, { { 67, 64, 60, 60 }, { 69, 65, 60, 60 } }, 1300 };
        chordOn (s.evs, 0, { 60, 64, 67 }, 3); chordOn (s.evs, 500, { 65, 69 }, 4); chordOff (s.evs, 540, { 64, 67 }, 10); chordOff (s.evs, 1000, { 60, 65, 69 }, 4);
        scenes.push_back (s);
    }
    {
        Scene s { "four notes to three and back, legato", {}, { 400, 800, 1300 }, { { 71, 67, 64, 60 }, { 72, 67, 64, 64 }, { 71, 67, 64, 60 } }, 1800 };
        chordOn (s.evs, 0, { 60, 64, 67, 71 }, 3); s.evs.push_back ({ 500, true, 72 }); chordOff (s.evs, 530, { 71, 60 }, 12);
        chordOn (s.evs, 1000, { 60, 71 }, 4); s.evs.push_back ({ 1040, false, 72 }); chordOff (s.evs, 1500, { 60, 64, 67, 71 }, 4);
        scenes.push_back (s);
    }
    for (auto& s : scenes)
    {
        const String name (s.name);
        if (name.contains ("not legato") || name.contains ("lifted first")) s.silence = 80.0;      // the hand's own gap
        if (name.contains ("to three and back")) s.silence = 230.0;                                 // a key let go and not replaced: its horn waits to see the hand is staying
        if (name.startsWith ("one finger") && ! name.contains ("slow to lift") || name.contains ("inner finger") || name.contains ("bottom finger")) s.attacks = 5;
        if (name.startsWith ("two fingers") || name.startsWith ("three common")) s.attacks = 6;
        if (name.startsWith ("whole chord")) s.attacks = 8;
    }
    for (const auto& s : scenes)
    {
        const bool print = std::getenv ("STAGERIG_TEST_VOICE_PRINT") != nullptr;
        const auto r = section::play (s.evs, s.at, s.length, 10, print);
        bool right = ! r.stuck;
        juce::String what;
        for (size_t i = 0; i < s.at.size(); ++i)
        {
            what << "  [";
            for (int v = 1; v <= 4; ++v) { const int n = r.sounding[v][i]; what << (v > 1 ? " " : "") << n; right = right && n == s.want[i][(size_t) v - 1]; }
            what << "]";
        }
        double silent = 0; int attacks = 0;
        for (int v = 1; v <= 4; ++v) { silent = jmax (silent, r.silentMs[v]); attacks += r.attacks[v]; }
        std::printf ("     %-46s %s%s   longest silence %3.0f ms, %d attacks  %s\n", s.name, what.toRawUTF8(), r.stuck ? " STUCK" : "", silent, attacks, right ? "" : "<-- WRONG");
        CHECK (right);
        CHECK (silent < s.silence);
        CHECK (s.attacks == 0 || attacks <= s.attacks);
    }

    /* Chord after chord at random, one to four fingers moving a step or two each time, legato or
       lifted, the fingers never quite together: once the hand has settled every horn is on its
       own note of the chord, and with the fingers overlapping none of them was ever silent. */
    /* And with more keys than horns -- five or six under the hand, the horns on the top four --
       and with the lip trill played by hand, as the five-piece section has it. */
    auto atRandom = [] (int fingers, int trill)
    {
    Random rnd (20261217);
    int wrong = 0, changes = 0, attacks = 0, moved = 0; double worstSilence = 0;
    for (int round = 0; round < 300; ++round)
    {
        std::vector<Ev> evs; std::vector<double> at; std::vector<std::vector<int>> want;
        std::vector<int> hand { 60, 64, 67, 71, 74, 77 };
        hand.resize ((size_t) fingers);
        double ms = 0; bool allLegato = true;
        for (int n : hand) evs.push_back ({ ms + rnd.nextInt (6), true, n });
        { auto sorted = hand; std::sort (sorted.rbegin(), sorted.rend()); at.push_back (350); want.push_back (sorted); }
        for (int step = 0; step < 6; ++step)
        {
            ms += 450;
            auto next = hand;
            const int movers = 1 + rnd.nextInt (fingers);
            for (int tries = 0, done = 0; done < movers && tries < 40; ++tries)
            {
                const int i = rnd.nextInt (fingers), to = next[(size_t) i] + (rnd.nextBool() ? 1 : -1) * (1 + rnd.nextInt (2));
                if (next[(size_t) i] != hand[(size_t) i]) continue;
                bool clear = to >= 40 && to <= 90;
                for (int j = 0; j < fingers; ++j) clear = clear && std::abs (to - next[(size_t) j]) >= (j == i ? 1 : 2) && std::abs (to - hand[(size_t) j]) >= 1
                                                  && (j == i || (to > next[(size_t) j]) == (hand[(size_t) i] > hand[(size_t) j]));
                if (clear) { next[(size_t) i] = to; ++done; }
            }
            const bool legato = rnd.nextInt (3) != 0;
            allLegato = allLegato && legato;
            const double overlap = legato ? 15 + rnd.nextInt (90) : -(20 + rnd.nextInt (60));
            for (size_t i = 0; i < (size_t) fingers; ++i)
                if (next[i] != hand[i])
                {
                    const double down = ms + (legato ? 0 : -overlap) + rnd.nextInt (6);
                    evs.push_back ({ down, true, next[i] });
                    evs.push_back ({ legato ? down + overlap + rnd.nextInt (10) : ms + rnd.nextInt (8), false, hand[i] });
                    ++moved;
                }
            hand = next; ++changes;
            auto sorted = hand; std::sort (sorted.rbegin(), sorted.rend());
            at.push_back (ms + 380); want.push_back (sorted);
        }
        ms += 450;
        for (int n : hand) evs.push_back ({ ms + rnd.nextInt (8), false, n });
        std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.ms < b.ms; });
        const auto r = section::play (evs, at, ms + 400, 10, false, trill);
        bool right = ! r.stuck;
        for (size_t i = 0; i < at.size(); ++i) for (int v = 1; v <= 4; ++v) right = right && r.sounding[v][i] == want[i][(size_t) v - 1];
        for (int v = 1; v <= 4; ++v) { attacks += r.attacks[v]; if (allLegato) worstSilence = jmax (worstSilence, r.silentMs[v]); }
        if (! right && wrong++ < 3)
        {
            std::printf ("     round %d wrong:\n", round);
            for (const auto& e : evs) std::printf ("       %6.0f %s %d\n", e.ms, e.on ? "down" : "up  ", e.note);
            for (size_t i = 0; i < at.size(); ++i) std::printf ("       at %5.0f  %d %d %d %d   want %d %d %d %d\n", at[i], r.sounding[1][i], r.sounding[2][i], r.sounding[3][i], r.sounding[4][i], want[i][0], want[i][1], want[i][2], want[i][3]);
        }
    }
    std::printf ("     four horns, %d keys%s, %d chord changes at random: %d rounds of 300 ended wrong; %d fingers moved, %d notes struck after the first chords; longest silence with the fingers overlapping %.0f ms\n",
                 fingers, trill == 4 ? ", trill by hand" : "", changes, wrong, moved, attacks - 300 * 4, worstSilence);
    CHECK (wrong == 0);
    CHECK (worstSilence < 25.0);
    };
    for (int fingers = 4; fingers <= 6; ++fingers)
        for (int trill : { 0, 4 })
            atRandom (fingers, trill);
}

/* The built-in Harmony and Vocoder, on a sung "ah" made here: a pulse train at
   the note sung, through three formants. Measured: the pitch each copy comes
   out at, its level against the voice's, how long it takes to come, and that
   it all fades when the keys are let go. STAGERIG_TEST_VOICEFX=1 runs this alone. */
namespace voicefx
{
    struct Formant { double b0, a1, a2, z1 = 0, z2 = 0; };
    static std::vector<float> sing (double hz, int n, double sr, double vibratoCents = 0.0)
    {
        std::vector<float> out ((size_t) n);
        const double fs[3] = { 700, 1220, 2600 }, bw[3] = { 110, 120, 160 }, amps[3] = { 1.0, 0.5, 0.25 };
        Formant f[3];
        for (int k = 0; k < 3; ++k)
        {
            const double r = std::exp (-MathConstants<double>::pi * bw[k] / sr), w = MathConstants<double>::twoPi * fs[k] / sr;
            f[k] = { (1 - r) * amps[k], -2 * r * std::cos (w), r * r };
        }
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double cents = vibratoCents * std::sin (MathConstants<double>::twoPi * 5.5 * i / sr);
            const double inc = hz * std::pow (2.0, cents / 1200.0) / sr;
            phase += inc;
            double src = 0.0;
            if (phase >= 1.0) { phase -= 1.0; src = 1.0; }        // a click each period: the glottis
            src -= inc;                                           // keeps it free of a DC offset
            double y = 0.0;
            for (auto& fk : f)
            {
                const double v = fk.b0 * src - fk.a1 * fk.z1 - fk.a2 * fk.z2;
                fk.z2 = fk.z1; fk.z1 = v; y += v;
            }
            out[(size_t) i] = (float) y;
        }
        float peak = 0; for (auto v : out) peak = jmax (peak, std::abs (v));
        for (auto& v : out) v *= 0.3f / peak;                     // about -10 dBFS
        return out;
    }

    /** How periodic x[from, from+len) is at about `hz` (within 3 %): 1 a pure repeat, near 0 noise. */
    static double clarityAt (const std::vector<float>& x, int from, int len, double sr, double hz)
    {
        const double lag0 = sr / hz;
        double best = 0;
        for (int lag = (int) (lag0 * 0.97); lag <= (int) (lag0 * 1.03) + 1; ++lag)
        {
            double sxy = 0, e1 = 0, e2 = 0;
            for (int i = from; i < from + len; ++i) { sxy += x[(size_t) i] * x[(size_t) (i + lag)]; e1 += x[(size_t) i] * x[(size_t) i]; e2 += x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
            best = jmax (best, sxy / std::sqrt (e1 * e2 + 1e-20));
        }
        return best;
    }

    /** The fundamental of x[from, from+len): normalised autocorrelation, the first lag near its best. */
    static double pitchOf (const std::vector<float>& x, int from, int len, double sr)
    {
        const int minLag = (int) (sr / 1000.0), maxLag = (int) (sr / 60.0);
        std::vector<double> r ((size_t) maxLag + 2);
        double best = 0;
        for (int lag = minLag; lag <= maxLag + 1; ++lag)
        {
            double s = 0, e1 = 0, e2 = 0;
            for (int i = from; i < from + len; ++i) { s += x[(size_t) i] * x[(size_t) (i + lag)]; e1 += x[(size_t) i] * x[(size_t) i]; e2 += x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
            r[(size_t) lag] = s / std::sqrt (e1 * e2 + 1e-20);
            best = jmax (best, r[(size_t) lag]);
        }
        for (int lag = minLag + 1; lag <= maxLag; ++lag)
            if (r[(size_t) lag] >= 0.9 * best && r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1])
            {
                const double a = r[(size_t) lag - 1], b = r[(size_t) lag], c = r[(size_t) lag + 1];
                const double d = (a - 2 * b + c) != 0 ? 0.5 * (a - c) / (a - 2 * b + c) : 0.0;
                return sr / (lag + d);
            }
        return 0.0;
    }

    static double rmsDb (const std::vector<float>& x, int from, int len)
    {
        double s = 0; for (int i = from; i < from + len; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
        return 10.0 * std::log10 (s / len + 1e-20);
    }

    static double centsOff (double hz, double wantHz) { return hz > 0 ? 1200.0 * std::log2 (hz / wantHz) : 9999.0; }
    static double hzOf (int key) { return 440.0 * std::pow (2.0, (key - 69) / 12.0); }

    /** Runs the harmony over the voice in blocks of 256; the keys go down at keysAt and up at upAt. */
    static std::vector<float> harmonise (const std::vector<float>& voice, std::vector<int> keyList, int keysAt, int upAt, Harmony::Settings s, double sr, Harmony* keep = nullptr)
    {
        Harmony local; Harmony& h = keep != nullptr ? *keep : local;
        h.prepare (sr);
        std::vector<float> outL (voice.size()), outR (voice.size());
        const int n = (int) voice.size();
        for (int at = 0; at < n; at += 256)
        {
            const int len = jmin (256, n - at);
            MidiBuffer midi;
            for (int k : keyList)
            {
                if (keysAt >= at && keysAt < at + len) midi.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), keysAt - at);
                if (upAt >= at && upAt < at + len)     midi.addEvent (MidiMessage::noteOff (1, k), upAt - at);
            }
            h.process (voice.data() + at, nullptr, midi, outL.data() + at, outR.data() + at, len, s);
        }
        for (size_t i = 0; i < outL.size(); ++i) outL[i] = 0.5f * (outL[i] + outR[i]);
        return outL;
    }
}

/** STAGERIG_TEST_HARMONY_RENDER=<voice.wav>: Harmony on a recording, written to
    STAGERIG_TEST_HARMONY_OUT (stereo wav), to measure and listen to. The chords:
    STAGERIG_TEST_HARMONY_EVENTS=<text: "seconds key on|off" a line>, or
    STAGERIG_TEST_HARMONY_GUITAR=<wav at the voice's rate> heard as a guitar.
    STAGERIG_TEST_HARMONY_SET="mode=1 follow=1 humanize=0.5 dry=0 gain=1 spread=0". */
static int harmonyRender (const File& wav)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (wav));
    if (r == nullptr) { std::printf ("cannot read %s\n", wav.getFullPathName().toRawUTF8()); return 1; }
    const double sr = r->sampleRate;
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (sr * 120)) / 256 * 256;
    AudioBuffer<float> buf ((int) r->numChannels, n);
    r->read (&buf, 0, n, 0, true, true);
    Harmony::Settings s;
    for (auto kv : StringArray::fromTokens (String (std::getenv ("STAGERIG_TEST_HARMONY_SET") != nullptr ? std::getenv ("STAGERIG_TEST_HARMONY_SET") : ""), " ", ""))
    {
        const auto k = kv.upToFirstOccurrenceOf ("=", false, false); const float v = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (k == "mode") s.mode = (int) v; else if (k == "follow") s.follow = v; else if (k == "humanize") s.humanize = v;
        else if (k == "dry") s.dryGain = v; else if (k == "gain") s.harmonyGain = v; else if (k == "spread") s.spread = v;
        else if (k == "hold") s.holdLastChord = v > 0.5f;
        else if (k == "gather") s.gatherArpeggios = v > 0.5f;
    }
    struct Ev { int at; int key; bool on; };
    std::vector<Ev> evs;
    if (const char* e = std::getenv ("STAGERIG_TEST_HARMONY_EVENTS"); e != nullptr && *e != 0)
        for (auto line : StringArray::fromLines (File (String (e)).loadFileAsString()))
        {
            auto t = StringArray::fromTokens (line.trim(), " ", "");
            if (t.size() >= 3) evs.push_back ({ (int) (t[0].getDoubleValue() * sr), t[1].getIntValue(), t[2] == "on" });
        }
    std::unique_ptr<AudioBuffer<float>> guitar;
    if (const char* g = std::getenv ("STAGERIG_TEST_HARMONY_GUITAR"); g != nullptr && *g != 0)
        if (std::unique_ptr<AudioFormatReader> gr (fm.createReaderFor (File (String (g)))); gr != nullptr)
        {
            guitar = std::make_unique<AudioBuffer<float>> ((int) gr->numChannels, n);
            guitar->clear();
            gr->read (guitar.get(), 0, (int) jmin<int64> (n, gr->lengthInSamples), 0, true, true);
        }
    Harmony h; h.prepare (sr);
    ChordFollow cf; cf.prepare (sr);
    AudioBuffer<float> out (2, n);
    for (int at = 0; at < n; at += 256)
    {
        MidiBuffer midi;
        for (auto& e : evs) if (e.at >= at && e.at < at + 256)
            midi.addEvent (e.on ? MidiMessage::noteOn (1, e.key, (uint8) 100) : MidiMessage::noteOff (1, e.key), e.at - at);
        if (guitar != nullptr) cf.process (guitar->getReadPointer (0) + at, nullptr, 256, midi);
        h.process (buf.getReadPointer (0) + at, nullptr, midi, out.getWritePointer (0) + at, out.getWritePointer (1) + at, 256, s);
        if (std::getenv ("STAGERIG_TEST_HARMONY_TRACE") != nullptr)
            std::printf ("%.3f heard %d sung %.2f hz %.1f\n", at / sr, h.heardNoteNow(), h.sungNoteNow(), h.detectedHz());
    }
    File f (String (std::getenv ("STAGERIG_TEST_HARMONY_OUT")));
    f.deleteFile();
    WavAudioFormat wf;
    std::unique_ptr<OutputStream> os (f.createOutputStream().release());
    std::unique_ptr<AudioFormatWriter> w (wf.createWriterFor (os.get(), sr, 2, 24, {}, 0));
    if (w == nullptr) return 1;
    os.release();
    w->writeFromAudioSampleBuffer (out, 0, n);
    return 0;
}

/** STAGERIG_TEST_VOICEFX_FILE=<voice.wav>: Harmony on a real recording, one key
    held: how often, where there is a voice, the copy is on the key. With
    STAGERIG_TEST_VOICEFX_OUT=<folder>, what came out is kept as wav files to
    listen to: the copy alone, and the voice with a C major chord under it. */
static int voiceEffectsOnFile (const File& wav, const File& outDir)
{
    using namespace voicefx;
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (wav));
    if (r == nullptr) { std::printf ("cannot read %s\n", wav.getFullPathName().toRawUTF8()); return 1; }
    const double sr = r->sampleRate;
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (sr * 60));
    AudioBuffer<float> buf ((int) r->numChannels, n);
    r->read (&buf, 0, n, 0, true, true);
    std::vector<float> voice ((size_t) n);
    for (int i = 0; i < n; ++i) voice[(size_t) i] = buf.getSample (0, i);
    auto write = [&] (const std::vector<float>& l, const std::vector<float>& rr, const String& name)
    {
        if (outDir == File()) return;
        outDir.createDirectory();
        WavAudioFormat wf;
        auto f = outDir.getChildFile (name);
        f.deleteFile();
        std::unique_ptr<OutputStream> os (f.createOutputStream().release());
        std::unique_ptr<AudioFormatWriter> w (wf.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w == nullptr) return;
        os.release();
        const float* ch[2] = { l.data(), rr.data() };
        w->writeFromFloatArrays (ch, 2, (int) l.size());
    };

    // Where there is a voice: frames whose pitch the plain voice shows clearly
    Harmony::Settings only; only.dryGain = 0.0f; only.spread = 0.0f;
    only.follow = 0.0f; only.humanize = 0.0f;          // on the key exactly, to measure how exactly
    const int frame = (int) (sr * 0.04);
    for (int key : { 55, 60, 64, 67 })
    {
        const auto out = harmonise (voice, { key }, 0, n, only, sr);
        int voiced = 0, onKey = 0, nearKey = 0, present = 0;
        double clarIn = 0, clarOut = 0;
        std::vector<double> errs;
        for (int at = frame; at + frame * 2 < n; at += frame)
        {
            if (rmsDb (voice, at, frame) < -40.0) continue;
            const double hz = pitchOf (voice, at, frame, sr);
            if (hz <= 0) continue;
            ++voiced;
            const int late = at + (int) (0.035 * sr);
            if (rmsDb (out, late, frame) > rmsDb (voice, at, frame) - 12.0) ++present;
            clarIn += clarityAt (voice, at, frame, sr, hz);
            clarOut += clarityAt (out, late, frame, sr, hzOf (key));
            const double got = pitchOf (out, late, frame, sr);
            double e = centsOff (got, hzOf (key));
            while (e > 600) e -= 1200;                 // an octave mistaken by the measuring, not the copy
            while (e < -600) e += 1200;
            errs.push_back (std::abs (e));
            if (std::abs (e) < 30.0) ++onKey;
            if (std::abs (e) < 100.0) ++nearKey;
        }
        std::sort (errs.begin(), errs.end());
        std::printf ("     key %d: sounding %.0f%%, within 30 cents %.0f%%, median %.0f cents, clarity %.2f (the voice %.2f) (%d voiced frames)\n", key,
                     voiced > 0 ? 100.0 * present / voiced : 0.0, voiced > 0 ? 100.0 * onKey / voiced : 0.0, errs.empty() ? 0.0 : errs[errs.size() / 2],
                     voiced > 0 ? clarOut / voiced : 0.0, voiced > 0 ? clarIn / voiced : 0.0, voiced);
        if (key == 60) write (out, out, "copy-on-C4.wav");
        else write (out, out, "copy-on-key-" + String (key) + ".wav");
    }
    // As it plays by itself -- following, humanized -- how clean, at whatever pitch it took
    {
        Harmony::Settings def; def.dryGain = 0.0f; def.spread = 0.0f;
        const auto out = harmonise (voice, { 60 }, 0, n, def, sr);
        int voiced = 0; double clarIn = 0, clarOut = 0;
        for (int at = frame; at + frame * 2 < n; at += frame)
        {
            if (rmsDb (voice, at, frame) < -40.0) continue;
            const double hz = pitchOf (voice, at, frame, sr);
            const int late = at + (int) (0.045 * sr);
            const double got = pitchOf (out, late, frame, sr);
            if (hz <= 0 || got <= 0) continue;
            ++voiced;
            clarIn += clarityAt (voice, at, frame, sr, hz);
            clarOut += clarityAt (out, late, frame, sr, got);
        }
        std::printf ("     following and humanized, key 60: clarity %.2f (the voice %.2f)\n", clarOut / jmax (1, voiced), clarIn / jmax (1, voiced));
        write (out, out, "copy-on-C4-following.wav");
    }
    /* Chords changing as a player would: C, Am, F, G, two and a half seconds
       each, hands off for a second after every fourth, round again. */
    const int chords[4][3] = { { 48, 52, 55 }, { 45, 48, 52 }, { 41, 45, 48 }, { 43, 47, 50 } };
    const int step = (int) (sr * 2.5), gap = (int) sr;
    /* STAGERIG_TEST_VOICEFX_CHORDS="from,to,key,key,key;...": the chords that go with this
       recording, in seconds, in place of those: a harmony is only to be judged under its own song. */
    struct Timed { int on, off; std::vector<int> keys; };
    std::vector<Timed> timed;
    if (const char* cp = std::getenv ("STAGERIG_TEST_VOICEFX_CHORDS"); cp != nullptr && *cp != 0)
        for (auto& one : StringArray::fromTokens (String (cp), ";", ""))
        {
            const auto f = StringArray::fromTokens (one, ",", "");
            if (f.size() < 3) continue;
            Timed t { (int) (f[0].getDoubleValue() * sr), (int) (f[1].getDoubleValue() * sr), {} };
            for (int i = 2; i < f.size(); ++i) t.keys.push_back (f[i].getIntValue());
            timed.push_back (t);
        }
    auto progression = [&] (int at, int len, MidiBuffer& midi)
    {
        if (! timed.empty())
        {
            for (auto& t : timed)
            {
                if (t.off >= at && t.off < at + len) for (int k : t.keys) midi.addEvent (MidiMessage::noteOff (1, k), t.off - at);
                if (t.on >= at && t.on < at + len) for (int k : t.keys) midi.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), t.on - at);
            }
            return;
        }
        const int cycle = 4 * step + gap;
        for (int i = at; i < at + len; ++i)
        {
            const int c = i % cycle;
            if (c % step == 0 && c < 4 * step)
            {
                const int which = c / step;
                if (which > 0) for (int k : chords[which - 1]) midi.addEvent (MidiMessage::noteOff (1, k + 12), i - at);
                for (int k : chords[which]) midi.addEvent (MidiMessage::noteOn (1, k + 12, (uint8) 100), i - at);   // an octave up: about where she speaks
            }
            if (c == 4 * step) for (int k : chords[3]) midi.addEvent (MidiMessage::noteOff (1, k + 12), i - at);
        }
    };
    std::vector<float> l ((size_t) n), rr ((size_t) n);
    for (int mode : { (int) Harmony::keysHeld, (int) Harmony::aboveAndBelow, -1, 100 + Harmony::oneAbove, 100 + Harmony::oneBelow })
    {
        Harmony h; h.prepare (sr);
        Harmony::Settings s; s.mode = jmax (0, mode % 100);
        if (mode >= 100) { s.dryGain = 0.0f; s.spread = 0.0f; }    // one copy alone, to see how it moves
        if (mode < 0) { s.follow = 0.0f; s.humanize = 0.0f; }      // as it was: exactly on the keys
        for (int at = 0; at < n; at += 256)
        {
            MidiBuffer midi; progression (at, jmin (256, n - at), midi);
            h.process (voice.data() + at, nullptr, midi, l.data() + at, rr.data() + at, jmin (256, n - at), s);
        }
        if (mode >= 100) write (l, rr, mode % 100 == Harmony::oneAbove ? "copy-one-above.wav" : "copy-one-below.wav");
        else write (l, rr, mode < 0 ? "harmony-keys-held-exact.wav" : mode == Harmony::keysHeld ? "harmony-keys-held.wav" : "harmony-above-and-below.wav");
    }
    /* STAGERIG_TEST_VOICEFX_GUITAR=<a.wav at the voice's rate>: the chords are
       the guitar's, heard; the voice harmonised to them, the guitar beside it. */
    if (const char* gp = std::getenv ("STAGERIG_TEST_VOICEFX_GUITAR"); gp != nullptr && *gp != 0)
    {
        std::unique_ptr<AudioFormatReader> gr (fm.createReaderFor (File (String (gp))));
        if (gr != nullptr)
        {
            const int gl = (int) gr->lengthInSamples;
            AudioBuffer<float> gb ((int) gr->numChannels, gl);
            gr->read (&gb, 0, gl, 0, true, true);
            const int skip = (int) (sr * 2.0);                   // past the narration's silent start
            const int len = jmin (gl, n - skip) / 256 * 256;
            for (int mode : { (int) Harmony::keysHeld, (int) Harmony::aboveAndBelow })
            {
                ChordFollow cf; cf.prepare (sr);
                Harmony h; h.prepare (sr);
                Harmony::Settings s; s.mode = mode;
                std::vector<float> gl2 ((size_t) len), gr2 ((size_t) len);
                String said;
                for (int at = 0; at < len; at += 256)
                {
                    MidiBuffer midi;
                    cf.process (gb.getReadPointer (0) + at, nullptr, 256, midi);
                    if (! midi.isEmpty()) said << String (at / sr, 1) << " " << (cf.chordName().isEmpty() ? String ("-") : cf.chordName()) << "  ";
                    h.process (voice.data() + skip + at, nullptr, midi, gl2.data() + at, gr2.data() + at, 256, s);
                    for (int i = 0; i < 256; ++i)
                    {
                        const float g = 0.7f * gb.getSample (0, at + i);
                        gl2[(size_t) (at + i)] += g; gr2[(size_t) (at + i)] += g;
                    }
                }
                if (mode == Harmony::keysHeld) std::printf ("     the guitar's chords: %s\n", said.toRawUTF8());
                write (gl2, gr2, mode == Harmony::keysHeld ? "guitar-led-harmony-keys.wav" : "guitar-led-harmony-above-and-below.wav");
            }
        }
    }
    // STAGERIG_TEST_VOICEFX_PLUGIN=<a .vst3>: another harmonizer on the same voice and chords, to compare by ear
    if (const char* pp = std::getenv ("STAGERIG_TEST_VOICEFX_PLUGIN"); pp != nullptr && *pp != 0)
    {
        VST3PluginFormat vst3;
        OwnedArray<PluginDescription> types;
        vst3.findAllTypesForFile (types, String (pp));
        String err;
        std::unique_ptr<AudioPluginInstance> inst;
        if (! types.isEmpty()) inst = vst3.createInstanceFromDescription (*types[0], sr, 256, err);
        if (inst == nullptr) std::printf ("     could not load %s: %s\n", pp, err.toRawUTF8());
        else
        {
            inst->setPlayConfigDetails (2, 2, sr, 256);
            inst->prepareToPlay (sr, 256);
            for (auto* prm : inst->getParameters())
                std::printf ("     %s: %s\n", prm->getName (60).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());
            AudioBuffer<float> b (jmax (2, inst->getTotalNumOutputChannels()), 256);
            for (int at = 0; at + 256 <= n; at += 256)
            {
                b.clear();
                b.copyFrom (0, 0, voice.data() + at, 256);
                b.copyFrom (1, 0, voice.data() + at, 256);
                MidiBuffer midi; progression (at, 256, midi);
                inst->processBlock (b, midi);
                for (int i = 0; i < 256; ++i) { l[(size_t) (at + i)] = b.getSample (0, i); rr[(size_t) (at + i)] = b.getSample (1, i); }
            }
            write (l, rr, "plugin-" + File (String (pp)).getFileNameWithoutExtension() + ".wav");
            inst->releaseResources();
        }
    }
    for (int sound = 0; sound < Vocoder::numSounds; ++sound)
    {
        Vocoder v; v.prepare (sr);
        Vocoder::Settings vs; vs.sound = sound;
        for (int at = 0; at < n; at += 256)
        {
            MidiBuffer midi; progression (at, jmin (256, n - at), midi);
            v.process (voice.data() + at, nullptr, midi, l.data() + at, rr.data() + at, jmin (256, n - at), vs);
        }
        write (l, rr, sound == 0 ? String ("vocoder-chords.wav") : "vocoder-" + String (Vocoder::soundNames[sound]).toLowerCase().replaceCharacter (' ', '-') + ".wav");
    }
    return 0;
}

/* A guitar, strummed: plucked strings (Karplus-Strong), the six of a chord
   15 ms apart, a chord every `every` seconds; muted at `muteAt`. */
namespace guitarfx
{
    struct Strum { double at; std::vector<int> notes; };
    static std::vector<float> play (const std::vector<Strum>& strums, double muteAt, int n, double sr, bool driven = false)
    {
        std::vector<float> out ((size_t) n, 0.0f);
        Random rnd (7);
        for (const auto& st : strums)
        {
            const double end = [&] { double e = muteAt; for (const auto& o : strums) if (o.at > st.at && o.at < e) e = o.at; return e; }();
            for (size_t s = 0; s < st.notes.size(); ++s)
            {
                const double hz = 440.0 * std::pow (2.0, (st.notes[s] - 69) / 12.0);
                const int len = jmax (2, (int) std::lround (sr / hz));
                std::vector<float> line ((size_t) len);
                for (auto& v : line) v = rnd.nextFloat() * 2.0f - 1.0f;
                const int start = (int) ((st.at + 0.015 * (double) s) * sr), stop = jmin (n, (int) (end * sr));
                int idx = 0;
                for (int i = start; i < stop; ++i)
                {
                    const int nx = (idx + 1) % len;
                    const float v = line[(size_t) idx];
                    line[(size_t) idx] = 0.996f * 0.5f * (v + line[(size_t) nx]);
                    idx = nx;
                    const float fade = i > stop - 240 ? (float) (stop - i) / 240.0f : 1.0f;   // the next strum, or the mute, damps it
                    out[(size_t) i] += 0.12f * v * fade;
                }
            }
        }
        if (driven) for (auto& v : out) v = 0.5f * std::tanh (4.0f * v);
        return out;
    }
}

static void testChordFollow()
{
    using namespace guitarfx;
    const double sr = 48000.0;
    const std::vector<int> C { 48, 52, 55, 60, 64 }, Am { 45, 52, 57, 60, 64 }, F { 41, 48, 53, 57, 60, 65 },
                           G { 43, 47, 50, 55, 59, 67 }, G7 { 43, 47, 50, 55, 59, 65 }, Fopen { 53, 57, 60, 65 };
    const std::vector<Strum> strums { { 0.5, C }, { 2.5, Am }, { 4.5, F }, { 6.5, G }, { 8.5, G7 }, { 10.5, C }, { 12.5, Fopen } };
    const char* want[] = { "C", "Am", "F", "G", "G7", "C", "F" };
    const double muteAt = 14.5;
    const int n = (int) (sr * 17.0);
    for (bool driven : { false, true })
    {
        const auto gtr = play (strums, muteAt, n, sr, driven);
        ChordFollow cf; cf.prepare (sr);
        std::vector<std::pair<double, String>> heard;     // when, what
        double letGoAt = -1.0;
        for (int at = 0; at < n; at += 256)
        {
            MidiBuffer notes;
            cf.process (gtr.data() + at, nullptr, jmin (256, n - at), notes);
            if (std::getenv ("STAGERIG_TEST_CHORD_TRACE") != nullptr && at % 2048 == 0 && ! driven)
                std::printf ("       %.2f s: %s %.2f b7 %.2f\n", at / sr, ChordFollow::nameOf (cf.lastBest % 12, cf.lastBest / 12).toRawUTF8(), cf.lastConfidence, cf.lastSeventh);
            if (! notes.isEmpty())
            {
                const auto name = cf.chordName();
                if (name.isNotEmpty()) heard.push_back ({ at / sr, name });
                else letGoAt = at / sr;
            }
        }
        String said;
        int right = 0;
        double worstLate = 0.0;
        for (size_t s = 0; s < strums.size(); ++s)
        {
            // What it held from the strum to the next
            const double from = strums[s].at, to = s + 1 < strums.size() ? strums[s + 1].at : muteAt;
            String got; double when = -1;
            for (const auto& [t, name] : heard) if (t >= from && t < to) { got = name; when = t; }
            if (got.isEmpty()) for (const auto& [t, name] : heard) if (t < from) got = name;     // the same chord again: kept
            said << got << (when >= 0 ? " (" + String ((when - from) * 1000.0, 0) + " ms) " : String (" (held) "));
            if (got == want[s]) { ++right; if (when >= 0) worstLate = jmax (worstLate, when - from); }
        }
        std::printf ("     %s guitar heard as: %s; let go %.2f s after the mute\n", driven ? "a driven" : "a clean", said.toRawUTF8(), letGoAt - muteAt);
        CHECK (right >= (driven ? 6 : 7));
        CHECK (worstLate < 0.4);
        CHECK (letGoAt > muteAt && letGoAt - muteAt < 1.3);
    }

    // The notes it holds: the chord from the root at or above C4
    {
        const auto gtr = play ({ { 0.2, Am } }, 3.0, (int) (sr * 2.0), sr);
        ChordFollow cf; cf.prepare (sr);
        for (int at = 0; at + 256 <= (int) gtr.size(); at += 256) { MidiBuffer m; cf.process (gtr.data() + at, nullptr, 256, m); }
        int keys[4]; const int k = cf.notesHeld (keys);
        CHECK (k == 3 && keys[0] == 69 && keys[1] == 72 && keys[2] == 76);
    }

    // Noise is not a chord
    {
        std::vector<float> hiss ((size_t) sr * 3);
        Random r (9); for (auto& v : hiss) v = 0.05f * (r.nextFloat() * 2 - 1);
        ChordFollow cf; cf.prepare (sr);
        int changes = 0;
        for (int at = 0; at + 256 <= (int) hiss.size(); at += 256) { MidiBuffer m; cf.process (hiss.data() + at, nullptr, 256, m); if (! m.isEmpty()) ++changes; }
        std::printf ("     white noise: %d chord changes heard (%s)\n", changes, cf.chordName().toRawUTF8());
        CHECK (changes <= 1);
    }
}

/** STAGERIG_TEST_CHORD_FILE=<a.wav>: the chords heard in a recording, each with when. */
static int chordsInFile (const File& wav)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (wav));
    if (r == nullptr) { std::printf ("cannot read %s\n", wav.getFullPathName().toRawUTF8()); return 1; }
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 120));
    AudioBuffer<float> buf ((int) r->numChannels, n);
    r->read (&buf, 0, n, 0, true, true);
    ChordFollow cf; cf.prepare (r->sampleRate);
    String line;
    for (int at = 0; at + 256 <= n; at += 256)
    {
        MidiBuffer m;
        cf.process (buf.getReadPointer (0) + at, buf.getNumChannels() > 1 ? buf.getReadPointer (1) + at : nullptr, 256, m);
        if (! m.isEmpty()) line << String (at / r->sampleRate, 2) << " " << (cf.chordName().isEmpty() ? String ("-") : cf.chordName()) << "   ";
    }
    std::printf ("CHORDS %s: %s\n", wav.getFileNameWithoutExtension().toRawUTF8(), line.toRawUTF8());
    return 0;
}

/* Harmony and the Vocoder under everything a stage can throw at them: every sample rate,
   blocks of any length, keys and settings at random (some out of range), silence, noise,
   overload, and samples that are not numbers at all (a plugin before them gone wrong).
   Nothing that comes out may be other than a number or run away, and afterwards, on a
   clean voice with keys held, both must sound again. */
static void testVoiceEffectsStress()
{
    using namespace voicefx;
    std::printf ("  Harmony and Vocoder: stress\n");
    Random rnd (20261219);
    for (double sr : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const int phase = (int) (sr * 1.2), n = phase * 6;
        auto voice = sing (150.0, n, sr);
        std::vector<float> a ((size_t) n), b ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float x = voice[(size_t) i];
            switch (i / phase)
            {
                case 1: x = 0.0f; break;                                              // silence
                case 2: x = rnd.nextFloat() * 2.0f - 1.0f; break;                      // noise, full scale
                case 3: x = ((i / 37) % 2 == 0 ? 4.0f : -4.0f); break;                 // far over full scale
                case 4: if (rnd.nextInt (500) == 0) x = rnd.nextBool() ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
                        else if (rnd.nextInt (800) == 0) x = 1.0e30f; break;           // not numbers, and absurd ones
                default: break;                                                       // 0: the voice; 5: the voice again
            }
            a[(size_t) i] = x; b[(size_t) i] = (i / phase == 2) ? rnd.nextFloat() * 2.0f - 1.0f : x;
        }
        for (int which = 0; which < 2; ++which)
        {
            Harmony h; Vocoder v;
            if (which == 0) h.prepare (sr); else v.prepare (sr);
            std::vector<float> outL ((size_t) n), outR ((size_t) n);
            int bad = 0; float peak = 0.0f;
            for (int at = 0; at < n;)
            {
                const int ph = at / phase;
                const int len = jmin (n - at, phase * (ph + 1) - at, 1 + rnd.nextInt (rnd.nextInt (8) == 0 ? 2048 : 300));
                MidiBuffer midi;
                Harmony::Settings hs; Vocoder::Settings vs;
                if (ph < 5)
                {
                    for (int e = rnd.nextInt (4); --e >= 0;)
                    {
                        const int key = rnd.nextInt (128), where = rnd.nextInt (len);
                        switch (rnd.nextInt (6))
                        {
                            case 0: case 1: midi.addEvent (MidiMessage::noteOn (1 + rnd.nextInt (16), key, (uint8) (1 + rnd.nextInt (127))), where); break;
                            case 2: midi.addEvent (MidiMessage::noteOff (1 + rnd.nextInt (16), key), where); break;
                            case 3: midi.addEvent (MidiMessage::pitchWheel (1, rnd.nextInt (16384)), where); break;
                            case 4: midi.addEvent (MidiMessage::controllerEvent (1, rnd.nextBool() ? 1 : 64, rnd.nextInt (128)), where); break;
                            default: midi.addEvent (rnd.nextBool() ? MidiMessage::allNotesOff (1) : MidiMessage::allSoundOff (1), where); break;
                        }
                    }
                    hs.mode = rnd.nextInt (10) - 2; hs.harmonyGain = rnd.nextFloat() * 4.0f; hs.dryGain = rnd.nextFloat() * 2.0f;
                    hs.spread = rnd.nextFloat() * 2.0f - 0.5f; hs.holdLastChord = rnd.nextBool(); hs.gatherArpeggios = rnd.nextBool();
                    hs.follow = rnd.nextFloat() * 2.0f - 0.5f; hs.humanize = rnd.nextFloat() * 2.0f - 0.5f;
                    vs.level = rnd.nextFloat() * 4.0f; vs.dryGain = rnd.nextFloat() * 2.0f; vs.consonants = rnd.nextFloat() * 2.0f - 0.5f;
                    vs.releaseMs = rnd.nextFloat() * 1200.0f - 100.0f; vs.octave = rnd.nextInt (9) - 4; vs.sound = rnd.nextInt (10) - 2;
                }
                else if (at == phase * 5)
                {
                    for (int ch = 1; ch <= 16; ++ch) { midi.addEvent (MidiMessage::allNotesOff (ch), 0); midi.addEvent (MidiMessage::controllerEvent (ch, 64, 0), 0); }
                    midi.addEvent (MidiMessage::pitchWheel (1, 8192), 0); midi.addEvent (MidiMessage::controllerEvent (1, 1, 0), 0);
                    for (int key : { 57, 60, 64 }) midi.addEvent (MidiMessage::noteOn (1, key, (uint8) 100), 0);
                }
                const float* inR = rnd.nextBool() ? b.data() + at : nullptr;
                if (which == 0) h.process (a.data() + at, inR, midi, outL.data() + at, outR.data() + at, len, hs);
                else            v.process (a.data() + at, inR, midi, outL.data() + at, outR.data() + at, len, vs);
                for (int i = at; i < at + len; ++i)
                {
                    const float l = outL[(size_t) i], r = outR[(size_t) i];
                    if (! (std::isfinite (l) && std::isfinite (r))) ++bad;
                    else peak = jmax (peak, std::abs (l), std::abs (r));
                }
                at += len;
            }
            // The clean voice at the end, keys held, the settings as they come: it sounds, at a sane level
            std::vector<float> mono ((size_t) n);
            for (int i = 0; i < n; ++i) mono[(size_t) i] = std::isfinite (outL[(size_t) i]) ? outL[(size_t) i] : 0.0f;
            const int tail = (int) (sr * 0.4);
            const double after = rmsDb (mono, n - tail, tail), voiceDb = rmsDb (voice, n - tail, tail);
            std::printf ("     %s at %.0f Hz: %d samples that are not numbers, peak %.1f, on the clean voice afterwards %.1f dB (voice %.1f)\n",
                         which == 0 ? "harmony" : "vocoder", sr, bad, peak, after, voiceDb);
            CHECK (bad == 0);
            CHECK (peak < 200.0f);
            CHECK (after > voiceDb - 15.0 && after < voiceDb + 15.0);
        }
    }
}

static void testVoiceEffects()
{
    using namespace voicefx;
    const double sr = 48000.0;
    const int n = (int) (sr * 2.0);
    Harmony::Settings only; only.dryGain = 0.0f;       // the copies alone, to measure them
    only.spread = 0.0f;
    only.follow = 0.0f; only.humanize = 0.0f;          // exactly on their notes: what is measured first

    // One key at a time: the copy comes out on it, from a fifth below to an octave above the note sung
    for (double sungHz : { 110.0, 220.0, 330.0 })
    {
        const auto voice = sing (sungHz, n, sr);
        const double voiceDb = rmsDb (voice, n / 2, 8192);
        const int sungKey = (int) std::lround (69 + 12 * std::log2 (sungHz / 440.0));
        for (int shift : { -7, -3, 4, 7, 12 })
        {
            const int key = sungKey + shift;
            Harmony h;
            const auto out = harmonise (voice, { key }, 0, n, only, sr, &h);
            const double got = pitchOf (out, n / 2, 8192, sr), off = centsOff (got, hzOf (key));
            const double gainDb = rmsDb (out, n / 2, 8192) - voiceDb;
            std::printf ("     sung %.0f Hz (taken as %+.1f cents), key %d (%+d): heard %.1f Hz, %+.1f cents, %+.1f dB against the voice\n", sungHz, centsOff (h.detectedHz(), sungHz), key, shift, got, off, gainDb);
            CHECK (std::abs (off) < 3.0);
            // The copy at -3 dB, give or take where its harmonics now fall on the formants:
            // moved an octave, none may land on one, as with a real voice
            CHECK (gainDb > -9.0 && gainDb < 2.0);
        }
    }

    // What it costs: four copies and the vocoder on ten seconds of voice
    {
        const auto voice = sing (220.0, (int) sr * 10, sr, 20.0);
        Harmony::Settings s; s.mode = Harmony::keysHeld;
        const double t0 = Time::getMillisecondCounterHiRes();
        harmonise (voice, { 57, 60, 64, 67 }, 0, (int) voice.size(), s, sr);
        const double t1 = Time::getMillisecondCounterHiRes();
        Vocoder v; v.prepare (sr);
        std::vector<float> l (256), r (256);
        for (int at = 0; at + 256 <= (int) voice.size(); at += 256)
        {
            MidiBuffer midi; if (at == 0) for (int k : { 57, 60, 64, 67 }) midi.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
            v.process (voice.data() + at, nullptr, midi, l.data(), r.data(), 256, {});
        }
        const double t2 = Time::getMillisecondCounterHiRes();
        std::printf ("     cost: harmony with four copies %.1f%% of a core, vocoder with four notes %.1f%%\n", (t1 - t0) / 100.0, (t2 - t1) / 100.0);
        CHECK (t1 - t0 < 5000.0 && t2 - t1 < 5000.0);         // a slow, shared test machine allowed for: here it is a few per cent
    }

    // A voice moving fast -- a semitone either way, five times a second -- and the copy still on its key
    {
        const auto voice = sing (220.0, n, sr, 100.0);
        const auto out = harmonise (voice, { 64 }, 0, n, only, sr);
        double worst = 0.0;
        for (int at = n / 4; at + 4096 < n; at += 2048)
            worst = jmax (worst, std::abs (centsOff (pitchOf (out, at, 2048, sr), hzOf (64))));
        std::printf ("     sung with a semitone of vibrato: the copy at most %.1f cents from its key\n", worst);
        CHECK (worst < 20.0);
    }

    /* Following the singer: the copy carries the voice's vibrato -- as deep
       as the voice's -- around its own note. */
    {
        Harmony::Settings fol = only; fol.follow = 1.0f;
        auto spanOf = [&] (const std::vector<float>& x, double wantHz, double& lo, double& hi, double& mean)
        {
            lo = 1e9; hi = -1e9; mean = 0; int k = 0;
            for (int at = n / 4; at + 2048 < n; at += 480, ++k)
            {
                const double c = centsOff (pitchOf (x, at, 1024, sr), wantHz);
                lo = jmin (lo, c); hi = jmax (hi, c); mean += c;
            }
            mean /= jmax (1, k);
        };
        const auto voice = sing (220.0, n, sr, 50.0);
        double vlo, vhi, vmean, clo, chi, cmean;
        spanOf (voice, 220.0, vlo, vhi, vmean);
        spanOf (harmonise (voice, { 64 }, 0, n, fol, sr), hzOf (64), clo, chi, cmean);
        std::printf ("     following: the voice's vibrato %.0f..%+.0f cents, the copy's %.0f..%+.0f around E4 (mean %+.1f)\n", vlo, vhi, clo, chi, cmean);
        CHECK (chi - clo > 0.7 * (vhi - vlo) && chi - clo < 1.3 * (vhi - vlo));
        CHECK (std::abs (cmean) < 6.0);
        /* A singer 30 cents flat all along: a following copy sits with them, a true
           interval away -- two voices 30 cents apart beat as an out-of-tune unison does;
           not following, it is on its key. */
        const auto flat = sing (220.0 * std::pow (2.0, -30.0 / 1200.0), n, sr);
        const double got = centsOff (pitchOf (harmonise (flat, { 64 }, 0, n, fol, sr), n / 2, 8192, sr), hzOf (64));
        const double pinned = centsOff (pitchOf (harmonise (flat, { 64 }, 0, n, only, sr), n / 2, 8192, sr), hzOf (64));
        std::printf ("     a singer 30 cents flat: the copy %+.1f cents from E4 following, %+.1f not\n", got, pinned);
        CHECK (std::abs (got + 30.0) < 6.0);
        CHECK (std::abs (pinned) < 6.0);
    }

    /* Humanize: each copy its own singer -- later than the voice by its own
       few milliseconds, its own tuning, and still on its note. */
    {
        Harmony::Settings hu = only; hu.humanize = 1.0f;
        const auto voice = sing (220.0, n, sr);
        const auto exact = harmonise (voice, { 64 }, 0, n, only, sr);
        const auto human = harmonise (voice, { 64 }, 0, n, hu, sr);
        // When each first sounds
        auto onset = [&] (const std::vector<float>& x) { for (int i = 0; i < n; ++i) if (std::abs (x[(size_t) i]) > 0.02f) return i; return n; };
        const double lateMs = 1000.0 * (onset (human) - onset (exact)) / sr;
        const double got = centsOff (pitchOf (human, n / 2, 8192, sr), hzOf (64));
        std::printf ("     humanized: comes in %.1f ms later, %+.1f cents from E4\n", lateMs, got);
        CHECK (lateMs > 5.0 && lateMs < 60.0);
        CHECK (std::abs (got) < 15.0);
        CHECK (rmsDb (human, n / 2, 8192) > rmsDb (exact, n / 2, 8192) - 3.0);
    }

    // The detector: the note sung, its latency, and a voice with vibrato followed
    {
        Harmony h;
        const auto voice = sing (196.0, n, sr, 30.0);
        harmonise (voice, { 67 + 4 }, 0, n, only, sr, &h);
        CHECK (std::abs (centsOff (h.detectedHz(), 196.0)) < 40.0);
        std::printf ("     latency %d samples (%.1f ms)\n", h.latencySamples(), 1000.0 * h.latencySamples() / sr);
        CHECK (h.latencySamples() > 0 && h.latencySamples() < (int) (sr * 0.045));
    }

    // A chord: three keys, three copies; the singer's own voice unchanged and undelayed
    {
        const auto voice = sing (220.0, n, sr);
        Harmony h;
        Harmony::Settings s; s.harmonyGain = 0.7f; s.dryGain = 1.0f;
        std::vector<float> outL (voice.size()), outR (voice.size());
        h.prepare (sr);
        for (int at = 0; at < n; at += 256)
        {
            MidiBuffer midi;
            if (at == 0) for (int k : { 60, 64, 67 }) midi.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
            h.process (voice.data() + at, nullptr, midi, outL.data() + at, outR.data() + at, jmin (256, n - at), s);
        }
        CHECK (h.voicesSounding() == 3);
        // Dry alone, keys up: the voice comes through sample for sample
        Harmony dryOnly; dryOnly.prepare (sr);
        std::vector<float> dl (voice.size()), dr (voice.size());
        for (int at = 0; at < n; at += 256)
            dryOnly.process (voice.data() + at, nullptr, {}, dl.data() + at, dr.data() + at, jmin (256, n - at), s);
        double worst = 0; for (int i = 0; i < n; ++i) worst = jmax (worst, (double) std::abs (0.5f * (dl[(size_t) i] + dr[(size_t) i]) - voice[(size_t) i]));
        std::printf ("     with no keys held the voice comes out within %.6f of itself\n", worst);
        CHECK (worst < 0.02);
        CHECK (dryOnly.voicesSounding() == 0);
    }

    // Keys let go: the copies fade within 100 ms, unless the last chord is held
    {
        const auto voice = sing (220.0, n, sr);
        const int upAt = n / 2;
        const auto out = harmonise (voice, { 64 }, 0, upAt, only, sr);
        const double before = rmsDb (out, upAt - 8192, 8192), after = rmsDb (out, upAt + (int) (0.15 * sr), 8192);
        std::printf ("     keys up: %.1f dB before, %.1f dB 150 ms after\n", before, after);
        CHECK (after < before - 40.0);
        Harmony::Settings hold = only; hold.holdLastChord = true;
        const auto held = harmonise (voice, { 64 }, 0, upAt, hold, sr);
        CHECK (rmsDb (held, upAt + (int) (0.15 * sr), 8192) > before - 3.0);
        CHECK (std::abs (centsOff (pitchOf (held, upAt + (int) (0.3 * sr), 8192, sr), hzOf (64))) < 15.0);
    }

    // Gather arpeggios: a chord played a note at a time is the chord
    {
        CHECK (Harmony::oneChord (1u << 0 | 1u << 4 | 1u << 7));                 // C
        CHECK (Harmony::oneChord (1u << 0 | 1u << 4 | 1u << 7 | 1u << 9));       // C6, Am7
        CHECK (Harmony::oneChord (1u << 5 | 1u << 9 | 1u << 0 | 1u << 3));       // F7
        CHECK (Harmony::oneChord (1u << 0 | 1u << 5 | 1u << 7));                 // Csus4
        CHECK (! Harmony::oneChord (1u << 0 | 1u << 4 | 1u << 7 | 1u << 5));     // C with an F: the next chord
        CHECK (! Harmony::oneChord (1u << 0 | 1u << 1 | 1u << 2));

        const int len = (int) (sr * 4.5);
        const auto voice = sing (hzOf (64), len, sr);      // singing E4
        // Each note 0.2 s, let go as the next is played: C E G, C E G, then F A C, F A C
        auto arpeggio = [&] (const Harmony::Settings& s, bool stopHalfWay, std::vector<int>* soundingAt = nullptr)
        {
            Harmony h; h.prepare (sr);
            std::vector<float> outL (voice.size()), outR (voice.size());
            const int step = (int) (0.2 * sr);
            const int notes[] = { 48, 52, 55, 48, 52, 55, 53, 57, 60, 53, 57, 60 };
            for (int at = 0; at < len; at += 256)
            {
                MidiBuffer midi;
                for (int i = 0; i < 12; ++i)
                {
                    if (stopHalfWay && i >= 6) break;
                    const int on = (int) (0.3 * sr) + i * step, off = on + step - 64;
                    if (on >= at && on < at + 256)   midi.addEvent (MidiMessage::noteOn (1, notes[i], (uint8) 100), on - at);
                    if (off >= at && off < at + 256) midi.addEvent (MidiMessage::noteOff (1, notes[i]), off - at);
                }
                h.process (voice.data() + at, nullptr, midi, outL.data() + at, outR.data() + at, jmin (256, len - at), s);
                if (soundingAt != nullptr) soundingAt->push_back (h.voicesSounding());
            }
            for (size_t i = 0; i < outL.size(); ++i) outL[i] = 0.5f * (outL[i] + outR[i]);
            return outL;
        };
        Harmony::Settings s = only; s.mode = Harmony::oneAbove; s.gatherArpeggios = true;
        // 1.2 s in, C E G has gone round: the copy is on G4 though only one key is down
        const auto out = arpeggio (s, false);
        const double overC = pitchOf (out, (int) (1.25 * sr), 8192, sr);
        std::printf ("     arpeggio gathered: sung E4 over C E G a note at a time, one above: %.1f Hz (G4 is %.1f)\n", overC, hzOf (67));
        CHECK (std::abs (centsOff (overC, hzOf (67))) < 15.0);
        // F ends the C chord: once F A C has been played the copy is on A4, not G4
        const double overF = pitchOf (out, (int) (2.3 * sr), 8192, sr);
        std::printf ("     then F A C: %.1f Hz (A4 is %.1f)\n", overF, hzOf (69));
        CHECK (std::abs (centsOff (overF, hzOf (69))) < 15.0);
        /* The F alone (1.5 s to 1.7 s): of C E G, the C is kept with it -- a fifth above -- and E and G go.
           Sung E4, one above is then that C5; without it, the F an octave and more up. */
        const double atF = pitchOf (out, (int) (1.6 * sr), 4096, sr);
        std::printf ("     on the F alone: %.1f Hz (C5 is %.1f, F5 %.1f)\n", atF, hzOf (72), hzOf (77));
        CHECK (std::abs (centsOff (atF, hzOf (72))) < 30.0);
        // Not gathered, the copy follows the one key down: it is not steady on G4
        Harmony::Settings plain = s; plain.gatherArpeggios = false;
        const auto loose = arpeggio (plain, false);
        int onG = 0, looked = 0;
        for (double at = 0.5; at < 1.4; at += 0.05, ++looked)
            if (std::abs (centsOff (pitchOf (loose, (int) (at * sr), 4096, sr), hzOf (67))) < 30.0) ++onG;
        int gatheredOnG = 0;
        for (double at = 1.0; at < 1.4; at += 0.05)
            if (std::abs (centsOff (pitchOf (out, (int) (at * sr), 4096, sr), hzOf (67))) < 30.0) ++gatheredOnG;
        std::printf ("     on G4: %d of %d looks without it; %d of 8 with it, once the chord is known\n", onG, looked, gatheredOnG);
        CHECK (onG < looked);
        CHECK (gatheredOnG == 8);
        // The playing stops after 1.5 s: the chord is let go two seconds later
        std::vector<int> sounding;
        arpeggio (s, true, &sounding);
        auto at = [&] (double sec) { return sounding[(size_t) jmin ((int) sounding.size() - 1, (int) (sec * sr / 256))]; };
        std::printf ("     after the last note: %d copy at 2.5 s, %d at 4.2 s\n", at (2.5), at (4.2));
        CHECK (at (2.5) == 1);
        CHECK (at (4.2) == 0);
    }

    // Harmony notes from the chord held: the voice on A3 with C major held
    {
        const auto voice = sing (hzOf (64), n, sr);        // singing E4
        Harmony::Settings s = only; s.mode = Harmony::oneAbove;
        const auto out = harmonise (voice, { 48, 52, 55 }, 0, n, s, sr);   // C major, low: the copy is G4, the chord note above E
        const double got = pitchOf (out, n / 2, 8192, sr);
        std::printf ("     sung E4 over C major, one above: %.1f Hz (G4 is %.1f)\n", got, hzOf (67));
        CHECK (std::abs (centsOff (got, hzOf (67))) < 15.0);
        s.mode = Harmony::oneBelow;
        const double below = pitchOf (harmonise (voice, { 48, 52, 55 }, 0, n, s, sr), n / 2, 8192, sr);
        std::printf ("     one below: %.1f Hz (C4 is %.1f)\n", below, hzOf (60));
        CHECK (std::abs (centsOff (below, hzOf (60))) < 15.0);
    }

    // Silence and noise: nothing made up, nothing blows up
    {
        std::vector<float> quiet ((size_t) n, 0.0f), hiss ((size_t) n);
        Random r (3); for (auto& v : hiss) v = 0.1f * (r.nextFloat() * 2 - 1);
        const auto a = harmonise (quiet, { 60, 64 }, 0, n, only, sr);
        const auto b = harmonise (hiss, { 60, 64 }, 0, n, only, sr);
        float pa = 0, pb = 0; bool finite = true;
        for (int i = 0; i < n; ++i) { pa = jmax (pa, std::abs (a[(size_t) i])); pb = jmax (pb, std::abs (b[(size_t) i])); finite = finite && std::isfinite (b[(size_t) i]); }
        std::printf ("     silence in: peak %.6f out; noise at -26 dB in: peak %.3f out\n", pa, pb);
        CHECK (pa < 1e-6f && finite && pb < 0.5f);
    }

    // The words: an "s" after a sung note is in the copies too, quieter and only its hiss; noise long after a word is not
    {
        auto voice = sing (220.0, n, sr);
        Random r (5);
        const int sAt = (int) (0.6 * sr), sLen = (int) (0.12 * sr), lateAt = (int) (1.4 * sr);
        for (int i = sAt; i < n; ++i) voice[(size_t) i] = 0.0f;
        for (int i = 0; i < sLen; ++i) { voice[(size_t) (sAt + i)] = 0.1f * (r.nextFloat() * 2 - 1); voice[(size_t) (lateAt + i)] = 0.1f * (r.nextFloat() * 2 - 1); }
        const auto out = harmonise (voice, { 60, 64 }, 0, n, only, sr);
        const int lat = (int) (0.045 * sr);
        const double in1 = rmsDb (voice, sAt + sLen / 4, sLen / 2), s1 = rmsDb (out, sAt + lat + sLen / 4, sLen / 2), s2 = rmsDb (out, lateAt + lat + sLen / 4, sLen / 2);
        std::printf ("     an s after a sung note: %.1f dB in the voice, %.1f dB in the copies; the same hiss 0.7 s after the word: %.1f dB\n", in1, s1, s2);
        CHECK (s1 > in1 - 20.0 && s1 < in1 - 2.0 && s2 < -80.0);
    }

    // The vocoder: the voice's shape on the keys held, nothing without keys
    {
        const auto voice = sing (150.0, n, sr);
        Vocoder v; v.prepare (sr);
        Vocoder::Settings s;
        std::vector<float> outL (voice.size()), outR (voice.size());
        for (int at = 0; at < n; at += 256)
        {
            MidiBuffer midi;
            if (at == 256 * 40) midi.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0);
            if (at == 256 * 300) midi.addEvent (MidiMessage::noteOff (1, 57), 0);
            v.process (voice.data() + at, nullptr, midi, outL.data() + at, outR.data() + at, jmin (256, n - at), s);
        }
        std::vector<float> mono (voice.size());
        for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (outL[i] + outR[i]);
        const double before = rmsDb (mono, 256 * 10, 4096), during = rmsDb (mono, 256 * 150, 8192), after = rmsDb (mono, 256 * 320, 8192);
        const double got = pitchOf (mono, 256 * 150, 8192, sr), voiceDb = rmsDb (voice, 256 * 150, 8192);
        std::printf ("     vocoder: %.1f dB before the key, %.1f dB with it (voice %.1f dB), %.1f dB after; heard %.1f Hz on A3 (%.1f)\n",
                     before, during, voiceDb, after, got, hzOf (57));
        CHECK (std::abs (centsOff (got, hzOf (57))) < 15.0);
        CHECK (during > voiceDb - 4.0 && during < voiceDb + 4.0);      // as loud as the voice it came from
        CHECK (before < during - 20.0 && after < during - 20.0);     // only the voice's hiss without keys
        // Its sounds: each as loud as the voice, on the note, and not the same as Bright
        {
            auto run = [&] (int sound)
            {
                Vocoder w; w.prepare (sr);
                Vocoder::Settings ws; ws.sound = sound;
                std::vector<float> l (voice.size()), r (voice.size());
                for (int at = 0; at < n; at += 256)
                {
                    MidiBuffer midi;
                    if (at == 256 * 40) midi.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0);
                    w.process (voice.data() + at, nullptr, midi, l.data() + at, r.data() + at, jmin (256, n - at), ws);
                }
                return l;
            };
            const auto brightOut = run (Vocoder::bright);
            for (int k = 1; k < Vocoder::numSounds; ++k)
            {
                const auto out = run (k);
                const double db = rmsDb (out, 256 * 150, 8192), hz = pitchOf (out, 256 * 150, 8192, sr);
                double diff = 0.0, ref = 0.0;
                for (int i = 256 * 150; i < 256 * 150 + 8192; ++i) { diff += square (out[(size_t) i] - brightOut[(size_t) i]); ref += square (brightOut[(size_t) i]); }
                std::printf ("     vocoder sound %s: %.1f dB (voice %.1f), heard %.1f Hz, %.0f%% apart from Bright\n", Vocoder::soundNames[k], db, voiceDb, hz, 100.0 * std::sqrt (diff / ref));
                CHECK (db > voiceDb - 7.0 && db < voiceDb + 5.0);
                CHECK (std::sqrt (diff / ref) > 0.2);
                CHECK (std::abs (centsOff (hz, hzOf (57))) < 25.0);
            }
            // Funk lead: one note, the last key pressed; it slides there, and the pitch wheel bends it
            {
                Vocoder w; w.prepare (sr);
                Vocoder::Settings ws; ws.sound = Vocoder::funkLead;
                std::vector<float> l (voice.size()), r (voice.size());
                for (int at = 0; at < n; at += 256)
                {
                    MidiBuffer midi;
                    if (at == 256 * 40)  midi.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0);
                    if (at == 256 * 120) midi.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 0);          // a second key, the first still held
                    if (at == 256 * 200) midi.addEvent (MidiMessage::pitchWheel (1, 16383), 0);               // the wheel all the way up: two semitones
                    if (at == 256 * 280) { midi.addEvent (MidiMessage::pitchWheel (1, 8192), 0); midi.addEvent (MidiMessage::noteOff (1, 64), 0); }
                    w.process (voice.data() + at, nullptr, midi, l.data() + at, r.data() + at, jmin (256, n - at), ws);
                }
                const double first = pitchOf (l, 256 * 80, 8192, sr), second = pitchOf (l, 256 * 160, 8192, sr),
                             bent = pitchOf (l, 256 * 240, 8192, sr), back = pitchOf (l, 256 * 320, 8192, sr);
                const double mid = pitchOf (l, 256 * 120 + 600, 2048, sr);
                std::printf ("     funk lead: A3 alone %.1f Hz (220.0); E4 pressed over it %.1f (329.6), %.1f on the way; wheel up %.1f (370.0); E4 let go %.1f (220.0)\n",
                             first, second, mid, bent, back);
                CHECK (std::abs (centsOff (first, hzOf (57))) < 20.0 && std::abs (centsOff (second, hzOf (64))) < 20.0);
                CHECK (std::abs (centsOff (bent, hzOf (66))) < 25.0 && std::abs (centsOff (back, hzOf (57))) < 20.0);
                CHECK (mid > 225.0 && mid < 325.0);          // sliding, not there at once
            }
        }
        // And silent with no voice at all
        Vocoder q; q.prepare (sr);
        std::vector<float> z (4096, 0.0f), ql (4096), qr (4096);
        for (int at = 0; at < 4096; at += 256)
        {
            MidiBuffer midi; if (at == 0) midi.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            q.process (z.data() + at, nullptr, midi, ql.data() + at, qr.data() + at, 256, s);
        }
        float peak = 0; for (int i = 2048; i < 4096; ++i) peak = jmax (peak, std::abs (ql[(size_t) i]));
        std::printf ("     vocoder with a key and no voice: peak %.6f\n", peak);
        CHECK (peak < 0.003f);
    }

    // In the engine: a microphone input with the Vocoder, hearing the first input's keys
    {
        const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigVoiceFxTest-" + String (Time::currentTimeMillis()));
        scratch.createDirectory();
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
        PropertiesFile::Options opts;
        opts.applicationName = "StageRigVoiceFxTest";
        opts.filenameSuffix = "settings";
        PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
        PluginHost host (settings);
        Engine engine (host, settings, /*startAudioDevice*/ false);
        auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
        const int mic = engine.addInput ("Vocal mic", InputDef::Kind::audio);
        engine.setInputAudioChannels (mic, 0, -1);
        String error;
        CHECK (engine.addEffect (mic, 0, -1, BuiltInEffectsFormat::describe ("stagerig:vocoder"), error));
        settle();
        const auto keyboard = engine.getSetup().inputs[0].name;
        CHECK (! engine.getSetup().inputs[0].isAudio());
        const double esr = engine.getSampleRate() > 0 ? engine.getSampleRate() : 48000.0;
        const auto voice = sing (150.0, (int) esr * 6, esr);
        int at = 0;
        std::vector<float> got;
        auto play = [&] (int blocks)
        {
            AudioBuffer<float> outBuf (2, kBlock);
            for (int b = 0; b < blocks && at + kBlock <= (int) voice.size(); ++b, at += kBlock)
            {
                const float* inp[1] = { voice.data() + at };
                outBuf.clear();
                engine.renderBlockForTesting (inp, 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                for (int i = 0; i < kBlock; ++i) got.push_back (0.5f * (outBuf.getSample (0, i) + outBuf.getSample (1, i)));
            }
        };
        // Not hearing the keyboard yet: a key does nothing
        engine.injectMidi (0, MidiMessage::noteOn (1, 57, (uint8) 100));
        play (20);
        const double deaf = rmsDb (got, (int) got.size() - 8 * kBlock, 8 * kBlock);
        engine.injectMidi (0, MidiMessage::noteOff (1, 57));
        engine.setInputNotesFrom (mic, keyboard);
        CHECK (engine.getSetup().inputs[(size_t) mic].notesFromName == keyboard);
        play (4);
        engine.injectMidi (0, MidiMessage::noteOn (1, 57, (uint8) 100));
        play (30);
        const double hearing = rmsDb (got, (int) got.size() - 16 * kBlock, 16 * kBlock);
        const double pitch = pitchOf (got, (int) got.size() - 16 * kBlock - 1000, 8192, esr);
        std::printf ("     in the engine: %.1f dB before it hears the keyboard, %.1f dB after, at %.1f Hz (A3 %.1f)\n", deaf, hearing, pitch, hzOf (57));
        CHECK (deaf < hearing - 20.0);
        CHECK (std::abs (centsOff (pitch, hzOf (57))) < 15.0);
        // Renamed, it is still heard; kept in the setup's file
        engine.setInputName (0, "Upper keys");
        CHECK (engine.getSetup().inputs[(size_t) mic].notesFromName == "Upper keys");
        CHECK (InputDef::fromVar (engine.getSetup().inputs[(size_t) mic].toVar()).notesFromName == "Upper keys");
        play (10);
        CHECK (rmsDb (got, (int) got.size() - 8 * kBlock, 8 * kBlock) > hearing - 3.0);
        engine.injectMidi (0, MidiMessage::noteOff (1, 57));
        play (20);
        const double after = rmsDb (got, (int) got.size() - 8 * kBlock, 8 * kBlock);
        std::printf ("     key let go: %.1f dB\n", after);
        CHECK (after < hearing - 20.0);

        /* Notes sent to the microphone -- as a part of a backing track's MIDI
           file pointed at it is -- are heard too, with nothing followed. */
        {
            engine.setInputNotesFrom (mic, {});
            const int kp = engine.getSetup().inputs[0].currentProgram;
            CHECK (engine.addInputSlot (0, kp, mic));
            const auto& sent = engine.getSetup().inputs[0].programs[(size_t) kp].slots.back();
            std::printf ("     a sound that plays the microphone is called: %s\n", sent.displayName().toRawUTF8());
            CHECK (sent.isInput() && sent.displayName() == "Vocal mic: Harmony and Vocoder");
            settle();
            play (4);
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            play (30);
            const double sentDb = rmsDb (got, (int) got.size() - 16 * kBlock, 16 * kBlock);
            const double sentHz = pitchOf (got, (int) got.size() - 16 * kBlock - 1000, 8192, esr);
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            play (20);
            const double sentAfter = rmsDb (got, (int) got.size() - 8 * kBlock, 8 * kBlock);
            std::printf ("     notes sent to the microphone: %.1f dB at %.1f Hz (C4 %.1f), %.1f dB once let go\n", sentDb, sentHz, hzOf (60), sentAfter);
            CHECK (sentDb > after + 20.0);
            CHECK (std::abs (centsOff (sentHz, hzOf (60))) < 15.0);
            CHECK (sentAfter < sentDb - 20.0);
            engine.removeSlot (0, kp, (int) engine.getSetup().inputs[0].programs[(size_t) kp].slots.size() - 1);
            settle();
        }

        /* Following a guitar: a second audio input, on the interface's other
           channel, strums A minor; the microphone follows it and the vocoder
           sounds A, C and E with no key touched. */
        const int gtrIn = engine.addInput ("Guitar", InputDef::Kind::audio);
        engine.setInputAudioChannels (gtrIn, 1, -1);
        settle();
        CHECK (engine.chordHeard (gtrIn).isEmpty());                  // nobody follows it yet: it is not listened to
        engine.setInputNotesFrom (mic, "Guitar");
        CHECK (InputDef::fromVar (engine.getSetup().inputs[(size_t) mic].toVar()).notesFromName == "Guitar");
        const int gn = (int) (esr * 4.0);
        const auto strummed = guitarfx::play ({ { 0.3, { 45, 52, 57, 60, 64 } } }, 3.0, gn, esr);
        const auto sung = sing (150.0, gn, esr);
        std::vector<float> mix;
        String chordAt2;
        {
            AudioBuffer<float> outBuf (2, kBlock);
            for (int a = 0; a + kBlock <= gn; a += kBlock)
            {
                const float* inp[2] = { sung.data() + a, strummed.data() + a };
                outBuf.clear();
                engine.renderBlockForTesting (inp, 2, outBuf.getArrayOfWritePointers(), 2, kBlock);
                // The guitar is heard too, on its own input: the vocoder is what is left when it is taken away
                for (int i = 0; i < kBlock; ++i) mix.push_back (0.5f * (outBuf.getSample (0, i) + outBuf.getSample (1, i)) - strummed[(size_t) (a + i)]);
                if (a <= (int) (esr * 2.0) && a + kBlock > (int) (esr * 2.0)) chordAt2 = engine.chordHeard (gtrIn);
            }
        }
        const int from = (int) (esr * 1.5), len = 16384;
        auto partial = [&] (double hz)
        {
            double re = 0, im = 0;
            for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / len), ph = MathConstants<double>::twoPi * hz * i / esr;
                                            re += w * mix[(size_t) (from + i)] * std::cos (ph); im += w * mix[(size_t) (from + i)] * std::sin (ph); }
            return 20.0 * std::log10 (std::sqrt (re * re + im * im) / len + 1e-12);
        };
        const double a4 = partial (hzOf (69)), c5 = partial (hzOf (72)), e5 = partial (hzOf (76)), off = jmax (partial (hzOf (70)), partial (hzOf (74)), partial (hzOf (77)));
        std::printf ("     following a guitar: heard %s; the vocoder's A4 %.0f, C5 %.0f, E5 %.0f dB, notes not in the chord %.0f dB; before the strum %.1f dB\n",
                     chordAt2.toRawUTF8(), a4, c5, e5, off, rmsDb (mix, 0, (int) (esr * 0.25)));
        CHECK (chordAt2 == "Am");
        CHECK (jmin (a4, c5, e5) > off + 12.0);
        CHECK (rmsDb (mix, 0, (int) (esr * 0.25)) < rmsDb (mix, from, len) - 20.0);       // no chord yet: the vocoder silent
        // The guitar quiet: the chord let go, the vocoder silent again
        CHECK (engine.chordHeard (gtrIn).isEmpty());
        // The end of what was played: whole blocks, so short of gn unless the rate divides evenly (44.1 kHz does not)
        CHECK (rmsDb (mix, (int) mix.size() - 4 * kBlock, 4 * kBlock) < rmsDb (mix, from, len) - 15.0);        // fading: it was let go a moment before the end
        // The guitar's input taken away: the microphone follows nothing, and nothing is left hanging
        engine.removeInput (gtrIn);
        play (4);
        CHECK (rmsDb (got, (int) got.size() - 2 * kBlock, 2 * kBlock) < hearing - 20.0);
    }

    // The format: described, made, and its settings kept
    {
        BuiltInEffectsFormat f;
        const auto d = BuiltInEffectsFormat::describe ("stagerig:harmony");
        CHECK (d.name == "Harmony" && BuiltInEffectsFormat::isBuiltIn (d) && d.fileOrIdentifier == "stagerig:harmony");
        CHECK (BuiltInEffectsFormat::describe ("Vocoder").fileOrIdentifier == "stagerig:vocoder");
        CHECK (BuiltInEffectsFormat::describe ("nothing").name.isEmpty());
        String error;
        auto p = BuiltInEffectsFormat::createInstance (d, sr, 256, error);
        CHECK (p != nullptr && error.isEmpty());
        if (p != nullptr)
        {
            auto params = p->getParameters();
            CHECK (params.size() == 8);
            params[0]->setValueNotifyingHost (1.0f);       // the last harmony mode
            params[1]->setValueNotifyingHost (0.25f);
            MemoryBlock state; p->getStateInformation (state);
            auto q = BuiltInEffectsFormat::createInstance (d, sr, 256, error);
            q->setStateInformation (state.getData(), (int) state.getSize());
            CHECK (std::abs (q->getParameters()[0]->getValue() - 1.0f) < 1e-4f && std::abs (q->getParameters()[1]->getValue() - 0.25f) < 1e-3f);
            // As a plugin, in blocks, with the keys as MIDI
            p->prepareToPlay (sr, 256);
            params[0]->setValueNotifyingHost (0.0f);
            const auto voice = sing (220.0, n, sr);
            AudioBuffer<float> buf (2, 256);
            std::vector<float> out ((size_t) n);
            for (int at = 0; at + 256 <= n; at += 256)
            {
                for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, voice.data() + at, 256);
                MidiBuffer midi; if (at == 0) midi.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 0);
                p->processBlock (buf, midi);
                CHECK (midi.isEmpty() || at > 0);
                for (int i = 0; i < 256; ++i) out[(size_t) (at + i)] = 0.5f * (buf.getSample (0, i) + buf.getSample (1, i));
            }
            CHECK (p->getLatencySamples() == 0);       // the voice is not held back: only the copies come late
            float peak = 0; for (auto v : out) peak = jmax (peak, std::abs (v));
            std::printf ("     as a plugin: peak %.3f\n", peak);
            CHECK (peak > 0.1f && peak < 1.0f);
        }
        auto vd = BuiltInEffectsFormat::describe ("stagerig:vocoder");
        auto v = BuiltInEffectsFormat::createInstance (vd, sr, 256, error);
        CHECK (v != nullptr && v->getParameters().size() == 6 && v->acceptsMidi());
        if (auto* sound = dynamic_cast<AudioParameterChoice*> (v->getParameters().getLast())) CHECK (sound->choices.size() == Vocoder::numSounds);
        OwnedArray<PluginDescription> found;
        f.findAllTypesForFile (found, "stagerig:vocoder");
        CHECK (found.size() == 1 && found[0]->name == "Vocoder");
    }
}

/** STAGERIG_TEST_EFFECTS_FILE=<a .stagerig-effects>: the set on a microphone
    input, as Add effect > Ready effects puts it there. Lists what each plugin
    stands at and the panel's knobs. With STAGERIG_TEST_EFFECTS_IN=<voice.wav>
    and STAGERIG_TEST_EFFECTS_OUT=<out.wav> the recording goes through it (its
    first channel; the wav's rate is taken to be the engine's). STAGERIG_TEST_EFFECTS_KNOBS
    ="Gate=0.8,Air=1" turns panel knobs first. */
static int effectsOnFile (const File& fxFile)
{
    const File scratch = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigEffectsFileTest-" + String (Time::currentTimeMillis()));
    scratch.createDirectory();
    struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { scratch };
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigEffectsFileTest";
    opts.filenameSuffix = "settings";
    PropertiesFile settings (scratch.getChildFile ("test.settings"), opts);
    PluginHost host (settings);
    if (auto xml = parseXML (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* kp = v->getChildByName ("KNOWNPLUGINS")) host.getKnownPlugins().recreateFromXml (*kp);
    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
    const int mic = engine.addInput ("Vocal mic", InputDef::Kind::audio);
    engine.setInputAudioChannels (mic, 0, -1);
    String name, error;
    std::vector<EffectDef> effects;
    std::vector<MappingDef> maps;
    std::vector<PanelKnob> panel;
    StringArray left;
    if (! EffectChains::read (fxFile, scratch, host, name, effects, maps, left, error, nullptr, nullptr, &panel))
    { std::printf ("cannot read: %s\n", error.toRawUTF8()); return 1; }
    for (const auto& l : left) std::printf ("left out: %s\n", l.toRawUTF8());
    const int added = engine.addEffects (mic, 0, -1, effects, maps, panel);
    settle();
    std::printf ("%s: %d of %d effects added, %d knobs\n", name.toRawUTF8(), added, (int) effects.size(), (int) engine.getPanel (mic, 0, -1).size());
    if (const char* k = std::getenv ("STAGERIG_TEST_EFFECTS_KNOBS"); k != nullptr && *k != 0)
    {
        const auto now = engine.getPanel (mic, 0, -1);
        for (const auto& kv : StringArray::fromTokens (String (k), ",", {}))
            for (int i = 0; i < (int) now.size(); ++i)
                if (now[(size_t) i].name == kv.upToFirstOccurrenceOf ("=", false, false).trim())
                    engine.setPanelKnob (mic, 0, -1, i, kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        settle();
    }
    int rc = added == (int) effects.size() && left.isEmpty() ? 0 : 1;
    for (int e = 0; e < added; ++e)
        if (auto* p = engine.getPlugin (mic, 0, -1, e))
        {
            std::printf ("  %d %s%s\n", e, p->getName().toRawUTF8(), p->isAlive() ? "" : "  (NOT RUNNING)");
            if (! p->isAlive()) rc = 1;
            for (const auto& pi : p->getParameters())
            {
                float v = 0.0f;
                p->fetchParameterValue (pi.index, v);
                std::printf ("      %-28s %.4f  %s\n", pi.name.toRawUTF8(), v, p->parameterText (pi.index, v).toRawUTF8());
            }
        }
    for (const auto& k : engine.getPanel (mic, 0, -1))
    {
        std::printf ("  knob %-12s %.2f ->", k.name.toRawUTF8(), k.value);
        for (const auto& t : k.targets) std::printf (" [%d %s %.3f..%.3f]", t.effect, t.paramName.toRawUTF8(), t.minValue, t.maxValue);
        std::printf ("\n");
    }
    const char* in = std::getenv ("STAGERIG_TEST_EFFECTS_IN");
    const char* out = std::getenv ("STAGERIG_TEST_EFFECTS_OUT");
    if (in == nullptr || *in == 0 || out == nullptr || *out == 0) return rc;
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (File (String (in))));
    if (r == nullptr) { std::printf ("cannot read %s\n", in); return 1; }
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 120));
    AudioBuffer<float> buf ((int) r->numChannels, n + kBlock);
    buf.clear();
    r->read (&buf, 0, n, 0, true, true);
    AudioBuffer<float> got (2, n), blockOut (2, kBlock);
    for (int at = 0; at + kBlock <= n; at += kBlock)
    {
        const float* inp[1] = { buf.getReadPointer (0, at) };
        blockOut.clear();
        engine.renderBlockForTesting (inp, 1, blockOut.getArrayOfWritePointers(), 2, kBlock);
        for (int c = 0; c < 2; ++c) got.copyFrom (c, at, blockOut, c, 0, kBlock);
    }
    WavAudioFormat wf;
    File of { String (out) };
    of.deleteFile();
    std::unique_ptr<OutputStream> os (of.createOutputStream().release());
    std::unique_ptr<AudioFormatWriter> w (os != nullptr ? wf.createWriterFor (os.get(), engine.getSampleRate(), 2, 24, {}, 0) : nullptr);
    if (w == nullptr) return 1;
    os.release();
    w->writeFromAudioSampleBuffer (got, 0, n);
    std::printf ("engine rate %.0f, recording's %.0f\n", engine.getSampleRate(), r->sampleRate);
    return rc;
}

/* Sidechain: a compressor on one input (a steady tone, "pads") listening to
   another input ("kick") ducks the pads only while the kick sounds, and not at
   all with no sidechain chosen. With ZamCompX2 (a VST3 with a sidechain input,
   in the helper process like every plugin); skipped when it is not installed.
   Removing an input before the kick keeps the sidechain on the kick. */
static void testSidechain (PluginHost& host, PropertiesFile& settings)
{
    std::printf ("--- sidechain\n");
    File bundle;
    for (const auto& dir : { File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3"), File ("/usr/lib/vst3"), File ("/usr/local/lib/vst3") })
        if (dir.getChildFile ("ZamCompX2.vst3").exists()) { bundle = dir.getChildFile ("ZamCompX2.vst3"); break; }
    AudioPluginFormat* vst3 = nullptr;
    for (auto* f : host.getFormatManager().getFormats()) if (f->getName() == "VST3") vst3 = f;
    if (vst3 == nullptr || ! bundle.exists()) { std::printf ("     SKIP: ZamCompX2.vst3 is not installed\n"); return; }
    OwnedArray<PluginDescription> found;
    host.getKnownPlugins().scanAndAddFile (bundle.getFullPathName(), true, found, *vst3);
    if (found.isEmpty()) { std::printf ("     SKIP: ZamCompX2.vst3 did not scan\n"); return; }

    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
    const int spare = engine.addInput ("Spare", InputDef::Kind::audio);
    const int pads = engine.addInput ("Pads", InputDef::Kind::audio);
    const int kick = engine.addInput ("Kick", InputDef::Kind::audio);
    engine.setInputAudioChannels (spare, 2, -1);
    engine.setInputAudioChannels (pads, 0, -1);
    engine.setInputAudioChannels (kick, 1, -1);
    const int side = engine.addOutput ("Side", 2, 3);
    engine.setInputOutput (kick, side);                 // the kick is heard elsewhere: output 1-2 is the pads alone
    engine.setInputOutput (spare, side);
    String error;
    CHECK (engine.addEffect (pads, 0, -1, *found[0], error));
    settle();
    auto* comp = engine.getPlugin (pads, 0, -1, 0);
    CHECK (comp != nullptr && comp->isAlive());
    if (comp == nullptr || ! comp->isAlive()) return;
    CHECK (engine.effectHasSidechain (pads, 0, -1, 0));
    for (const auto& p : comp->getParameters())
    {
        const auto n = p.name.toLowerCase();
        float v = -1.0f;
        if (n.contains ("sidechain") || n.contains ("side chain")) v = 1.0f;
        else if (n.contains ("threshold")) v = 0.0f;
        else if (n.contains ("ratio"))     v = 1.0f;
        else if (n.contains ("attack"))    v = 0.0f;
        else if (n.contains ("makeup"))    v = 0.0f;
        else if (n.contains ("knee"))      v = 0.0f;
        if (v >= 0.0f) comp->setParameterValue (p.index, v, 2000);
        std::printf ("     %s%s\n", p.name.toRawUTF8(), v >= 0.0f ? "  (set)" : "");
    }

    const double sr = engine.getSampleRate();
    double phase = 0.0;
    auto level = [&] (float kickAmp)
    {
        AudioBuffer<float> in (3, kBlock), out (4, kBlock);
        double sum = 0.0; int count = 0;
        const int blocks = (int) (sr * 1.0) / kBlock;
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < kBlock; ++i)
            {
                const float tone = (float) std::sin (phase);
                in.setSample (0, i, 0.25f * tone);
                in.setSample (1, i, kickAmp * (float) std::sin (phase * 0.25));
                in.setSample (2, i, 0.0f);
                phase += 2.0 * MathConstants<double>::pi * 440.0 / sr;
            }
            out.clear();
            const float* inp[3] = { in.getReadPointer (0), in.getReadPointer (1), in.getReadPointer (2) };
            engine.renderBlockForTesting (inp, 3, out.getArrayOfWritePointers(), 4, kBlock);
            if (b >= blocks / 2)                              // after the compressor has settled
                for (int i = 0; i < kBlock; ++i) { sum += out.getSample (0, i) * out.getSample (0, i); ++count; }
        }
        return std::sqrt (sum / jmax (1, count));
    };

    const double plain = level (0.9f);                       // no sidechain chosen: the kick changes nothing
    engine.setEffectSidechain (pads, 0, -1, 0, kick);
    const double ducked = level (0.9f);
    const double quietKick = level (0.0f);
    std::printf ("     pads alone %.4f, ducked by the kick %.4f, kick silent %.4f\n", plain, ducked, quietKick);
    CHECK (plain > 0.01);
    CHECK (ducked < plain * 0.6);                            // the kick through the sidechain pushes the pads down
    CHECK (quietKick > plain * 0.8);                         // and lets them back up when it stops
    CHECK (engine.getSetup().inputs[(size_t) pads].programs[0].effects[0].sidechain == kick);
    {
        const auto again = EffectDef::fromVar (engine.getSetup().inputs[(size_t) pads].programs[0].effects[0].toVar());
        CHECK (again.sidechain == kick);
    }

    // For a look at it in the window: STAGERIG_TEST_SIDECHAIN_SETUP=<file> keeps the setup there.
    if (const char* keep = std::getenv ("STAGERIG_TEST_SIDECHAIN_SETUP"); keep != nullptr && *keep != 0)
        File (String (keep)).replaceWithText (engine.getSetup().toText());

    /* An input before this one is heard in the same block, one after it from the block before --
       whatever plays side by side. From silence, which block of the kick is the first to push the pads down? */
    engine.setInputAudioChannels (spare, 1, -1);
    auto duckedFrom = [&] (int source)
    {
        engine.setEffectSidechain (pads, 0, -1, 0, source);
        level (0.0f);
        const double open = level (0.0f);
        AudioBuffer<float> in (3, kBlock), out (4, kBlock);
        for (int b = 0; b < 6; ++b)
        {
            double sum = 0.0;
            for (int i = 0; i < kBlock; ++i)
            {
                in.setSample (0, i, 0.25f * (float) std::sin (phase));
                in.setSample (1, i, 0.9f);
                in.setSample (2, i, 0.0f);
                phase += 2.0 * MathConstants<double>::pi * 440.0 / sr;
            }
            out.clear();
            const float* inp[3] = { in.getReadPointer (0), in.getReadPointer (1), in.getReadPointer (2) };
            engine.renderBlockForTesting (inp, 3, out.getArrayOfWritePointers(), 4, kBlock);
            for (int i = 0; i < kBlock; ++i) sum += out.getSample (0, i) * out.getSample (0, i);
            if (std::sqrt (sum / kBlock) < open * 0.85) return b;
        }
        return -1;
    };
    const int afterIt = duckedFrom (kick), beforeIt = duckedFrom (spare);
    std::printf ("     the kick is heard in its own block +%d when it is a later input, +%d when an earlier one\n", afterIt, beforeIt);
    CHECK (beforeIt >= 0 && afterIt == beforeIt + 1);
    engine.setEffectSidechain (pads, 0, -1, 0, kick);

    engine.removeInput (spare);
    CHECK (engine.getSetup().inputs[(size_t) pads - 1].programs[0].effects[0].sidechain == kick - 1);
    const double afterRemove = level (0.9f);
    CHECK (afterRemove < plain * 0.6);                       // still the kick, under its new number
    engine.removeInput (kick - 1);
    CHECK (engine.getSetup().inputs[(size_t) pads - 1].programs[0].effects[0].sidechain == EffectDef::sidechainNone);
}

/* Many effects at once. Eight audio inputs, each through an effect of its own
   (the input's) and two in its sound, and the output with one: 25 effects of
   0.6 ms each, 15 ms of work one after another, in a block of 11.6. Side by side
   they are four deep. The sound is worked out here as well, to the last digit.
   Then one effect sticks, and no other effect is late for it. */
static void testEffectsSideBySide (PluginHost& host, PropertiesFile& settings)
{
    std::printf ("--- effects side by side\n");
    perf::ClapPluginFormat clapFmt;
    OwnedArray<PluginDescription> found;
    clapFmt.findAllTypesForFile (found, STAGERIG_TEST_SLOW_EFFECT);
    CHECK (found.size() == 1);
    if (found.size() != 1) return;
    const auto& slow = *found[0];

    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
    constexpr int count = 8, stuck = 4;
    String error;
    std::vector<int> ins;
    for (int i = 0; i < count; ++i)
    {
        ins.push_back (engine.addInput ("In " + String (i + 1), InputDef::Kind::audio));
        engine.setInputAudioChannels (ins.back(), i, -1);
        CHECK (engine.addEffect (Engine::inputRackAddress (ins.back()), 0, -1, slow, error));
        for (int k = 0; k < 2; ++k) CHECK (engine.addEffect (ins.back(), 0, -1, slow, error));
    }
    CHECK (engine.addEffect (Engine::outputAddress (0), 0, -1, slow, error));
    settle();

    constexpr int n = kBlock;
    const double period = n / engine.getSampleRate();
    AudioBuffer<float> in (count, n), out (2, n);
    int block = 0;
    double worst = 0.0, error2 = 0.0;
    // One block, every input at a level of its own that is new each time
    auto play = [&] (bool check)
    {
        ++block;
        float expected = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float v = 0.02f * (float) (1 + (block * (i + 3)) % 7);
            FloatVectorOperations::fill (in.getWritePointer (i), v, n);
            expected += 0.0625f * v;                         // four halvings
        }
        out.clear();
        const auto t0 = Time::getMillisecondCounterHiRes();
        engine.renderBlockForTesting (in.getArrayOfReadPointers(), count, out.getArrayOfWritePointers(), 2, n);
        const double took = Time::getMillisecondCounterHiRes() - t0;
        if (check)
        {
            worst = jmax (worst, took);
            for (const int at : { 0, n / 2, n - 1 }) for (int c = 0; c < 2; ++c) error2 = jmax (error2, (double) std::abs (out.getSample (c, at) - expected));
        }
        std::this_thread::sleep_for (std::chrono::duration<double, std::milli> (jmax (0.0, period * 1000.0 - took)));
    };
    for (int b = 0; b < 20; ++b) play (false);
    const int lateBefore = engine.getLateBlockCount();
    for (int b = 0; b < 60; ++b) play (true);
    std::printf ("     %d effects of 0.6 ms in a block of %.1f ms: worst %.1f ms, furthest from the sum %.7f, late %d\n",
                 count * 3 + 1, period * 1000.0, worst, error2, engine.getLateBlockCount() - lateBefore);
    CHECK (error2 < 1.0e-5);
    CHECK (engine.getLateBlockCount() == lateBefore);

    auto* victim = engine.getPlugin (ins[stuck], 0, -1, 0);
    CHECK (victim != nullptr);
    if (victim == nullptr) return;
    if (auto* p = engine.getPlugin (Engine::outputAddress (0), 0, -1, 0)) p->setParameterValue (0, 0.001f, 2000);      // a light one: 0.1 ms
    victim->setParameterValue (0, 1.0f, 2000);               // 100 ms a block: never in time
    for (int b = 0; b < 10; ++b) play (false);
    const int lateThen = engine.getLateBlockCount();
    for (int b = 0; b < 20; ++b) play (false);
    std::printf ("     one stuck: %d late in 20 blocks\n", engine.getLateBlockCount() - lateThen);
    int othersLate = 0;
    for (int i = 0; i < count; ++i)
        for (const int at : { Engine::inputRackAddress (ins[(size_t) i]), ins[(size_t) i] })
            for (int k = 0; k < (at < 0 ? 1 : 2); ++k)
                if (auto* p = engine.getPlugin (at, 0, -1, k); p != nullptr && i != stuck) othersLate += p->getMissedBlocks();
    CHECK (othersLate == 0);
    auto* master = engine.getPlugin (Engine::outputAddress (0), 0, -1, 0);
    CHECK (master != nullptr && master->getMissedBlocks() == 0);      // nor is the output's effect, which comes last
    CHECK (engine.getLateBlockCount() > lateThen);           // and the stuck one was
}

/* A keyboard swapped for another: its pedal sends 30 where the setup's pedal
   job is on 20. Taught once, CC 30 does the job; teaching reports the number as
   the keyboard sends it and does nothing else; the setup keeps it. */
/** The desk's own memory, with nothing playing: what a song's mix, a solo and the house switch do as channels and outputs come and go. */
static void testDeskState (PluginHost& host, PropertiesFile& settings)
{
    Engine engine (host, settings, false);
    engine.loadSetup (Setup::makeDefault());
    const auto& s = engine.getSetup();
    const int a = engine.addSong ("Own mix"), b = engine.addSong ("Plain"), c = engine.addSong ("Own mix too");
    for (int k : { a, c }) { engine.selectSong (k); engine.setSongOwnMix (k, true); }

    // A microphone added while one song's mix is up, and muted there: not muted anywhere else.
    engine.selectSong (a);
    const int mic = engine.addInput ("Guest mic");
    const int band = engine.addMixGroup ("Band");
    engine.setInputMuted (mic, true);
    engine.setMixGroupMuted (band, true);
    engine.selectSong (c);
    CHECK (! s.inputs[(size_t) mic].muted && ! s.mixGroups[(size_t) band].muted);
    engine.selectSong (b);
    CHECK (! s.inputs[(size_t) mic].muted && ! s.mixGroups[(size_t) band].muted);
    engine.selectSong (a);
    CHECK (s.inputs[(size_t) mic].muted && s.mixGroups[(size_t) band].muted);

    // Saved with that mix up and opened with no song up: the setup's own faders, and a move stays out of the song.
    const auto saved = Setup::fromVar (s.toVar());
    engine.loadSetup (saved);
    CHECK (s.mixSong == -1 && ! s.inputs[(size_t) mic].muted);
    engine.setInputLevelDb (mic, -9.0f);
    CHECK (s.songs[(size_t) a].mix.inputs[(size_t) mic].levelDb == 0.0f);
    engine.selectSong (a);
    engine.selectSong (b);
    CHECK (s.inputs[(size_t) mic].levelDb == -9.0f);

    // Solos listened to on an output that is removed are let go, not turned on the house.
    const int ears = engine.addOutput ("Ears", 2, 3);
    engine.setSoloOutput (ears);
    engine.setInputSolo (mic, true);
    CHECK (engine.anySolo());
    engine.removeOutput (ears);
    CHECK (! engine.anySolo() && s.soloOutput == -1);

    // An in-ear mix listening to the house stops when it is no longer one.
    const int mix = engine.addOutput ("Drummer", 2, 3);
    engine.setOutputMonitor (mix, true);
    engine.setOutputHearsHouse (mix, true);
    CHECK (engine.outputHearsHouse (mix));
    engine.setOutputMonitor (mix, false);
    CHECK (! engine.outputHearsHouse (mix));

    // From before the click was apart: a mix that heard Main's click with the track is set to what it heard.
    engine.setOutputMonitor (mix, true);
    engine.setMonitorLevel (mix, Engine::monitorTrack, -6.0f);
    engine.setSongCountIn (b, 4, 0);
    auto old = s.toVar();
    CHECK (Setup::fromVar (old).outputs[(size_t) mix].monitorClickDb == -60.0f);
    old.getDynamicObject()->removeProperty ("clickApart");
    CHECK (std::abs (Setup::fromVar (old).outputs[(size_t) mix].monitorClickDb + 6.0f) < 0.05f);
    std::printf ("ok   the desk keeps its place as channels, outputs and songs come and go\n");
}

/** Songs and set lists as they are worked on in the middle of a gig: the show keeps its place, and no song takes another's. */
static void testSongPlaces (PluginHost& host, PropertiesFile& settings, const File& scratch)
{
    Engine engine (host, settings, false);
    engine.loadSetup (Setup::makeDefault());
    engine.setSetupFile (scratch.getChildFile ("places.stagerig.json"));
    const auto& s = engine.getSetup();
    std::vector<int> song;
    for (int i = 0; i < 5; ++i) song.push_back (engine.addSong ("Song " + String (i)));
    const int set = engine.addSet ("Tonight"), other = engine.addSet ("Tomorrow");
    engine.setSetSongs (set, song);
    engine.setSetSongs (other, { song[4] });
    engine.selectSet (set);
    engine.selectSongInSet (2);

    // The list that is up chosen again: still on its third song.
    engine.selectSet (set);
    CHECK (s.currentSongInSet == 2);

    // The song being played taken out: Next is the one that moved up into its place, not the first.
    engine.removeFromSet (set, 2);
    CHECK (s.currentSongInSet == -1 && engine.currentSongIndex() == song[2] && engine.nextInSet() == 2);
    engine.nextSong();
    CHECK (s.currentSongInSet == 2 && engine.currentSongIndex() == song[3]);
    engine.removeFromSet (set, 2);
    engine.previousSong();
    CHECK (s.currentSongInSet == 1);

    // Deleted altogether while it is played: the same.
    engine.setSetSongs (set, song);
    engine.selectSongInSet (3);
    engine.removeSong (song[3]);                                   // songs 0 1 2 4, the last now number 3
    CHECK (s.currentSongInSet == -1 && engine.nextInSet() == 3);
    engine.nextSong();
    CHECK (engine.getSongs()[(size_t) engine.currentSongIndex()].name == "Song 4");
    CHECK (engine.nextInSet() == -1);                              // the end
    engine.nextSong();
    CHECK (s.currentSongInSet == 3);

    // Put straight at another place: the song in play stays the song in play.
    engine.placeInSet (set, 3, 0);
    CHECK (s.currentSongInSet == 0 && s.sets[(size_t) set].songs == (std::vector<int> { 3, 0, 1, 2 }));
    engine.placeInSet (set, 3, 0);
    CHECK (s.currentSongInSet == 1);
    engine.placeInSet (set, 0, 3);
    CHECK (s.currentSongInSet == 0 && s.sets[(size_t) set].songs == (std::vector<int> { 3, 0, 1, 2 }));

    // The tempo of the song that is up, changed: heard at once. Capture leaves a song that has none without.
    const int up = engine.currentSongIndex();
    engine.setSongTempo (up, 126.0);
    CHECK (s.tempoBpm == 126.0);
    engine.setSongTempo (up, 0.0);
    engine.captureSong (up, true);
    CHECK (s.songs[(size_t) up].tempoBpm == 0.0);

    // A song captured while another's backing track is up does not take that song's instruments.
    const auto mid = scratch.getChildFile ("places.mid");
    {
        MidiMessageSequence seq;
        seq.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0.0);
        seq.addEvent (MidiMessage::noteOff (1, 60), 480.0);
        MidiFile f;
        f.setTicksPerQuarterNote (480);
        f.addTrack (seq);
        FileOutputStream out (mid);
        CHECK (out.openedOk() && f.writeTo (out));
    }
    StemDef d;
    d.file = mid.getFileName();
    CHECK (d.isMidi());
    engine.addSongStem (0, d);
    engine.selectSong (0);
    const int track = s.trackInput();
    const int newer = engine.addSong ("Made from it");
    engine.captureSong (newer);
    CHECK (track >= 0 && s.songs[0].programFor (track) >= 0 && s.songs[(size_t) newer].programFor (track) == -1);
    // A copy of it has instruments of its own.
    const int twin = engine.duplicateSong (0);
    CHECK (twin >= 0 && s.songs[(size_t) twin].name == s.songs[0].name + " copy"
           && s.songs[(size_t) twin].programFor (track) >= 0 && s.songs[(size_t) twin].programFor (track) != s.songs[0].programFor (track));

    // Parts made by hand, then a click through the song: they are set out along it, in order.
    engine.selectSong (newer);
    engine.setSongTempo (newer, 120.0);
    engine.addScene (newer, "Verse");
    engine.addScene (newer, "Chorus");
    engine.setSongClick (newer, true, 4);
    CHECK (s.songs[(size_t) newer].markers[0].seconds == 0.0 && std::abs (s.songs[(size_t) newer].markers[1].seconds - 16.0) < 1e-6);
    // Deleted with its track up: nothing is left armed.
    CHECK (engine.hasTrack());
    engine.removeSong (newer);
    CHECK (! engine.hasTrack());
    std::printf ("ok   songs and set lists keep their place\n");
}

static void testControlSwaps (PluginHost& host, PropertiesFile& settings)
{
    std::printf ("--- keyboard controls swapped\n");
    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [] { MessageManager::getInstance()->runDispatchLoopUntil (80); };
    if (engine.getSetup().inputs.empty()) engine.addInput ("Upper");
    const int a = engine.addSong ("One"), b = engine.addSong ("Two"), c = engine.addSong ("Three");
    const int set = engine.addSet ("Gig");
    engine.setSetSongs (set, { a, b, c });
    engine.selectSet (set);
    engine.selectSongInSet (0); settle();
    engine.setPedalCC (Engine::Pedal::nextSong, 20);
    auto press = [&] (int cc) { engine.receiveFromKeyboard (0, MidiMessage::controllerEvent (1, cc, 127)); engine.receiveFromKeyboard (0, MidiMessage::controllerEvent (1, cc, 0)); settle(); };

    press (30);
    CHECK (engine.getCurrentSongInSet() == 0);                  // the new keyboard's pedal: nothing yet
    press (20);
    CHECK (engine.getCurrentSongInSet() == 1);                  // the old number still works
    {
        const auto uses = engine.controlUses (0);
        bool listed = false;
        for (const auto& u : uses) if (u.cc == 20 && u.jobs.joinIntoString (";").contains ("Next song")) listed = true;
        CHECK (listed);
    }

    struct Taught : Engine::Listener { int input = -1, cc = -1; void controlTaught (int i, int n) override { input = i; cc = n; } } taught;
    engine.addListener (&taught);
    engine.armControlTeach (0);
    press (30);
    CHECK (taught.input == 0 && taught.cc == 30);
    CHECK (engine.getCurrentSongInSet() == 1 && engine.getControlTeachInput() == -1);   // taught, not acted on
    engine.removeListener (&taught);

    engine.setInputControlSwaps (0, { { 30, 20 } });
    engine.setInputControlNames (0, { { 20, "Next song footswitch" } });
    press (30);
    CHECK (engine.getCurrentSongInSet() == 2);                  // CC 30 now does what 20 did
    CHECK (engine.getSetup().inputs[0].controlName (20) == "Next song footswitch" && engine.getSetup().inputs[0].controlName (7) == "CC 7");

    // Saved and read back with the setup.
    const auto back = InputDef::fromVar (engine.getSetup().inputs[0].toVar());
    CHECK (back.controlSwaps.size() == 1 && back.controlSwaps.at (30) == 20);
    CHECK (back.controlNames.size() == 1 && back.controlNames.at (20) == "Next song footswitch");
    engine.setInputControlSwaps (0, {});
    engine.selectSongInSet (0); settle();
    press (30);
    CHECK (engine.getCurrentSongInSet() == 0);                  // forgotten: heard as it is again
    engine.setPedalCC (Engine::Pedal::nextSong, 0);
}

/* OSC: songs, parts, sounds, knobs and the tempo by OSC message, what goes back
   (only what changed), a button's release ignored, and a real round trip over
   UDP on this computer. Needs no plugin. */
static void testGmSounds (PluginHost& host, PropertiesFile& settings)
{
    std::printf ("--- General MIDI sounds as ready sounds, GeneralUser GS first\n");
    // An instrument as one number: bank 0 as ever, a variation above variationBase, kits apart
    CHECK (GmSynth::instrumentCode (0, 33) == 33 && GmSynth::bankOf (33) == 0 && GmSynth::programOf (33) == 33);
    const int coupled = GmSynth::instrumentCode (8, 6);
    CHECK (coupled >= GmSynth::variationBase && GmSynth::bankOf (coupled) == 8 && GmSynth::programOf (coupled) == 6);
    CHECK (GmSynth::validCode (coupled) == coupled && GmSynth::validCode (200) == 127 && GmSynth::validCode (-5) == -1);
    CHECK (GmSynth::isKitChoice (1025) && ! GmSynth::isKitChoice (coupled) && ! GmSynth::isKitChoice (25));

    // Every instrument, variation and kit, once each, under a kind the Ready sound menu has
    const auto all = gmSounds();
    size_t variations = 0;
    for (int p = 0; p < 128; ++p) variations += gmVariations (p).size();
    CHECK (all.size() == 128 + variations + gmKitPrograms().size());
    std::set<String> names;
    for (const auto& g : all) { names.insert (g.name); CHECK (SfzSynth::categories().contains (g.kind)); }
    CHECK (names.size() == all.size());
    auto kindOf = [&] (int p) { for (const auto& g : all) if (g.program == p) return g.kind; return String(); };
    CHECK (kindOf (0) == "Pianos & Keys" && kindOf (35) == "Bass" && kindOf (47) == "Drums & Percussion" && kindOf (52) == "Voices"
           && kindOf (56) == "Brass" && kindOf (73) == "Woodwinds" && kindOf (81) == "Synths" && kindOf (1025) == "Drums & Percussion");

    /* The pack's GeneralUser GS before the distribution's soundfont, and a
       chosen one before both. STAGERIG_TEST_SOUNDFONT: a soundfont to put in
       the pack's folder of this (scratch) home for the check. */
    const auto packFile = GmSynth::packSoundfontFolders()[0].getChildFile (GmSynth::packDefault);
    if (const char* src = std::getenv ("STAGERIG_TEST_SOUNDFONT"); src != nullptr && *src != 0 && ! packFile.existsAsFile())
    {
        packFile.getParentDirectory().createDirectory();
        File (src).copyFileTo (packFile);
    }
    if (! packFile.existsAsFile()) std::printf ("     SKIP the pack's soundfont: set STAGERIG_TEST_SOUNDFONT\n");
    else
    {
        CHECK (GmSynth::findSoundfont() == packFile);
        CHECK (GmSynth::installedSoundfonts ({}).contains (packFile));
        const auto chosen = packFile.getSiblingFile ("Chosen.sf2");
        packFile.copyFileTo (chosen);
        CHECK (GmSynth::findSoundfont (chosen) == chosen);
        chosen.deleteFile();

        // GeneralUser GS's own table: 261 instruments in GS banks and its kits, named as its maker names them
        const auto presets = GmSynth::presets (packFile);
        int melodic = 0, kits = 0;
        for (const auto& pr : presets) { if (pr.bank == 128) ++kits; else if (pr.bank < 120) ++melodic; }
        const auto gu = gmSounds (packFile);
        std::printf ("     GeneralUser GS: %d presets, %d instruments, %d kits; %d sounds offered\n", (int) presets.size(), melodic, kits, (int) gu.size());
        CHECK (melodic == 261 && kits >= 12);
        CHECK ((int) gu.size() == melodic + kits);
        CHECK (gmInstrumentName (coupled, packFile) == "Coupled Harpsichord" && gmInstrumentName (0, packFile) == "Grand Piano");
        CHECK (gmKitName (26, packFile).containsIgnoreCase ("Dance") && gmKitName (25, packFile).contains ("808"));
        const auto harps = gmVariations (6, packFile);
        CHECK (std::find (harps.begin(), harps.end(), coupled) != harps.end());
        std::set<String> guNames;
        for (const auto& g : gu) guNames.insert (g.name);
        CHECK (guNames.size() == gu.size());
        // A soundfont without a readable table: the General MIDI names, and no variations
        const auto notSf = File::getSpecialLocation (File::tempDirectory).getChildFile ("not-a-soundfont.sf2");
        notSf.replaceWithText ("hello");
        CHECK (GmSynth::presets (notSf).empty() && gmInstrumentName (33, notSf) == "Fingered Bass" && gmVariations (6, notSf).empty());
        notSf.deleteFile();
    }
    if (! GmSynth::unavailableReason().isEmpty()) { std::printf ("     SKIP playing: %s\n", GmSynth::unavailableReason().toRawUTF8()); return; }
    std::printf ("     soundfont: %s\n", GmSynth::findSoundfont().getFileName().toRawUTF8());

    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [&engine] { pump (30); for (const auto t0 = Time::getMillisecondCounterHiRes(); engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 60000.0;) pump (20); };
    const int bass = engine.addInput ("Bass keys"), drums = engine.addInput ("Pads");
    CHECK (engine.addGmSound (bass, 0, 33));                 // Electric Bass (finger)
    CHECK (engine.addGmSound (drums, 0, 1000 + 25));         // TR-808 kit
    settle();
    const auto& bd = engine.getSetup().inputs[(size_t) bass].programs[0].slots.back();
    const auto& dd = engine.getSetup().inputs[(size_t) drums].programs[0].slots.back();
    CHECK (bd.isGm() && bd.gmChannels[0].program == 33 && bd.gmChannels[15].program == 33 && bd.gmChannels[9].program == -1 && bd.outChannel == 0);
    CHECK (dd.isGm() && dd.gmChannels[9].program == 25 && dd.gmChannels[0].program == -1 && dd.outChannel == 10);

    auto level = [&] (int input, int note)
    {
        /* As a running audio device would: a block just before the key. JUCE's collector
           keeps for the next block at most 32 blocks' worth of what came since the last
           one, and these keys carry no time of their own: with no block since the input
           was made, a soundfont slower to load than that (a cold disk) left the first
           key out, and the bass came out silent now and then. */
        {
            AudioBuffer<float> warm (2, kBlock);
            for (int b = 0; b < 2; ++b) { warm.clear(); engine.renderBlockForTesting (nullptr, 0, warm.getArrayOfWritePointers(), 2, kBlock); }
        }
        engine.receiveFromKeyboard (input, MidiMessage::noteOn (1, note, (uint8) 110));
        AudioBuffer<float> out (2, kBlock);
        double sum = 0.0; int count = 0;
        for (int b = 0; b < (int) (engine.getSampleRate() * 0.4) / kBlock; ++b)
        {
            out.clear();
            engine.renderBlockForTesting (nullptr, 0, out.getArrayOfWritePointers(), 2, kBlock);
            for (int i = 0; i < kBlock; ++i) { sum += out.getSample (0, i) * out.getSample (0, i); ++count; }
        }
        engine.receiveFromKeyboard (input, MidiMessage::noteOff (1, note));
        for (int b = 0; b < 40; ++b) { out.clear(); engine.renderBlockForTesting (nullptr, 0, out.getArrayOfWritePointers(), 2, kBlock); }
        return std::sqrt (sum / jmax (1, count));
    };
    const double bassLevel = level (bass, 40), kitLevel = level (drums, 36);
    std::printf ("     GM Electric Bass (finger) %.4f, GM TR-808 kit %.4f\n", bassLevel, kitLevel);
    CHECK (bassLevel > 0.005 && kitLevel > 0.005);

    // A variation: kept as its code, played from its bank (12-String Guitar, bank 8 of program 25)
    const int twelve = GmSynth::instrumentCode (8, 25);
    const int guitar = engine.addInput ("Guitar keys");
    CHECK (engine.addGmSound (guitar, 0, twelve));
    settle();
    const auto& gd = engine.getSetup().inputs[(size_t) guitar].programs[0].slots.back();
    CHECK (gd.isGm() && gd.gmChannels[0].program == twelve);
    const double twelveLevel = level (guitar, 64);
    std::printf ("     variation %s %.4f\n", gmSlotSoundName (gd).toRawUTF8(), twelveLevel);
    CHECK (twelveLevel > 0.005);

    // System exclusive reaches FluidSynth: a GS reset, then it still plays
    String err;
    if (auto synth = GmSynth::create (48000.0, GmSynth::findSoundfont(), err))
    {
        const uint8 gsReset[] = { 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, 0x41 };
        MidiBuffer mb;
        mb.addEvent (MidiMessage::createSysExMessage (gsReset, (int) sizeof (gsReset)), 0);
        mb.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 10);
        AudioBuffer<float> out (2, 4800);
        out.clear();
        synth->renderAdding (mb, out.getWritePointer (0), out.getWritePointer (1), 4800, 1.0f, 1.0f);
        std::printf ("     after a GS reset: %.4f\n", out.getRMSLevel (0, 0, 4800));
        CHECK (out.getRMSLevel (0, 0, 4800) > 0.001f);
    }
    else CHECK (err.isEmpty());
}

static void testOsc (PluginHost& host, PropertiesFile& settings)
{
    std::printf ("--- OSC control\n");
    Engine engine (host, settings, /*startAudioDevice*/ false);
    auto settle = [] { MessageManager::getInstance()->runDispatchLoopUntil (60); };
    if (engine.getSetup().inputs.empty()) engine.addInput ("Upper");
    engine.setInputName (0, "Upper");
    const int intro = engine.addSong ("Intro song");
    const int ballad = engine.addSong ("Ballad");
    engine.selectProgram (0, 10);
    engine.addScene (ballad, "Verse");
    engine.selectProgram (0, 11);
    engine.addScene (ballad, "Chorus");
    settle();

    OscControl osc (engine);
    CHECK (osc.handle (OSCMessage ("/stagerig/song", 2)));
    settle();
    CHECK (engine.currentSongIndex() == ballad && engine.getScene() == 0);
    osc.handle (OSCMessage ("/stagerig/song", String ("intro SONG")));
    settle();
    CHECK (engine.currentSongIndex() == intro);
    osc.handle (OSCMessage ("/stagerig/song", 2.0f));                  // TouchOSC sends floats
    settle();
    CHECK (engine.currentSongIndex() == ballad);

    osc.handle (OSCMessage ("/stagerig/part", String ("chorus")));
    settle();
    CHECK (engine.getScene() == 1 && engine.getSetup().inputs[0].currentProgram == 11);
    osc.handle (OSCMessage ("/stagerig/part/previous", 1.0f));
    settle();
    CHECK (engine.getScene() == 0);
    osc.handle (OSCMessage ("/stagerig/part/next", 0.0f));               // the button let go: nothing
    settle();
    CHECK (engine.getScene() == 0);
    osc.handle (OSCMessage ("/stagerig/part/next"));
    settle();
    CHECK (engine.getScene() == 1);

    osc.handle (OSCMessage ("/stagerig/sound", 1, 7));
    settle();
    CHECK (engine.getSetup().inputs[0].currentProgram == 7);
    osc.handle (OSCMessage ("/stagerig/sound", String ("upper"), 9));
    settle();
    CHECK (engine.getSetup().inputs[0].currentProgram == 9);

    osc.handle (OSCMessage ("/stagerig/tempo", 133.0f));
    CHECK (std::abs (engine.getTempoBpm() - 133.0) < 0.01);
    osc.handle (OSCMessage ("/stagerig/transpose", -2));
    CHECK (engine.getTranspose() == -2);
    osc.handle (OSCMessage ("/stagerig/transpose", 0));

    {
        PanelKnob k; k.name = "Drive"; k.slot = -1; k.value = 0.5f;
        engine.setPanel (0, 9, -1, { k });
        bool edited = false;
        osc.onEdited = [&] { edited = true; };
        osc.handle (OSCMessage ("/stagerig/knob", 1, String ("drive"), 0.25f));
        CHECK (std::abs (engine.getSetup().inputs[0].programs[9].panel[0].value - 0.25f) < 0.001f && edited);
        osc.handle (OSCMessage ("/stagerig/knob", String ("Upper"), 1, 127));   // MIDI's 0..127 is taken too
        CHECK (std::abs (engine.getSetup().inputs[0].programs[9].panel[0].value - 1.0f) < 0.001f);
    }
    {
        const auto before = engine.getInputMidiCount (0);
        osc.handle (OSCMessage ("/stagerig/cc", 1, 11, 0.5f));
        osc.handle (OSCMessage ("/stagerig/note", 1, 60, 100));
        osc.handle (OSCMessage ("/stagerig/note", 1, 60, 0));
        CHECK (engine.getInputMidiCount (0) >= before + 3);
    }
    CHECK (! osc.handle (OSCMessage ("/stagerig/nonsense")));
    CHECK (! osc.handle (OSCMessage ("/other/song", 1)));

    // What goes back: everything the first time, then only what changed.
    {
        auto has = [] (const std::vector<OSCMessage>& v, const String& addr, const String& text)
        {
            for (const auto& m : v)
                if (m.getAddressPattern().toString() == addr && m.size() == 1
                    && (m[0].isString() ? m[0].getString() : m[0].isInt32() ? String (m[0].getInt32()) : String (m[0].getFloat32(), 1)) == text)
                    return true;
            return false;
        };
        const auto first = osc.takeChanges();
        CHECK (has (first, "/stagerig/song/name", "Ballad") && has (first, "/stagerig/song/number", "2"));
        CHECK (has (first, "/stagerig/part/name", "Chorus") && has (first, "/stagerig/input/1/sound", "9"));
        CHECK (has (first, "/stagerig/tempo", "133.0") && has (first, "/stagerig/input/1/name", "Upper"));
        CHECK (osc.takeChanges().empty());
        engine.selectSong (intro); settle();
        const auto next = osc.takeChanges();
        CHECK (has (next, "/stagerig/song/name", "Intro song") && ! has (next, "/stagerig/tempo", "133.0"));
    }

    // Over the network: StageRig listens, a controller sends, and hears back.
    {
        const int port = 47000 + Random::getSystemRandom().nextInt (1000), reply = port + 1000;
        CHECK (osc.start (port, reply, "127.0.0.1").isEmpty());
        OscControl other (engine);
        CHECK (other.start (port, reply, {}).isNotEmpty());              // the port is taken: said, not crashed

        // A program started while OSC is on (a plugin's host) does not keep the port: off and on again works.
        {
            ChildProcess child;
            CHECK (child.start (StringArray { "sleep", "20" }));
            osc.stop();
            CHECK (osc.start (port, reply, "127.0.0.1").isEmpty());
            child.kill();
            child.waitForProcessToFinish (2000);    // reaped: the scanner's check below counts this program's sleeps
        }

        struct Heard : OSCReceiver::Listener<OSCReceiver::MessageLoopCallback>
        {
            std::vector<OSCMessage> got;
            void oscMessageReceived (const OSCMessage& m) override { got.push_back (m); }
        } heard;
        OSCReceiver controller;
        CHECK (controller.connect (reply));
        controller.addListener (&heard);

        OSCSender to;
        CHECK (to.connect ("127.0.0.1", port));
        to.send (OSCMessage ("/stagerig/tempo", 99.0f));
        to.send (OSCMessage ("/stagerig/song", 2));
        for (int i = 0; i < 30 && (std::abs (engine.getTempoBpm() - 99.0) > 0.01 || engine.currentSongIndex() != ballad); ++i) settle();
        CHECK (std::abs (engine.getTempoBpm() - 99.0) < 0.01 && engine.currentSongIndex() == ballad);
        osc.sendAll();
        bool tempoBack = false, songBack = false;
        for (int i = 0; i < 30 && ! (tempoBack && songBack); ++i)
        {
            settle();
            for (const auto& m : heard.got)
            {
                if (m.getAddressPattern().toString() == "/stagerig/tempo" && m.size() == 1 && m[0].isFloat32() && std::abs (m[0].getFloat32() - 99.0f) < 0.01f) tempoBack = true;
                if (m.getAddressPattern().toString() == "/stagerig/song/name" && m.size() == 1 && m[0].isString() && m[0].getString() == "Ballad") songBack = true;
            }
        }
        CHECK (tempoBack && songBack);
        controller.removeListener (&heard);
        controller.disconnect();
        osc.stop();
        CHECK (! osc.isRunning());
    }
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    std::setvbuf (stdout, nullptr, _IOLBF, 1 << 16);      // a log file can be followed, and keeps its order with stderr
    /* The checks that need nothing from each other can run side by side, as scripts/engine-test does:
       STAGERIG_TEST_PART is one of them; without it they all run, one after another. */
    const char* partEnv = std::getenv ("STAGERIG_TEST_PART");
    const String onlyPart (partEnv != nullptr ? partEnv : "");
    if (onlyPart.isNotEmpty() && ! StringArray ({ "sounds", "voices", "setup", "songs", "levels", "rig" }).contains (onlyPart))
    {
        std::printf ("EngineTest: no part called %s\n", onlyPart.toRawUTF8());
        return 2;
    }
    auto wanted = [&onlyPart] (const char* part) { return onlyPart.isEmpty() || onlyPart == part; };
    auto finished = [] { std::printf (failures == 0 ? "EngineTest: all checks passed\n" : "EngineTest: %d failure(s)\n", failures); return failures == 0 ? 0 : 1; };
    if (const char* n = std::getenv ("STAGERIG_TEST_EFFECTS_FILE"); n != nullptr && *n != 0)
    {
        const int rc = effectsOnFile (File (String (n)));
        std::fflush (stdout);
        std::_Exit (rc);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_OSC"); n != nullptr && *n != 0)
    {
        // Only the OSC checks: no plugin scan.
        const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigOscTest-" + String (Time::currentTimeMillis()));
        dir.createDirectory();
        PropertiesFile::Options o; o.applicationName = "StageRigEngineTest"; o.filenameSuffix = "settings"; o.storageFormat = PropertiesFile::storeAsXML;
        {
            PropertiesFile st (dir.getChildFile ("test.settings"), o);
            PluginHost h (st);
            testOsc (h, st);
            testControlSwaps (h, st);
            testGmSounds (h, st);
    testSidechain (h, st);
        }
        dir.deleteRecursively();
        std::printf (failures == 0 ? "EngineTest: OSC checks passed\n" : "EngineTest: %d failure(s)\n", failures);
        std::fflush (stdout);
        std::_Exit (failures == 0 ? 0 : 1);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_SIDE_BY_SIDE"); n != nullptr && *n != 0)
    {
        const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigSideBySide-" + String (Time::currentTimeMillis()));
        dir.createDirectory();
        PropertiesFile::Options o; o.applicationName = "StageRigEngineTest"; o.filenameSuffix = "settings"; o.storageFormat = PropertiesFile::storeAsXML;
        {
            PropertiesFile st (dir.getChildFile ("test.settings"), o);
            PluginHost h (st);
            testSidechain (h, st);
            testEffectsSideBySide (h, st);
        }
        dir.deleteRecursively();
        std::printf (failures == 0 ? "EngineTest: side by side checks passed\n" : "EngineTest: %d failure(s)\n", failures);
        std::fflush (stdout);
        std::_Exit (failures == 0 ? 0 : 1);
    }
    if (const char* m = std::getenv ("STAGERIG_TEST_MIDI2"); m != nullptr && *m != 0)
        return probeMidi2();
    if (const char* m = std::getenv ("STAGERIG_TEST_MIDICI"); m != nullptr && *m != 0)
        return checkMidiCi() == 0 ? 0 : 1;
    if (const char* k = std::getenv ("STAGERIG_TEST_KONTROL_SECONDS"); k != nullptr && *k != 0)
        return probeKompleteKontrol (String (k).getIntValue());
    if (const char* n = std::getenv ("STAGERIG_TEST_GROUPS"); n != nullptr && *n != 0)
        return probeGroups();
    if (const char* n = std::getenv ("STAGERIG_TEST_BENCH"); n != nullptr && *n != 0)
        return benchBlocks (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_CROSS"); n != nullptr && *n != 0)
        return probeCrossVersion (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_NKS"); n != nullptr && *n != 0)
        return probeNks (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_SOUNDS"); n != nullptr && *n != 0)
        return probeSounds (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_EXPORT_SOUND"); n != nullptr && *n != 0)
        return exportSounds (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_OPEN_SETUP"); n != nullptr && *n != 0)
        return openSetup (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_CHORD_FILE"); n != nullptr && *n != 0)
    {
        const int rc = chordsInFile (File (String (n)));
        std::fflush (stdout);
        std::_Exit (rc);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_HARMONY_RENDER"); n != nullptr && *n != 0)
    {
        const int rc = harmonyRender (File (String (n)));
        std::fflush (stdout);
        std::_Exit (rc);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_VOICEFX_FILE"); n != nullptr && *n != 0)
    {
        const char* o = std::getenv ("STAGERIG_TEST_VOICEFX_OUT");
        const int rc = voiceEffectsOnFile (File (String (n)), o != nullptr && *o != 0 ? File (String (o)) : File());
        std::fflush (stdout);
        std::_Exit (rc);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_VOICEFX"); n != nullptr && *n != 0)
    {
        testChordFollow();
        testVoiceEffects();
        testVoiceEffectsStress();
        std::printf (failures == 0 ? "EngineTest: voice effect checks passed\n" : "EngineTest: %d failure(s)\n", failures);
        std::fflush (stdout);
        std::_Exit (failures == 0 ? 0 : 1);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_VOICE"); n != nullptr && *n != 0)
    {
        testVoice();
        testVoiceSection();
        std::printf (failures == 0 ? "EngineTest: voice checks passed\n" : "EngineTest: %d failure(s)\n", failures);
        std::fflush (stdout);
        std::_Exit (failures == 0 ? 0 : 1);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_ORGAN"); n != nullptr && *n != 0)
    {
        checkOrganControls();
        checkLoudness();
        std::printf (failures == 0 ? "EngineTest: organ checks passed\n" : "EngineTest: %d failure(s)\n", failures);
        std::fflush (stdout);
        std::_Exit (failures == 0 ? 0 : 1);
    }
    if (const char* n = std::getenv ("STAGERIG_TEST_LEVELS"); n != nullptr && *n != 0)
        return probeLevels (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_READY_NEEDS"); n != nullptr && *n != 0)
        return probeReadyNeeds (String (n));
    if (const char* n = std::getenv ("STAGERIG_TEST_SAMPLER"); n != nullptr && *n != 0)
        return probeSampler (String (n));

    // Own scratch folder: PluginHost keeps its crash list ("dead man's pedal") next to
    // the settings file, and a plain temp file would share /tmp with every other run,
    // so an aborted run could blacklist a plugin for the next one.
    const File scratchDir = File::getSpecialLocation (File::tempDirectory)
                                .getChildFile ("StageRigEngineTest-" + String (Time::currentTimeMillis()));
    scratchDir.createDirectory();
    struct ScratchCleanup { File d; ~ScratchCleanup() { d.deleteRecursively(); } } scratchCleanup { scratchDir };
    if (wanted ("sounds"))
    {
        testSoundBrowser();
        testSoundIndex();
        testClapPresets();
        testDw8000Banks (scratchDir);
    }
    if (wanted ("voices"))
    {
        testChordFollow();
        testVoiceEffects();
        testVoiceEffectsStress();
    }
    if (onlyPart == "levels") { checkOrganControls(); checkLoudness(); }      // at the end when all run
    if (onlyPart == "sounds" || onlyPart == "voices" || onlyPart == "levels") return finished();
    TemporaryFile settingsTmp (scratchDir.getChildFile ("test.settings"));
    PropertiesFile::Options opts;
    opts.applicationName = "StageRigEngineTest";
    opts.filenameSuffix = "settings";
    opts.folderName = "StageRigEngineTest";
    opts.storageFormat = PropertiesFile::storeAsXML;
    PropertiesFile settings (settingsTmp.getFile(), opts);

    PluginHost host (settings);
    if (wanted ("setup"))
    {
        testOsc (host, settings);
        testControlSwaps (host, settings);
        testGmSounds (host, settings);
        testDeskState (host, settings);
        const auto places = File::createTempFile ("places");
        places.createDirectory();
        testSongPlaces (host, settings, places);
        places.deleteRecursively();
        testSidechain (host, settings);
        testEffectsSideBySide (host, settings);
        if (onlyPart == "setup") return finished();
    }

    // --- scan LV2 plugins and pick an instrument -------------------------------
    AudioPluginFormat* lv2 = nullptr;
    for (auto* f : host.getFormatManager().getFormats())
        if (f->getName() == "LV2") lv2 = f;
    CHECK (lv2 != nullptr);
    if (lv2 == nullptr) return 1;

    auto ids = lv2->searchPathsForPlugins (lv2->getDefaultLocationsToSearch(), true, false);
    ids.removeDuplicates (false);        // LV2 reports the bundle path once per plugin
    std::printf ("     %d LV2 bundles found\n", ids.size());
    for (auto& id : ids)
        if (id.containsIgnoreCase ("calf"))
        {
            OwnedArray<PluginDescription> found;
            host.getKnownPlugins().scanAndAddFile (id, true, found, *lv2);
        }

    PluginDescription synth;
    bool haveSynth = false;
    for (auto& d : host.getKnownPlugins().getTypes())
        if (d.isInstrument && d.name.containsIgnoreCase ("Monosynth")) { synth = d; haveSynth = true; }
    if (! haveSynth)
        for (auto& d : host.getKnownPlugins().getTypes())
            if (d.isInstrument) { synth = d; haveSynth = true; break; }
    CHECK (haveSynth);
    if (! haveSynth) { std::printf ("SKIP: no LV2 instrument available (install calf-plugins on Debian/Ubuntu, lv2-calf-plugins on Fedora)\n"); return 77; }
    std::printf ("     using instrument: %s (%s)\n", synth.name.toRawUTF8(), synth.fileOrIdentifier.toRawUTF8());

    if (wanted ("songs")) testSongFiles (host, settings, scratchDir, synth);
    if (onlyPart == "songs") return finished();
    if (const char* only = std::getenv ("STAGERIG_TEST_SONGFILES"); only != nullptr && *only != 0)
    {
        std::printf (failures == 0 ? "all checks passed\n" : "%d checks failed\n", failures);
        return failures == 0 ? 0 : 1;
    }

    // --- engine ------------------------------------------------------------------
    Engine engine (host, settings, /*startAudioDevice*/ false);
    engine.setPreloadAllPrograms (false);   // Free up memory, as these checks were written for; preloading has its own
    TestListener listener;
    engine.addListener (&listener);
    engine.setReleaseTailSeconds (0.1);
    CHECK (engine.getKnobTakeover() == 0);  // Pickup unless told otherwise
    engine.setKnobTakeover (2);             // the mapping checks below send the value where the knob is; takeover has its own

    // Plugins load on a background thread; wait for them (pumping the message loop so
    // the loaded processes get attached) before checking anything that needs them.
    auto settle = [&engine]
    {
        const auto t0 = Time::getMillisecondCounterHiRes();
        pump (30);
        while (engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0 < 120000.0) pump (30);
    };

    CHECK (engine.getSetup().inputs.size() == 2);         // Upper (ch1), Lower (ch2)
    CHECK (engine.isProgramLoaded (0, 0));

    CHECK (RemotePlugin::findHostExecutable().existsAsFile());
    std::printf ("     plugin host: %s\n", RemotePlugin::findHostExecutable().getFullPathName().toRawUTF8());

    String err;
    CHECK (engine.addSlot (0, 0, synth, err));
    settle();
    if (err.isNotEmpty()) std::printf ("     addSlot error: %s\n", err.toRawUTF8());
    auto* inst = engine.getPlugin (0, 0, 0);
    CHECK (inst != nullptr && inst->isAlive());
    if (inst == nullptr) return 1;
    std::printf ("     plugin '%s' pid-hosted, params=%d\n", inst->getName().toRawUTF8(), (int) inst->getParameters().size());

    // Silence before any note.
    const float silence = render (engine, 4);
    CHECK (silence < 1e-4f);

    // --- a note held through a program change keeps sounding until it is let go ------------
    {
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        render (engine, 4);
        engine.selectProgram (0, 1); settle();                       // program 1 is empty
        const float heldAfterChange = render (engine, 24);           // about a quarter of a second later
        std::printf ("     held through a change: rms %.3f\n", heldAfterChange);
        CHECK (heldAfterChange > 0.02f);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        render (engine, 40);                                         // release, then the 0.1 s tail
        CHECK (render (engine, 4) < 1e-4f);

        // Hold off: the change releases everything, and only the tail remains.
        engine.setHoldAcrossChange (false);
        engine.selectProgram (0, 0); settle();
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        render (engine, 4);
        engine.selectProgram (0, 1); settle();
        render (engine, 24);
        CHECK (render (engine, 4) < 1e-4f);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        engine.setHoldAcrossChange (true);
        engine.selectProgram (0, 0); settle();
        render (engine, 10);
    }

    // --- note on channel 1 -> Upper sounds -----------------------------------------
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    const float sounding = render (engine, 20);
    std::printf ("     rms while note held: %f\n", sounding);
    CHECK (sounding > 0.01f);

    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    render (engine, 200);                                    // ~2.3 s of release
    const float afterRelease = render (engine, 4);
    std::printf ("     rms after release: %f\n", afterRelease);
    CHECK (afterRelease < sounding * 0.5f);

    // --- channel filter: ch 2 must not reach Upper (ch 1) ---------------------------
    engine.injectMidi (0, MidiMessage::noteOn (2, 60, (uint8) 100));
    CHECK (render (engine, 20) < 1e-4f);
    engine.injectMidi (0, MidiMessage::noteOff (2, 60));

    // --- key range + transpose ------------------------------------------------------
    engine.setSlotKeyRange (0, 0, 0, 60, 72);
    engine.injectMidi (0, MidiMessage::noteOn (1, 48, (uint8) 100));   // below range
    CHECK (render (engine, 20) < 1e-4f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 48));
    engine.setSlotKeyRange (0, 0, 0, 0, 127);

    // A transpose or key range moved while a key is down: the release still lets go of the note that was played.
    {
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        const float held = render (engine, 20);
        engine.setSlotTranspose (0, 0, 0, -6);
        engine.setSlotKeyRange (0, 0, 0, 80, 90);
        render (engine, 5);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        render (engine, 400);
        const float after = render (engine, 20);
        CHECK (held > 0.01f && after < held * 0.01f);
        std::printf ("     transpose and key range moved under a held key: let go all the same (%.4f -> %.6f)\n", held, after);
        engine.setSlotTranspose (0, 0, 0, 0);
        engine.setSlotKeyRange (0, 0, 0, 0, 127);
    }

    // --- Program Change channel ---------------------------------------------------------
    // Input 0 plays on channel 1. A keyboard may send Program Change somewhere else
    // entirely (a Jupiter-50 sends registrations on 16 while playing on 1/3/4).
    {
        engine.selectProgram (0, 0); settle();
        const int start = engine.getSetup().inputs[0].currentProgram;
        CHECK (start == 0);

        // default (same as notes): a change on the note channel selects, one elsewhere does not
        engine.injectMidi (0, MidiMessage::programChange (1, 5)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 5);
        engine.injectMidi (0, MidiMessage::programChange (16, 9)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 5);      // ignored: wrong channel

        // a specific channel: only that one is accepted
        engine.setInputProgramChangeChannel (0, 16);
        engine.injectMidi (0, MidiMessage::programChange (1, 7)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 5);      // the note channel no longer selects
        engine.injectMidi (0, MidiMessage::programChange (16, 9)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 9);
        std::printf ("     program change on ch16 while playing ch1: program %d\n", engine.getSetup().inputs[0].currentProgram);

        // any channel
        engine.setInputProgramChangeChannel (0, InputDef::pcChannelAny);
        engine.injectMidi (0, MidiMessage::programChange (4, 3)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 3);

        // notes still obey the note channel, whatever the PC channel is
        engine.setInputProgramChangeChannel (0, 16);
        engine.selectProgram (0, 0); settle();
        engine.injectMidi (0, MidiMessage::noteOn (16, 60, (uint8) 100));   // wrong channel for notes
        CHECK (render (engine, 20) < 1e-4f);
        engine.injectMidi (0, MidiMessage::noteOff (16, 60));
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));    // the note channel
        CHECK (render (engine, 20) > 0.01f);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60)); render (engine, 60);

        // respondToProgramChange still wins over any of this
        engine.setInputRespondToProgramChange (0, false);
        engine.injectMidi (0, MidiMessage::programChange (16, 11)); pump (40);
        CHECK (engine.getSetup().inputs[0].currentProgram == 0);
        engine.setInputRespondToProgramChange (0, true);

        /* The MIDI monitor and the list's light: every message counted; while the
           monitor is open, kept with what became of it. */
        {
            using What = Engine::MidiSeen::What;
            std::vector<Engine::MidiSeen> seen;
            const auto before = engine.getInputMidiCount (0);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 1, 10));
            CHECK (engine.getInputMidiCount (0) == before + 1);
            auto mark = engine.readMidiSeen (seen, 0);
            seen.clear();
            CHECK (engine.readMidiSeen (seen, mark) == mark && seen.empty());      // shut: nothing kept
            engine.setMidiMonitor (true);
            engine.setInputProgramChangeChannel (0, 16);
            engine.injectMidi (0, MidiMessage::programChange (1, 0));               // the wrong channel
            engine.injectMidi (0, MidiMessage::programChange (16, 0));              // the right one
            engine.setInputRespondToProgramChange (0, false);
            engine.injectMidi (0, MidiMessage::programChange (16, 0));
            engine.setInputRespondToProgramChange (0, true);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 1, 20));
            pump (40);
            CHECK (engine.readMidiSeen (seen, mark) == mark + 4);
            CHECK (seen.size() == 4);
            if (seen.size() == 4)
            {
                CHECK (seen[0].what == What::wrongProgramChannel && seen[0].wants == 16 && seen[0].message.isProgramChange() && seen[0].message.getChannel() == 1);
                CHECK (seen[1].what == What::accepted && seen[1].input == 0 && seen[1].controller.isEmpty() && seen[1].movedToChannel == 0);
                CHECK (seen[2].what == What::respondOff);
                CHECK (seen[3].what == What::plain && seen[3].message.isController() && seen[3].message.getControllerValue() == 20);
            }
            engine.setMidiMonitor (false);
            CHECK (engine.getSetup().inputs[0].currentProgram == 0);
            std::printf ("     the MIDI monitor: four messages kept, each with what became of it\n");
        }
        engine.setInputProgramChangeChannel (0, InputDef::pcChannelSameAsNotes);
    }

    // --- following a MIDI clock: the rig's tempo is the clock's, and stays it against a change made here ---
    {
        const double was = engine.getTempoBpm();
        double t = 100.0;
        auto ticks = [&] (double bpm, int n) { for (int i = 0; i < n; ++i) { t += 60.0 / (24.0 * bpm); engine.clockInMessage (MidiMessage::midiClock(), t); } };
        CHECK (! engine.isClockArriving());
        ticks (96.0, 48); pump (60);
        CHECK (std::abs (engine.getTempoBpm() - 96.0) < 0.05);
        CHECK (engine.isClockArriving());
        engine.setTempoBpm (130.0);                  // tapped, or a song's own tempo: the clock has it back
        ticks (96.0, 24); pump (60);
        CHECK (std::abs (engine.getTempoBpm() - 96.0) < 0.05);
        ticks (141.5, 60); pump (60);
        CHECK (std::abs (engine.getTempoBpm() - 141.5) < 0.05);
        std::printf ("     a MIDI clock followed: 96, then 141.5 -> the rig at %.1f bpm\n", engine.getTempoBpm());
        // Start and Stop do nothing unless asked to, and nothing without a backing track.
        engine.clockInMessage (MidiMessage::midiStart(), t); engine.clockInMessage (MidiMessage::midiStop(), t); pump (40);
        CHECK (! engine.isTrackRunning());
        engine.setTempoBpm (was);
    }

    // --- velocity range, velocity curve, pan -----------------------------------------
    engine.setSlotVelocityRange (0, 0, 0, 90, 127);
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 50));    // too soft for this layer
    CHECK (render (engine, 20) < 1e-4f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 110));   // inside
    CHECK (render (engine, 20) > 0.01f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    render (engine, 100);
    engine.setSlotVelocityRange (0, 0, 0, 1, 127);

    CHECK (Engine::curveVelocity (127, 0.7f) == 127 && Engine::curveVelocity (1, -0.7f) >= 1);
    CHECK (Engine::curveVelocity (64, 0.0f) == 64);
    CHECK (Engine::curveVelocity (64, 1.0f) > 100 && Engine::curveVelocity (64, -1.0f) < 20);
    for (int v = 2; v <= 127; ++v) CHECK (Engine::curveVelocity (v, 0.5f) >= Engine::curveVelocity (v - 1, 0.5f));   // monotonic


    {
        float l = 0, r = 0;
        Engine::panGains (0.0f, l, r);  CHECK (l == 1.0f && r == 1.0f);
        Engine::panGains (-1.0f, l, r); CHECK (l == 1.0f && r == 0.0f);
        Engine::panGains (0.5f, l, r);  CHECK (std::abs (l - 0.5f) < 1e-6f && r == 1.0f);
        // Hard left: the right channel of the mix must be silent while the left sounds.
        engine.setSlotPan (0, 0, 0, -1.0f);
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        AudioBuffer<float> buf (2, 512);
        double sl = 0, sr = 0;
        for (int b = 0; b < 20; ++b)
        {
            buf.clear();
            float* outs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
            engine.renderBlockForTesting (outs, 2, 512);
            sl += buf.getRMSLevel (0, 0, 512); sr += buf.getRMSLevel (1, 0, 512);
        }
        std::printf ("     pan hard left: L %.4f  R %.4f\n", sl / 20, sr / 20);
        CHECK (sl / 20 > 0.005 && sr / 20 < 1e-5);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        engine.setSlotPan (0, 0, 0, 0.0f);
        render (engine, 100);
    }

    // --- slot disabled -> silent ------------------------------------------------------
    engine.setSlotEnabled (0, 0, 0, false);
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    CHECK (render (engine, 20) < 1e-4f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
    engine.setSlotEnabled (0, 0, 0, true);
    render (engine, 100);

    // --- a keyboard's notes muted -> silent; the output's meter ------------------------
    {
        engine.setInputNotesMuted (0, true);
        CHECK (InputDef::fromVar (engine.getSetup().inputs[0].toVar()).notesMuted);
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        const float muted = render (engine, 20);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        render (engine, 100);
        CHECK (engine.getOutputLevel (0).left < 1e-3f);
        engine.setInputNotesMuted (0, false);
        CHECK (! InputDef::fromVar (engine.getSetup().inputs[0].toVar()).notesMuted);
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        const float heard = render (engine, 20);
        const auto out = engine.getOutputLevel (0);
        std::printf ("     notes muted: %.5f; not muted: %.5f, the output's meter at %.3f / %.3f\n", muted, heard, out.left, out.right);
        CHECK (muted < 1e-4f && heard > 1e-3f);
        CHECK (out.left > 1e-3f && out.right > 1e-3f && ! out.clipped);
        // Muted with the key down: the note is let go
        engine.setInputNotesMuted (0, true);
        render (engine, 400);
        const float after = render (engine, 20);
        std::printf ("     muted with the key held: %.5f\n", after);
        CHECK (after < heard * 0.05f);
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        engine.setInputNotesMuted (0, false);
        render (engine, 100);
    }

    // --- CC mapping -----------------------------------------------------------------
    const ParamInfo* target = nullptr;
    for (auto& p : inst->getParameters())
        if (p.automatable && ! p.discrete && p.name.containsIgnoreCase ("cutoff")) { target = &p; break; }
    if (target == nullptr)
        for (auto& p : inst->getParameters())
            if (p.automatable && ! p.discrete) { target = &p; break; }
    CHECK (target != nullptr);
    if (target != nullptr)
    {
        std::printf ("     mapping CC 74 -> '%s' (id %s)\n", target->name.toRawUTF8(), target->id.toRawUTF8());
        MappingDef m;
        m.source = MappingDef::Source::CC; m.number = 74; m.slot = 0;
        m.paramId = target->id;
        m.minValue = 0.25f; m.maxValue = 0.75f;
        engine.addMapping (0, 0, m);
        CHECK (engine.getSetup().inputs[0].programs[0].mappings.size() == 1);

        // Values are read back from the plugin process, not from the host's cache.
        float v = -1.0f;
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 74, 127));
        render (engine, 2);
        CHECK (inst->fetchParameterValue (target->index, v));
        std::printf ("     param after CC=127: %f\n", v);
        CHECK (std::abs (v - 0.75f) < 0.02f);

        engine.injectMidi (0, MidiMessage::controllerEvent (1, 74, 0));
        render (engine, 2);
        CHECK (inst->fetchParameterValue (target->index, v));
        std::printf ("     param after CC=0: %f\n", v);
        CHECK (std::abs (v - 0.25f) < 0.02f);

        // A different CC is not affected by the mapping.
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 75, 127));
        render (engine, 2);
        CHECK (inst->fetchParameterValue (target->index, v));
        CHECK (std::abs (v - 0.25f) < 0.02f);

        /* "Each press flips it": a pad on CC 76. Down flips the setting to the
           other end of the mapping's range; letting go does nothing. */
        {
            MappingDef flip = m; flip.number = 76; flip.toggle = true;
            CHECK (MappingDef::fromVar (flip.toVar()).toggle && ! MappingDef::fromVar (m.toVar()).toggle);
            engine.addMapping (0, 0, flip);
            auto pad = [&] (int value) { engine.injectMidi (0, MidiMessage::controllerEvent (1, 76, value)); render (engine, 2); pump (20); render (engine, 2);
                                         float got = -1.0f; CHECK (inst->fetchParameterValue (target->index, got)); return got; };
            const float down1 = pad (127), up1 = pad (0), down2 = pad (127), up2 = pad (0);
            std::printf ("     a pad that flips: press %.2f, let go %.2f, press %.2f, let go %.2f\n", down1, up1, down2, up2);
            CHECK (std::abs (down1 - 0.75f) < 0.02f && std::abs (up1 - 0.75f) < 0.02f);
            CHECK (std::abs (down2 - 0.25f) < 0.02f && std::abs (up2 - 0.25f) < 0.02f);
            engine.removeMapping (0, 0, 1);
            CHECK (engine.getSetup().inputs[0].programs[0].mappings.size() == 1);
        }

        /* Takeover. The value moved elsewhere (here, as the screen would): in
           Pickup the knob does nothing until it reaches the value, then has it. */
        {
            auto cc74 = [&] (int value) { engine.injectMidi (0, MidiMessage::controllerEvent (1, 74, value)); render (engine, 2); pump (20);
                                          float got = -1.0f; CHECK (inst->fetchParameterValue (target->index, got)); return got; };
            engine.setKnobTakeover (0);
            CHECK (inst->setParameterValue (target->index, 0.5f));       // half way in the mapping's 0.25..0.75
            Thread::sleep (1100); pump (20);        // the knob's own last move is a moment old: this is another's
            const float a = cc74 (10), b = cc74 (40);
            std::printf ("     pickup: knob 10 -> %f, 40 -> %f (the value stays at 0.5)\n", a, b);
            CHECK (std::abs (a - 0.5f) < 0.01f && std::abs (b - 0.5f) < 0.01f);
            const float c = cc74 (70);
            std::printf ("     pickup: knob 70 (past it) -> %f\n", c);
            CHECK (std::abs (c - (0.25f + 0.5f * 70.0f / 127.0f)) < 0.01f);
            CHECK (std::abs (cc74 (60) - (0.25f + 0.5f * 60.0f / 127.0f)) < 0.01f);   // and has it from then on

            // Scale: the value at the top, the knob at 60 turned down to 40: the value comes down with it, ahead of the knob.
            engine.setKnobTakeover (1);
            CHECK (inst->setParameterValue (target->index, 0.75f));
            Thread::sleep (1100); pump (20);
            const float s = cc74 (40);
            const float k60 = 60.0f / 127.0f, k40 = 40.0f / 127.0f;
            const float want = 0.25f + 0.5f * (1.0f + (k40 - k60) / k60);
            std::printf ("     scale: knob 60 -> 40 with the value at the top: %f (want %f)\n", s, want);
            CHECK (std::abs (s - want) < 0.01f && s > 0.25f + 0.5f * k40 + 0.05f);
            const float s0 = cc74 (0);
            CHECK (std::abs (s0 - 0.25f) < 0.01f);                   // the ends meet

            // Jump, the old way: wherever the knob is.
            engine.setKnobTakeover (2);
            CHECK (inst->setParameterValue (target->index, 0.75f));
            Thread::sleep (1100); pump (20);
            CHECK (std::abs (cc74 (10) - (0.25f + 0.5f * 10.0f / 127.0f)) < 0.01f);

            // A keyboard's own choice is over the rig's; saved with it.
            auto c2 = engine.getSetup().inputs[0].controls;
            c2.takeover = 0;
            engine.setInputControls (0, c2);
            CHECK (engine.takeoverOf (0) == perf::TakeoverMode::pickup);
            CHECK (engine.captureSetup().inputs[0].controls.takeover == 0 && engine.captureSetup().knobTakeover == 2);
            c2.takeover = -1;
            engine.setInputControls (0, c2);
            CHECK (engine.takeoverOf (0) == perf::TakeoverMode::jump);
        }

        // The spare controllers a MIDI-CI keyboard is told to send are its knobs only while it is there.
        listener.knobTurned = -1;
        engine.injectMidi (0, MidiMessage::controllerEvent (1, SurfaceControls::autoKnobCC + 2, 90));
        pump (50);
        CHECK (listener.knobTurned == -1);
        engine.setInputAutoKnobs (0, true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, SurfaceControls::autoKnobCC + 2, 90));
        pump (50);
        CHECK (listener.knobTurned == 2 && listener.knobValue == 90);

        // A knob taught a spare controller keeps it; the untaught knob whose spare that was is heard on the
        // next free one -- the same answer the keyboard is told (SurfaceControls::heardCC), so a turn of it arrives.
        {
            auto c = engine.getSetup().inputs[0].controls;
            c.knobCC[1] = SurfaceControls::autoKnobCC + 2;
            engine.setInputControls (0, c);
            CHECK (engine.keyboardKnobFor (0, SurfaceControls::autoKnobCC + 2) == 1);
            CHECK (engine.keyboardKnobFor (0, SurfaceControls::autoKnobCC + 3) == 2);     // its spare is taken: the next one
            CHECK (engine.keyboardKnobFor (0, SurfaceControls::autoKnobCC + 4) == 3);     // and the ones after shift along
            listener.knobTurned = -1;
            engine.injectMidi (0, MidiMessage::controllerEvent (1, SurfaceControls::autoKnobCC + 3, 70));
            pump (50);
            CHECK (listener.knobTurned == 2 && listener.knobValue == 70);
            c.knobCC[1] = 0;
            engine.setInputControls (0, c);
        }
        engine.setInputAutoKnobs (0, false);

        // MIDI 2.0: what the plugins get as MIDI 1.0, and the full value beside it.
        {
            namespace ump = juce::universal_midi_packets;
            ump::SingleGroupMidi1ToBytestreamTranslator translator (64);
            std::vector<std::pair<MidiMessage, int64>> got;
            auto keep = [&got] (const MidiMessage& mm, int64 exact) { got.emplace_back (mm, exact); };
            const auto cc = ump::Factory::makeControlChangeV2 (0, 2, 74, 0x9abcdef0u);
            Midi2Inputs::translate (ump::View (cc.data()), 0.0, translator, keep);
            CHECK (got.size() == 1 && got[0].first.isController() && got[0].first.getChannel() == 3 && got[0].first.getControllerNumber() == 74
                   && got[0].first.getControllerValue() == (0x9abcdef0 >> 25) && got[0].second == 0x9abcdef0);
            got.clear();
            const auto bend = ump::Factory::makePitchBendV2 (0, 0, 0x80000000u);
            Midi2Inputs::translate (ump::View (bend.data()), 0.0, translator, keep);
            CHECK (got.size() == 1 && got[0].first.isPitchWheel() && got[0].first.getPitchWheelValue() == 8192 && got[0].second == 0x80000000);
            got.clear();
            const auto note = ump::Factory::makeNoteOnV2 (0, 0, 60, ump::Factory::NoteAttributeKind::none, 0x8000, 0);
            Midi2Inputs::translate (ump::View (note.data()), 0.0, translator, keep);
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getVelocity() == 64 && got[0].second == -1);
        }

        /* MIDI 2.0, packet by packet, with the words written out: everything a
           keyboard sends, checked against the UMP specification's default
           translation (JUCE's Conversion::midi2ToMidi1DefaultTranslation, the
           same as the Linux kernel's ump_convert.c). A MIDI 2.0 channel voice
           word is 0x4 (type), group, status, channel, then two bytes (note or
           controller index, and a flag or attribute byte); the second word is
           the value. Narrowing to 7 or 14 bits is a shift: the top bits. */
        {
            namespace ump = juce::universal_midi_packets;
            ump::SingleGroupMidi1ToBytestreamTranslator translator (64);
            std::vector<std::pair<MidiMessage, int64>> got;
            auto keep = [&got] (const MidiMessage& mm, int64 exact) { got.emplace_back (mm, exact); };
            auto feed = [&] (std::vector<uint32> words) { got.clear(); Midi2Inputs::translate (ump::View (words.data()), 0.0, translator, keep); };
            auto exactOf = [] (int64 e) { return (float) ((double) e / 4294967295.0); };

            // Pitch bend, status 0xe: the centre 0x80000000 is 8192 and 0.5 to the digit, the ends are the ends.
            feed ({ 0x40E00000,       // type 4, group 0, pitch bend, channel 1, no index
                    0x80000000 });    // centre
            CHECK (got.size() == 1 && got[0].first.isPitchWheel() && got[0].first.getPitchWheelValue() == 8192 && got[0].second == 0x80000000 && exactOf (got[0].second) == 0.5f);
            feed ({ 0x40E00000, 0xFFFFFFFF });    // all the way up
            CHECK (got.size() == 1 && got[0].first.getPitchWheelValue() == 16383 && exactOf (got[0].second) == 1.0f);
            feed ({ 0x40E00000, 0x00000000 });    // all the way down
            CHECK (got.size() == 1 && got[0].first.getPitchWheelValue() == 0 && got[0].second == 0 && exactOf (got[0].second) == 0.0f);

            // A controller, status 0xb, index in the third byte: 32 bits to 7.
            feed ({ 0x40B04A00,       // CC 74 (0x4a) on channel 1
                    0xFFFFFFFF });
            CHECK (got.size() == 1 && got[0].first.isController() && got[0].first.getControllerNumber() == 74 && got[0].first.getControllerValue() == 127 && exactOf (got[0].second) == 1.0f);
            feed ({ 0x40B04A00, 0x80000000 });
            CHECK (got.size() == 1 && got[0].first.getControllerValue() == 64 && exactOf (got[0].second) == 0.5f);
            feed ({ 0x40B04A00, 0x00000000 });
            CHECK (got.size() == 1 && got[0].first.getControllerValue() == 0 && got[0].second == 0);
            // On another channel, group and controller: the channel is the low nibble of the second byte.
            feed ({ 0x43BF0100,       // group 3, CC 1 (mod wheel) on channel 16
                    0x12345678 });
            CHECK (got.size() == 1 && got[0].first.getChannel() == 16 && got[0].first.getControllerNumber() == 1 && got[0].first.getControllerValue() == (0x12345678 >> 25) && got[0].second == 0x12345678);

            // Channel pressure, status 0xd: the value is the second word, with its exact value.
            feed ({ 0x40D00000,       // channel pressure, channel 1
                    0xFFFFFFFF });
            CHECK (got.size() == 1 && got[0].first.isChannelPressure() && got[0].first.getChannelPressureValue() == 127 && exactOf (got[0].second) == 1.0f);
            feed ({ 0x40D00000, 0x80000000 });
            CHECK (got.size() == 1 && got[0].first.getChannelPressureValue() == 64 && exactOf (got[0].second) == 0.5f);

            // Note on, status 0x9, 16-bit velocity in the top half of the second word: no exact value, velocity to 7 bits.
            feed ({ 0x40903C00,       // note 60 (0x3c), attribute type 0 (none)
                    0xFFFF0000 });    // velocity 0xffff, no attribute
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getNoteNumber() == 60 && got[0].first.getVelocity() == 127 && got[0].second == -1);
            // In MIDI 2.0 a note on at velocity 0 is a note on, so it becomes velocity 1 and not a note off.
            feed ({ 0x40903C00, 0x00000000 });
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getVelocity() == 1);
            feed ({ 0x40903C00, 0x01FF0000 });    // velocity 0x01ff, under one 7-bit step: still a note on
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getVelocity() == 1);
            // Attribute type 3 (pitch 7.9) and type 1 (manufacturer specific): the note and velocity, the attribute set aside.
            feed ({ 0x40903C03,       // note 60, attribute type 3
                    0x80007A00 });    // velocity 0x8000, attribute 0x7a00 (pitch 61.0)
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getNoteNumber() == 60 && got[0].first.getVelocity() == 64 && got[0].first.getRawDataSize() == 3);
            feed ({ 0x40903C01, 0x4000ABCD });
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getVelocity() == 32);
            // Note off, status 0x8: release velocity scaled the same way.
            feed ({ 0x40803C00,       // note off 60
                    0x80000000 });    // release velocity 0x8000
            CHECK (got.size() == 1 && got[0].first.isNoteOff() && got[0].first.getNoteNumber() == 60 && got[0].first.getVelocity() == 64 && got[0].second == -1);

            // Poly pressure, status 0xa: 32 bits to 7, and nothing exact (StageRig keeps exact values per channel, not per note).
            feed ({ 0x40A03C00,       // poly pressure on note 60
                    0x80000000 });
            CHECK (got.size() == 1 && got[0].first.isAftertouch() && got[0].first.getNoteNumber() == 60 && got[0].first.getAfterTouchValue() == 64 && got[0].second == -1);

            // Registered controller (RPN), status 0x2: bank and index in the first word, 32-bit data in the second;
            // as MIDI 1.0 it is the four controllers 101, 100, 6, 38, in that order, none of them with an exact value.
            feed ({ 0x40200001,       // RPN bank 0, index 1 (fine tuning), channel 1
                    0x80000000 });    // 14-bit data 8192 = MSB 64, LSB 0
            CHECK (got.size() == 4 && got[0].first.getControllerNumber() == 101 && got[0].first.getControllerValue() == 0
                                   && got[1].first.getControllerNumber() == 100 && got[1].first.getControllerValue() == 1
                                   && got[2].first.getControllerNumber() == 6   && got[2].first.getControllerValue() == 64
                                   && got[3].first.getControllerNumber() == 38  && got[3].first.getControllerValue() == 0
                                   && got[0].second == -1 && got[1].second == -1 && got[2].second == -1 && got[3].second == -1);
            // Assignable controller (NRPN), status 0x3: controllers 99, 98, 6, 38.
            feed ({ 0x40300102,       // NRPN bank 1, index 2
                    0xFFFFFFFF });    // 14-bit data 16383
            CHECK (got.size() == 4 && got[0].first.getControllerNumber() == 99 && got[0].first.getControllerValue() == 1
                                   && got[1].first.getControllerNumber() == 98 && got[1].first.getControllerValue() == 2
                                   && got[2].first.getControllerNumber() == 6  && got[2].first.getControllerValue() == 127
                                   && got[3].first.getControllerNumber() == 38 && got[3].first.getControllerValue() == 127);
            // Relative registered and assignable controllers, status 0x4 and 0x5: nothing in MIDI 1.0 says this, so nothing is sent.
            feed ({ 0x40400001, 0x00000100 });
            CHECK (got.empty());
            feed ({ 0x40500102, 0xFFFFFF00 });
            CHECK (got.empty());
            // Per-note controllers (status 0x0 registered, 0x1 assignable), per-note pitch bend (0x6) and per-note
            // management (0xf): per note, which MIDI 1.0 has no words for; dropped, and never a channel controller.
            feed ({ 0x40003C01,       // registered per-note controller 1 on note 60
                    0x80000000 });
            CHECK (got.empty());
            feed ({ 0x40103C4A,       // assignable per-note controller 74 on note 60: not CC 74
                    0xFFFFFFFF });
            CHECK (got.empty());
            feed ({ 0x40603C00,       // per-note pitch bend on note 60
                    0x80000000 });
            CHECK (got.empty());
            feed ({ 0x40F03C01,       // per-note management, note 60, detach flag
                    0x00000000 });
            CHECK (got.empty());

            // Program change, status 0xc: with the bank valid flag (bit 0 of the first word) it is
            // Bank Select MSB (CC 0), LSB (CC 32), then the program; without, the program alone.
            feed ({ 0x40C00001,       // program change, channel 1, bank valid
                    0x05000102 });    // program 5, bank MSB 1, LSB 2
            CHECK (got.size() == 3 && got[0].first.isController() && got[0].first.getControllerNumber() == 0  && got[0].first.getControllerValue() == 1
                                   && got[1].first.isController() && got[1].first.getControllerNumber() == 32 && got[1].first.getControllerValue() == 2
                                   && got[2].first.isProgramChange() && got[2].first.getProgramChangeNumber() == 5 && got[2].second == -1);
            feed ({ 0x40C10000,       // program change, channel 2, no bank
                    0x07000000 });    // program 7
            CHECK (got.size() == 1 && got[0].first.isProgramChange() && got[0].first.getChannel() == 2 && got[0].first.getProgramChangeNumber() == 7);
            // The controllers MIDI 2.0 replaces with its own messages (0, 6, 32, 38, 98-101) are not passed on as controllers.
            feed ({ 0x40B00000, 0xFFFFFFFF });    // CC 0 as a plain controller
            CHECK (got.empty());
            feed ({ 0x40B00600, 0xFFFFFFFF });    // CC 6
            CHECK (got.empty());
            feed ({ 0x40B06500, 0xFFFFFFFF });    // CC 101
            CHECK (got.empty());
            // A malformed packet, its controller index with the top bit set: not MIDI, and goes no further.
            feed ({ 0x40B0CA00,       // CC "202"
                    0x12345678 });
            CHECK (got.empty());
            feed ({ 0x4090C000, 0xFFFF0000 });    // note "192"
            CHECK (got.empty());

            // MIDI 1.0 channel voice on a MIDI 2.0 endpoint, type 2: the bytes as they are, with no exact value.
            feed ({ 0x20B04A20 });    // type 2, group 0, CC 74 = 32
            CHECK (got.size() == 1 && got[0].first.isController() && got[0].first.getControllerNumber() == 74 && got[0].first.getControllerValue() == 32 && got[0].second == -1);
            feed ({ 0x20E00040 });    // pitch bend LSB 0, MSB 64: centre
            CHECK (got.size() == 1 && got[0].first.isPitchWheel() && got[0].first.getPitchWheelValue() == 8192 && got[0].second == -1);
            feed ({ 0x20903C64 });    // note on 60, velocity 100
            CHECK (got.size() == 1 && got[0].first.isNoteOn() && got[0].first.getVelocity() == 100 && got[0].second == -1);
            feed ({ 0x20D07F00 });    // channel pressure 127
            CHECK (got.size() == 1 && got[0].first.isChannelPressure() && got[0].first.getChannelPressureValue() == 127 && got[0].second == -1);

            // System real time, type 1: clock, start and stop come out as themselves (the engine, hearing no clock, lets them go).
            feed ({ 0x10F80000 });
            CHECK (got.size() == 1 && got[0].first.isMidiClock() && got[0].second == -1);
            feed ({ 0x10FA0000 });
            CHECK (got.size() == 1 && got[0].first.isMidiStart());
            feed ({ 0x10FC0000 });
            CHECK (got.size() == 1 && got[0].first.isMidiStop());
            // System exclusive, type 3: status (complete / begin / continue / end) and byte count in the third nibbles,
            // the data in the bytes after. One in a packet, then one over two packets, each a whole message.
            feed ({ 0x30047E7F,       // complete, 4 bytes: 7e 7f
                    0x09010000 });    //                    09 01
            CHECK (got.size() == 1 && got[0].first.isSysEx() && got[0].first.getSysExDataSize() == 4 && got[0].first.getSysExData()[2] == 0x09);
            feed ({ 0x30167E7F,       // begin, 6 bytes: 7e 7f
                    0x0D710100 });    //                 0d 71 01 00
            CHECK (got.empty());
            feed ({ 0x30320102,       // end, 2 bytes: 01 02
                    0x00000000 });
            CHECK (got.size() == 1 && got[0].first.isSysEx() && got[0].first.getSysExDataSize() == 8 && got[0].first.getSysExData()[7] == 0x02);
            // What has no MIDI 1.0 form at all: a utility NOOP (type 0), SysEx8 (type 5), flex data (type 0xd) and a stream message (type 0xf).
            feed ({ 0x00000000 });
            CHECK (got.empty());
            feed ({ 0x50030100, 0x7E7F0900, 0, 0 });
            CHECK (got.empty());
            feed ({ 0xD0100000, 0, 0, 0 });
            CHECK (got.empty());
            feed ({ 0xF0000000, 0, 0, 0 });
            CHECK (got.empty());
        }

        /* The same through the engine: the exact value reaches the keyboard's
           knobs, a mapping on pressure and on pitch bend, and what cannot be
           played stops short of the plugins. */
        {
            namespace ump = juce::universal_midi_packets;
            auto inject = [&] (std::vector<uint32> words) { engine.injectMidi2 (0, ump::View (words.data())); };

            // A knob the keyboard is told to send as a spare controller: its place in 24 bits, 0..1, beside the 7-bit value.
            engine.setInputAutoKnobs (0, true);
            listener.knobTurned = -1; listener.knobExact = -2.0f;
            inject ({ 0x40B00000u | (uint32) (SurfaceControls::autoKnobCC + 2) << 8, 0xFFFFFFFF });    // CC of knob 3 on channel 1, all the way up
            pump (50);
            CHECK (listener.knobTurned == 2 && listener.knobValue == 127 && listener.knobExact == 1.0f);
            inject ({ 0x40B00000u | (uint32) (SurfaceControls::autoKnobCC + 2) << 8, 0x80000000 });    // half way
            pump (50);
            CHECK (listener.knobValue == 64 && std::abs (listener.knobExact - 0.5f) < 1e-6f);
            inject ({ 0x40B00000u | (uint32) (SurfaceControls::autoKnobCC + 2) << 8, 0x00000000 });    // down
            pump (50);
            CHECK (listener.knobValue == 0 && listener.knobExact == 0.0f);
            // From MIDI 1.0 there is nothing exact to give.
            engine.injectMidi (0, MidiMessage::controllerEvent (1, SurfaceControls::autoKnobCC + 2, 90));
            pump (50);
            CHECK (listener.knobValue == 90 && listener.knobExact < 0.0f);
            engine.setInputAutoKnobs (0, false);

            // Channel pressure mapped to the parameter: a slow press within one 7-bit step still moves it.
            {
                MappingDef pm;
                pm.source = MappingDef::Source::ChannelPressure; pm.slot = 0; pm.paramId = target->id;
                pm.minValue = 0.25f; pm.maxValue = 0.75f;
                engine.addMapping (0, 0, pm);
                auto press = [&] (uint32 value)
                {
                    inject ({ 0x40D00000, value });    // channel pressure, channel 1
                    render (engine, 2);
                    float now = -1.0f;
                    CHECK (inst->fetchParameterValue (target->index, now));
                    return now;
                };
                const float low = press (0x41000000u), high = press (0x41ffffffu);
                const float wantLow = 0.25f + 0.5f * (float) (0x41000000u / 4294967295.0), wantHigh = 0.25f + 0.5f * (float) (0x41ffffffu / 4294967295.0);
                std::printf ("     MIDI 2.0 pressure: within one MIDI 1.0 step the parameter went %.5f -> %.5f (wanted %.5f -> %.5f)\n", low, high, wantLow, wantHigh);
                CHECK (std::abs (low - wantLow) < 2e-4f && std::abs (high - wantHigh) < 2e-4f && high > low + 0.001f);
                engine.removeMapping (0, 0, (int) engine.getSetup().inputs[0].programs[0].mappings.size() - 1);
            }
            // Pitch bend mapped to the parameter, 0..1: MIDI 1.0's centre is 8192 of 16383, a hair over half; MIDI 2.0's is half to the digit.
            {
                MappingDef bm;
                bm.source = MappingDef::Source::PitchBend; bm.slot = 0; bm.paramId = target->id;
                bm.minValue = 0.0f; bm.maxValue = 1.0f;
                engine.addMapping (0, 0, bm);
                auto read = [&] { render (engine, 2); float now = -1.0f; CHECK (inst->fetchParameterValue (target->index, now)); return now; };
                engine.injectMidi (0, MidiMessage::pitchWheel (1, 8192));
                const float centre1 = read();
                inject ({ 0x40E00000, 0x80000000 });    // pitch bend, channel 1, centre
                const float centre2 = read();
                inject ({ 0x40E00000, 0xC0000000 });    // three quarters up
                const float threeQuarters = read();
                std::printf ("     pitch bend centre: MIDI 1.0 %.6f, MIDI 2.0 %.6f; three quarters %.6f\n", centre1, centre2, threeQuarters);
                CHECK (std::abs (centre1 - 8192.0f / 16383.0f) < 1e-5f && std::abs (centre2 - 0.5f) < 1e-5f && std::abs (threeQuarters - 0.75f) < 1e-5f);
                engine.removeMapping (0, 0, (int) engine.getSetup().inputs[0].programs[0].mappings.size() - 1);
            }

            // Clock, a system exclusive, a per-note controller and a malformed controller: taken in, nothing to show for them.
            render (engine, 1);
            float before = -1.0f;
            CHECK (inst->fetchParameterValue (target->index, before));
            inject ({ 0x10F80000 });                    // clock
            inject ({ 0x10FA0000 });                    // start
            inject ({ 0x30047E7F, 0x09010000 });        // sysex
            inject ({ 0x40103C4A, 0xFFFFFFFF });        // per-note controller 74: not CC 74
            inject ({ 0x40B0CA00, 0x12345678 });        // CC "202"
            inject ({ 0x50030100, 0x7E7F0900, 0, 0 });  // sysex8
            render (engine, 2);
            float still = -1.0f;
            CHECK (inst->fetchParameterValue (target->index, still) && still == before);    // CC 74's mapping, untouched by any of them
        }

        /* A slow turn on a MIDI 2.0 keyboard, within one of MIDI 1.0's 128
           steps (0x41000000 and 0x41ffffff are both 32 of 127), still moves
           the plugin's parameter, while the plugin is sent MIDI 1.0. */
        {
            namespace ump = juce::universal_midi_packets;
            auto turn2 = [&] (uint32 value)
            {
                const auto p = ump::Factory::makeControlChangeV2 (0, 0, 74, value);
                engine.injectMidi2 (0, ump::View (p.data()));
                render (engine, 2);
                float now = -1.0f;
                CHECK (inst->fetchParameterValue (target->index, now));
                return now;
            };
            const float low = turn2 (0x41000000u), high = turn2 (0x41ffffffu);
            const float wantLow = 0.25f + 0.5f * (float) (0x41000000u / 4294967295.0), wantHigh = 0.25f + 0.5f * (float) (0x41ffffffu / 4294967295.0);
            std::printf ("     MIDI 2.0: within one MIDI 1.0 step the parameter went %.5f -> %.5f (wanted %.5f -> %.5f)\n", low, high, wantLow, wantHigh);
            CHECK (std::abs (low - wantLow) < 2e-4f && std::abs (high - wantHigh) < 2e-4f && high > low + 0.001f);
            // The same controller from MIDI 1.0 afterwards is its own 7 bits, not the last exact value.
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 74, 100));
            render (engine, 2);
            float seven = -1.0f;
            CHECK (inst->fetchParameterValue (target->index, seven) && std::abs (seven - (0.25f + 0.5f * 100.0f / 127.0f)) < 2e-4f);
        }

        /* A keyboard speaking MIDI 2.0, made in software (where the system's
           ALSA can make one): heard through its own MIDI 2.0 connection. */
        {
            namespace ump = juce::universal_midi_packets;
            auto session = ump::Endpoints::getInstance()->makeSession ("StageRig test");
            const auto block = ump::Block{}.withName ("Keys").withFirstGroup (0).withNumGroups (1).withEnabled (true)
                                           .withDirection (ump::BlockDirection::bidirectional);
            auto keys = session.createVirtualEndpoint ("StageRig MIDI 2 test keys", ump::DeviceInfo{}, "stagerig-test-1",
                                                       ump::PacketProtocol::MIDI_2_0, Span<const ump::Block> (&block, 1), ump::BlocksAreStatic::yes);
            String id;
            for (int tries = 0; tries < 40 && keys.isAlive() && id.isEmpty(); ++tries)
            {
                pump (50);
                if (const auto info = ump::Endpoints::getInstance()->getStaticDeviceInfo (keys.getId()))
                    id = info->getLegacyIdentifiersSrc()[0];
            }
            if (! keys.isAlive() || id.isEmpty())
                std::printf ("     MIDI 2.0: no virtual MIDI 2.0 keyboard can be made here; skipped\n");
            else
            {
                const auto before = engine.getSetup().inputs[0];
                /* As the system lists it, the way a player picks it: ALSA puts the block's name after the
                   keyboard's, and a port whose name is not the one saved is another device's by now. */
                MidiDeviceInfo listed;
                for (const auto& d : MidiInput::getAvailableDevices()) if (d.identifier == id) listed = d;
                CHECK (listed.name.startsWith ("StageRig MIDI 2 test keys"));
                engine.setInputMidiDevice (0, listed);
                std::printf ("     MIDI 2.0: test keyboard %s, MIDI 2.0 %d, heard as MIDI 2.0 %d\n", id.toRawUTF8(),
                             (int) Engine::isMidi2Device (id), (int) engine.isInputHeardAsMidi2 (0));
                CHECK (Engine::isMidi2Device (id) && engine.isInputHeardAsMidi2 (0));
                auto out = session.connectOutput (keys.getId());
                auto turn = [&] (uint32 value)
                {
                    ump::Packets p;
                    p.add (ump::Factory::makeControlChangeV2 (0, 0, 74, value));
                    out.send (p.begin(), p.end());
                    pump (100);
                    render (engine, 2);
                    float now = -1.0f;
                    CHECK (inst->fetchParameterValue (target->index, now));
                    return now;
                };
                // 0x41000000 and 0x41ffffff are both 32 of 127 in MIDI 1.0.
                const float low = turn (0x41000000u), high = turn (0x41ffffffu);
                const float wantLow = 0.25f + 0.5f * (float) (0x41000000u / 4294967295.0), wantHigh = 0.25f + 0.5f * (float) (0x41ffffffu / 4294967295.0);
                std::printf ("     MIDI 2.0: within one MIDI 1.0 step the parameter went %.5f -> %.5f (wanted %.5f -> %.5f)\n", low, high, wantLow, wantHigh);
                CHECK (std::abs (low - wantLow) < 2e-4f && std::abs (high - wantHigh) < 2e-4f && high > low + 0.001f);

                // Heard as MIDI 1.0 at the input's asking: the same turn is one step.
                engine.setInputMidi1Only (0, true);
                CHECK (! engine.isInputHeardAsMidi2 (0));
                const float low1 = turn (0x41000000u), high1 = turn (0x41ffffffu);
                std::printf ("     MIDI 2.0 heard as MIDI 1.0: %.5f -> %.5f\n", low1, high1);
                CHECK (std::abs (low1 - high1) < 1e-5f && std::abs (low1 - (0.25f + 0.5f * 32.0f / 127.0f)) < 2e-4f);
                engine.setInputMidi1Only (0, false);
                engine.setInputMidiDevice (0, MidiDeviceInfo (before.midiDeviceName, before.midiDeviceIdentifier));
            }
        }
    }

    // --- a MIDI device is known by its name, and followed as it comes and goes ---------------
    {
        auto infoOf = [] (const String& name) { for (const auto& d : MidiInput::getAvailableDevices()) if (d.name == name) return d; return MidiDeviceInfo(); };
        auto waitFor = [] (std::function<bool()> done) { for (int i = 0; i < 40 && ! done(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50); return done(); };
        const auto before = engine.getSetup().inputs[0];
        auto a = MidiOutput::createNewDevice ("StageRig Test Keys A"), b = MidiOutput::createNewDevice ("StageRig Test Keys B");
        if (a != nullptr && b != nullptr && waitFor ([&] { return infoOf ("StageRig Test Keys B").identifier.isNotEmpty(); }))
        {
            const auto infoA = infoOf ("StageRig Test Keys A"), infoB = infoOf ("StageRig Test Keys B");
            // An old port number now belonging to another device: the name decides.
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Test Keys A", infoB.identifier));
            engine.refreshMidiDevices();
            CHECK (engine.getSetup().inputs[0].midiDeviceIdentifier == infoA.identifier);
            // Switched on after the input was set up: found with nobody pressing Rescan.
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Test Keys C", "no-such-port"));
            auto c = MidiOutput::createNewDevice ("StageRig Test Keys C");
            CHECK (c != nullptr);
            String idC;
            CHECK (waitFor ([&] { idC = infoOf ("StageRig Test Keys C").identifier; return idC.isNotEmpty() && engine.getSetup().inputs[0].midiDeviceIdentifier == idC; }));
        }
        else std::printf ("     no virtual MIDI devices here; device following skipped\n");
        engine.setInputMidiDevice (0, MidiDeviceInfo (before.midiDeviceName, before.midiDeviceIdentifier));
    }

    // --- two keyboards of one name stay two; a keyboard gone mid-note lets go of it --------
    {
        auto idsOf = [] (const String& name) { StringArray ids; for (const auto& d : MidiInput::getAvailableDevices()) if (d.name == name) ids.add (d.identifier); return ids; };
        auto waitFor = [] (std::function<bool()> done) { for (int i = 0; i < 60 && ! done(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50); return done(); };
        const auto before0 = engine.getSetup().inputs[0];
        while ((int) engine.getSetup().inputs.size() < 2) engine.addInput ("Lower");
        const auto before1 = engine.getSetup().inputs[1];

        auto t1 = MidiOutput::createNewDevice ("StageRig Twin");
        auto t2 = MidiOutput::createNewDevice ("StageRig Twin");
        if (t1 != nullptr && t2 != nullptr && waitFor ([&] { return idsOf ("StageRig Twin").size() == 2; }))
        {
            const auto ids = idsOf ("StageRig Twin");
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Twin", ids[0]));
            engine.setInputMidiDevice (1, MidiDeviceInfo ("StageRig Twin", ids[1]));
            // The second twin unplugged and back under a new port number.
            t2.reset();
            CHECK (waitFor ([&] { return idsOf ("StageRig Twin").size() == 1; }));
            t2 = MidiOutput::createNewDevice ("StageRig Twin");
            // Back, perhaps under its old number, perhaps a new one: either way on its own keyboard again.
            CHECK (waitFor ([&] { const auto now = idsOf ("StageRig Twin");
                                  const auto in1 = engine.getSetup().inputs[1].midiDeviceIdentifier;
                                  return now.size() == 2 && now.contains (in1) && in1 != engine.getSetup().inputs[0].midiDeviceIdentifier; }));
            std::printf ("     twins: input 1 on %s, input 2 on %s\n", engine.getSetup().inputs[0].midiDeviceIdentifier.toRawUTF8(),
                         engine.getSetup().inputs[1].midiDeviceIdentifier.toRawUTF8());
            CHECK (engine.getSetup().inputs[0].midiDeviceIdentifier == ids[0]);
            CHECK (engine.getSetup().inputs[1].midiDeviceIdentifier != engine.getSetup().inputs[0].midiDeviceIdentifier);
        }
        else std::printf ("     no virtual MIDI devices here; twins skipped\n");
        /* The twins stay plugged in to the end of this block, and so do the pads below:
           a port this program makes under a number another of its ports just freed is
           not heard, because JUCE joins a program's own ports up without ALSA and keeps
           the old one. Keyboards that are other programs are fine (checked below with
           STAGERIG_TEST_PYTHON_MIDO), so this is the test's own ports, not StageRig. */
        std::vector<std::unique_ptr<MidiOutput>> keptPlugged;
        keptPlugged.push_back (std::move (t1)); keptPlugged.push_back (std::move (t2));

        /* A keyboard's extra controller (a pad box, a footswitch): what it
           sends arrives on the keyboard's input, on the keyboard's channel,
           whatever channel the box sends on; taken off, it is not heard. */
        {
            auto pads = MidiOutput::createNewDevice ("StageRig Test Pads");
            // Longer than the others: a port just enabled can take a while to deliver its first messages.
            auto waitLong = [] (std::function<bool()> done) { for (int i = 0; i < 200 && ! done(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50); return done(); };
            if (pads != nullptr && waitFor ([&] { return idsOf ("StageRig Test Pads").size() == 1; }))
            {
                engine.setInputMidiDevice (0, MidiDeviceInfo());
                engine.setInputChannel (0, 3);
                engine.setInputExtraDevices (0, { "StageRig Test Pads" });
                CHECK (engine.getSetup().inputs[0].extraDeviceNames == StringArray { "StageRig Test Pads" });
                CHECK (waitFor ([&] { return engine.getInputExtraDevicesHeard (0).contains ("StageRig Test Pads"); }));
                // Channel 10 from the box, held with the sustain pedal: heard on the keyboard's channel 3.
                const bool delivers = waitLong ([&] { pads->sendMessageNow (MidiMessage::noteOn (10, 60, (uint8) 100));
                                      pads->sendMessageNow (MidiMessage::controllerEvent (10, 64, 127));
                                      render (engine, 1); return engine.isHoldingNotes (0); });
                CHECK (delivers);
                std::printf ("     an extra controller on channel 10, heard on the keyboard's channel 3 (port %s)\n", idsOf ("StageRig Test Pads")[0].toRawUTF8());
                pads->sendMessageNow (MidiMessage::controllerEvent (10, 64, 0));
                pads->sendMessageNow (MidiMessage::noteOff (10, 60));
                CHECK (waitLong ([&] { render (engine, 1); return ! engine.isHoldingNotes (0); }));

                /* Its program changes: moved to the keyboard's channel like the rest,
                   until Arrive on names a channel -- then they keep the channel the box
                   sends them on, for Arrive on to judge. Read off the MIDI monitor, with
                   Respond to Program Change off so that no sound changes under the tests. */
                if (delivers)      // a virtual port that delivers nothing says nothing about channels
                {
                    engine.setInputRespondToProgramChange (0, false);
                    engine.setMidiMonitor (true);
                    std::vector<Engine::MidiSeen> seen;
                    auto mark = engine.readMidiSeen (seen, 0);
                    auto lastProgramChange = [&] () -> const Engine::MidiSeen*
                    {
                        seen.clear(); engine.readMidiSeen (seen, mark);
                        for (auto it = seen.rbegin(); it != seen.rend(); ++it) if (it->message.isProgramChange()) return &*it;
                        return nullptr;
                    };
                    CHECK (waitLong ([&] { pads->sendMessageNow (MidiMessage::programChange (10, 4));
                                          auto* m = lastProgramChange(); return m != nullptr && m->message.getProgramChangeNumber() == 4; }));
                    if (auto* m = lastProgramChange())
                        CHECK (m->movedToChannel == 3 && m->message.getChannel() == 10 && m->controller == "StageRig Test Pads");
                    engine.setInputProgramChangeChannel (0, 2);
                    CHECK (waitLong ([&] { pads->sendMessageNow (MidiMessage::programChange (10, 6));
                                          auto* m = lastProgramChange(); return m != nullptr && m->message.getProgramChangeNumber() == 6; }));
                    if (auto* m = lastProgramChange())
                        CHECK (m->movedToChannel == 0 && m->message.getChannel() == 10);      // channel 10 stays channel 10: not channel 2
                    std::printf ("     an extra controller's program change: keeps its own channel once Arrive on names one\n");
                    engine.setMidiMonitor (false);
                    /* The program changes were sent until one was seen, so more are on
                       their way: let them all arrive while they still change nothing, or
                       a late one moves input 0 off its sound under every check after. */
                    for (int k = 0; k < 25; ++k) { render (engine, 1); pump (20); }
                    engine.setInputProgramChangeChannel (0, InputDef::pcChannelSameAsNotes);
                    engine.setInputRespondToProgramChange (0, true);
                    for (int k = 0; k < 10; ++k) { render (engine, 1); pump (20); }
                    CHECK (engine.getSetup().inputs[0].currentProgram == 0);
                }

                // Saved with the input.
                CHECK (InputDef::fromVar (engine.getSetup().inputs[0].toVar()).extraDeviceNames == StringArray { "StageRig Test Pads" });

                engine.setInputExtraDevices (0, {});
                CHECK (engine.getInputExtraDevicesHeard (0).isEmpty());
                for (int k = 0; k < 20; ++k)
                {
                    pads->sendMessageNow (MidiMessage::noteOn (10, 62, (uint8) 100));
                    pads->sendMessageNow (MidiMessage::controllerEvent (10, 64, 127));
                    render (engine, 1);
                }
                CHECK (! engine.isHoldingNotes (0));
                pads->sendMessageNow (MidiMessage::controllerEvent (10, 64, 0));
                pads->sendMessageNow (MidiMessage::noteOff (10, 62));
                engine.setInputChannel (0, 0);
            }
            else std::printf ("     no virtual MIDI devices here; extra controllers skipped\n");
            keptPlugged.push_back (std::move (pads));
        }

        auto held = MidiOutput::createNewDevice ("StageRig Held Keys");
        String idH;
        if (held != nullptr && waitFor ([&] { idH = idsOf ("StageRig Held Keys")[0]; return idH.isNotEmpty(); }))
        {
            std::printf ("     held keys on port %s\n", idH.toRawUTF8());
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Held Keys", idH));
            engine.setInputChannel (0, 0);
            // Sent until held: the port may still be opening when the first one goes.
            CHECK (waitFor ([&] { held->sendMessageNow (MidiMessage::noteOn (1, 60, (uint8) 100));
                                  held->sendMessageNow (MidiMessage::controllerEvent (1, 64, 127));
                                  render (engine, 1); return engine.isHoldingNotes (0); }));
            held.reset();            // pulled out with the key and the pedal down
            const bool released = waitFor ([&] { render (engine, 1); return ! engine.isHoldingNotes (0); });
            std::printf ("     a keyboard gone mid-note: %s\n", released ? "its note and pedal let go" : "STILL HELD");
            CHECK (released);
        }
        else std::printf ("     no virtual MIDI devices here; held-note release skipped\n");

        /* Keyboards that are other programs, as real ones are: one goes, another
           arrives under the port number it had, and is heard. (The virtual ports
           above live in this program, which JUCE joins up without ALSA.)
           STAGERIG_TEST_PYTHON_MIDO: a python with mido and python-rtmidi. */
        if (const char* py = std::getenv ("STAGERIG_TEST_PYTHON_MIDO"); py != nullptr && *py != 0)
        {
            auto playing = [py] (const String& name)
            {
                auto cp = std::make_unique<ChildProcess>();
                const String code = "import mido,time\np=mido.open_output('" + name + "',virtual=True)\n"
                                    "while True:\n p.send(mido.Message('note_on',note=60,velocity=100)); "
                                    "p.send(mido.Message('control_change',control=64,value=127)); time.sleep(0.05)\n";
                cp->start (StringArray { py, "-c", code });
                return cp;
            };
            auto idOf = [&idsOf] (const String& name) { const auto ids = idsOf (name); return ids.isEmpty() ? String() : ids[0]; };
            auto waitLong = [] (std::function<bool()> done) { for (int i = 0; i < 200 && ! done(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50); return done(); };
            engine.setInputChannel (0, 0);
            engine.setInputExtraDevices (0, {});
            String idA, idB;
            auto a = playing ("StageRig Other A");
            CHECK (waitLong ([&] { idA = idOf ("StageRig Other A"); return idA.isNotEmpty(); }));
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Other A", idA));
            CHECK (waitLong ([&] { render (engine, 1); return engine.isHoldingNotes (0); }));
            a->kill(); a.reset();
            CHECK (waitLong ([&] { render (engine, 1); return idOf ("StageRig Other A").isEmpty() && ! engine.isHoldingNotes (0); }));
            auto b = playing ("StageRig Other B");
            CHECK (waitLong ([&] { idB = idOf ("StageRig Other B"); return idB.isNotEmpty(); }));
            engine.setInputMidiDevice (0, MidiDeviceInfo ("StageRig Other B", idB));
            const bool heardB = waitLong ([&] { render (engine, 1); return engine.isHoldingNotes (0); });
            std::printf ("     another program's keyboard on %s, then one on %s: %s\n", idA.toRawUTF8(), idB.toRawUTF8(), heardB ? "heard" : "NOT HEARD");
            CHECK (heardB);
            b->kill(); b.reset();
            waitLong ([&] { render (engine, 1); return ! engine.isHoldingNotes (0); });
        }

        engine.setInputMidiDevice (0, MidiDeviceInfo (before0.midiDeviceName, before0.midiDeviceIdentifier));
        engine.setInputMidiDevice (1, MidiDeviceInfo (before1.midiDeviceName, before1.midiDeviceIdentifier));
    }

    // --- MIDI sent to a device follows it when it comes back under another port number -------
    {
        struct Counter : MidiInputCallback
        {
            std::atomic<int> got { 0 };
            void handleIncomingMidiMessage (MidiInput*, const MidiMessage& m) override { if (m.isController()) got++; }
        };
        auto outIdOf = [] (const String& name) { for (const auto& d : MidiOutput::getAvailableDevices()) if (d.name == name) return d.identifier; return String(); };
        auto waitFor = [] (std::function<bool()> done) { for (int i = 0; i < 60 && ! done(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50); return done(); };
        Counter first, second;
        auto synth = MidiInput::createNewDevice ("StageRig Test Synth", &first);
        String oldId;
        if (synth != nullptr && waitFor ([&] { oldId = outIdOf ("StageRig Test Synth"); return oldId.isNotEmpty(); }))
        {
            synth->start();
            engine.sendMidiToDevice (oldId, "StageRig Test Synth", MidiMessage::controllerEvent (1, 7, 100));
            CHECK (waitFor ([&] { return first.got.load() > 0; }));
            // A placeholder takes its old number, then the synth comes back under a new one.
            synth.reset();
            CHECK (waitFor ([&] { return outIdOf ("StageRig Test Synth").isEmpty(); }));
            auto stand = MidiInput::createNewDevice ("StageRig Placeholder", &first);
            synth = MidiInput::createNewDevice ("StageRig Test Synth", &second);
            synth->start();
            String newId;
            CHECK (waitFor ([&] { newId = outIdOf ("StageRig Test Synth"); return newId.isNotEmpty() && newId != oldId; }));
            engine.refreshMidiDevices();
            engine.sendMidiToDevice (oldId, "StageRig Test Synth", MidiMessage::controllerEvent (1, 7, 90));    // as a saved cue has it
            const bool followed = waitFor ([&] { return second.got.load() > 0; });
            std::printf ("     MIDI to a synth back under %s (was %s): %s\n", newId.toRawUTF8(), oldId.toRawUTF8(), followed ? "arrives" : "LOST");
            CHECK (followed);
        }
        else std::printf ("     no virtual MIDI devices here; output following skipped\n");
    }

    // --- a pedal on the instrument itself: on / off, toggled, and a level ------------------
    {
        MappingDef onOff;
        onOff.source = MappingDef::Source::CC; onOff.number = 80; onOff.slot = 0; onOff.paramId = "#on"; onOff.paramName = "On / off";
        engine.addMapping (0, 0, onOff);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 0));
        render (engine, 2);
        pump (50);
        std::printf ("     CC 80 = 0 -> instrument enabled %d\n", (int) engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        CHECK (! engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 127));
        render (engine, 2);
        pump (50);
        CHECK (engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        engine.removeMapping (0, 0, (int) engine.getSetup().inputs[0].programs[0].mappings.size() - 1);

        MappingDef tog = onOff; tog.number = 81; tog.paramId = "#toggle";
        engine.addMapping (0, 0, tog);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));           // press: off
        render (engine, 2);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 0));             // release: nothing
        render (engine, 2);
        pump (50);
        CHECK (! engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));           // press again: on
        render (engine, 2);
        pump (50);
        std::printf ("     CC 81 pressed twice -> instrument enabled %d\n", (int) engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        CHECK (engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        // Teaching the same switch to something else: the press that is learned does not also flip this layer.
        engine.setLearnArmed (true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));
        render (engine, 2);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 0));
        render (engine, 2);
        pump (50);
        CHECK (! engine.isLearnArmed());
        CHECK (engine.getSetup().inputs[0].programs[0].slots[0].enabled);
        engine.removeMapping (0, 0, (int) engine.getSetup().inputs[0].programs[0].mappings.size() - 1);

        MappingDef lev = onOff; lev.number = 82; lev.paramId = "#level";
        engine.addMapping (0, 0, lev);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 82, 64));            // halfway up the fader: about -24 dB
        render (engine, 2);
        pump (50);
        std::printf ("     CC 82 = 64 -> level %.1f dB\n", engine.getSetup().inputs[0].programs[0].slots[0].gainDb);
        CHECK (std::abs (engine.getSetup().inputs[0].programs[0].slots[0].gainDb + 24.0f) < 1.5f);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 82, 106));           // 0 dB
        render (engine, 2);
        pump (50);
        CHECK (std::abs (engine.getSetup().inputs[0].programs[0].slots[0].gainDb) < 1.0f);
        engine.removeMapping (0, 0, (int) engine.getSetup().inputs[0].programs[0].mappings.size() - 1);
        engine.setSlotGainDb (0, 0, 0, 0.0f);
    }

    // --- the looper: a bar of playing goes round on its own ---------------------------------
    {
        auto peakBlock = [&]
        {
            AudioBuffer<float> b (2, kBlock);
            b.clear();
            engine.renderBlockForTesting (b.getArrayOfWritePointers(), 2, kBlock);
            return b.getMagnitude (0, kBlock);
        };
        engine.setTempoBpm (120.0);                                      // a bar is two seconds
        const int blocksPerBar = (int) std::ceil (engine.getSampleRate() * 2.0 / kBlock);
        CHECK (engine.getLoopState (0) == Engine::LoopState::empty);
        engine.loopPedal (0);                                            // record
        render (engine, 1);
        CHECK (engine.getLoopState (0) == Engine::LoopState::recording);
        engine.injectMidi (0, MidiMessage::noteOn (1, 64, (uint8) 100));
        render (engine, 10);
        engine.injectMidi (0, MidiMessage::noteOff (1, 64));
        render (engine, blocksPerBar - 11);
        engine.injectMidi (0, MidiMessage::noteOn (1, 67, (uint8) 100));  // a second note, still down when the loop closes
        render (engine, 2);
        engine.loopPedal (0);                                            // play: one bar, the nearest
        render (engine, 1);
        engine.injectMidi (0, MidiMessage::noteOff (1, 67));
        std::printf ("     loop: state %d, %d bar(s)\n", (int) engine.getLoopState (0), engine.getLoopBars (0));
        CHECK (engine.getLoopState (0) == Engine::LoopState::playing && engine.getLoopBars (0) == 1);
        // Round it goes: in the second pass the note sounds again with nothing played.
        render (engine, blocksPerBar - 2);
        float loud = 0.0f;
        for (int b = 0; b < 12; ++b) loud = jmax (loud, peakBlock());
        std::printf ("     the loop playing the note again: peak %.3f\n", loud);
        CHECK (loud > 0.01f);
        /* The note that was still down when the loop closed has its note-off at
           the loop's last sample now, so each pass lets it go: at the end of a
           pass the program is quiet again rather than holding it for ever. */
        render (engine, blocksPerBar - 14);
        float seam = 0.0f;
        for (int b = 0; b < 2; ++b) seam = jmax (seam, peakBlock());
        render (engine, 8);
        float afterSeam = 0.0f;
        for (int b = 0; b < 2; ++b) afterSeam = jmax (afterSeam, peakBlock());
        std::printf ("     around the seam: %.3f then %.3f (the held note is let go, the loop's note restarts)\n", seam, afterSeam);
        engine.loopStop (0);
        render (engine, 30);
        float quiet = 0.0f;
        for (int b = 0; b < 4; ++b) quiet = jmax (quiet, peakBlock());
        std::printf ("     stopped: peak %.4f\n", quiet);
        CHECK (engine.getLoopState (0) == Engine::LoopState::stopped && quiet < 0.01f);
        engine.loopClear (0);
        render (engine, 1);
        CHECK (engine.getLoopState (0) == Engine::LoopState::empty && engine.getLoopBars (0) == 0);

        // An input added while running is made the same way as one loaded: its looper works too.
        const int added = engine.addInput ("Added while running");
        engine.loopPedal (added);
        render (engine, 1);
        CHECK (engine.getLoopState (added) == Engine::LoopState::recording);
        engine.loopClear (added);
        render (engine, 1);
        engine.removeInput (added);
    }

    // --- learn ------------------------------------------------------------------------
    engine.setLearnArmed (true);
    engine.injectMidi (0, MidiMessage::controllerEvent (1, 11, 64));
    pump (50);
    CHECK (! engine.isLearnArmed());
    CHECK (listener.learnInput == 0 && listener.learnSource == MappingDef::Source::CC && listener.learnNumber == 11);

    // --- program change via MIDI ------------------------------------------------------
    engine.injectMidi (0, MidiMessage::programChange (1, 5));
    pump (50);
    CHECK (listener.programChangedInput == 0 && listener.programChangedTo == 5);
    CHECK (engine.getSetup().inputs[0].currentProgram == 5);
    CHECK (engine.isProgramLoaded (0, 5));
    CHECK (engine.isProgramLoaded (0, 0));                  // still releasing
    render (engine, 20);                                     // > 0.1 s tail
    pump (1600);                                             // housekeeping tick unloads it
    CHECK (! engine.isProgramLoaded (0, 0));
    // Definition of program 0 survives unloading, with captured plugin state.
    CHECK (engine.getSetup().inputs[0].programs[0].slots.size() == 1);
    CHECK (engine.getSetup().inputs[0].programs[0].slots[0].state.getSize() > 0);

    // Program 5 is empty: notes produce silence.
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    CHECK (render (engine, 10) < 1e-4f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));

    // Switching back reloads program 0 from its definition and it plays again.
    engine.selectProgram (0, 0);
    settle();
    CHECK (engine.isProgramLoaded (0, 0));
    CHECK (engine.isPluginAlive (0, 0, 0));
    CHECK (engine.getSetup().inputs[0].programs[0].mappings.size() == 1);
    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
    const float again = render (engine, 20);
    std::printf ("     rms after reload: %f\n", again);
    CHECK (again > 0.01f);
    engine.injectMidi (0, MidiMessage::noteOff (1, 60));

    // --- preload mode loads every used program ----------------------------------------
    CHECK (engine.addSlot (0, 7, synth, err));               // program 7 not loaded: def only
    CHECK (! engine.isProgramLoaded (0, 7));
    engine.setPreloadAllPrograms (true);
    pump (1600);
    settle();
    CHECK (engine.isProgramLoaded (0, 7));
    CHECK (engine.isPluginAlive (0, 7, 0));

    // --- copy / clear / removeSlot ------------------------------------------------------
    engine.copyProgram (0, 0, 9);
    settle();
    CHECK (engine.getSetup().inputs[0].programs[9].slots.size() == 1);
    CHECK (engine.getSetup().inputs[0].programs[9].mappings.size() == 1);
    {
        // A ready sound added alongside: its instruments after the sound's own, its mappings,
        // knobs and own-device actions moved with them; its whole-sound effects left out.
        ProgramDef add = engine.getSetup().inputs[0].programs[0];
        add.name = "Layer";
        add.mappings[0].slot = 0;
        add.effects.push_back (add.slots[0].effects.empty() ? EffectDef() : add.slots[0].effects[0]);
        SoundMessage m; m.slot = 0; add.messages = { m };
        SoundMessage port; port.slot = -1; add.messages.push_back (port);
        const auto before = engine.getSetup().inputs[0].programs[9];
        const int leftOut = engine.addProgramAlongside (0, 9, add);
        settle();
        const auto& p9 = engine.getSetup().inputs[0].programs[9];
        std::printf ("     alongside: %d slots, %d mappings, %d messages, %d left out\n",
                     (int) p9.slots.size(), (int) p9.mappings.size(), (int) p9.messages.size(), leftOut);
        CHECK (p9.slots.size() == 2 && p9.mappings.size() == 2 && p9.mappings[1].slot == 1);
        CHECK (p9.messages.size() == 2 && p9.messages[0].slot == 1 && p9.messages[1].slot == -1);
        CHECK (leftOut == 1 && p9.effects.size() == before.effects.size());
        CHECK (p9.name == (before.name.isNotEmpty() ? before.name : String ("Layer")));
        CHECK (engine.isPluginAlive (0, 9, 1) || ! engine.isProgramLoaded (0, 9));
        engine.removeSlot (0, 9, 1);                      // taking it back moves nothing of the sound's own
        CHECK (p9.slots.size() == 1 && p9.mappings.size() == 1 && p9.mappings[0].slot == 0 && p9.messages.size() == 1);
    }
    engine.clearProgram (0, 9);
    settle();
    CHECK (engine.getSetup().inputs[0].programs[9].isEmpty());
    engine.removeSlot (0, 0, 0);
    CHECK (engine.getSetup().inputs[0].programs[0].slots.empty());
    CHECK (engine.getSetup().inputs[0].programs[0].mappings.empty());   // mapping to removed slot gone
    CHECK (render (engine, 4) >= 0.0f);                       // still renders fine

    // --- panic + save round trip ----------------------------------------------------------
    engine.panic();
    render (engine, 2);
    TemporaryFile setupTmp (".stagerig.json");
    CHECK (engine.captureSetup().saveToFile (setupTmp.getFile()).wasOk());
    Setup reloaded;
    CHECK (Setup::loadFromFile (setupTmp.getFile(), reloaded).wasOk());
    CHECK (reloaded.inputs[0].programs[7].slots.size() == 1 && reloaded.inputs[0].programs[7].slots[0].plugin.name == synth.name);
    CHECK (reloaded.preloadAllPrograms);

    // --- effect chains ----------------------------------------------------------------------
    {
        // Pick a Calf effect with a controllable input level; fall back to any effect.
        PluginDescription fx; bool haveFx = false;
        for (auto& d : host.getKnownPlugins().getTypes())
            if (! d.isInstrument && d.name.containsIgnoreCase ("Stereo Tools")) { fx = d; haveFx = true; }
        if (! haveFx)
            for (auto& d : host.getKnownPlugins().getTypes())
                if (! d.isInstrument && d.name.containsIgnoreCase ("Compressor")) { fx = d; haveFx = true; break; }
        CHECK (haveFx);
        if (haveFx)
        {
            std::printf ("     using effect: %s\n", fx.name.toRawUTF8());
            engine.setPreloadAllPrograms (false);
            engine.selectProgram (0, 0);
            settle();
            CHECK (engine.addSlot (0, 0, synth, err));
            settle();
            CHECK (engine.isPluginAlive (0, 0, 0));

            // Baseline level, instrument only.
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            render (engine, 10);
            const float dry = render (engine, 10);
            std::printf ("     dry rms: %f\n", dry);
            CHECK (dry > 0.01f);

            // Slot insert chain: audio must still pass with the effect in place.
            CHECK (engine.addEffect (0, 0, 0, fx, err));
            settle();
            if (err.isNotEmpty()) std::printf ("     addEffect error: %s\n", err.toRawUTF8());
            CHECK (engine.getSetup().inputs[0].programs[0].slots[0].effects.size() == 1);
            auto* fxInst = engine.getPlugin (0, 0, 0, 0);
            CHECK (fxInst != nullptr && fxInst->isAlive());
            render (engine, 5);
            const float wet = render (engine, 10);
            std::printf ("     rms through slot effect: %f\n", wet);
            CHECK (wet > 0.01f);

            // Find a level/gain parameter and turn it down: output must drop.
            const ParamInfo* level = nullptr;
            if (fxInst != nullptr)
                for (auto& p : fxInst->getParameters())
                {
                    const auto n = p.name;
                    if (n.containsIgnoreCase ("Level In") || n.containsIgnoreCase ("Input Gain") || n.containsIgnoreCase ("Input Level")) { level = &p; break; }
                }
            if (level == nullptr && fxInst != nullptr)
                for (auto& p : fxInst->getParameters())
                    if (p.name.containsIgnoreCase ("Level Out") || p.name.containsIgnoreCase ("Output")) { level = &p; break; }
            CHECK (level != nullptr);
            if (level != nullptr)
            {
                std::printf ("     effect level parameter: '%s'\n", level->name.toRawUTF8());
                const String levelId = level->id;

                // Via a mapping to the effect (slot 0, effect 0): CC 7 -> level, min 0.
                MappingDef m;
                m.source = MappingDef::Source::CC; m.number = 7; m.slot = 0; m.effect = 0;
                m.paramId = levelId; m.minValue = 0.0f; m.maxValue = 1.0f;
                engine.addMapping (0, 0, m);
                engine.injectMidi (0, MidiMessage::controllerEvent (1, 7, 0));
                render (engine, 5);
                const float muted = render (engine, 10);
                std::printf ("     rms with effect level at min: %f\n", muted);
                CHECK (muted < wet * 0.2f);

                // Bypass restores the dry signal even though the level is still down.
                engine.setEffectBypassed (0, 0, 0, 0, true);
                CHECK (engine.getSetup().inputs[0].programs[0].slots[0].effects[0].bypassed);
                render (engine, 5);
                const float bypassed = render (engine, 10);
                std::printf ("     rms with effect bypassed: %f\n", bypassed);
                CHECK (bypassed > 0.01f);
                engine.setEffectBypassed (0, 0, 0, 0, false);

                // Removing the effect drops its mapping and leaves the instrument alone.
                engine.removeEffect (0, 0, 0, 0);
                level = nullptr;   // its process is gone with the effect
                CHECK (engine.getSetup().inputs[0].programs[0].slots[0].effects.empty());
                CHECK (engine.getSetup().inputs[0].programs[0].mappings.empty());
                render (engine, 5);
                CHECK (render (engine, 10) > 0.01f);

                // Program-level chain: same effect after the mix, mapped via slot == -1.
                CHECK (engine.addEffect (0, 0, -1, fx, err));
                settle();
                CHECK (engine.getSetup().inputs[0].programs[0].effects.size() == 1);
                auto* progFx = engine.getPlugin (0, 0, -1, 0);
                CHECK (progFx != nullptr && progFx->isAlive());
                if (progFx != nullptr)
                {
                    const int pLevel = progFx->findParameterIndex (levelId);
                    CHECK (pLevel >= 0);
                    float unity = 0.0f;
                    if (pLevel >= 0) progFx->fetchParameterValue (pLevel, unity);
                    MappingDef pm = m; pm.slot = -1; pm.effect = 0; pm.number = 8;
                    engine.addMapping (0, 0, pm);
                    render (engine, 5);
                    CHECK (render (engine, 10) > 0.01f);
                    engine.injectMidi (0, MidiMessage::controllerEvent (1, 8, 0));
                    render (engine, 5);
                    const float progMuted = render (engine, 10);
                    std::printf ("     rms with program effect level at min: %f\n", progMuted);
                    CHECK (progMuted < wet * 0.2f);
                    if (pLevel >= 0) progFx->setParameterValue (pLevel, unity);   // back to unity gain
                    render (engine, 2);
                }

                // Reordering: add a second program effect, move it first, mapping follows.
                CHECK (engine.addEffect (0, 0, -1, fx, err));
                settle();
                engine.moveEffect (0, 0, -1, 1, 0);
                CHECK (engine.getSetup().inputs[0].programs[0].mappings.size() == 1);
                CHECK (engine.getSetup().inputs[0].programs[0].mappings[0].effect == 1);   // the mapped one moved to index 1
                engine.removeEffect (0, 0, -1, 0);
                CHECK (engine.getSetup().inputs[0].programs[0].mappings[0].effect == 0);

                /* Ready effects: the chain kept as it is set, with the knob on it,
                   then added to another chain -- here the instrument's own. */
                if (auto* keptFx = engine.getPlugin (0, 0, -1, 0))
                {
                    const int kLevel = keptFx->findParameterIndex (levelId);
                    float before = 0.0f;
                    keptFx->fetchParameterValue (kLevel, before);
                    keptFx->setParameterValue (kLevel, 0.3f);
                    settle();
                    render (engine, 5);     // the plugin takes a setting in as it plays
                    std::vector<EffectDef> keptEffects;
                    std::vector<MappingDef> keptMaps;
                    CHECK (engine.captureEffects (0, 0, -1, keptEffects, keptMaps));
                    CHECK (keptEffects.size() == 1 && keptEffects[0].state.getSize() > 0 && keptMaps.size() == 1 && keptMaps[0].effect == 0);
                    const auto fxDir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-effects-test-" + String (Time::currentTimeMillis()));
                    const auto fxFile = EffectChains::myEffectsFolder (fxDir).getChildFile (String ("Kept") + EffectChains::extension);
                    String keepErr;
                    CHECK (EffectChains::write (fxFile, "Kept", "Dynamics", "", keptEffects, keptMaps, keepErr));
                    const auto listed = EffectChains::installed (fxDir, engine.getPluginHost());
                    bool found = false;
                    for (const auto& i : listed) found = found || (i.file == fxFile && i.name == "Kept" && i.kind == "Dynamics" && i.needs.isEmpty());
                    CHECK (found);
                    ProgramDef notASound;       // a sound it is not: an older StageRig, and this one's sound reader, turn it away
                    StringArray l0;
                    CHECK (! SoundFiles::read (fxFile, fxDir, engine.getPluginHost(), notASound, l0, keepErr));
                    String gotName;
                    std::vector<EffectDef> gotEffects;
                    std::vector<MappingDef> gotMaps;
                    StringArray fxLeft;
                    CHECK (EffectChains::read (fxFile, fxDir, engine.getPluginHost(), gotName, gotEffects, gotMaps, fxLeft, keepErr));
                    CHECK (gotName == "Kept" && gotEffects.size() == 1 && gotMaps.size() == 1 && fxLeft.isEmpty());
                    CHECK (engine.addEffects (0, 0, 0, gotEffects, gotMaps) == 1);
                    settle();
                    const auto& prog = engine.getSetup().inputs[0].programs[0];
                    CHECK (prog.slots[0].effects.size() == 1 && prog.mappings.size() == 2);
                    CHECK (prog.mappings.back().slot == 0 && prog.mappings.back().effect == 0 && prog.mappings.back().number == 8);
                    if (auto* addedFx = engine.getPlugin (0, 0, 0, 0))
                    {
                        float got = -1.0f;
                        addedFx->fetchParameterValue (addedFx->findParameterIndex (levelId), got);
                        std::printf ("     ready effects: level kept at 0.3 came back as %f\n", got);
                        CHECK (std::abs (got - 0.3f) < 0.02f);
                    }
                    else CHECK (false);
                    /* Its panel: one knob of the player's own turning the level between two
                       ends, and a switch that is the effect on or off; kept with the chain,
                       and following the effect when another is put in front of it. */
                    {
                        PanelKnob knob, sw;
                        knob.name = "Drive"; knob.cc = 21;
                        PanelKnob::Target lt; lt.effect = 0; lt.paramId = levelId; lt.paramName = "Level"; lt.minValue = 0.2f; lt.maxValue = 0.6f;
                        knob.targets = { lt };
                        sw.name = "In"; sw.isSwitch = true; sw.value = 1.0f;
                        PanelKnob::Target ot; ot.effect = 0; ot.paramId = "#on";
                        sw.targets = { ot };
                        engine.setPanel (0, 0, 0, { knob, sw });
                        CHECK (engine.getPanel (0, 0, 0).size() == 2 && engine.getPanel (0, 0, -1).empty());
                        auto* pFx = engine.getPlugin (0, 0, 0, 0);
                        const int pl = pFx != nullptr ? pFx->findParameterIndex (levelId) : -1;
                        auto levelNow = [&] { float v = -1.0f; if (pFx != nullptr) pFx->fetchParameterValue (pl, v); return v; };
                        engine.setPanelKnob (0, 0, 0, 0, 1.0f);
                        CHECK (std::abs (levelNow() - 0.6f) < 0.02f);
                        engine.setPanelKnob (0, 0, 0, 0, 0.0f);
                        CHECK (std::abs (levelNow() - 0.2f) < 0.02f);
                        engine.setPanelKnob (0, 0, 0, 1, 0.0f);
                        CHECK (engine.getSetup().inputs[0].programs[0].slots[0].effects[0].bypassed);
                        engine.setPanelKnob (0, 0, 0, 1, 1.0f);
                        CHECK (! engine.getSetup().inputs[0].programs[0].slots[0].effects[0].bypassed);
                        // The keyboard's knob it was given: CC 21 at the top is the knob at the top
                        engine.injectMidi (0, MidiMessage::controllerEvent (1, 21, 127));
                        render (engine, 5);
                        std::printf ("     panel knob from CC 21: level %f\n", levelNow());
                        CHECK (std::abs (levelNow() - 0.6f) < 0.02f);
                        pump (150);
                        CHECK (std::abs (engine.getPanel (0, 0, 0)[0].value - 1.0f) < 0.01f);       // the knob on the screen went with it
                        // Kept and read back, the panel comes too; added after another effect, it points at its own
                        std::vector<EffectDef> pe; std::vector<MappingDef> pm; std::vector<PanelKnob> pp;
                        CHECK (engine.captureEffects (0, 0, 0, pe, pm, &pp));
                        CHECK (pp.size() == 2);
                        const auto panelFile = fxFile.getSiblingFile (String ("Panel") + EffectChains::extension);
                        CHECK (EffectChains::write (panelFile, "Panel", "Dynamics", "", pe, pm, keepErr, pp));
                        std::vector<PanelKnob> gp;
                        StringArray pLeft;
                        CHECK (EffectChains::read (panelFile, fxDir, engine.getPluginHost(), gotName, pe, pm, pLeft, keepErr, nullptr, nullptr, &gp));
                        CHECK (gp.size() == 2 && gp[0].name == "Drive" && gp[0].cc == 21 && gp[0].targets.size() == 1 && gp[1].isSwitch && gp[1].targets[0].isOnOff());
                        CHECK (engine.addEffects (0, 0, 0, pe, {}, gp) == 1);
                        settle();
                        const auto all = engine.getPanel (0, 0, 0);
                        CHECK (all.size() == 4 && all[2].targets.size() == 1 && all[2].targets[0].effect == 1 && all[3].targets[0].effect == 1);
                        // The first effect goes: its knobs stay, turning nothing, and the second's follow it down
                        engine.removeEffect (0, 0, 0, 0);
                        const auto after = engine.getPanel (0, 0, 0);
                        CHECK (after.size() == 4 && after[0].targets.empty() && after[2].targets.size() == 1 && after[2].targets[0].effect == 0);
                        // A setup written and read holds the panel
                        const auto round = ProgramDef::fromVar (engine.getSetup().inputs[0].programs[0].toVar());
                        CHECK (round.panel.size() == 4 && round.panel[2].name == "Drive" && round.panel[2].targets[0].maxValue == 0.6f);
                        engine.setPanel (0, 0, 0, {});
                        CHECK (engine.getPanel (0, 0, 0).empty());
                    }
                    // One whose plugin is nowhere: nothing to add, and it says what is missing
                    auto gone = keptEffects;
                    gone[0].plugin.name = "Nowhere Comp"; gone[0].plugin.fileOrIdentifier = "urn:nowhere:comp"; gone[0].plugin.pluginFormatName = "LV2";
                    gone[0].plugin.uniqueId = gone[0].plugin.deprecatedUid = 0;
                    const auto goneFile = fxFile.getSiblingFile (String ("Gone") + EffectChains::extension);
                    CHECK (EffectChains::write (goneFile, "Gone", "Dynamics", "", gone, keptMaps, keepErr));
                    fxLeft.clear();
                    CHECK (! EffectChains::read (goneFile, fxDir, engine.getPluginHost(), gotName, gotEffects, gotMaps, fxLeft, keepErr));
                    CHECK (fxLeft.size() == 1 && keepErr.contains ("Nowhere Comp"));
                    for (const auto& i : EffectChains::installed (fxDir, engine.getPluginHost()))
                        if (i.file == goneFile) CHECK (i.needs.size() == 1 && i.needs[0] == "Nowhere Comp");
                    fxDir.deleteRecursively();
                    engine.removeEffect (0, 0, 0, 0);
                    CHECK (engine.getSetup().inputs[0].programs[0].mappings.size() == 1);
                    keptFx->setParameterValue (kLevel, before);
                    settle();
                }
                else CHECK (false);
            }

            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            render (engine, 20);

            // Effects survive a save/load round trip, including on the program chain.
            TemporaryFile fxTmp (".stagerig.json");
            CHECK (engine.captureSetup().saveToFile (fxTmp.getFile()).wasOk());
            Setup rl;
            CHECK (Setup::loadFromFile (fxTmp.getFile(), rl).wasOk());
            CHECK (rl.inputs[0].programs[0].effects.size() == 1);
            CHECK (rl.inputs[0].programs[0].effects[0].plugin.name == fx.name);
            CHECK (rl.inputs[0].programs[0].mappings.size() == 1 && rl.inputs[0].programs[0].mappings[0].slot == -1);

            // Loading that setup rebuilds the chain live.
            engine.loadSetup (rl);
            settle();
            CHECK (engine.isPluginAlive (0, 0, -1, 0));
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            render (engine, 10);
            const float afterLoad = render (engine, 10);
            std::printf ("     rms after reloading setup with chain: %f\n", afterLoad);
            CHECK (afterLoad > 0.01f);
            CHECK (afterLoad < dry * 1.5f);   // effect state (unity gain) survived the round trip
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            render (engine, 20);
        }
    }

    // --- mapping suggestions ------------------------------------------------------------------
    {
        engine.setPreloadAllPrograms (false);
        engine.selectProgram (0, 30);
        settle();
        CHECK (engine.addSlot (0, 30, synth, err));
        settle();
        auto* mono = engine.getPlugin (0, 30, 0);
        CHECK (mono != nullptr && mono->isAlive());
        if (mono != nullptr)
        {
            auto byNames = suggestMappingsFromNames (mono->getParameters());
            std::printf ("     %d name-based suggestions for %s:\n", (int) byNames.size(), synth.name.toRawUTF8());
            for (auto& sg : byNames)
                std::printf ("       %-12s -> %-28s (%s)\n", sg.mapping.sourceDescription().toRawUTF8(), sg.mapping.paramName.toRawUTF8(), sg.reason.toRawUTF8());

            auto find = [&] (int cc) -> const MappingSuggestion* { for (auto& sg : byNames) if (sg.mapping.number == cc) return &sg; return nullptr; };
            CHECK (find (74) != nullptr && find (74)->mapping.paramName.containsIgnoreCase ("cutoff"));
            CHECK (find (71) != nullptr && find (71)->mapping.paramName.containsIgnoreCase ("reso"));
            CHECK (find (73) != nullptr && find (73)->mapping.paramName.containsIgnoreCase ("attack"));
            CHECK (find (72) != nullptr && find (72)->mapping.paramName.containsIgnoreCase ("release"));
            CHECK (find (5)  != nullptr && find (5)->mapping.paramName.containsIgnoreCase ("portamento"));
            CHECK (find (1) == nullptr);                          // mod wheel is left to the plugin

            // No CC and no parameter is used twice.
            std::set<int> ccs; std::set<String> ids;
            for (auto& sg : byNames) { ccs.insert (sg.mapping.number); ids.insert (sg.mapping.paramId); }
            CHECK (ccs.size() == byNames.size() && ids.size() == byNames.size());

            // Full pipeline without a template: same set, targeted at slot 0, skipping existing ones.
            auto& templates = host.getMappingTemplates();
            CHECK (! templates.has (synth));
            std::vector<MappingDef> existing;
            existing.push_back (find (74)->mapping); existing.back().slot = 0; existing.back().effect = -1;
            auto pipeline = suggestMappings (mono->getParameters(), synth, templates, 0, -1, existing);
            CHECK (pipeline.size() == byNames.size() - 1);
            for (auto& sg : pipeline) { CHECK (sg.mapping.slot == 0 && sg.mapping.effect == -1); CHECK (sg.mapping.number != 74); }

            // Template: save two mappings, one of them for a parameter that doesn't exist.
            std::vector<MappingDef> tmpl;
            MappingDef a; a.number = 20; a.paramId = find (74)->mapping.paramId; a.minValue = 0.1f; a.maxValue = 0.9f;
            MappingDef b; b.number = 21; b.paramId = "sym:does_not_exist";
            tmpl.push_back (a); tmpl.push_back (b);
            templates.set (synth, tmpl);
            CHECK (templates.has (synth));
            auto fromTemplate = suggestMappings (mono->getParameters(), synth, templates, 2, 1, {});
            CHECK (fromTemplate.size() == 1);
            if (fromTemplate.size() == 1)
            {
                CHECK (fromTemplate[0].mapping.number == 20 && fromTemplate[0].mapping.slot == 2 && fromTemplate[0].mapping.effect == 1);
                CHECK (std::abs (fromTemplate[0].mapping.minValue - 0.1f) < 1e-6f);
                CHECK (fromTemplate[0].mapping.paramName.containsIgnoreCase ("cutoff"));
            }
            // Persisted: a fresh instance reads the same file.
            MappingTemplates reloaded (settings.getFile().getSiblingFile ("mapping-templates.json"));
            CHECK (reloaded.has (synth) && reloaded.get (synth).size() == 2);
            templates.remove (synth);
            CHECK (! templates.has (synth));
        }
        engine.clearProgram (0, 30);
        settle();
    }

    // --- helper environment -----------------------------------------------------------------
    {
        std::vector<char*> envp;
        auto env = RemotePlugin::buildHelperEnvironment (envp);
        CHECK (envp.size() == env.size() + 1 && envp.back() == nullptr);
        String path;
        int pathEntries = 0;
        for (auto& e : env) if (String (e).startsWith ("PATH=")) { path = String (e).substring (5); ++pathEntries; }
        CHECK (pathEntries == 1);
        const auto localBin = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/bin");
        if (localBin.getChildFile ("wine").existsAsFile())
        {
            std::printf ("     ~/.local/bin/wine shim present: PATH starts with %s\n", StringArray::fromTokens (path, ":", {})[0].toRawUTF8());
            CHECK (StringArray::fromTokens (path, ":", {})[0] == localBin.getFullPathName());
        }
        for (auto& e : env) if (String (e).startsWith ("WINELOADER=")) std::printf ("     %s\n", e.c_str());
    }

    // --- scanner robustness -----------------------------------------------------------------
    {
        using HR = PluginHost::HelperResult;
        // A helper that never finishes must be killed at the timeout, not waited for.
        String out;
        auto t0 = Time::getMillisecondCounterHiRes();
        const auto r1 = PluginHost::runHelperWithTimeout (File ("/bin/sleep"), StringArray { "30" }, 600, 100, [] { return false; }, out);
        const auto ms1 = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("     hung helper: result %d after %.0f ms\n", (int) r1, ms1);
        CHECK (r1 == HR::timedOut && ms1 < 2000.0);

        // A stop request (dialog closing) gives the child a grace period, then kills it.
        t0 = Time::getMillisecondCounterHiRes();
        const auto r2 = PluginHost::runHelperWithTimeout (File ("/bin/sleep"), StringArray { "30" }, 60000, 300,
                                                          [t0] { return Time::getMillisecondCounterHiRes() - t0 > 250.0; }, out);
        const auto ms2 = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("     stopped helper: result %d after %.0f ms\n", (int) r2, ms2);
        CHECK (r2 == HR::stopped && ms2 > 500.0 && ms2 < 2000.0);

        // A stop request while the child is about to finish still yields its output.
        t0 = Time::getMillisecondCounterHiRes();
        const auto r4 = PluginHost::runHelperWithTimeout (File ("/bin/sh"), StringArray { "-c", "sleep 0.5; echo late-result" }, 60000, 5000,
                                                          [] { return true; }, out);
        CHECK (r4 == HR::finished && out.trim() == "late-result");

        // Output is collected completely from a process that finishes.
        const auto r3 = PluginHost::runHelperWithTimeout (File ("/bin/echo"), StringArray { "hello", "scanner" }, 5000, 100, [] { return false; }, out);
        CHECK (r3 == HR::finished && out.trim() == "hello scanner");

        // A hard stop (application exiting) ignores the grace period.
        t0 = Time::getMillisecondCounterHiRes();
        const auto r5 = PluginHost::runHelperWithTimeout (File ("/bin/sleep"), StringArray { "30" }, 60000, 45000, [] { return false; }, out,
                                                          [t0] { return Time::getMillisecondCounterHiRes() - t0 > 200.0; });
        const auto ms5 = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("     hard-stopped helper: result %d after %.0f ms\n", (int) r5, ms5);
        CHECK (r5 == HR::stopped && ms5 < 1500.0);

        // Nothing left behind.
        ChildProcess pgrep;
        pgrep.start (StringArray { "pgrep", "-P", String ((int) ::getpid()), "sleep" });
        CHECK (pgrep.readAllProcessOutput().trim().isEmpty());

        // Real bridged VST3s, if this machine has them (yabridge + Wine): replay exactly
        // what PluginListComponent does -- four pool threads, and as soon as one runs
        // out of files the pool is torn down with removeAllJobs (true, ...), which asks
        // the still-running probes to exit. Nothing may end up blacklisted.
        // Any yabridge bundles this machine has; skipped where there are none.
        File yabridgeDir (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3/yabridge"));
        // STAGERIG_TEST_NO_BRIDGED_SCAN=1 leaves out scanning every bridged plugin: minutes, more when one hangs on a licence dialog
        if (yabridgeDir.isDirectory() && std::getenv ("STAGERIG_TEST_NO_BRIDGED_SCAN") == nullptr)
        {
            AudioPluginFormat* vst3 = nullptr;
            for (auto* fmt : host.getFormatManager().getFormats()) if (fmt->getName() == "VST3") vst3 = fmt;

            /* Plugins the rig's owner switched off (Remove in the Plugins window
               puts them on the rig's blacklist) stay off here too: a bridged
               plugin with no licence puts a dialog on the desktop each time it
               is probed. STAGERIG_TEST_SKIP_PLUGINS names more, by substring,
               separated by colons. */
            StringArray skipped;
            {
                File settingsFile = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("StageRig/StageRig.settings");
                if (const char* dir = std::getenv ("STAGERIG_SETTINGS_DIR"); dir != nullptr && *dir != 0) settingsFile = File (dir).getChildFile ("StageRig.settings");
                if (auto xml = parseXML (settingsFile))
                    for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
                        if (v->getStringAttribute ("name") == "pluginList")
                            if (auto* kp = v->getChildByName ("KNOWNPLUGINS"))
                                for (auto* b : kp->getChildWithTagNameIterator ("BLACKLISTED")) skipped.add (b->getStringAttribute ("id"));
                if (const char* more = std::getenv ("STAGERIG_TEST_SKIP_PLUGINS"); more != nullptr && *more != 0)
                    for (const auto& part : StringArray::fromTokens (String (more), ":", ""))
                        for (const auto& bundle : yabridgeDir.findChildFiles (File::findFilesAndDirectories, true, "*.vst3"))
                            if (part.isNotEmpty() && bundle.getFileName().containsIgnoreCase (part)
                                && (bundle.getParentDirectory().getFileName() == "yabridge" || bundle.getParentDirectory().getParentDirectory().getFileName() == "yabridge"
                                    || (bundle.isDirectory() && bundle.getChildFile ("Contents").isDirectory())))     // a bundle further down (KORG/Contents/x86_64-win/TRITON.vst3)
                                skipped.addIfNotAlreadyThere (bundle.getFullPathName());     // the bundle, not the DLL inside it
            }
            for (const auto& f : skipped) std::printf ("     (skipping %s: switched off on this rig)\n", File (f).getFileName().toRawUTF8());

            KnownPluginList list;
            list.setCustomScanner (std::make_unique<PluginHost::OutOfProcessScanner>());
            for (const auto& f : skipped) list.addToBlacklist (f);
            TemporaryFile dmp (".txt");
            PluginDirectoryScanner ds (list, *vst3, FileSearchPath (yabridgeDir.getFullPathName()), true, dmp.getFile(), false);
            /* Bundles whose Windows plugin is currently missing (being reinstalled)
               can't load. Counted recursively, because the scanner searches that
               way: yabridge puts a vendor folder beside the bundles when a plugin
               installs into one (Steinberg/HALion Sonic.vst3), and counting only
               the top level made the scanner look like it had found one too many. */
            int expected = 0;
            for (const auto& bundle : yabridgeDir.findChildFiles (File::findFilesAndDirectories, true, "*.vst3"))
            {
                /* A VST3 bundle is a directory that itself ends in .vst3 and
                   contains Contents/, so a recursive search also turns up the
                   Windows DLL inside each one. Those are not plugins to scan. */
                if (bundle.getParentDirectory().getFileName() != "yabridge"
                    && bundle.getParentDirectory().getParentDirectory().getFileName() != "yabridge")
                    continue;

                if (skipped.contains (bundle.getFullPathName())) continue;
                if (PluginHost::brokenBridgeTarget (bundle.getFullPathName()).isEmpty()) ++expected;
                else std::printf ("     (skipping %s: bridge target missing)\n", bundle.getFileName().toRawUTF8());
            }

            struct Job : public ThreadPoolJob
            {
                Job (PluginDirectoryScanner& s, std::atomic<bool>& f) : ThreadPoolJob ("scan"), ds (s), finished (f) {}
                JobStatus runJob() override
                {
                    String name;
                    while (! finished.load() && ds.scanNextFile (true, name) && ! shouldExit()) {}
                    finished.store (true);
                    return jobHasFinished;
                }
                PluginDirectoryScanner& ds; std::atomic<bool>& finished;
            };
            std::atomic<bool> finished { false };
            t0 = Time::getMillisecondCounterHiRes();
            {
                ThreadPool pool (ThreadPoolOptions{}.withNumberOfThreads (4));
                for (int i = 0; i < 4; ++i) pool.addJob (new Job (ds, finished), true);
                while (! finished.load()) Thread::sleep (20);
                pool.removeAllJobs (true, 60000);        // what ~Scanner does
            }
            std::printf ("     dialog-style scan of %s: %d plugin(s) expected, %d found, %d blacklisted, %d failed, %.1f s\n",
                         yabridgeDir.getFullPathName().toRawUTF8(), expected, list.getNumTypes(),
                         list.getBlacklistedFiles().size(), ds.getFailedFiles().size(), (Time::getMillisecondCounterHiRes() - t0) / 1000.0);
            for (auto& b : list.getBlacklistedFiles()) if (! skipped.contains (b)) std::printf ("       BLACKLISTED %s\n", b.toRawUTF8());
            // A probe stopped by the teardown may legitimately yield nothing (it will be
            // scanned next time); what must never happen is a blacklist entry.
            CHECK (list.getBlacklistedFiles().size() == skipped.size());
            /* One bundle can hold more than one plugin -- a VST3 "shell" exposes
               several, and at least one here does -- so the count found may
               exceed the number of bundles. What matters is that nothing went
               missing: every bundle produced something, or is accounted for as
               a failure. */
            CHECK (list.getNumTypes() + ds.getFailedFiles().size() >= expected);
            CHECK (list.getNumTypes() >= 1);

            // The app-owned background scanner (what the Plugins window uses).
            auto& sc = host.getScanner();
            for (const auto& f : skipped) host.getKnownPlugins().addToBlacklist (f);
            CHECK (! sc.isScanning());
            CHECK (sc.startScan (*vst3, FileSearchPath (yabridgeDir.getFullPathName())));
            CHECK (sc.isScanning());
            CHECK (! sc.startScan (*vst3, FileSearchPath (yabridgeDir.getFullPathName())));   // busy
            t0 = Time::getMillisecondCounterHiRes();
            double lastReport = 0.0;
            /* Long enough for a real library. Each bridged plugin is a Wine
               subprocess that can take a second or more, so a hundred of them
               is minutes, not seconds -- and a timeout here reads as a scanner
               that stopped working rather than one that was still going. */
            const double scanBudgetMs = jmax (120000.0, 3000.0 * (double) expected);
            while (sc.isScanning() && Time::getMillisecondCounterHiRes() - t0 < scanBudgetMs)
            {
                pump (50);
                const auto el = Time::getMillisecondCounterHiRes() - t0;
                if (el - lastReport > 5000.0)
                {
                    lastReport = el;
                    std::printf ("       ... %.0f s: progress %.2f, current '%s'\n", el / 1000.0, sc.getProgress(), sc.getCurrentFile().toRawUTF8());
                }
            }
            int fromYabridge = 0;
            for (auto& d : host.getKnownPlugins().getTypes()) if (d.fileOrIdentifier.startsWith (yabridgeDir.getFullPathName())) ++fromYabridge;
            std::printf ("     background scanner: %d/%d yabridge plugins, %d newly blacklisted, %d failed, %.1f s\n",
                         fromYabridge, expected, sc.getNewlyBlacklistedFiles().size(), sc.getFailedFiles().size(), (Time::getMillisecondCounterHiRes() - t0) / 1000.0);
            CHECK (! sc.isScanning());
            CHECK (sc.getNewlyBlacklistedFiles().isEmpty());
            CHECK (fromYabridge >= expected);      // shells can exceed one per bundle
        }
    }

    // --- crash isolation --------------------------------------------------------------------
    {
        engine.setPreloadAllPrograms (false);
        engine.selectProgram (0, 40);
        settle();
        CHECK (engine.addSlot (0, 40, synth, err));
        settle();
        auto* victim = engine.getPlugin (0, 40, 0);
        CHECK (victim != nullptr && victim->isAlive());
        if (victim != nullptr && victim->isAlive())
        {
            /* No host may hold another host's control socket. The pair is made
               on one loader thread while others are spawning; a copy that
               leaked into a sibling would keep the socket from ever reaching
               end-of-file when its owner dies. */
            {
                ChildProcess pgrep;
                pgrep.start (StringArray { "pgrep", "-P", String ((int) ::getpid()), "-f", "plugin-host" });
                auto hosts = StringArray::fromLines (pgrep.readAllProcessOutput().trim());
                auto socketInodes = [] (const String& pidText)
                {
                    std::set<String> out;
                    for (auto& f : File ("/proc/" + pidText.trim() + "/fd").findChildFiles (File::findFiles, false))
                    {
                        char buf[64] = {};
                        const auto n = ::readlink (f.getFullPathName().toRawUTF8(), buf, sizeof (buf) - 1);
                        if (n > 0 && String (buf).startsWith ("socket:")) out.insert (String (buf));
                    }
                    return out;
                };
                int shared = 0;
                for (auto& a : hosts)
                {
                    char buf[64] = {};
                    const auto n = ::readlink (("/proc/" + a.trim() + "/fd/3").toRawUTF8(), buf, sizeof (buf) - 1);
                    if (n <= 0) continue;
                    const String control (buf);
                    for (auto& b : hosts)
                        if (b != a && socketInodes (b).count (control) > 0) ++shared;
                }
                std::printf ("     %d plugin hosts; control sockets leaked into siblings: %d\n", hosts.size(), shared);
                CHECK (hosts.size() >= 2);
                CHECK (shared == 0);
            }

            /* A host that stops answering is put down after the state timeout,
               not left to cost every later request the same wait. Freeze it:
               alive, silent, like a bridged plugin whose Wine half has died. */
            {
                const auto frozen = victim->getHostPid();
                CHECK (frozen > 0);
                ::kill (frozen, SIGSTOP);
                MemoryBlock mb;
                const auto t0 = Time::getMillisecondCounterHiRes();
                const bool got = victim->getState (mb, 1500);
                const auto ms = Time::getMillisecondCounterHiRes() - t0;
                std::printf ("     frozen host: getState returned %s after %.0f ms; %s\n", got ? "state" : "failure", ms,
                             victim->getLastError().toRawUTF8());
                CHECK (! got);
                CHECK (ms >= 1400 && ms < 4000);
                CHECK (! victim->isAlive());
                CHECK (victim->getHostPid() == -1);
                CHECK (::kill (frozen, 0) != 0 && errno == ESRCH);     // killed and reaped, not a zombie
                const int restartsBefore = engine.getAutoRestartCount();
                pump (300);
                CHECK (engine.getAutoRestartCount() == restartsBefore + 1);   // on its way back by itself
                engine.reloadPlugin (0, 40, 0);                              // a Reload pressed meanwhile is harmless
                settle();
                victim = engine.getPlugin (0, 40, 0);
                CHECK (victim != nullptr && victim->isAlive());
            }

            /* A host that dies while something else still holds its end of the
               control socket -- no end-of-file will ever arrive -- is still
               noticed within a moment, from the process table. */
           #if HAVE_PIDFD
            if (victim != nullptr && victim->isAlive())
            {
                const auto doomed = victim->getHostPid();
                const int pidfd = (int) ::syscall (SYS_pidfd_open, doomed, 0u);
                const int held  = pidfd >= 0 ? (int) ::syscall (SYS_pidfd_getfd, pidfd, 3, 0u) : -1;
                if (held < 0)
                {
                    std::printf ("     skip held-socket check (pidfd_getfd: %s)\n", strerror (errno));
                }
                else
                {
                    ::kill (doomed, SIGKILL);
                    MemoryBlock mb;
                    const auto t0 = Time::getMillisecondCounterHiRes();
                    const bool got = victim->getState (mb, 10000);
                    const auto ms = Time::getMillisecondCounterHiRes() - t0;
                    std::printf ("     killed host with its socket held open: getState returned %s after %.0f ms; %s\n",
                                 got ? "state" : "failure", ms, victim->getLastError().toRawUTF8());
                    CHECK (! got);
                    CHECK (ms < 3000);
                    CHECK (! victim->isAlive());
                    CHECK (victim->getHostPid() == -1);
                    ::close (held);
                    pump (300);
                    engine.reloadPlugin (0, 40, 0);
                    settle();
                    victim = engine.getPlugin (0, 40, 0);
                    CHECK (victim != nullptr && victim->isAlive());
                }
                if (pidfd >= 0) ::close (pidfd);
            }
           #endif
        }
        if (victim != nullptr && victim->isAlive())
        {
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            CHECK (render (engine, 10) > 0.01f);

            // Find and kill our plugin host children the hard way, like a plugin crash would.
            ChildProcess pgrep;
            pgrep.start (StringArray { "pgrep", "-P", String ((int) ::getpid()), "-f", "plugin-host" });
            auto pids = StringArray::fromLines (pgrep.readAllProcessOutput().trim());
            std::printf ("     %d plugin host processes running; killing them all\n", pids.size());
            CHECK (pids.size() >= 1);
            for (auto& pidText : pids)
                if (pidText.trim().isNotEmpty()) ::kill ((pid_t) pidText.getIntValue(), SIGKILL);

            /* The crash is noticed and the plugin is started again by
               itself -- no Reload pressed. `victim` is the old process's
               client, freed by the restart: not touched from here. */
            const int restartsBefore = engine.getAutoRestartCount();
            pump (300);
            CHECK (engine.getAutoRestartCount() > restartsBefore);   // on its way back, or back already

            // The engine keeps rendering (silence from the dead slot) instead of hanging.
            CHECK (render (engine, 5) < 1e-4f);

            settle();
            CHECK (engine.isPluginAlive (0, 40, 0));
            CHECK (engine.getAutoRestartCount() >= 1);
            std::printf ("     after crash: restarted by itself (%d automatic restarts so far)\n", engine.getAutoRestartCount());
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            const float back = render (engine, 20);
            std::printf ("     rms after reload of crashed plugin: %f\n", back);
            CHECK (back > 0.01f);
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            render (engine, 10);
        }
        engine.clearProgram (0, 40);

        /* A host stuck inside the plugin's processing -- alive, never dying,
           silent for the rest of the night -- is noticed by the watchdog and
           restarted. Stopped with SIGSTOP while a block is in flight. Then a
           plugin that keeps dying is left off after the per-minute limit
           instead of restarting for ever. A fresh program, so the earlier
           deaths do not count against it. */
        engine.selectProgram (0, 41);
        settle();
        CHECK (engine.addSlot (0, 41, synth, err));
        settle();
        if (auto* stuck = engine.getPlugin (0, 41, 0); stuck != nullptr && stuck->isAlive())
        {
            const auto frozen = stuck->getHostPid();
            const int before = engine.getAutoRestartCount();
            ::kill (frozen, SIGSTOP);
            render (engine, 3);                               // a block goes in and never comes back
            const auto t0 = Time::getMillisecondCounterHiRes();
            while (engine.getAutoRestartCount() == before && Time::getMillisecondCounterHiRes() - t0 < Engine::stalledPluginMs + 4000)
            {
                render (engine, 1);
                pump (100);
            }
            const auto ms = Time::getMillisecondCounterHiRes() - t0;
            std::printf ("     stuck host: restarted after %.0f ms\n", ms);
            CHECK (engine.getAutoRestartCount() == before + 1);
            CHECK (ms >= Engine::stalledPluginMs - 1000);
            CHECK (::kill (frozen, 0) != 0 && errno == ESRCH);
            settle();
            CHECK (engine.isPluginAlive (0, 41, 0));
            CHECK (engine.getPlugin (0, 41, 0) != nullptr && engine.getPlugin (0, 41, 0)->getHostPid() != frozen);
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            CHECK (render (engine, 20) > 0.01f);
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            render (engine, 10);

            // Two more deaths use up the minute's restarts; the next is left off.
            for (int k = 0; k < Engine::maxAutoRestartsPerMinute; ++k)
            {
                auto* p = engine.getPlugin (0, 41, 0);
                if (p == nullptr || ! p->isAlive()) break;
                ::kill (p->getHostPid(), SIGKILL);
                pump (300);
                settle();
            }
            std::printf ("     after %d deaths in a minute: %s\n", Engine::maxAutoRestartsPerMinute + 1,
                         engine.isPluginAlive (0, 41, 0) ? "still restarting (wrong)" : "left off");
            CHECK (! engine.isPluginAlive (0, 41, 0));
            CHECK (! engine.hasPendingLoads());
            engine.reloadPlugin (0, 41, 0);                   // Reload by hand still works
            settle();
            CHECK (engine.isPluginAlive (0, 41, 0));
        }
        else CHECK (false);
        engine.clearProgram (0, 41);
        engine.selectProgram (0, 0);
        settle();
        settle();
    }

    // --- optional: write a demo setup for eyeballing the UI ----------------------------------
    if (auto outPath = SystemStats::getEnvironmentVariable ("STAGERIG_TEST_WRITE_SETUP", {}); outPath.isNotEmpty())
    {
        PluginDescription fx; bool haveFx = false;
        for (auto& d : host.getKnownPlugins().getTypes())
            if (! d.isInstrument && (d.name.containsIgnoreCase ("Stereo Tools") || d.name.containsIgnoreCase ("Reverb"))) { fx = d; haveFx = true; }
        Setup demo = Setup::makeDefault();
        auto& prog = demo.inputs[0].programs[0];
        prog.name = "Demo Lead";
        SlotDef sd; sd.plugin = synth; sd.gainDb = -3.0f; sd.lowKey = 48;
        if (haveFx) { EffectDef e; e.plugin = fx; sd.effects.push_back (e); e.bypassed = true; sd.effects.push_back (e); }
        prog.slots.push_back (sd);
        SlotDef pad = sd; pad.effects.clear(); pad.transpose = -12; pad.highKey = 47; pad.lowKey = 0;
        prog.slots.push_back (pad);
        if (haveFx) { EffectDef e; e.plugin = fx; prog.effects.push_back (e); }
        MappingDef mm; mm.number = 74; mm.slot = 0; mm.effect = -1; mm.paramId = "sym:cutoff"; mm.paramName = "Cutoff";
        prog.mappings.push_back (mm);
        if (haveFx) { MappingDef fm; fm.number = 7; fm.slot = -1; fm.effect = 0; fm.paramId = "sym:level_in"; fm.paramName = "Input Gain"; prog.mappings.push_back (fm); }
        demo.inputs[0].programs[3].name = "Organ split";
        CHECK (demo.saveToFile (File (outPath)).wasOk());
        std::printf ("     demo setup written to %s\n", outPath.toRawUTF8());
    }

    // --- optional: an arbitrary VST3 (e.g. a yabridge-bridged plugin) --------------------
    // STAGERIG_TEST_VST3=/path/to/Plugin.vst3 loads it, plays a note and renders blocks;
    // this reproduces the multi-out / inactive-bus crash seen with Kontakt via yabridge.
    if (auto vst3Path = SystemStats::getEnvironmentVariable ("STAGERIG_TEST_VST3", {}); vst3Path.isNotEmpty())
    {
        // A tempo no default would produce, so the helper's report proves this
        // value reached the plugin rather than 120 being a coincidence.
        engine.setTempoBpm (137.0);

        // STAGERIG_TEST_FORMAT=CLAP loads a plugin of that format instead.
        const auto formatName = SystemStats::getEnvironmentVariable ("STAGERIG_TEST_FORMAT", "VST3");
        AudioPluginFormat* vst3 = nullptr;
        for (auto* f : host.getFormatManager().getFormats())
            if (f->getName() == formatName) vst3 = f;
        CHECK (vst3 != nullptr);
        if (vst3 != nullptr)
        {
            OwnedArray<PluginDescription> found;
            host.getKnownPlugins().scanAndAddFile (vst3Path, true, found, *vst3);
            CHECK (found.size() > 0);
            if (found.size() > 0)
            {
                const PluginDescription desc (*found[0]);
                std::printf ("     extra VST3: %s (%s)\n", desc.name.toRawUTF8(), desc.manufacturerName.toRawUTF8());
                engine.setPreloadAllPrograms (false);
                engine.selectProgram (0, 20);
                settle();
                CHECK (engine.addSlot (0, 20, desc, err));
                settle();
                if (err.isNotEmpty()) std::printf ("     addSlot error: %s\n", err.toRawUTF8());
                if (auto* x = engine.getPlugin (0, 20, 0); x != nullptr && x->isAlive())
                {
                    std::printf ("     loaded in its own process: %s, %d parameters\n", x->getName().toRawUTF8(), (int) x->getParameters().size());
                    {
                        // VST3 MIDI controller proxies: the helper asks IMidiMapping which copy is which channel.
                        int proxies = 0, vol1 = -1, vol2 = -1;
                        for (auto& p : x->getParameters())
                        {
                            if (p.midiChannel > 0) ++proxies;
                            if (p.midiController == 7 && p.midiChannel == 1) vol1 = p.index;
                            if (p.midiController == 7 && p.midiChannel == 2) vol2 = p.index;
                        }
                        std::printf ("     %d MIDI controller proxies; CC7 ch1 -> #%d, CC7 ch2 -> #%d\n", proxies, vol1, vol2);
                        if (vol1 >= 0 && vol2 >= 0)
                        {
                            // Send CC 7 on channel 1 (the Upper input's channel): the ch1 copy must move, the ch2 copy must not.
                            float a1 = 0, a2 = 0, b1 = 0, b2 = 0;
                            CHECK (x->fetchParameterValue (vol1, a1) && x->fetchParameterValue (vol2, a2));
                            const float target = a1 > 0.5f ? 0.1f : 0.9f;
                            engine.injectMidi (0, MidiMessage::controllerEvent (1, 7, (int) std::lround (target * 127.0f)));
                            render (engine, 5);
                            CHECK (x->fetchParameterValue (vol1, b1) && x->fetchParameterValue (vol2, b2));
                            std::printf ("     CC7 ch1 -> %d: ch1 copy %.3f -> %.3f, ch2 copy %.3f -> %.3f\n", (int) std::lround (target * 127.0f), a1, b1, a2, b2);
                            CHECK (std::abs (b1 - target) < 0.02f);
                            CHECK (std::abs (b2 - a2) < 1e-3f);
                        }
                    }
                    // STAGERIG_TEST_TWO_INPUTS=1 loads the same plugin into a second input as
                    // well: two instances of one bridged plugin, which is what a two-manual rig does.
                    if (SystemStats::getEnvironmentVariable ("STAGERIG_TEST_TWO_INPUTS", "0").getIntValue() > 0)
                    {
                        std::printf ("     loading a SECOND instance of %s on input 1\n", desc.name.toRawUTF8()); std::fflush (stdout);
                        const auto t0b = Time::getMillisecondCounterHiRes();
                        engine.selectProgram (1, 20);
                        settle();
                        String err2;
                        const bool added = engine.addSlot (1, 20, desc, err2);
                        settle();
                        std::printf ("     second instance: added=%d err='%s' after %.0f ms\n",
                                     (int) added, err2.toRawUTF8(), Time::getMillisecondCounterHiRes() - t0b);
                        auto* second = engine.getPlugin (1, 20, 0);
                        std::printf ("     second alive=%d  first alive=%d\n",
                                     (int) (second != nullptr && second->isAlive()),
                                     (int) (x != nullptr && x->isAlive()));
                        CHECK (added && second != nullptr && second->isAlive());
                        CHECK (x != nullptr && x->isAlive());      // the first must survive the second
                        engine.injectMidi (1, MidiMessage::noteOn (2, 60, (uint8) 100));
                        std::printf ("     rms with both loaded: %f\n", render (engine, 60));
                        engine.injectMidi (1, MidiMessage::noteOff (2, 60));
                    }

                    // STAGERIG_TEST_EDITOR_SECONDS=N keeps the plugin's editor open for N seconds so a
                    // script can drive and screenshot it (GUI/mouse investigations).
                    if (const int hold = SystemStats::getEnvironmentVariable ("STAGERIG_TEST_EDITOR_SECONDS", "0").getIntValue(); hold > 0)
                    {
                        std::printf ("     opening editor 'PERFTEST %s' for %d s\n", desc.name.toRawUTF8(), hold); std::fflush (stdout);
                        CHECK (x->showEditor ("PERFTEST " + desc.name));
                        const auto tEd = Time::getMillisecondCounterHiRes();
                        while (Time::getMillisecondCounterHiRes() - tEd < hold * 1000.0) { pump (20); render (engine, 1); }
                        x->hideEditor();
                        pump (200);
                    }
                    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
                    const float r = render (engine, 100);                      // ~1.2 s; would segfault before the fix
                    std::printf ("     rms with extra VST3 (may be 0 if no preset loaded): %f\n", r);
                    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                    render (engine, 20);
                    CHECK (true);   // survived processing
                }
            }
        }
    }

    // --- parallel loading: several plugins load at once ---------------------------------
    {
        std::printf ("     loader pool: %d threads\n", engine.getParallelLoads());
        CHECK (engine.getParallelLoads() >= 2);
        engine.selectProgram (0, 60);
        settle();
        int maxInFlight = 0;
        for (int k = 0; k < 6; ++k) { String e2; engine.addSlot (0, 60, synth, e2); }
        const auto t0p = Time::getMillisecondCounterHiRes();
        while (engine.hasPendingLoads() && Time::getMillisecondCounterHiRes() - t0p < 60000.0)
        {
            maxInFlight = jmax (maxInFlight, engine.getLoadsInFlight());
            pump (2);
        }
        std::printf ("     6 loads: max %d in flight, %.0f ms total\n", maxInFlight, Time::getMillisecondCounterHiRes() - t0p);
        CHECK (maxInFlight >= 2);
        int alive = 0;
        for (int k = 0; k < 6; ++k) if (engine.isPluginAlive (0, 60, k)) ++alive;
        CHECK (alive == 6);
        CHECK (render (engine, 3) < 1e-4f);     // silent until played
    }

    // --- a CLAP synth that takes CLAP note events: PANIC silences it (Surge XT, when installed) ---
    {
        File surgeFile;
        for (const char* p : { "/usr/lib/clap/Surge XT.clap", "/usr/local/lib/clap/Surge XT.clap" })
            if (File (p).exists()) { surgeFile = File (p); break; }
        if (surgeFile == File()) surgeFile = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".clap/Surge XT.clap");
        if (! surgeFile.exists())
            std::printf ("     skip Surge XT PANIC check (not installed)\n");
        else
        {
            perf::ClapPluginFormat clapFmt;
            OwnedArray<PluginDescription> found;
            clapFmt.findAllTypesForFile (found, surgeFile.getFullPathName());
            const PluginDescription* surge = nullptr;
            for (auto* d : found) if (d->isInstrument && d->name == "Surge XT") surge = d;
            CHECK (surge != nullptr);
            if (surge != nullptr)
            {
                engine.clearProgram (0, 61);
                engine.selectProgram (0, 61); settle();
                String sErr;
                CHECK (engine.addSlot (0, 61, *surge, sErr));
                settle();
                CHECK (engine.isPluginAlive (0, 61, 0));
                render (engine, 10);
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
                engine.injectMidi (0, MidiMessage::noteOn (1, 64, (uint8) 100));
                const float sounding = render (engine, 20);
                std::printf ("     Surge XT playing two notes: %.4f\n", sounding);
                CHECK (sounding > 1e-3f);
                engine.panic();                                          // the keys are still held
                render (engine, 10);
                const float afterPanic = render (engine, 10);
                std::printf ("     after PANIC with the keys held: %.6f\n", afterPanic);
                CHECK (afterPanic < 1e-4f);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                engine.injectMidi (0, MidiMessage::noteOff (1, 64));
                render (engine, 5);

                /* Its stable id: the CLAP id, which names it whatever the file is called
                   or wherever it is; a sound that carries it finds the plugin by it alone. */
                {
                    CHECK (SoundFiles::stableId (*surge) == "clap:org.surge-synth-team.surge-xt");
                    PluginHost scratchHost (settings);
                    scratchHost.getKnownPlugins().addType (*surge);
                    PluginDescription byId;
                    byId.name = "Surge XT (renamed)"; byId.pluginFormatName = perf::ClapPluginFormat::getFormatName(); byId.manufacturerName = "Surge Synth Team";
                    byId.fileOrIdentifier = "Surge XT.clap";
                    SoundFiles::applyStableId (byId, "clap:org.surge-synth-team.surge-xt");
                    String note;
                    CHECK (SoundFiles::findPlugin (byId, File(), scratchHost, &note) && byId.fileOrIdentifier == surge->fileOrIdentifier && note.isEmpty());
                    PluginDescription v3; v3.pluginFormatName = "VST3"; v3.uniqueId = 0x1234abcd;
                    CHECK (SoundFiles::stableId (v3) == "vst3:1234abcd");
                    PluginDescription v3b; v3b.pluginFormatName = "VST3";
                    SoundFiles::applyStableId (v3b, "vst3:1234abcd");
                    CHECK (v3b.uniqueId == 0x1234abcd && SoundFiles::stableId (v3b) == SoundFiles::stableId (v3));
                    PluginDescription lv2; lv2.pluginFormatName = "LV2"; lv2.fileOrIdentifier = "http://calf.sourceforge.net/plugins/Reverb";
                    CHECK (SoundFiles::stableId (lv2) == "lv2:http://calf.sourceforge.net/plugins/Reverb");
                }

                /* Its own patch files (.fxp) are its sounds: listed where its maker
                   keeps them, and one of them loads into the CLAP version, which
                   keeps its sound the way the file does. */
                const auto patches = fxpPatchFilesFor (*surge);
                std::printf ("     Surge XT patch files: %d\n", (int) patches.size());
                if (patches.empty()) std::printf ("     skip the patch load (no Surge XT patches installed)\n");
                else
                {
                    CHECK (patches.front().group.size() >= 1 && patches.front().group[0].endsWith ("patches"));
                    auto* plugin = engine.getPlugin (0, 61, 0);
                    MemoryBlock now, made;
                    CHECK (plugin != nullptr && plugin->getState (now, 10000) && now.getSize() >= 4 && std::memcmp (now.getData(), "sub3", 4) == 0);
                    const auto r = fxpState (patches.front().file, now, made);
                    if (r.failed()) std::printf ("     fxpState: %s\n", r.getErrorMessage().toRawUTF8());
                    CHECK (r.wasOk() && made.getSize() > 4 && std::memcmp (made.getData(), "sub3", 4) == 0);
                    CHECK (engine.setPluginState (0, 61, 0, -1, made, patches.front().file.getFileNameWithoutExtension()).isEmpty());
                    settle();
                    MemoryBlock after;
                    CHECK (plugin->getState (after, 10000) && after.getSize() > 4);
                    CHECK (engine.getSetup().inputs[0].programs[61].slots[0].soundName == patches.front().file.getFileNameWithoutExtension());
                }
                engine.clearProgram (0, 61);

                /* A sound made with one version of a plugin, played by another: the
                   VST3's state, saved into a sound, opened on a computer that has only
                   the CLAP, then only the LV2. The plugin keeps the same sound in each,
                   so the patch comes through, and the definition then holds the state
                   as this version keeps it. */
                OwnedArray<PluginDescription> others;
                for (const char* p : { "/usr/lib/vst3/Surge XT.vst3", "/usr/local/lib/vst3/Surge XT.vst3", "/usr/lib/lv2/Surge XT.lv2", "/usr/local/lib/lv2/Surge XT.lv2" })
                    if (File (p).exists())
                        for (auto* fmt : engine.getPluginHost().getFormatManager().getFormats())
                            if (fmt->fileMightContainThisPluginType (p)) fmt->findAllTypesForFile (others, p);
                for (const auto* home : { ".vst3/Surge XT.vst3", ".lv2/Surge XT.lv2" })
                    if (const auto f = File::getSpecialLocation (File::userHomeDirectory).getChildFile (home); f.exists())
                        for (auto* fmt : engine.getPluginHost().getFormatManager().getFormats())
                            if (fmt->fileMightContainThisPluginType (f.getFullPathName())) fmt->findAllTypesForFile (others, f.getFullPathName());
                const PluginDescription* surgeVst3 = nullptr; const PluginDescription* surgeLv2 = nullptr;
                for (auto* d : others)
                {
                    if (! d->isInstrument || d->name != "Surge XT") continue;
                    if (d->pluginFormatName == "VST3" && surgeVst3 == nullptr) surgeVst3 = d;
                    if (d->pluginFormatName == "LV2" && surgeLv2 == nullptr) surgeLv2 = d;
                }
                if (surgeVst3 == nullptr || patches.empty()) std::printf ("     skip the cross-version sound check (no Surge XT VST3 here, or no patches)\n");
                else
                {
                    const auto patchName = patches.front().file.getFileNameWithoutExtension();
                    auto contains = [] (const MemoryBlock& b, const String& what)
                    {
                        const auto* p = static_cast<const char*> (b.getData());
                        return std::search (p, p + b.getSize(), what.toRawUTF8(), what.toRawUTF8() + what.getNumBytesAsUTF8()) != p + b.getSize();
                    };
                    engine.clearProgram (0, 62); engine.selectProgram (0, 62); settle();
                    String e3;
                    CHECK (engine.addSlot (0, 62, *surgeVst3, e3));
                    settle();
                    CHECK (engine.isPluginAlive (0, 62, 0));
                    MemoryBlock now, made;
                    auto* v3 = engine.getPlugin (0, 62, 0);
                    CHECK (v3 != nullptr && v3->getState (now, 10000) && fxpState (patches.front().file, now, made).wasOk());
                    CHECK (engine.setPluginState (0, 62, 0, -1, made, patchName).isEmpty());
                    settle();
                    auto madeWith = engine.captureProgram (0, 62);
                    MemoryBlock rawV3;
                    CHECK (madeWith.slots.size() == 1 && rawSoundFromState (madeWith.slots[0].state, "VST3", rawV3) && contains (rawV3, patchName));
                    const auto soundFile = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigCrossVersion-" + String (Time::currentTimeMillis()) + SoundFiles::extension);
                    madeWith.name = "Cross Version";
                    madeWith.slots[0].plugin.fileOrIdentifier = "/nowhere/Surge XT.vst3";    // the other computer has no VST3 under any path
                    String werr;
                    CHECK (SoundFiles::write (soundFile, madeWith, "Synths", "", werr));
                    engine.clearProgram (0, 62);

                    auto playedBy = [&] (const PluginDescription& other, const String& label)
                    {
                        PluginHost otherHost (settings);
                        otherHost.getKnownPlugins().addType (other);
                        ProgramDef got;
                        StringArray left2, standIns;
                        String rerr;
                        CHECK (SoundFiles::read (soundFile, File(), otherHost, got, left2, rerr, nullptr, &standIns));
                        CHECK (left2.isEmpty() && got.slots.size() == 1 && got.slots[0].plugin.pluginFormatName == other.pluginFormatName && got.slots[0].stateFormat == "VST3"
                               && standIns.size() == 1 && standIns[0].contains ("plays as " + other.pluginFormatName));
                        engine.clearProgram (0, 63); engine.selectProgram (0, 63); settle();
                        engine.replaceProgram (0, 63, got);
                        settle();
                        CHECK (engine.isPluginAlive (0, 63, 0));
                        MemoryBlock after, raw;
                        auto* p = engine.getPlugin (0, 63, 0);
                        CHECK (p != nullptr && p->getState (after, 10000) && rawSoundFromState (after, other.pluginFormatName, raw) && contains (raw, patchName));
                        std::printf ("     %s: the VST3's patch \"%s\" came through (%d bytes of state)\n", label.toRawUTF8(), patchName.toRawUTF8(), (int) after.getSize());
                        const auto& def = engine.getSetup().inputs[0].programs[63].slots[0];
                        CHECK (def.stateFormat.isEmpty() && def.state.getSize() > 0 && rawSoundFromState (def.state, other.pluginFormatName, raw) && contains (raw, patchName));
                        engine.clearProgram (0, 63);
                    };
                    playedBy (*surge, "the CLAP");
                    if (surgeLv2 != nullptr) playedBy (*surgeLv2, "the LV2");
                    else std::printf ("     skip the LV2 (no Surge XT LV2 here)\n");

                    /* One that cannot be converted here plays the plugin's default --
                       and a save keeps the shared bytes, not that default, so the sound
                       is still there for a StageRig that can convert it. */
                    {
                        ProgramDef bad;
                        bad.name = "Unconvertible";
                        SlotDef sd;
                        sd.plugin = *surge;
                        sd.state = MemoryBlock ("XXXX not a state any version keeps", 34);
                        sd.stateFormat = "VST3";
                        bad.slots.push_back (sd);
                        engine.clearProgram (0, 63); engine.selectProgram (0, 63); settle();
                        engine.replaceProgram (0, 63, bad);
                        settle();
                        CHECK (engine.isPluginAlive (0, 63, 0));
                        const auto saved = engine.captureSetup (-1, false);
                        const auto& kept = saved.inputs[0].programs[63].slots[0];
                        CHECK (kept.stateFormat == "VST3" && kept.state == sd.state);
                        engine.clearProgram (0, 63);
                    }
                    soundFile.deleteFile();
                }
            }
        }
    }

    // --- a state saved by one version, as another takes it: the converter's own rules ---
    {
        const String chunk = "sub3 the plugin's own bytes";
        XmlElement vst3 ("VST3PluginState");
        vst3.createNewChildElement ("IComponent")->addTextElement (MemoryBlock (chunk.toRawUTF8(), (size_t) chunk.length()).toBase64Encoding());
        MemoryBlock v3State, raw, out;
        AudioProcessor::copyXmlToBinary (vst3, v3State);
        CHECK (rawSoundFromState (v3State, "VST3", raw) && raw.getSize() == (size_t) chunk.length());
        const MemoryBlock clapNow ("sub3 what it plays now", 22);
        CHECK (convertPluginState (v3State, "VST3", clapNow, out).wasOk() && out.getSize() == (size_t) chunk.length());      // VST3 -> CLAP: the bytes as they are
        CHECK (convertPluginState (out, "CLAP", v3State, raw).wasOk() && rawSoundFromState (raw, "VST3", out) && out.getSize() == (size_t) chunk.length());   // and back
        const MemoryBlock other ("XXXX something else", 19);
        CHECK (convertPluginState (v3State, "VST3", other, out).failed());      // a plugin that keeps its sound differently: refused

        /* An LV2 built with another wrapper (older Linux Dexeds, through DISTRHO's):
           the sound under a key of its own, typed base64Binary, beside a short
           literal that is not it. Found by what it holds, and written over. */
        const String lv2Text = String ("@prefix atom: <http://lv2plug.in/ns/ext/atom#> .\n@prefix xsd: <http://www.w3.org/2001/XMLSchema#> .\n"
                                       "<> a pset:Preset ;\n  state:state [ <urn:distrho:programName> \"QUJDREVGR0g=\" ;\n  <urn:juce:stateBinary> \"")
                               + Base64::toBase64 ("sub3 what it plays now", 22) + "\"^^xsd:base64Binary ] .\n";      // standard base64, as other wrappers write it
        const MemoryBlock lv2Now (lv2Text.toRawUTF8(), lv2Text.getNumBytesAsUTF8());
        CHECK (convertPluginState (v3State, "VST3", lv2Now, out).wasOk());
        CHECK (rawSoundFromState (out, "LV2", raw) && raw.getSize() == (size_t) chunk.length() && std::memcmp (raw.getData(), chunk.toRawUTF8(), raw.getSize()) == 0);
        CHECK (String::fromUTF8 (static_cast<const char*> (out.getData()), (int) out.getSize()).contains ("<urn:distrho:programName> \"QUJDREVGR0g=\""));   // the rest left as it was
        CHECK (String::fromUTF8 (static_cast<const char*> (out.getData()), (int) out.getSize()).contains ("\"" + Base64::toBase64 (chunk.toRawUTF8(), (size_t) chunk.length()) + "\"^^xsd:base64Binary"));   // written back in standard base64
        CHECK (convertPluginState (out, "LV2", v3State, raw).wasOk() && rawSoundFromState (raw, "VST3", out) && out.getSize() == (size_t) chunk.length());   // and back to a VST3
        CHECK (convertPluginState (clapNow, "LV2", clapNow, out).failed());     // not an LV2 state at all
    }

    // --- an .fxp as a sound, for a VST3: its chunk, wrapped the way this host sets a VST3's state ---
    {
        const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigFxpTest-" + String (Time::currentTimeMillis()));
        dir.createDirectory();
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { dir };
        const String chunk = "sub3 the plugin's own bytes";
        MemoryBlock fxp;
        auto be = [&] (uint32 v) { uint8 b[4] = { (uint8) (v >> 24), (uint8) (v >> 16), (uint8) (v >> 8), (uint8) v }; fxp.append (b, 4); };
        fxp.append ("CcnK", 4); be ((uint32) (52 + chunk.length())); fxp.append ("FPCh", 4); be (1); fxp.append ("cjs3", 4); be (1); be (1);
        char name[28] = "Test Patch"; fxp.append (name, 28); be ((uint32) chunk.length()); fxp.append (chunk.toRawUTF8(), (size_t) chunk.length());
        const auto f = dir.getChildFile ("Test Patch.fxp");
        CHECK (f.replaceWithData (fxp.getData(), fxp.getSize()));
        XmlElement vst3 ("VST3PluginState");
        vst3.createNewChildElement ("IComponent")->addTextElement (MemoryBlock ("old", 3).toBase64Encoding());
        MemoryBlock current, out;
        AudioProcessor::copyXmlToBinary (vst3, current);
        CHECK (fxpState (f, current, out).wasOk());
        auto got = AudioProcessor::getXmlFromBinary (out.getData(), (int) out.getSize());
        MemoryBlock comp;
        CHECK (got != nullptr && got->getChildByName ("IComponent") != nullptr && comp.fromBase64Encoding (got->getChildByName ("IComponent")->getAllSubText())
               && comp.getSize() == (size_t) chunk.length() && std::memcmp (comp.getData(), chunk.toRawUTF8(), comp.getSize()) == 0);
        /* A DX7 cartridge for Dexed: 32 voices named in the dump; a voice's state
           is Dexed's 1.0 form, the cartridge whole and the voice number. */
        {
            MemoryBlock syx (4104, true);
            auto* d = static_cast<uint8*> (syx.getData());
            d[0] = 0xf0; d[1] = 0x43; d[2] = 0x00; d[3] = 0x09; d[4] = 0x20; d[5] = 0x00; d[4103] = 0xf7;
            std::memcpy (d + 6 + 118, "E.PIANO 1 ", 10);
            std::memcpy (d + 6 + 128 + 118, "TUB BELLS ", 10);
            const auto cart = dir.getChildFile ("rom1a.syx");
            CHECK (cart.replaceWithData (syx.getData(), syx.getSize()));
            StringArray names;
            CHECK (dexedCartridgeNames (cart, names) && names.size() == 32 && names[0] == "E.PIANO 1" && names[1] == "TUB BELLS" && names[2] == "Voice 3");
            CHECK (! dexedCartridgeNames (f, names));         // the .fxp is not one
            MemoryBlock made;
            CHECK (dexedVoiceState (cart, 1, current, made).wasOk());
            auto wrapped = AudioProcessor::getXmlFromBinary (made.getData(), (int) made.getSize());
            MemoryBlock inner;
            CHECK (wrapped != nullptr && wrapped->getChildByName ("IComponent") != nullptr && inner.fromBase64Encoding (wrapped->getChildByName ("IComponent")->getAllSubText()));
            auto dexed = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
            CHECK (dexed != nullptr && dexed->hasTagName ("dexedState") && dexed->getIntAttribute ("currentProgram") == 1);
            NamedValueSet blob;
            if (dexed != nullptr && dexed->getChildByName ("dexedBlob") != nullptr) blob.setFromXmlAttributes (*dexed->getChildByName ("dexedBlob"));
            const auto* bin = blob["sysex"].getBinaryData();
            CHECK (bin != nullptr && bin->getSize() == 4104 && std::memcmp (bin->getData(), syx.getData(), 4104) == 0);
            PluginDescription dx; dx.name = "Dexed"; dx.pluginFormatName = "VST3";
            CHECK (dexedVoicesFor (dx).size() % 32 == 0);      // whatever cartridges this computer has, 32 voices each

            /* Dexed's folder on Linux is $XDG_DATA_HOME/DigitalSuburban/Dexed/Cartridges
               (else ~/.local/share/...), subfolders and all; an archive bigger than
               20,000 voices is listed whole; a cartridge with more after its 32 voices
               (a DX7II supplement) is listed and given to Dexed as its first bank. */
            const auto hadXdg = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
            const auto xdg = dir.getChildFile ("xdg-data");
            const auto carts = xdg.getChildFile ("DigitalSuburban/Dexed/Cartridges");
            CHECK (carts.getChildFile ("Mine").createDirectory().wasOk());
            CHECK (cart.copyFileTo (carts.getChildFile ("Mine/rom1a.syx")));
            MemoryBlock longer (syx);
            longer.append ("\xf0\x43\x00\x06\x08\x60\xf7", 7);
            CHECK (carts.getChildFile ("Mine/dx7ii.syx").replaceWithData (longer.getData(), longer.getSize()));
            bool copied = carts.getChildFile ("Archive").createDirectory().wasOk();
            for (int i = 0; i < 700; ++i)
                copied = cart.copyFileTo (carts.getChildFile ("Archive/bank" + String (i).paddedLeft ('0', 3) + ".syx")) && copied;
            CHECK (copied);
            ::setenv ("XDG_DATA_HOME", xdg.getFullPathName().toRawUTF8(), 1);
            const auto listed = dexedVoicesFor (dx);
            auto from = [&listed, &carts] (const String& sub)
            {
                size_t n = 0;
                for (const auto& v : listed) if (v.file.isAChildOf (carts.getChildFile (sub))) ++n;
                return n;
            };
            CHECK (from ("Mine") == 64 && from ("Archive") == 700 * 32);
            bool grouped = false;
            for (const auto& v : listed)
                if (v.file == carts.getChildFile ("Mine/rom1a.syx") && v.index == 0)
                    grouped = v.name == "E.PIANO 1" && v.group == StringArray { "DX7 cartridges", "Mine", "rom1a" };
            CHECK (grouped);
            made.reset();
            CHECK (dexedVoiceState (carts.getChildFile ("Mine/dx7ii.syx"), 0, current, made).wasOk());
            wrapped = AudioProcessor::getXmlFromBinary (made.getData(), (int) made.getSize());
            CHECK (wrapped != nullptr && wrapped->getChildByName ("IComponent") != nullptr && inner.fromBase64Encoding (wrapped->getChildByName ("IComponent")->getAllSubText()));
            dexed = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
            NamedValueSet blob2;
            if (dexed != nullptr && dexed->getChildByName ("dexedBlob") != nullptr) blob2.setFromXmlAttributes (*dexed->getChildByName ("dexedBlob"));
            CHECK (blob2["sysex"].getBinaryData() != nullptr && blob2["sysex"].getBinaryData()->getSize() == 4104);
            // A second name for the same folder (a link) lists it once.
            const auto alias = dir.getChildFile ("xdg-alias");
            CHECK (xdg.createSymbolicLink (alias, true));
            ::setenv ("XDG_DATA_HOME", alias.getFullPathName().toRawUTF8(), 1);
            CHECK (dexedVoicesFor (dx).size() == listed.size());
            if (hadXdg.isEmpty()) ::unsetenv ("XDG_DATA_HOME");
            else ::setenv ("XDG_DATA_HOME", hadXdg.toRawUTF8(), 1);
            xdg.deleteRecursively();
            alias.deleteFile();
        }
        // A CLAP that keeps its sound the same way takes the chunk as it is; one that does not is left alone
        const MemoryBlock clapNow ("sub3 what it plays now", 22);
        CHECK (fxpState (f, clapNow, out).wasOk() && out.getSize() == (size_t) chunk.length());
        const MemoryBlock other ("XXXX something else", 19);
        CHECK (fxpState (f, other, out).failed());
        f.replaceWithText ("not a patch");
        CHECK (fxpState (f, current, out).failed());

        // The sound inside a VST3 state this host made: JUCE's XML, or null
        auto innerXml = [] (const MemoryBlock& state) -> std::unique_ptr<XmlElement>
        {
            auto w = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            MemoryBlock in;
            if (w == nullptr || w->getChildByName ("IComponent") == nullptr || ! in.fromBase64Encoding (w->getChildByName ("IComponent")->getAllSubText())) return nullptr;
            return AudioProcessor::getXmlFromBinary (in.getData(), (int) in.getSize());
        };
        auto vst3Of = [] (const XmlElement& sound)
        {
            MemoryBlock raw, st;
            AudioProcessor::copyXmlToBinary (sound, raw);
            XmlElement w ("VST3PluginState");
            w.createNewChildElement ("IComponent")->addTextElement (raw.toBase64Encoding());
            AudioProcessor::copyXmlToBinary (w, st);
            return st;
        };
        /* OB-Xf: a patch's settings sit on its <OB-Xf>; the plugin keeps them on
           a <program> inside, beside its other state, which stays. */
        {
            XmlElement patch ("OB-Xf");
            patch.setAttribute ("ob-xf_version", "1.0.3");
            patch.setAttribute ("programName", "Obright");
            patch.setAttribute ("Cutoff", "0.7");
            MemoryBlock chunkXml;
            AudioProcessor::copyXmlToBinary (patch, chunkXml);
            MemoryBlock obx;
            auto be2 = [&] (uint32 v) { uint8 b[4] = { (uint8) (v >> 24), (uint8) (v >> 16), (uint8) (v >> 8), (uint8) v }; obx.append (b, 4); };
            obx.append ("CcnK", 4); be2 ((uint32) (52 + chunkXml.getSize())); obx.append ("FPCh", 4); be2 (1); obx.append ("OBXf", 4); be2 (1); be2 (1);
            char nm[28] = "Obright"; obx.append (nm, 28); be2 ((uint32) chunkXml.getSize()); obx.append (chunkXml.getData(), chunkXml.getSize());
            const auto pf = dir.getChildFile ("Obright.fxp");
            CHECK (pf.replaceWithData (obx.getData(), obx.getSize()));
            XmlElement now ("OB-Xf");
            now.setAttribute ("single-program-format", "1");
            now.createNewChildElement ("program")->setAttribute ("programName", "Init");
            now.createNewChildElement ("dawExtraState")->setAttribute ("zoom", "2");
            MemoryBlock made;
            CHECK (fxpState (pf, vst3Of (now), made).wasOk());
            auto got = innerXml (made);
            auto* prog = got != nullptr ? got->getChildByName ("program") : nullptr;
            CHECK (prog != nullptr && prog->getStringAttribute ("programName") == "Obright" && prog->getStringAttribute ("Cutoff") == "0.7"
                   && ! prog->hasAttribute ("ob-xf_version") && got->getStringAttribute ("single-program-format") == "1"
                   && got->getChildByName ("dawExtraState") != nullptr && got->getNumChildElements() == 2);
            CHECK (fxpState (pf, current, made).failed());      // a plugin that does not keep it so is left alone
        }
        /* Odin 2: a .odin is a ValueTree; the plugin keeps the same as XML, with
           the tuning and MIDI learn it has now. */
        {
            ValueTree preset ("Odin");
            ValueTree param ("PARAM");
            param.setProperty ("id", "amp_gain", nullptr).setProperty ("value", 0.25, nullptr);
            preset.appendChild (param, nullptr);
            preset.appendChild (ValueTree ("misc").setProperty ("patch_name", "Lead 64", nullptr), nullptr);
            const auto of = dir.getChildFile ("Factory Presets/Chiptune/Lead 64.odin");
            of.getParentDirectory().createDirectory();
            {
                FileOutputStream os (of);
                preset.writeToStream (os);
            }
            XmlElement now ("Odin");
            now.createNewChildElement ("PARAM")->setAttribute ("id", "amp_gain");
            now.createNewChildElement ("tuning_scl")->setAttribute ("text", "even");
            now.createNewChildElement ("tuning_kbm")->setAttribute ("text", "even");
            now.createNewChildElement ("midi_learn");
            MemoryBlock made;
            CHECK (fxpState (of, vst3Of (now), made).wasOk());
            auto got = innerXml (made);
            CHECK (got != nullptr && got->hasTagName ("Odin") && got->getChildByName ("PARAM") != nullptr
                   && got->getChildByName ("PARAM")->getDoubleAttribute ("value") == 0.25
                   && got->getChildByName ("tuning_scl") != nullptr && got->getChildByName ("tuning_kbm") != nullptr && got->getChildByName ("midi_learn") != nullptr
                   && got->getChildByName ("misc") != nullptr);
            CHECK (fxpState (of, current, made).failed());
            PluginDescription od; od.name = "Odin2"; od.pluginFormatName = "VST3";
            for (const auto& p : fxpPatchFilesFor (od)) CHECK (p.file.hasFileExtension ("odin") && p.group.size() >= 1);
        }
    }

    // --- plugin icons: generated badges always, embedded Windows icons when present ------
    {
        PluginDescription d; d.name = "Kontakt 8"; d.manufacturerName = "Native Instruments"; d.pluginFormatName = "VST3";
        CHECK (PluginIcons::initials ("Kontakt 8") == "K8");
        CHECK (PluginIcons::initials ("Calf Monosynth") == "CM");
        CHECK (PluginIcons::initials ("Dirt") == "D");
        CHECK (PluginIcons::badgeColour ("Native Instruments") == PluginIcons::badgeColour ("native instruments "));
        auto b = PluginIcons::badge (d, 48);
        CHECK (b.isValid() && b.getWidth() == 48 && b.getPixelAt (24, 24).getAlpha() > 200);
        TemporaryFile iconCache;
        PluginIcons icons (iconCache.getFile());
        CHECK (icons.get (d, 32).getWidth() == 32);
        d.fileOrIdentifier = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3/yabridge/Kontakt 8.vst3").getFullPathName();
        if (File (d.fileOrIdentifier).isDirectory())
        {
            const auto pe = PluginIcons::windowsBinaryFor (d);
            std::printf ("     Kontakt windows binary: %s\n", pe.getFullPathName().toRawUTF8());
            CHECK (pe.existsAsFile());
            const auto t0i = Time::getMillisecondCounterHiRes();
            const auto img = PluginIcons::fromWindowsBinary (pe);
            std::printf ("     embedded icon: %dx%d in %.1f ms\n", img.getWidth(), img.getHeight(), Time::getMillisecondCounterHiRes() - t0i);
            CHECK (img.isValid() && img.getWidth() >= 128);
            CHECK (icons.native (d).isValid());
            CHECK (iconCache.getFile().getNumberOfChildFiles (File::findFiles, "*.png") == 1);   // cached
        }
        PluginDescription none; none.name = "No Icon"; none.manufacturerName = "X"; none.fileOrIdentifier = "/nonexistent";
        CHECK (! icons.native (none).isValid() && icons.get (none, 24).isValid());
    }

    engine.removeListener (&listener);
    // ---- tempo and tap tempo ---------------------------------------------------
    /* Plugins were handed no playhead at all, so a tempo-synced delay had
       nothing to sync to. One tempo for the whole rig, and a tap that settles
       fast enough to be useful between songs. */
    {
        engine.setTempoBpm (120.0);
        CHECK (std::abs (engine.getTempoBpm() - 120.0) < 0.001);

        engine.setTempoBpm (10.0);
        CHECK (engine.getTempoBpm() >= 20.0);          // clamped, not accepted
        engine.setTempoBpm (10000.0);
        CHECK (engine.getTempoBpm() <= 300.0);

        engine.setTempoBpm (120.0);
        engine.resetTapTempo();
        CHECK (engine.tapTempo() == 0.0);              // one tap implies nothing

        // Four taps at 500ms is 120 bpm. Real taps are not exact, so allow a
        // little slop -- and this is the interval a player would actually use.
        engine.resetTapTempo();
        engine.tapTempo();
        double tapped = 0.0;
        for (int i = 0; i < 3; ++i) { Thread::sleep (500); tapped = engine.tapTempo(); }
        std::printf ("     four taps at 500ms -> %.1f bpm\n", tapped);
        CHECK (tapped > 100.0 && tapped < 140.0);

        // A long pause starts a fresh count rather than averaging across it.
        engine.resetTapTempo();
        engine.tapTempo();
        Thread::sleep (2100);
        CHECK (engine.tapTempo() == 0.0);              // treated as a first tap

        // The tap controller is remembered and clamped.
        engine.setTapTempoCC (64);
        CHECK (engine.getTapTempoCC() == 64);
        engine.setTapTempoCC (999);
        CHECK (engine.getTapTempoCC() == 127);
        engine.setTapTempoCC (0);                      // none

        // Tempo and the tap controller survive a save and load.
        engine.setTempoBpm (143.0);
        engine.setTapTempoCC (80);
        const auto saved = Setup::fromVar (engine.captureSetup().toVar());
        CHECK (std::abs (saved.tempoBpm - 143.0) < 0.001);
        CHECK (saved.tapTempoCC == 80);

        /* The footswitch path: a CC arriving on any input taps the tempo. This is
           the part that runs on the audio thread and posts to the message
           thread, so it exercises more than tapTempo() alone. */
        engine.setTempoBpm (120.0);
        engine.setTapTempoCC (80);
        engine.resetTapTempo();
        for (int i = 0; i < 4; ++i)
        {
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 127));
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            if (i < 3) Thread::sleep (480);
        }
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        std::printf ("     four CC 80 taps at ~500ms -> %.1f bpm\n", engine.getTempoBpm());
        CHECK (engine.getTempoBpm() > 100.0 && engine.getTempoBpm() < 140.0);

        // The release half of a footswitch press must not count as a tap.
        engine.setTempoBpm (120.0);
        engine.resetTapTempo();
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 0));
        MessageManager::getInstance()->runDispatchLoopUntil (30);
        CHECK (std::abs (engine.getTempoBpm() - 120.0) < 0.001);

        // A different CC does nothing.
        engine.resetTapTempo();
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (30);
        CHECK (std::abs (engine.getTempoBpm() - 120.0) < 0.001);
        engine.setTapTempoCC (0);

        /* Learning the tap controller: press the pedal rather than look up what
           it sends. Must work outside the channel filter, and must be able to
           replace a controller that is already assigned. */
        engine.setTapTempoCC (0);
        engine.armTapTempoLearn (true);
        CHECK (engine.isTapTempoLearnArmed());
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 67, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getTapTempoCC() == 67);
        CHECK (! engine.isTapTempoLearnArmed());       // disarms itself

        // The release half must not be what gets learned.
        engine.setTapTempoCC (0);
        engine.armTapTempoLearn (true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 70, 0));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getTapTempoCC() == 0);           // ignored, still waiting
        CHECK (engine.isTapTempoLearnArmed());
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 70, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getTapTempoCC() == 70);

        // Reassigning while a controller is already assigned: learning wins,
        // rather than the old controller swallowing the press as a tap.
        engine.armTapTempoLearn (true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 70, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        engine.armTapTempoLearn (true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 64, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getTapTempoCC() == 64);
        engine.setTapTempoCC (0);

        // One learn at a time, and none once the window is closed: cancelPedalLearns lets go of every pedal.
        engine.armTapTempoLearn (true);
        engine.armSongLearn (true);
        CHECK (engine.isSongLearnArmed (true) && ! engine.isSongLearnArmed (false));   // the next-song row waits, not the previous
        engine.armSongLearn (false);
        CHECK (! engine.isSongLearnArmed (true) && engine.isSongLearnArmed (false));
        engine.armTransportLearn();
        engine.armSectionLearn();
        engine.armLooperLearn (false);
        engine.armLooperLearn (true);
        engine.cancelPedalLearns();
        CHECK (! engine.isTapTempoLearnArmed() && ! engine.isSongLearnArmed() && ! engine.isTransportLearnArmed()
               && ! engine.isSectionLearnArmed() && ! engine.isLooperLearnArmed (false) && ! engine.isLooperLearnArmed (true)
               && ! engine.isOutputVolumeLearnArmed());
        const int wasNext = engine.getNextSongCC(), wasPrev = engine.getPrevSongCC(), wasTransport = engine.getTransportCC();
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 66, 127));      // nothing is waiting: a press teaches nothing
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getTapTempoCC() == 0 && engine.getNextSongCC() == wasNext && engine.getPrevSongCC() == wasPrev && engine.getTransportCC() == wasTransport);

        // One controller, one job: a pedal taught another pedal's controller takes it; so does an output's volume.
        engine.setNextSongCC (66);
        engine.setTapTempoCC (66);
        CHECK (engine.getTapTempoCC() == 66 && engine.getNextSongCC() == 0);
        engine.setOutputVolumeCC (0, 66);
        CHECK (engine.getTapTempoCC() == 0 && engine.getSetup().outputs[0].volumeCC == 66);
        engine.armPedalLearn (Engine::Pedal::section);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 66, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getSectionCC() == 66 && engine.getSetup().outputs[0].volumeCC == 0);
        // While a mapping is being learned, a pedal's press is reported, not acted on, and the learn keeps waiting.
        engine.setLearnArmed (true);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 66, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.isLearnArmed());
        engine.setLearnArmed (false);
        engine.setSectionCC (0);
        engine.setNextSongCC (wasNext);
        engine.setPrevSongCC (wasPrev);
        engine.setTransportCC (wasTransport);

        // A setup written before tempo existed loads at a sane default.
        auto older = engine.captureSetup().toVar();
        if (auto* o = older.getDynamicObject()) { o->removeProperty ("tempoBpm"); o->removeProperty ("tapTempoCC"); }
        const auto legacy = Setup::fromVar (older);
        CHECK (std::abs (legacy.tempoBpm - 120.0) < 0.001);
        CHECK (legacy.tapTempoCC == 0);
    }

    // ---- songs and sets ---------------------------------------------------
    /* A song sets every keyboard at once and brings its own tempo; a set is the
       order they are played in. The footswitch path matters most: on stage that
       is how the set is driven, and it runs through the MIDI thread. */
    {
        std::printf ("  songs and sets\n");

        while ((int) engine.getSetup().inputs.size() < 2) engine.addInput ("Lower");
        CHECK (engine.getSetup().inputs.size() >= 2);

        engine.setProgramName (0, 4, "Oye Como");
        engine.setProgramName (1, 1, "FM EP");
        engine.setProgramName (0, 2, "B3");

        // A song captured from what is loaded right now.
        engine.selectProgram (0, 4);
        engine.selectProgram (1, 1);
        engine.setTempoBpm (116.0);
        const int oye = engine.addSong ("Oye Como Va");
        engine.captureSong (oye);
        CHECK (engine.getSongs()[(size_t) oye].programFor (0) == 4);
        CHECK (engine.getSongs()[(size_t) oye].programFor (1) == 1);
        CHECK (std::abs (engine.getSongs()[(size_t) oye].tempoBpm - 116.0) < 0.001);

        // A second song, built by hand, that leaves Lower alone.
        const int onions = engine.addSong ("Green Onions");
        engine.setSongProgram (onions, 0, 2);
        engine.setSongProgram (onions, 1, -1);
        engine.setSongTempo (onions, 132.0);

        // Selecting a song moves every input it names, and only those.
        engine.selectProgram (0, 0);
        engine.selectProgram (1, 1);
        engine.setTempoBpm (90.0);
        engine.selectSong (onions);
        CHECK (engine.getSetup().inputs[0].currentProgram == 2);
        CHECK (engine.getSetup().inputs[1].currentProgram == 1);      // untouched
        CHECK (std::abs (engine.getTempoBpm() - 132.0) < 0.001);

        // A song with no tempo of its own leaves the tempo where it is.
        const int quiet = engine.addSong ("No tempo");
        engine.setSongProgram (quiet, 0, 4);
        engine.setTempoBpm (101.0);
        engine.selectSong (quiet);
        CHECK (std::abs (engine.getTempoBpm() - 101.0) < 0.001);

        // A set orders songs, and stepping through it stops at the end.
        const int first = engine.addSet ("First set");
        engine.setSetSongs (first, { oye, onions, quiet });
        engine.selectSet (first);
        CHECK (engine.getCurrentSet() == first);
        CHECK (engine.getCurrentSongInSet() == -1);      // chosen, not started

        engine.nextSong();
        CHECK (engine.getCurrentSongInSet() == 0);
        CHECK (engine.getSetup().inputs[0].currentProgram == 4);
        engine.nextSong();
        CHECK (engine.getCurrentSongInSet() == 1);
        engine.nextSong();
        CHECK (engine.getCurrentSongInSet() == 2);
        engine.nextSong();                                // past the end
        CHECK (engine.getCurrentSongInSet() == 2);        // stays put, does not wrap
        engine.previousSong();
        CHECK (engine.getCurrentSongInSet() == 1);
        while (engine.getCurrentSongInSet() > 0) engine.previousSong();
        engine.previousSong();
        CHECK (engine.getCurrentSongInSet() == 0);        // and does not run off the front

        /* The footswitch: a CC steps the set whatever is loaded. This goes
           through the MIDI thread and the event queue, like the real thing. */
        engine.setNextSongCC (80);
        engine.setPrevSongCC (81);
        engine.selectSongInSet (0);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (60);
        CHECK (engine.getCurrentSongInSet() == 1);
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 81, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (60);
        CHECK (engine.getCurrentSongInSet() == 0);

        // The release half must not step again.
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 80, 0));
        MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (engine.getCurrentSongInSet() == 0);

        // Learning a footswitch, like the tap.
        engine.setNextSongCC (0);
        engine.armSongLearn (true);
        CHECK (engine.isSongLearnArmed());
        engine.injectMidi (0, MidiMessage::controllerEvent (1, 67, 127));
        MessageManager::getInstance()->runDispatchLoopUntil (60);
        CHECK (! engine.isSongLearnArmed());
        CHECK (engine.getNextSongCC() == 67);

        /* Deleting a song must not leave a set playing the wrong one: the
           indices after it shift, and any set using it drops it. */
        const int before = (int) engine.getSets()[(size_t) first].songs.size();
        // On the set's last song, which stays the one in play when a song before it goes.
        engine.selectSongInSet (before - 1);
        const String playing = engine.getSongs()[(size_t) engine.getSets()[(size_t) first].songs[(size_t) (before - 1)]].name;
        engine.removeSong (onions);                       // the middle song
        const auto& songs = engine.getSets()[(size_t) first].songs;
        CHECK ((int) songs.size() == before - 1);
        CHECK (engine.getCurrentSongInSet() == before - 2 && engine.getSongs()[(size_t) songs[(size_t) (before - 2)]].name == playing);
        for (int i : songs) CHECK (i >= 0 && i < (int) engine.getSongs().size());
        CHECK (engine.getSongs()[(size_t) songs[0]].name == "Oye Como Va");
        CHECK (engine.getSongs()[(size_t) songs[1]].name == "No tempo");

        /* Reordering the songs list must not change what any set plays: sets
           hold indices, so a swap has to rewrite them. This is the one that
           would quietly ruin a gig -- the set list would look the same and
           play something else. */
        {
            const int a = engine.addSong ("Alpha");
            const int b = engine.addSong ("Bravo");
            const int c = engine.addSong ("Charlie");
            const int st = engine.addSet ("Order test");
            engine.setSetSongs (st, { c, a, b });          // deliberately not in order

            auto namesInSet = [&]
            {
                StringArray out;
                for (int i : engine.getSets()[(size_t) st].songs)
                    out.add (engine.getSongs()[(size_t) i].name);
                return out.joinIntoString (",");
            };
            const auto before = namesInSet();
            CHECK (before == "Charlie,Alpha,Bravo");

            const int moved = engine.moveSong (b, -1);     // Bravo up one
            CHECK (moved == b - 1);
            CHECK (engine.getSongs()[(size_t) moved].name == "Bravo");
            CHECK (namesInSet() == before);                // the set plays the same order

            engine.moveSong (moved, 1);                    // and back
            CHECK (namesInSet() == before);

            // Moving off either end does nothing rather than corrupting anything.
            CHECK (engine.moveSong (0, -1) == 0);
            const int last = (int) engine.getSongs().size() - 1;
            CHECK (engine.moveSong (last, 1) == last);
            CHECK (namesInSet() == before);

            // Edited a step at a time, as from the stand: the position being played follows its song.
            {
                const int a = engine.addSong ("Edit a"), b = engine.addSong ("Edit b"), c = engine.addSong ("Edit c");
                const int es = engine.addSet ("Edited");
                engine.addSongToSet (es, a); engine.addSongToSet (es, b); engine.addSongToSet (es, c);
                engine.addSongToSet (es, 9999);                                           // no such song: ignored
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ a, b, c }));
                engine.selectSet (es);
                engine.selectSongInSet (1);                                               // playing b
                engine.moveInSet (es, 1, 1);                                              // b moves last
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ a, c, b }) && engine.getCurrentSongInSet() == 2);
                engine.moveInSet (es, 0, 1);                                              // a and c swap around the playing one
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ c, a, b }) && engine.getCurrentSongInSet() == 2);
                engine.removeFromSet (es, 0);                                             // one before it goes: the position moves up
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ a, b }) && engine.getCurrentSongInSet() == 1);
                const int copy = engine.duplicateSet (es, "Edited again");
                CHECK (copy >= 0 && engine.getSets()[(size_t) copy].name == "Edited again" && engine.getSets()[(size_t) copy].songs == std::vector<int> ({ a, b }));
                const int copy2 = engine.duplicateSet (es, "");
                CHECK (engine.getSets()[(size_t) copy2].name == "Edited copy");
                engine.removeFromSet (es, 1);                                             // the one playing goes: no position, the song plays on
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ a }) && engine.getCurrentSongInSet() == -1 && engine.currentSongIndex() == b);
                engine.moveInSet (es, 0, 1);                                              // off the end: nothing
                CHECK (engine.getSets()[(size_t) es].songs == std::vector<int> ({ a }));
                engine.removeSet (copy2); engine.removeSet (copy); engine.removeSet (es);
                engine.removeSong (c); engine.removeSong (b); engine.removeSong (a);
                engine.selectSet (st);
            }

            // Sets reorder too, and keep playing the one you were playing.
            engine.addSet ("Second");
            engine.selectSet (st);
            const int newPos = engine.moveSet (st, 1);
            CHECK (engine.getCurrentSet() == newPos);
            CHECK (engine.getSets()[(size_t) newPos].name == "Order test");
            CHECK (engine.getSets()[(size_t) st].name == "Second");
            engine.removeSet (jmax (newPos, st));
            engine.removeSet (jmin (newPos, st));
        }

        // Charts attach to a song and come off it again.
        {
            const int withChart = engine.addSong ("Charted");
            engine.addSongChart (withChart, { "charted.pdf", "Sheet" });
            engine.addSongChart (withChart, { "charted.cho", "" });
            CHECK (engine.getSongs()[(size_t) withChart].charts.size() == 2);
            engine.removeSongChart (withChart, 0);
            CHECK (engine.getSongs()[(size_t) withChart].charts.size() == 1);
            CHECK (engine.getSongs()[(size_t) withChart].charts[0].file == "charted.cho");
            engine.removeSongChart (withChart, 5);                    // out of range: ignored
            CHECK (engine.getSongs()[(size_t) withChart].charts.size() == 1);
            engine.removeSong (withChart);
        }

        // All of it survives a save and load.
        engine.setNextSongCC (80);
        engine.setPrevSongCC (81);
        const auto saved = Setup::fromVar (engine.captureSetup().toVar());
        CHECK (saved.songs.size() == engine.getSongs().size());
        CHECK (saved.sets.size() == engine.getSets().size());
        CHECK (saved.nextSongCC == 80 && saved.prevSongCC == 81);
        CHECK (saved.songs[0].name == "Oye Como Va");
        CHECK (std::abs (saved.songs[0].tempoBpm - 116.0) < 0.001);
    }

    // --- two instances of one plugin keep their own state -----------------------------
    /* Reported: with the same plugin in two programs, saving left both with the
       state of the one edited last. Walk the reporter's steps: load, set each
       differently, switch between them (which captures the one being left),
       save, reload, and ask each plugin what it has. Run for the LV2 synth and,
       when one is installed, for a native VST3 -- the reporter's format. */
    auto twoInstances = [&] (const PluginDescription& desc, const char* label)
    {
        std::printf ("     --- two instances of %s (%s) ---\n", desc.name.toRawUTF8(), label);
        engine.setPreloadAllPrograms (false);
        engine.clearProgram (0, 50); engine.clearProgram (0, 51);
        engine.selectProgram (0, 50); settle();
        CHECK (engine.addSlot (0, 50, desc, err)); settle();
        engine.selectProgram (0, 51); settle();
        CHECK (engine.addSlot (0, 51, desc, err)); settle();
        auto* a = engine.getPlugin (0, 50, 0);
        auto* b = engine.getPlugin (0, 51, 0);
        CHECK (a != nullptr && b != nullptr && a != b);
        if (a == nullptr || b == nullptr) return;

        int idx = -1;
        for (auto& p : a->getParameters())
            if (p.automatable && ! p.discrete && p.name.containsIgnoreCase ("cutoff")) { idx = p.index; break; }
        if (idx < 0)
            for (auto& p : a->getParameters())
                if (p.automatable && ! p.discrete) { idx = p.index; break; }
        CHECK (idx >= 0);
        if (idx < 0) return;
        std::printf ("     parameter %d '%s'\n", idx, a->getParameters()[(size_t) idx].name.toRawUTF8());

        /* Set each with its program sounding and a block rendered, as a hand on
           a knob would: an LV2 plugin's new value reaches it with the next block,
           and its saved state reads the plugin's ports, not the host's cache. */
        engine.selectProgram (0, 50); settle();
        CHECK (a->setParameterValue (idx, 0.2f)); render (engine, 2);
        engine.selectProgram (0, 51); settle();
        CHECK (b->setParameterValue (idx, 0.8f)); render (engine, 2);
        {
            float fa = -1, fb = -1; a->fetchParameterValue (idx, fa); b->fetchParameterValue (idx, fb);
            MemoryBlock ga, gb; a->getState (ga); b->getState (gb);
            std::printf ("     right after set: a=%.3f b=%.3f  direct getState a %d bytes, b %d bytes, %s\n",
                         fa, fb, (int) ga.getSize(), (int) gb.getSize(), ga == gb ? "IDENTICAL" : "different");
        }
        engine.selectProgram (0, 50); settle();        // leaving 51 captures it
        engine.selectProgram (0, 51); settle();        // leaving 50 captures it

        /* Captured once, a plugin is left alone by the autosave until
           something could have changed it: it is the asking that costs. */
        CHECK (! a->stateMayHaveChanged() && ! b->stateMayHaveChanged());
        CHECK (b->setParameterValue (idx, 0.75f));
        CHECK (b->stateMayHaveChanged() && ! a->stateMayHaveChanged());
        engine.captureSetup (-1, true);
        CHECK (! b->stateMayHaveChanged());

        // What counts as playing: held, or plainly heard; something faint only as the tail of a note.
        CHECK (Engine::countsAsPlaying (true, 0.0f, 0) && Engine::countsAsPlaying (false, 0.1f, -1) && Engine::countsAsPlaying (false, 0.1f, 600000));
        CHECK (Engine::countsAsPlaying (false, 5.0e-4f, 3000) && ! Engine::countsAsPlaying (false, 5.0e-4f, 20000) && ! Engine::countsAsPlaying (false, 5.0e-4f, -1));
        CHECK (! Engine::countsAsPlaying (false, 5.0e-5f, 100));

        /* Mid-phrase the autosave leaves the plugins alone: reading a state is
           heard. It says one is waiting, and reads it once nothing has been
           held or heard for as long as asked. */
        {
            auto untilQuiet = [&engine] { for (int i = 0; i < 600 && engine.getQuietMs() < 200; ++i) { render (engine, 8); Thread::sleep (10); } return engine.getQuietMs() >= 200; };
            CHECK (b->setParameterValue (idx, 0.7f));
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            render (engine, 4);
            CHECK (engine.getQuietMs() < 200);
            bool waiting = false;
            engine.captureSetup (-1, true, 200, &waiting);
            CHECK (waiting && b->stateMayHaveChanged());
            // Still held, however long and however quiet: still playing.
            for (int i = 0; i < 30; ++i) { render (engine, 2); Thread::sleep (10); }
            CHECK (engine.getQuietMs() < 200);
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            engine.panic();
            CHECK (untilQuiet());
            engine.captureSetup (-1, true, 200, &waiting);
            CHECK (! waiting && ! b->stateMayHaveChanged());
            // Nothing to read is nothing to wait for; and a save does not wait.
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
            render (engine, 4);
            engine.captureSetup (-1, true, 200, &waiting);
            CHECK (! waiting);
            CHECK (b->setParameterValue (idx, 0.72f));
            engine.captureSetup (-1, true);
            CHECK (! b->stateMayHaveChanged());
            engine.injectMidi (0, MidiMessage::noteOff (1, 60));
            engine.panic(); render (engine, 4);
        }

        CHECK (b->setParameterValue (idx, 0.8f)); render (engine, 2);
        engine.selectProgram (0, 50); settle(); engine.selectProgram (0, 51); settle();

        TemporaryFile two (".stagerig.json");
        CHECK (engine.captureSetup().saveToFile (two.getFile()).wasOk());
        Setup rl;
        CHECK (Setup::loadFromFile (two.getFile(), rl).wasOk());
        const auto& sa = rl.inputs[0].programs[50].slots[0].state;
        const auto& sb = rl.inputs[0].programs[51].slots[0].state;
        std::printf ("     saved states: program 50 %d bytes, program 51 %d bytes, %s\n",
                     (int) sa.getSize(), (int) sb.getSize(), sa == sb ? "IDENTICAL" : "different");
        CHECK (sa.getSize() > 0 && sb.getSize() > 0 && sa != sb);

        engine.loadSetup (rl); settle();
        engine.selectProgram (0, 50); settle();
        engine.selectProgram (0, 51); settle();
        float va = -1.0f, vb = -1.0f;
        auto* ra = engine.getPlugin (0, 50, 0);
        auto* rb = engine.getPlugin (0, 51, 0);
        CHECK (ra != nullptr && rb != nullptr);
        if (ra == nullptr || rb == nullptr) return;
        CHECK (ra->fetchParameterValue (idx, va));
        CHECK (rb->fetchParameterValue (idx, vb));
        std::printf ("     after reload: program 50 -> %.3f (want 0.2), program 51 -> %.3f (want 0.8)\n", va, vb);
        CHECK (std::abs (va - 0.2f) < 0.05f);
        CHECK (std::abs (vb - 0.8f) < 0.05f);
    };
    twoInstances (synth, "LV2");
    {
        AudioPluginFormat* vst3 = nullptr;
        for (auto* f : host.getFormatManager().getFormats())
            if (f->getName() == "VST3") vst3 = f;
        PluginDescription nativeVst3; bool haveVst3 = false;
        if (vst3 != nullptr)
            for (const char* path : { "/usr/lib/vst3/Surge XT.vst3", "/usr/local/lib/vst3/Surge XT.vst3" })
                if (File (path).exists() && ! haveVst3)
                {
                    OwnedArray<PluginDescription> found;
                    host.getKnownPlugins().scanAndAddFile (path, true, found, *vst3);
                    for (auto* d : found)
                        if (d->isInstrument) { nativeVst3 = *d; haveVst3 = true; break; }
                }
        if (haveVst3) twoInstances (nativeVst3, "VST3");
        else std::printf ("     skip VST3 two-instance check (no native VST3 instrument found)\n");

        /* More of the ways two instances of one plugin come about, with the
           VST3: a layer (two slots in one program), copy-and-paste of a program,
           and the editor path -- a change made with the window open, captured
           when the window closes -- followed by a save with no program switch. */
        if (haveVst3)
        {
            const auto& desc = nativeVst3;
            auto param = [] (RemotePlugin* p)
            {
                for (auto& q : p->getParameters()) if (q.automatable && ! q.discrete && q.name.containsIgnoreCase ("cutoff")) return q.index;
                return 0;
            };
            auto saveReload = [&] (const char* label, std::function<void()> checks)
            {
                TemporaryFile f (".stagerig.json");
                CHECK (engine.captureSetup().saveToFile (f.getFile()).wasOk());
                Setup rl; CHECK (Setup::loadFromFile (f.getFile(), rl).wasOk());
                engine.loadSetup (rl); settle();
                std::printf ("     --- %s: saved and reloaded ---\n", label);
                checks();
            };

            // Layer: two slots in one program.
            engine.clearProgram (0, 60); engine.selectProgram (0, 60); settle();
            CHECK (engine.addSlot (0, 60, desc, err)); settle();
            CHECK (engine.addSlot (0, 60, desc, err)); settle();
            if (auto* s0 = engine.getPlugin (0, 60, 0)) if (auto* s1 = engine.getPlugin (0, 60, 1))
            {
                const int idx = param (s0);
                s0->setParameterValue (idx, 0.3f); s1->setParameterValue (idx, 0.7f);
                saveReload ("layer", [&]
                {
                    engine.selectProgram (0, 60); settle();
                    float v0 = -1, v1 = -1;
                    if (auto* r0 = engine.getPlugin (0, 60, 0)) r0->fetchParameterValue (idx, v0);
                    if (auto* r1 = engine.getPlugin (0, 60, 1)) r1->fetchParameterValue (idx, v1);
                    std::printf ("     layer: slot0 %.3f (want 0.3) slot1 %.3f (want 0.7)\n", v0, v1);
                    CHECK (std::abs (v0 - 0.3f) < 0.05f && std::abs (v1 - 0.7f) < 0.05f);
                });
            }

            // Copy and paste: program 61 from 60, then change the copy.
            engine.selectProgram (0, 60); settle();
            engine.copyProgram (0, 60, 61);
            engine.selectProgram (0, 61); settle();
            if (auto* c = engine.getPlugin (0, 61, 0))
            {
                const int idx = param (c);
                c->setParameterValue (idx, 0.9f);
                saveReload ("copy-paste", [&]
                {
                    engine.selectProgram (0, 60); settle(); engine.selectProgram (0, 61); settle();
                    float v60 = -1, v61 = -1;
                    if (auto* r = engine.getPlugin (0, 60, 0)) r->fetchParameterValue (idx, v60);
                    if (auto* r = engine.getPlugin (0, 61, 0)) r->fetchParameterValue (idx, v61);
                    std::printf ("     copy-paste: program 60 %.3f (want 0.3) program 61 %.3f (want 0.9)\n", v60, v61);
                    CHECK (std::abs (v60 - 0.3f) < 0.05f && std::abs (v61 - 0.9f) < 0.05f);
                });
            }

            // Editor path, no program switch before saving.
            engine.clearProgram (0, 62); engine.clearProgram (0, 63);
            engine.selectProgram (0, 62); settle(); CHECK (engine.addSlot (0, 62, desc, err)); settle();
            engine.selectProgram (0, 63); settle(); CHECK (engine.addSlot (0, 63, desc, err)); settle();
            auto* e62 = engine.getPlugin (0, 62, 0); auto* e63 = engine.getPlugin (0, 63, 0);
            if (e62 != nullptr && e63 != nullptr)
            {
                const int idx = param (e62);
                CHECK (e62->showEditor ("62")); pump (1500);
                e62->setParameterValue (idx, 0.15f);
                CHECK (e62->hideEditor()); pump (800);
                CHECK (e63->showEditor ("63")); pump (1500);
                e63->setParameterValue (idx, 0.85f);
                CHECK (e63->hideEditor()); pump (800);
                const auto& d62 = engine.getSetup().inputs[0].programs[62].slots[0].state;
                const auto& d63 = engine.getSetup().inputs[0].programs[63].slots[0].state;
                std::printf ("     after closing editors, model holds %d / %d bytes (%s)\n", (int) d62.getSize(), (int) d63.getSize(),
                             d62 == d63 ? "IDENTICAL" : "different");
                saveReload ("editor path", [&]
                {
                    engine.selectProgram (0, 62); settle(); engine.selectProgram (0, 63); settle();
                    float v62 = -1, v63 = -1;
                    if (auto* r = engine.getPlugin (0, 62, 0)) r->fetchParameterValue (idx, v62);
                    if (auto* r = engine.getPlugin (0, 63, 0)) r->fetchParameterValue (idx, v63);
                    std::printf ("     editor path: program 62 %.3f (want 0.15) program 63 %.3f (want 0.85)\n", v62, v63);
                    CHECK (std::abs (v62 - 0.15f) < 0.05f && std::abs (v63 - 0.85f) < 0.05f);
                });
            }
        }
    }

    // --- an audio input: the signal through a program's chain, trimmed, with a tail ----------
    {
        const int ai = engine.addInput ("Guitar", InputDef::Kind::audio);
        CHECK (engine.getSetup().inputs[(size_t) ai].isAudio());
        engine.setInputAudioChannels (ai, 0, -1);                  // mono, device channel 1
        settle();

        // A 1 kHz tone at 0.5 peak: 0.354 RMS if it comes through untouched.
        AudioBuffer<float> tone (1, kBlock), outBuf (2, kBlock);
        double phase = 0.0;
        auto feed = [&] (int blocks)
        {
            float peak = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < kBlock; ++i) { tone.setSample (0, i, 0.5f * (float) std::sin (phase)); phase += MathConstants<double>::twoPi * 1000.0 / 48000.0; }
                outBuf.clear();
                engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                peak = jmax (peak, outBuf.getRMSLevel (0, 0, kBlock), outBuf.getRMSLevel (1, 0, kBlock));
            }
            return peak;
        };
        const float through = feed (4);
        std::printf ("     audio input, no effects: %.3f rms (tone 0.354)\n", through);
        CHECK (std::abs (through - 0.354f) < 0.03f);
        /* A volume pulled all the way down in one go glides: no sample is further from the one
           before than the tone itself ever is (0.065), where a step was as far as the tone is loud. */
        {
            auto jump = [&]
            {
                const float before = outBuf.getSample (0, kBlock - 1);
                feed (1);
                float most = std::abs (outBuf.getSample (0, 0) - before);
                for (int i = 1; i < kBlock; ++i) most = jmax (most, std::abs (outBuf.getSample (0, i) - outBuf.getSample (0, i - 1)));
                return most;
            };
            engine.setOutputGainDb (0, -60.0f);
            const float down = jump();
            engine.setOutputGainDb (0, 0.0f);
            const float up = jump();
            engine.setInputPan (ai, 1.0f);
            const float panned = jump();
            engine.setInputPan (ai, 0.0f);
            const float back = jump();
            std::printf ("     a volume dropped and raised, a pan thrown across: largest step %.3f %.3f %.3f %.3f\n", down, up, panned, back);
            CHECK (jmax (jmax (down, up), jmax (panned, back)) < 0.08f);
            feed (2);
        }

        /* Finding feedback: a steady lone tone on a microphone is heard as a ring, at its
           frequency; a cut there takes it down 12 dB, a second one 6 more; taken out, it is back. */
        {
            engine.setFindFeedback (true);
            feed (40);
            const auto ring = engine.listenForRinging();
            std::printf ("     finding feedback: input %d rings at %.1f Hz\n", ring.input, ring.hz);
            // (the tone is written as 1 kHz at 48 kHz: at the engine's own rate it is that much lower)
            CHECK (ring.input == ai && std::abs (ring.hz - 1000.0f * (float) (engine.getSampleRate() / 48000.0)) < 5.0f);
            engine.addInputNotch (ai, ring.hz);
            feed (20);
            const float cut = feed (4);
            engine.addInputNotch (ai, ring.hz);
            feed (20);
            const float deeper = feed (4);
            std::printf ("     cut there: %.3f, then %.3f (was %.3f)\n", cut, deeper, through);
            CHECK (std::abs (Decibels::gainToDecibels (cut / through) + 12.0f) < 1.0f);
            CHECK (std::abs (Decibels::gainToDecibels (deeper / through) + 18.0f) < 1.0f);
            const auto keptCuts = Setup::fromVar (engine.getSetup().toVar());
            CHECK (keptCuts.inputs[(size_t) ai].notches.size() == 1 && keptCuts.inputs[(size_t) ai].notches[0].db == -18.0f && keptCuts.neededFormatVersion() == 8);
            engine.removeInputNotch (ai, 0);
            feed (20);
            CHECK (std::abs (feed (4) - through) < 0.03f);
            engine.setFindFeedback (false);
        }

        // The meter reads the arriving peak, both sides for a mono input, before the trim.
        {
            const auto lv = engine.getInputLevel (ai);
            std::printf ("     meter: L %.3f R %.3f clip %d (tone peak 0.5)\n", lv.left, lv.right, (int) lv.clipped);
            CHECK (std::abs (lv.left - 0.5f) < 0.02f && std::abs (lv.right - 0.5f) < 0.02f && ! lv.clipped);
            const auto none = engine.getInputLevel (0);
            CHECK (none.left == 0.0f && none.right == 0.0f);               // a keyboard input has no meter
        }

        engine.setProgramInputGainDb (ai, 0, -6.0f);
        feed (1);                                            // it glides there over one block
        const float trimmed = feed (4);
        std::printf ("     trimmed -6 dB: %.3f rms (want 0.177)\n", trimmed);
        CHECK (std::abs (trimmed - 0.177f) < 0.02f);
        CHECK (std::abs (engine.getInputLevel (ai).left - 0.5f) < 0.02f);    // the trim does not move the meter

        // Full scale lights the clip mark; silence lets the meter fall.
        for (int i = 0; i < kBlock; ++i) tone.setSample (0, i, i % 2 ? 1.0f : -1.0f);
        outBuf.clear();
        engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
        CHECK (engine.getInputLevel (ai).clipped);
        tone.clear();
        for (int b = 0; b < 48; ++b) { outBuf.clear(); engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock); }

        /* The safety guard: nothing over the ceiling, and nothing that is not
           a number, leaves for the PA -- and below the ceiling it does
           nothing at all. Four times full scale, with a NaN and an infinity
           in it, as a broken plugin or a feedback squeal might send. */
        {
            engine.setProgramInputGainDb (ai, 0, 0.0f);
            const int limitedBefore = engine.getGuardLimitedBlocks();
            for (int i = 0; i < kBlock; ++i) tone.setSample (0, i, i % 2 ? 4.0f : -4.0f);
            float worst = 0.0f;
            bool finite = true;
            for (int b = 0; b < 4; ++b)
            {
                outBuf.clear();
                engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < kBlock; ++i)
                    {
                        const float v = outBuf.getSample (c, i);
                        if (! std::isfinite (v)) finite = false;
                        else worst = jmax (worst, std::abs (v));
                    }
            }
            std::printf ("     safety guard: 4x full scale in, peak %.3f out, all finite %d\n", worst, (int) finite);
            CHECK (finite);
            CHECK (worst <= Engine::safetyCeiling + 1e-5f);
            CHECK (worst > 0.9f);                                   // turned down, not shut off
            CHECK (engine.getGuardLimitedBlocks() > limitedBefore);

            /* What is not a number never gets as far as the guard from a device
               channel: the block it comes in is taken as silence, so it cannot
               settle in a notch or an effect and stay. With a notch on the input,
               the very next clean block is heard. */
            engine.addInputNotch (ai, 1000.0f);
            tone.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
            tone.setSample (0, 11, std::numeric_limits<float>::infinity());
            bool badFinite = true; float badPeak = 0.0f;
            for (int b = 0; b < 4; ++b)
            {
                outBuf.clear();
                engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < kBlock; ++i)
                    {
                        const float v = outBuf.getSample (c, i);
                        if (! std::isfinite (v)) badFinite = false; else badPeak = jmax (badPeak, std::abs (v));
                    }
            }
            for (int i = 0; i < kBlock; ++i) tone.setSample (0, i, i % 2 ? 0.5f : -0.5f);
            float afterPeak = 0.0f; bool afterFinite = true;
            for (int b = 0; b < 2; ++b)
            {
                outBuf.clear();
                engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                for (int i = 0; i < kBlock; ++i) { const float v = outBuf.getSample (0, i); if (! std::isfinite (v)) afterFinite = false; else afterPeak = jmax (afterPeak, std::abs (v)); }
            }
            std::printf ("     NaN and inf on a device channel: peak %.3f out while they come, %.3f from the clean block after\n", badPeak, afterPeak);
            CHECK (badFinite && afterFinite);
            CHECK (afterPeak > 0.2f);                               // the notch still works: it was never given the bad block
            while (! engine.getSetup().inputs[(size_t) ai].notches.empty()) engine.removeInputNotch (ai, 0);

            tone.clear();
            for (int b = 0; b < 48000 / kBlock; ++b)             // a second of silence: the guard lets go
            { outBuf.clear(); engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock); }
            const int limitedNow = engine.getGuardLimitedBlocks();
            const float clean = feed (4);
            std::printf ("     after the guard let go: %.4f rms (tone 0.354, untouched)\n", clean);
            CHECK (std::abs (clean - 0.3536f) < 0.006f);
            CHECK (engine.getGuardLimitedBlocks() == limitedNow);
            engine.setProgramInputGainDb (ai, 0, -6.0f);
            // Leave the meter as the checks below expect it: full scale, then half a second of silence.
            for (int i = 0; i < kBlock; ++i) tone.setSample (0, i, i % 2 ? 1.0f : -1.0f);
            outBuf.clear();
            engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
            tone.clear();
            for (int b = 0; b < 48; ++b) { outBuf.clear(); engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock); }
        }
        std::printf ("     after half a second of silence: %.3f\n", engine.getInputLevel (ai).left);
        CHECK (engine.getInputLevel (ai).left < 0.4f && engine.getInputLevel (ai).left > 0.2f);   // 20 dB/s: about -10 dB in 0.5 s

        // An effect in the chain still carries the signal.
        PluginDescription anyFx; bool haveAnyFx = false;
        for (auto& d : host.getKnownPlugins().getTypes())
            if (! d.isInstrument && d.name.containsIgnoreCase ("Stereo Tools")) { anyFx = d; haveAnyFx = true; }
        if (haveAnyFx)
        {
            CHECK (engine.addEffect (ai, 0, -1, anyFx, err)); settle();
            const float withFx = feed (6);
            std::printf ("     through %s: %.3f rms\n", anyFx.name.toRawUTF8(), withFx);
            CHECK (withFx > 0.08f);
        }

        // A program change: the new program carries the input at its own trim; the old one rings out.
        engine.selectProgram (ai, 1); settle();
        const float switched = feed (6);
        std::printf ("     after a change to an empty program: %.3f rms (want 0.354)\n", switched);
        CHECK (std::abs (switched - 0.354f) < 0.03f);

        /* The tuner: it hears the input, silences the sound while it does if
           asked, and names the note. */
        {
            engine.setTuner (ai, true);
            const float muted = feed (48000 / kBlock / 4);     // a quarter of a second: enough to hear a note
            const auto r = engine.readTuner();
            std::printf ("     tuner on 1 kHz: %s %+.1f cents, %.1f Hz; sound while tuning %.4f rms\n", r.name().toRawUTF8(), r.cents, r.hz, muted);
            // The tone is made for 48 kHz; at the engine's own rate it is that much lower.
            const float wantHz = (float) (1000.0 * engine.getSampleRate() / 48000.0);
            const double wantNote = 69.0 + 12.0 * std::log2 (wantHz / 440.0);
            const float wantCents = (float) ((wantNote - std::round (wantNote)) * 100.0);
            std::printf ("     (want %.1f Hz, %+.1f cents)\n", wantHz, wantCents);
            CHECK (std::abs (r.hz - wantHz) < 2.0f && std::abs (r.cents - wantCents) < 2.0f && r.midiNote == (int) std::round (wantNote));
            CHECK (muted < 1e-3f);
            engine.setTuner (ai, false);
            CHECK (feed (4) > 0.08f);                   // not silenced: heard while tuning
            engine.setTuner (-1, true);
            CHECK (engine.getTunerInput() == -1 && feed (4) > 0.08f);
        }

        /* The input's own effects: before the sound, the same whatever the
           sound, worked from the input's pedals by their own mappings. */
        if (haveAnyFx)
        {
            const int rackAt = Engine::inputRackAddress (ai);
            CHECK (Engine::isInputRackAddress (rackAt) && ! Engine::isOutputAddress (rackAt) && ! Engine::isSharedAddress (rackAt));
            CHECK (Engine::isOutputAddress (Engine::outputAddress (3)) && ! Engine::isOutputAddress (Engine::sharedAddress));
            CHECK (engine.addEffect (rackAt, 0, -1, anyFx, err)); settle();
            CHECK (engine.isPluginAlive (rackAt, 0, -1, 0));
            CHECK (engine.getSetup().inputs[(size_t) ai].rack.effects.size() == 1);
            auto* rackFx = engine.getPlugin (rackAt, 0, -1, 0);
            const float open = feed (6);
            std::printf ("     through the input's own %s: %.3f rms\n", anyFx.name.toRawUTF8(), open);
            CHECK (open > 0.08f);

            // A controller on its output level: at 0 the input is all but silent, whatever the sound.
            int levelParam = -1;
            if (rackFx != nullptr)
                for (auto& pi : rackFx->getParameters())
                    if (pi.name.containsIgnoreCase ("output") || pi.name.containsIgnoreCase ("level out")) { levelParam = pi.index; break; }
            CHECK (levelParam >= 0);
            if (levelParam >= 0)
            {
                MappingDef m;
                m.source = MappingDef::Source::CC; m.number = 21; m.slot = -1; m.effect = 0;
                m.paramId = rackFx->getParameters()[(size_t) levelParam].id;
                m.paramName = rackFx->getParameters()[(size_t) levelParam].name;
                engine.addMapping (rackAt, 0, m);
                CHECK (engine.getSetup().inputs[(size_t) ai].rack.mappings.size() == 1);
                engine.injectMidi (ai, MidiMessage::controllerEvent (1, 21, 0));
                feed (2); pump (30);
                const float down = feed (6);
                std::printf ("     input effect's level at 0 by CC 21: %.4f rms (was %.3f)\n", down, open);
                CHECK (down < open * 0.25f);

                // A change of sound leaves the input's effects alone: the same plugin, still turned down.
                engine.selectProgram (ai, 2); settle();
                CHECK (engine.getPlugin (rackAt, 0, -1, 0) == rackFx);
                const float after = feed (6);
                std::printf ("     after a sound change: %.4f rms (still down)\n", after);
                CHECK (after < open * 0.25f);
                engine.injectMidi (ai, MidiMessage::controllerEvent (1, 21, 127));
                feed (2); pump (30);
                CHECK (feed (6) > open * 0.5f);
                engine.removeMapping (rackAt, 0, 0);
            }

            // A pedal switches it off and on: the model follows, so it is saved as it is.
            {
                MappingDef m;
                m.source = MappingDef::Source::CC; m.number = 20; m.slot = -1; m.effect = 0; m.paramId = "#on";
                engine.addMapping (rackAt, 0, m);
                engine.injectMidi (ai, MidiMessage::controllerEvent (1, 20, 0));
                feed (2); pump (30);
                CHECK (engine.getSetup().inputs[(size_t) ai].rack.effects[0].bypassed);
                engine.injectMidi (ai, MidiMessage::controllerEvent (1, 20, 127));
                feed (2); pump (30);
                CHECK (! engine.getSetup().inputs[(size_t) ai].rack.effects[0].bypassed);
            }
            // As the effects window's Learn makes it: each press flips it, and it stays with its effect when that is moved.
            {
                CHECK (engine.addEffect (rackAt, 0, -1, anyFx, err)); settle();
                MappingDef m;
                m.source = MappingDef::Source::CC; m.number = 23; m.slot = -1; m.effect = 0; m.paramId = "#toggle";
                engine.addMapping (rackAt, 0, m);
                const auto& effects = engine.getSetup().inputs[(size_t) ai].rack.effects;
                auto press = [&] { engine.injectMidi (ai, MidiMessage::controllerEvent (1, 23, 127)); feed (2); pump (30);
                                   engine.injectMidi (ai, MidiMessage::controllerEvent (1, 23, 0));   feed (2); pump (30); };
                press(); CHECK (effects[0].bypassed && ! effects[1].bypassed);
                press(); CHECK (! effects[0].bypassed && ! effects[1].bypassed);
                engine.moveEffect (rackAt, 0, -1, 0, 1); settle();
                press(); CHECK (! effects[0].bypassed && effects[1].bypassed);
                press();
                engine.moveEffect (rackAt, 0, -1, 1, 0); settle();
                engine.removeMapping (rackAt, 0, 1);
                engine.removeEffect (rackAt, 0, -1, 1); settle();
            }
            // Saved with the input, mappings and all.
            {
                const auto saved = engine.captureSetup();
                CHECK (saved.inputs[(size_t) ai].rack.effects.size() == 1 && saved.inputs[(size_t) ai].rack.mappings.size() == 1);
                CHECK (saved.neededFormatVersion() == 4);
            }
        }

        // Nothing leaks to a keyboard input's programs.
        engine.removeInput (ai);
        CHECK (feed (2) < 1e-3f);
    }

    // --- outputs: an input on its own device channels, through a master chain, at a master volume --
    {
        CHECK (engine.getSetup().outputs.size() == 1);
        const int mon = engine.addOutput ("Monitors", 2, 3);
        CHECK (mon == 1);
        engine.clearProgram (0, 70);
        engine.selectProgram (0, 70); settle();
        CHECK (engine.addSlot (0, 70, synth, err)); settle();
        engine.setInputOutput (0, mon);

        AudioBuffer<float> out4 (4, kBlock);
        auto levels = [&] (int blocks)
        {
            std::array<float, 4> peak {};
            for (int b = 0; b < blocks; ++b)
            {
                out4.clear();
                engine.renderBlockForTesting (out4.getArrayOfWritePointers(), 4, kBlock);
                for (int c = 0; c < 4; ++c) peak[(size_t) c] = jmax (peak[(size_t) c], out4.getRMSLevel (c, 0, kBlock));
            }
            return peak;
        };
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        const auto p = levels (8);
        std::printf ("     on Monitors (3+4): ch1 %.3f ch2 %.3f ch3 %.3f ch4 %.3f\n", p[0], p[1], p[2], p[3]);
        CHECK (p[2] > 0.02f && p[3] > 0.02f && p[0] < 1e-4f && p[1] < 1e-4f);

        // A monitor mix: the input plays on the first output, and the monitor output hears it at its own level
        {
            engine.setInputOutput (0, 0);
            levels (8);                                         // the note settles on its new output
            const auto house = levels (8);
            CHECK (house[0] > 0.02f && house[2] < 1e-4f);
            engine.setOutputMonitor (0, true);
            CHECK (! engine.getSetup().outputs[0].monitor);             // never the house's
            engine.setOutputMonitor (mon, true);
            const auto same = levels (8);
            engine.setMonitorLevel (mon, 0, -6.0f);
            levels (1);                                          // it glides there over one block
            const auto less = levels (8);
            std::printf ("     a monitor mix: house %.3f, in the mix %.3f, at -6 dB %.3f (house still %.3f)\n", house[0], same[2], less[2], less[0]);
            CHECK (std::abs (same[2] - same[0]) < same[0] * 0.1f);
            CHECK (std::abs (less[2] - less[0] * 0.5f) < less[0] * 0.1f);
            // (the house against itself over time is no check: this synth's level wanders; ch1 against ch3 in one pass is)
            const auto kept = Setup::fromVar (engine.getSetup().toVar());
            CHECK (kept.outputs[(size_t) mon].monitor && kept.inputs[0].monitorDb.size() == 2 && kept.inputs[0].monitorDb[1] == -6.0f);
            CHECK (engine.getMonitorLevel (mon, 0) == -6.0f && engine.getMonitorLevel (mon, Engine::monitorTrack) == 0.0f);
            // The click in a mix: none until asked for, then kept with the mix
            CHECK (engine.getMonitorLevel (mon, Engine::monitorClick) == -60.0f);
            engine.setMonitorLevel (mon, Engine::monitorClick, -3.0f);
            CHECK (Setup::fromVar (engine.getSetup().toVar()).outputs[(size_t) mon].monitorClickDb == -3.0f);
            engine.setMonitorLevel (mon, Engine::monitorClick, -60.0f);
            /* The mixing desk: the input's channel. Its fader moves the house and not the
               monitor mix; a group's fader comes on top; a mute, its own or a group's,
               silences it in the house and leaves the monitor mix alone. (The monitor mix hears it at -6 dB here.) */
            {
                engine.setInputLevelDb (0, -6.0f);
                levels (2);
                const auto fad = levels (8);
                std::printf ("     the desk: channel at -6 dB: house %.3f, monitor mix %.3f\n", fad[0], fad[2]);
                CHECK (std::abs (fad[0] - fad[2]) < fad[2] * 0.1f);             // both at half now
                const int band = engine.addMixGroup ("Band");
                CHECK (band == 0);
                engine.setInputGroups (0, 1);
                engine.setMixGroupLevelDb (band, -6.0f);
                levels (2);
                const auto grp = levels (8);
                std::printf ("     in a group at -6 dB: house %.3f, monitor mix %.3f\n", grp[0], grp[2]);
                CHECK (std::abs (grp[0] - grp[2] * 0.5f) < grp[2] * 0.06f);
                const auto keptDesk = Setup::fromVar (engine.getSetup().toVar());
                CHECK (keptDesk.neededFormatVersion() == 8);
                CHECK (keptDesk.inputs[0].levelDb == -6.0f && keptDesk.inputs[0].groups == 1
                       && keptDesk.mixGroups.size() == 1 && keptDesk.mixGroups[0].name == "Band" && keptDesk.mixGroups[0].levelDb == -6.0f);
                engine.setMixGroupMuted (band, true);
                levels (2);
                const auto gm = levels (8);
                CHECK (gm[0] < 1e-4f && gm[2] > 0.01f);         // the house; the in-ear mix keeps it
                engine.setMixGroupMuted (band, false);
                engine.setInputMuted (0, true);
                levels (2);
                const auto cm = levels (8);
                CHECK (cm[0] < 1e-4f && cm[2] > 0.01f);
                engine.setInputMuted (0, false);
                /* A song's own mix. The song that is up takes the house faders and mutes as they
                   are; moving one changes that song's mix alone; a song without its own plays on
                   the setup's; and both come back in a saved setup. */
                {
                    const int was = engine.currentSongIndex();
                    const int lead = engine.addSong ("Her lead"), plain = engine.addSong ("Everyone else's");
                    auto level = [&] { return engine.getSetup().inputs[0].levelDb; };
                    engine.selectSong (lead);
                    CHECK (! engine.songHasOwnMix (lead) && level() == -6.0f);
                    engine.setSongOwnMix (lead, true);
                    engine.setInputLevelDb (0, -12.0f);
                    engine.setMixGroupMuted (band, true);
                    CHECK (engine.getSetup().songs[(size_t) lead].mix.inputs[0].levelDb == -12.0f
                           && engine.getSetup().songs[(size_t) lead].mix.groups[(size_t) band].muted);
                    engine.selectSong (plain);
                    std::printf ("     a song's own mix: leaving it, the channel is at %.1f dB\n", level());
                    CHECK (level() == -6.0f && ! engine.getSetup().mixGroups[(size_t) band].muted);
                    engine.setInputLevelDb (0, -3.0f);                      // the setup's mix, moved at a plain song
                    CHECK (engine.getSetup().songs[(size_t) lead].mix.inputs[0].levelDb == -12.0f);
                    engine.selectSong (lead);
                    CHECK (level() == -12.0f && engine.getSetup().mixGroups[(size_t) band].muted);
                    levels (2);
                    CHECK (levels (8)[0] < 1e-4f);                          // and it is what plays: the group is muted
                    // Saved while the song's mix is up: the setup's own mix is kept beside it
                    auto kept = Setup::fromVar (engine.getSetup().toVar());
                    CHECK (kept.neededFormatVersion() == 8 && kept.mixSong == lead && kept.songs[(size_t) lead].ownMix
                           && kept.songs[(size_t) lead].mix.inputs[0].levelDb == -12.0f && kept.baseMix.inputs[0].levelDb == -3.0f
                           && ! kept.songs[(size_t) plain].ownMix);
                    // The song moved in the list: its mix goes with it
                    CHECK (engine.moveSong (lead, 1) == plain && engine.getSetup().mixSong == plain);
                    CHECK (engine.moveSong (plain, -1) == lead && engine.getSetup().mixSong == lead);
                    engine.selectSong (plain);
                    CHECK (level() == -3.0f);
                    engine.selectSong (lead);
                    engine.setSongOwnMix (lead, false);                     // given up while it is up: back to the setup's
                    CHECK (level() == -3.0f && ! engine.getSetup().mixGroups[(size_t) band].muted && engine.getSetup().mixSong == -1);
                    engine.setSongOwnMix (lead, true);
                    engine.setInputLevelDb (0, -20.0f);
                    engine.removeSong (lead);                               // removed while its mix is up
                    CHECK (level() == -3.0f && engine.getSetup().mixSong == -1);
                    engine.removeSong (engine.getSetup().songs.size() > 0 ? (int) engine.getSetup().songs.size() - 1 : 0);
                    engine.setInputLevelDb (0, -6.0f);
                    if (was >= 0) engine.selectSong (was);
                }
                engine.removeMixGroup (band);
                CHECK (engine.getSetup().inputs[0].groups == 0 && engine.getSetup().mixGroups.empty());
                /* Solo. In place: another input soloed, this one goes quiet in the house and stays
                   in the monitor mix. Listened to on an output: that output plays the soloed
                   channel alone, ahead of its fader, and the house is as it was. */
                {
                    const int other = engine.addInput ("Other", InputDef::Kind::midi);
                    settle();
                    engine.setInputSolo (other, true);
                    levels (2);
                    const auto away = levels (8);
                    std::printf ("     another channel soloed in place: house %.4f, monitor mix %.3f\n", away[0], away[2]);
                    CHECK (away[0] < 1e-4f && away[2] > 0.01f);
                    engine.setInputSolo (other, false);
                    engine.setInputSolo (0, true);
                    engine.setInputLevelDb (0, -12.0f);
                    engine.setSoloOutput (mon);
                    levels (2);
                    const auto heard = levels (8);
                    std::printf ("     soloed to an output, its fader at -12 dB: house %.3f, there %.3f\n", heard[0], heard[2]);
                    CHECK (std::abs (heard[2] - heard[0] * 4.0f) < heard[2] * 0.1f);       // ahead of the fader: four times the house's
                    CHECK (Setup::fromVar (engine.getSetup().toVar()).soloOutput == mon);
                    engine.clearSolos();
                    CHECK (! engine.anySolo());
                    engine.setSoloOutput (-1);
                    engine.removeInput (other);
                    settle();
                }
                engine.setInputLevelDb (0, 0.0f);
                engine.setInputPan (0, -1.0f);
                levels (2);
                const auto left = levels (8);
                std::printf ("     panned hard left: ch1 %.3f ch2 %.3f\n", left[0], left[1]);
                CHECK (left[0] > 0.02f && left[1] < 1e-4f);
                engine.setInputPan (0, 0.0f);
                levels (2);
                const auto back = levels (8);
                CHECK (std::abs (back[2] - back[0] * 0.5f) < back[0] * 0.1f);  // as it was: the house full, the mix at -6 dB
                CHECK (Setup::fromVar (engine.getSetup().toVar()).neededFormatVersion() < 8);
                /* The channel's own sends. The Harmony with no key held gives back what it is
                   sent, so at 0 dB the house is twice as loud. After the fader the send goes down
                   with it; ahead of it, it stays; muted, neither sends; the pan reaches the one after. */
                {
                    const float dry = back[0];
                    const int fx = engine.addSend ("Verb");
                    CHECK (fx == 0);
                    engine.setMonitorLevel (mon, Engine::monitorSend (fx), -60.0f);
                    auto house = [&] { levels (2); return levels (8); };
                    CHECK (std::abs (house()[0] - dry) < dry * 0.06f);                      // off until it is turned up
                    CHECK (engine.getSetup().feeding (fx).isEmpty());
                    engine.setInputSendDb (0, fx, 0.0f);
                    CHECK (engine.getSetup().feeding (fx) == StringArray { engine.getSetup().inputs[0].name });
                    CHECK (std::abs (house()[0] - dry) < dry * 0.06f);                      // no effect on it: nothing comes back
                    // The levels here are read from what the Harmony hands on of the voice itself
                    auto passing = [&engine, &err] (int k)
                    {
                        CHECK (engine.addEffect (Engine::sendAddress (k), 0, -1, BuiltInEffectsFormat::describe ("stagerig:harmony"), err));
                        pump (30);
                        for (int w = 0; w < 200 && ! engine.isPluginAlive (Engine::sendAddress (k), 0, -1, 0); ++w) pump (20);
                        CHECK (engine.isPluginAlive (Engine::sendAddress (k), 0, -1, 0));
                    };
                    passing (fx);
                    const auto post0 = house();
                    // Switched off, it is silent: in the house and in the monitor mix, and not the sound again. On, it is back.
                    engine.setMonitorLevel (mon, Engine::monitorSend (fx), 0.0f);
                    const auto lit = house();
                    engine.setEffectBypassed (Engine::sendAddress (fx), 0, -1, 0, true);
                    const auto unlit = house();
                    engine.setEffectBypassed (Engine::sendAddress (fx), 0, -1, 0, false);
                    const auto again = house();
                    engine.setMonitorLevel (mon, Engine::monitorSend (fx), -60.0f);
                    std::printf ("     a send effect on, off, on: house %.3f %.3f %.3f, monitor mix %.3f %.3f %.3f\n", lit[0], unlit[0], again[0], lit[2], unlit[2], again[2]);
                    CHECK (std::abs (unlit[0] - dry) < dry * 0.06f && std::abs (unlit[2] - back[2]) < back[2] * 0.1f);
                    CHECK (std::abs (again[0] - lit[0]) < dry * 0.12f && lit[0] > dry * 1.7f && lit[2] > back[2] * 2.0f);
                    engine.setInputLevelDb (0, -6.0f);
                    const auto post6 = house();
                    engine.setInputSendPre (0, fx, true);
                    const auto pre6 = house();
                    std::printf ("     a channel's send at 0 dB: dry %.3f, with it %.3f; fader at -6: after it %.3f, ahead of it %.3f\n", dry, post0[0], post6[0], pre6[0]);
                    CHECK (std::abs (post0[0] - dry * 2.0f) < dry * 0.12f);
                    CHECK (std::abs (post6[0] - dry) < dry * 0.08f);
                    CHECK (std::abs (pre6[0] - dry * 1.5f) < dry * 0.1f);
                    CHECK (std::abs (pre6[2] - back[2]) < back[2] * 0.1f);                  // the in-ear mix, its effects off, hears none of it
                    /* In a monitor mix each send effect has a level of its own, ahead of its return:
                       the house's fader for it moves nothing there, and one mix's no other's. */
                    {
                        engine.setInputLevelDb (0, 0.0f);
                        engine.setInputSendPre (0, fx, false);
                        engine.setMonitorLevel (mon, Engine::monitorSend (fx), 0.0f);
                        const auto up = house();                                            // the input at half, the effect at one
                        engine.setSendReturnDb (fx, -60.0f);
                        const auto returnDown = house();
                        engine.setMonitorLevel (mon, Engine::monitorSend (fx), -6.0f);
                        const auto less = house();
                        std::printf ("     a send in a monitor mix: %.3f there; its return off in the house %.3f, there %.3f; at -6 dB there %.3f\n", up[2], returnDown[0], returnDown[2], less[2]);
                        CHECK (std::abs (up[2] - dry * 1.5f) < dry * 0.1f);
                        CHECK (std::abs (returnDown[0] - dry) < dry * 0.06f);
                        CHECK (std::abs (returnDown[2] - up[2]) < dry * 0.08f);
                        CHECK (std::abs (less[2] - dry) < dry * 0.08f);
                        // Its return on the monitor's own output: one level for the two, and the house without it
                        engine.setSendReturnDb (fx, 0.0f);
                        engine.setSendOutput (fx, mon);
                        engine.setMonitorLevel (mon, Engine::monitorSend (fx), -20.0f);
                        CHECK (engine.getSetup().sends[(size_t) fx].returnDb == -20.0f && engine.getMonitorLevel (mon, Engine::monitorSend (fx)) == -20.0f);
                        engine.setSendReturnDb (fx, 0.0f);
                        engine.setSendOutput (fx, 0);
                        CHECK (engine.getMonitorLevel (mon, Engine::monitorSend (fx)) == -6.0f);
                        CHECK (Setup::fromVar (engine.getSetup().toVar()).monitorSendDb (mon, fx) == -6.0f);
                        // A mix made later starts as the house hears it
                        engine.setSendReturnDb (fx, -9.0f);
                        engine.setOutputMonitor (mon, false);
                        engine.setOutputMonitor (mon, true);
                        CHECK (engine.getMonitorLevel (mon, Engine::monitorSend (fx)) == -9.0f);
                        engine.setSendReturnDb (fx, 0.0f);
                        engine.setMonitorLevel (mon, Engine::monitorSend (fx), -60.0f);
                        engine.setInputLevelDb (0, -6.0f);                                  // as it was found
                        engine.setInputSendPre (0, fx, true);
                    }
                    engine.setInputMuted (0, true);
                    CHECK (house()[0] < 1e-4f);
                    engine.setInputMuted (0, false);
                    const auto kept9 = Setup::fromVar (engine.getSetup().toVar());
                    CHECK (kept9.neededFormatVersion() == 9 && kept9.inputs[0].channelSend (fx).db == 0.0f && kept9.inputs[0].channelSend (fx).pre);
                    engine.setInputLevelDb (0, 0.0f);
                    engine.setInputSendPre (0, fx, false);
                    engine.setInputPan (0, -1.0f);
                    const auto side = house();
                    CHECK (side[0] > 0.02f && side[1] < 1e-4f);
                    engine.setInputPan (0, 0.0f);
                    // One removed ahead of it: its level goes with it to its new number
                    const int second = engine.addSend ("Echo");
                    passing (second);
                    engine.setInputSendDb (0, second, -6.0f);
                    CHECK (engine.getMonitorLevel (mon, Engine::monitorSend (second)) == 0.0f);
                    engine.setMonitorLevel (mon, Engine::monitorSend (second), 6.0f);
                    engine.removeSend (fx);
                    CHECK (engine.getMonitorLevel (mon, Engine::monitorSend (0)) == 6.0f);       // in the monitor mix too
                    CHECK (engine.getSetup().inputs[0].channelSends.size() == 1 && engine.getSetup().inputs[0].channelSend (0).db == -6.0f);
                    const auto moved = house();
                    std::printf ("     one send removed, the other at -6 dB: %.3f\n", moved[0]);
                    CHECK (std::abs (moved[0] - dry * 1.5f) < dry * 0.1f);
                    CHECK (std::abs (moved[2] - dry * 1.5f) < dry * 0.1f);                  // half, and half again twice as loud
                    engine.removeSend (0);
                    CHECK (std::abs (house()[0] - dry) < dry * 0.06f);
                    CHECK (Setup::fromVar (engine.getSetup().toVar()).neededFormatVersion() < 8);
                }
            }
            // The in-ear mix listening to the house: what leaves the first output, whatever its own mix holds
            {
                engine.setOutputGainDb (0, -12.0f);         // a quarter: its own mix would be at half
                engine.setOutputHearsHouse (mon, true);
                levels (2);
                const auto hh = levels (8);
                std::printf ("     an in-ear mix on the house (house at -12 dB): house %.3f, there %.3f\n", hh[0], hh[2]);
                CHECK (std::abs (hh[2] - hh[0]) < hh[0] * 0.05f);
                engine.setOutputHearsHouse (mon, false);
                engine.setOutputGainDb (0, 0.0f);
                levels (2);
            }
            engine.setMonitorLevel (mon, 0, -60.0f);
            levels (1);
            const auto off = levels (8);
            CHECK (off[2] < 1e-4f && off[0] > 0.02f);
            // Sent there itself, its level in the mix is its level
            engine.setInputOutput (0, mon);
            engine.setMonitorLevel (mon, 0, 0.0f);
            levels (8);
            const auto full = levels (8);
            engine.setMonitorLevel (mon, 0, -6.0f);
            const auto own = levels (8);
            std::printf ("     sent to the monitor output itself at -6 dB: %.3f (%.3f at 0)\n", own[2], full[2]);
            CHECK (own[2] > full[2] * 0.3f && own[2] < full[2] * 0.8f && own[0] < 1e-4f);     // about half; this synth's level wanders a little
            engine.setMonitorLevel (mon, 0, 0.0f);
            engine.setOutputMonitor (mon, false);
            engine.setInputOutput (0, 0);
            const auto none = levels (8);
            CHECK (none[2] < 1e-4f && none[0] > 0.02f);
            engine.setInputOutput (0, mon);
        }

        engine.setOutputGainDb (mon, -6.0f);
        const auto q = levels (8);
        std::printf ("     master -6 dB: ch3 %.3f (was %.3f)\n", q[2], p[2]);
        CHECK (std::abs (q[2] - p[2] * 0.5f) < p[2] * 0.15f);

        PluginDescription masterFx; bool haveMasterFx = false;
        for (auto& d : host.getKnownPlugins().getTypes())
            if (! d.isInstrument && d.name.containsIgnoreCase ("Stereo Tools")) { masterFx = d; haveMasterFx = true; }
        if (haveMasterFx)
        {
            CHECK (engine.addEffect (Engine::outputAddress (mon), 0, -1, masterFx, err)); settle();
            CHECK (engine.isPluginAlive (Engine::outputAddress (mon), 0, -1, 0));
            const auto r = levels (8);
            std::printf ("     through the master chain: ch3 %.3f\n", r[2]);
            CHECK (r[2] > 0.01f);
            CHECK (engine.getSetup().outputs[(size_t) mon].chain.effects.size() == 1);

            /* A panel knob on the master effects, given a controller: any input's
               knob turns it, as an output's volume is turned; and the switch it
               also has is the effect off and on. */
            const int oa = Engine::outputAddress (mon);
            if (auto* mfx = engine.getPlugin (oa, 0, -1, 0); mfx != nullptr && ! mfx->getParameters().empty())
            {
                const auto& par = mfx->getParameters().front();
                PanelKnob k;
                k.name = "Width"; k.cc = 22;
                PanelKnob::Target t; t.effect = 0; t.paramId = par.id; t.paramName = par.name; t.minValue = 0.25f; t.maxValue = 0.75f;
                k.targets = { t };
                PanelKnob sw;
                sw.name = "In"; sw.isSwitch = true; sw.value = 1.0f; sw.cc = 23;
                PanelKnob::Target on; on.effect = 0; on.paramId = "#on";
                sw.targets = { on };
                engine.setPanel (oa, 0, -1, { k, sw });
                auto parNow = [&] { float v = -1.0f; mfx->fetchParameterValue (par.index, v); return v; };
                const float parWas = parNow();
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 22, 127));
                pump (120);
                std::printf ("     master panel knob from CC 22: %s at %f\n", par.name.toRawUTF8(), parNow());
                CHECK (std::abs (parNow() - 0.75f) < 0.02f);
                CHECK (std::abs (engine.getPanel (oa, 0, -1)[0].value - 1.0f) < 0.01f);      // the knob on the screen went with it
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 22, 0));
                pump (120);
                CHECK (std::abs (parNow() - 0.25f) < 0.02f);
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 23, 0));
                pump (120);
                CHECK (engine.getSetup().outputs[(size_t) mon].chain.effects[0].bypassed);
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 23, 127));
                pump (120);
                CHECK (! engine.getSetup().outputs[(size_t) mon].chain.effects[0].bypassed);

                /* A rig knob's controller is not used up: the same CC still
                   reaches everything else on it (here, the output's volume). */
                engine.setOutputVolumeCC (mon, 22);
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 22, 0));
                pump (120);
                std::printf ("     CC 22 also turns the volume: %.1f dB, knob at %f\n",
                             engine.getSetup().outputs[(size_t) mon].gainDb, parNow());
                CHECK (engine.getSetup().outputs[(size_t) mon].gainDb < -40.0f);
                CHECK (std::abs (parNow() - 0.25f) < 0.02f);
                engine.injectMidi (1, MidiMessage::controllerEvent (3, 22, 127));
                pump (120);
                CHECK (std::abs (engine.getSetup().outputs[(size_t) mon].gainDb) < 0.01f);
                CHECK (std::abs (parNow() - 0.75f) < 0.02f);
                engine.setOutputVolumeCC (mon, 0);

                // The knobs are saved with the output, and come back with it
                {
                    const auto saved = Setup::fromVar (engine.captureSetup().toVar());
                    const auto& p = saved.outputs[(size_t) mon].chain.panel;
                    CHECK (p.size() == 2 && p[0].name == "Width" && p[0].cc == 22 && p[1].isSwitch && p[1].cc == 23);
                    CHECK (p.size() == 2 && p[0].targets.size() == 1 && p[0].targets[0].paramId == par.id);
                }
                engine.setPanel (oa, 0, -1, {});
                mfx->setParameterValue (par.index, parWas);
            }
        }

        // A volume controller, on any input: CC 7 at 0 is silence, at 127 full.
        engine.setOutputVolumeCC (mon, 7);
        engine.injectMidi (1, MidiMessage::controllerEvent (3, 7, 0));
        pump (60);
        levels (1);
        CHECK (levels (4)[2] < 1e-3f);
        engine.injectMidi (1, MidiMessage::controllerEvent (3, 7, 127));
        pump (60);
        CHECK (levels (4)[2] > 0.02f);
        CHECK (std::abs (engine.getSetup().outputs[(size_t) mon].gainDb) < 0.01f);     // the model followed the pedal

        /* From a MIDI 2.0 keyboard the fader lands exactly where the pedal is,
           and the model (what is saved, and what the fader shows) with it,
           not at the nearest of MIDI 1.0's 128 steps. */
        {
            namespace ump = juce::universal_midi_packets;
            const uint32 words[] = { 0x40B20700,       // type 4, group 0, control change, channel 3, CC 7
                                     0x41800000 };     // 0x41800000: 32 of 127 in MIDI 1.0, a little over a third of the way to 33
            engine.injectMidi2 (1, ump::View (words));
            pump (60);
            const float exact = (float) (0x418000 / 16777215.0), seven = 32.0f / 127.0f;
            const float gotDb = engine.getSetup().outputs[(size_t) mon].gainDb;
            std::printf ("     MIDI 2.0 volume: model %.3f dB, exact %.3f dB, MIDI 1.0 would be %.3f dB\n", gotDb,
                         Decibels::gainToDecibels (exact * exact, -60.0f), Decibels::gainToDecibels (seven * seven, -60.0f));
            CHECK (std::abs (gotDb - Decibels::gainToDecibels (exact * exact, -60.0f)) < 0.01f);
            CHECK (std::abs (gotDb - Decibels::gainToDecibels (seven * seven, -60.0f)) > 0.1f);
            engine.injectMidi (1, MidiMessage::controllerEvent (3, 7, 127));
            pump (60);
        }

        /* The volume set on the screen, then the pedal in Pickup: nothing until it
           reaches the volume, so the room never jumps to where the pedal was. */
        {
            engine.setKnobTakeover (0);
            engine.setOutputGainDb (mon, -12.0f);                 // a fader's half way
            Thread::sleep (1100);
            auto pedal = [&] (int v) { engine.injectMidi (1, MidiMessage::controllerEvent (3, 7, v)); pump (60); return engine.getSetup().outputs[(size_t) mon].gainDb; };
            const float a = pedal (120), b = pedal (100);
            std::printf ("     volume pickup: pedal 120 -> %.2f dB, 100 -> %.2f dB (stays at -12)\n", a, b);
            CHECK (std::abs (a + 12.0f) < 0.05f && std::abs (b + 12.0f) < 0.05f);
            const float c = pedal (50);                            // past half way: it has it
            CHECK (std::abs (c - Decibels::gainToDecibels (std::pow (50.0f / 127.0f, 2.0f), -60.0f)) < 0.1f);
            CHECK (std::abs (pedal (127)) < 0.01f);
            engine.setKnobTakeover (2);

            // A pedal whose top is +3 dB: all the way up is +3, half way 12 dB under that; saved with the output.
            engine.setOutputPedalTopDb (mon, 3.0f);
            const float up = pedal (127);
            const float half = pedal (64);
            std::printf ("     pedal's top +3 dB: up %.2f dB, half way %.2f dB\n", up, half);
            CHECK (std::abs (up - 3.0f) < 0.05f);
            CHECK (std::abs (half - (3.0f + Decibels::gainToDecibels (std::pow (64.0f / 127.0f, 2.0f)))) < 0.1f);
            CHECK (std::abs (Setup::fromVar (engine.captureSetup().toVar()).outputs[(size_t) mon].pedalTopDb - 3.0f) < 1e-4f);
            engine.setOutputPedalTopDb (mon, 0.0f);
            CHECK (std::abs (pedal (127)) < 0.01f);
        }

        /* An instrument on an output of its own: the keyboard is on Monitors,
           the instrument goes to Main straight, and back to the keyboard's
           when told. Saved with the sound. */
        {
            engine.setSlotOutput (0, 70, 0, 0);
            const auto own = levels (8);
            std::printf ("     instrument on Main, keyboard on Monitors: ch1 %.3f ch3 %.3f\n", own[0], own[2]);
            CHECK (own[0] > 0.02f && own[1] > 0.02f && own[2] < 1e-4f && own[3] < 1e-4f);
            const auto saved = Setup::fromVar (engine.captureSetup().toVar());
            CHECK (saved.inputs[0].programs[70].slots[0].output == 0);
            engine.setSlotOutput (0, 70, 0, -1);
            const auto kb = levels (8);
            CHECK (kb[2] > 0.02f && kb[0] < 1e-4f);
            CHECK (Setup::fromVar (engine.captureSetup().toVar()).inputs[0].programs[70].slots[0].output == -1);
            engine.setSlotOutput (0, 70, 0, 7);            // not an output: the keyboard's
            CHECK (engine.getSetup().inputs[0].programs[70].slots[0].output == -1);
            engine.setSlotOutput (0, 70, 0, mon);          // on the output about to go: back to the keyboard's with it
        }

        /* Moving a sound: to an empty number it goes, the songs and their parts'
           actions follow, the keyboard stays on it, and it still plays. Onto a
           number with a sound, the two swap. */
        {
            const int song = engine.addSong ("Move me");
            engine.setSongProgram (song, 0, 70);
            MarkerDef mk; mk.name = "Verse";
            ActionDef act; act.kind = ActionDef::Kind::program; act.input = 0; act.program = 70;
            mk.actions.push_back (act);
            engine.setSongMarkers (song, { mk });
            engine.clearProgram (0, 71);
            engine.setProgramName (0, 72, "Other");
            CHECK (engine.getSetup().inputs[0].currentProgram == 70);
            // Another keyboard's row that plays this sound by number follows it too.
            engine.clearProgram (1, 8);
            CHECK (engine.addInputSlot (1, 8, 0, 70));
            engine.moveProgram (0, 70, 71); settle();
            CHECK (engine.getSetup().inputs[1].programs[8].slots[0].targetProgram == 71);
            const auto& s1 = engine.getSetup();
            CHECK (s1.inputs[0].programs[71].slots.size() == 1 && s1.inputs[0].programs[70].isEmpty());
            CHECK (s1.inputs[0].currentProgram == 71 && engine.isProgramLoaded (0, 71));
            CHECK (s1.songs[(size_t) song].programFor (0) == 71 && s1.songs[(size_t) song].markers[0].actions[0].program == 71);
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));   // the held note went with the plugin it was in
            const auto moved = levels (8);
            std::printf ("     moved to 71: still plays, ch3 %.3f\n", moved[2]);
            CHECK (moved[2] > 0.02f);
            engine.moveProgram (0, 71, 72); settle();
            const auto& s2 = engine.getSetup();
            CHECK (s2.inputs[0].programs[72].slots.size() == 1 && s2.inputs[0].programs[71].name == "Other");
            CHECK (s2.inputs[0].currentProgram == 72 && s2.songs[(size_t) song].programFor (0) == 72);
            engine.moveProgram (0, 72, 70); settle();
            CHECK (engine.getSetup().inputs[1].programs[8].slots[0].targetProgram == 70);
            engine.clearProgram (1, 8);
            engine.clearProgram (0, 72);
            CHECK (engine.getSetup().inputs[0].currentProgram == 70 && engine.getSetup().inputs[0].programs[70].slots.size() == 1);
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));   // held again, as the checks after this one expect
            CHECK (levels (8)[2] > 0.02f);
            engine.removeSong (song);
        }

        // Removing the output puts its input back on Main (1+2).
        engine.removeOutput (mon); settle();
        CHECK (engine.getSetup().inputs[0].programs[70].slots[0].output == -1);
        CHECK (engine.getSetup().outputs.size() == 1 && engine.getSetup().inputs[0].output == 0);
        const auto back = levels (8);
        std::printf ("     after removing Monitors: ch1 %.3f ch3 %.3f\n", back[0], back[2]);
        CHECK (back[0] > 0.02f && back[2] < 1e-4f);

        /* A keyboard's own effects come after its sounds: turned down there,
           its note is turned down, and the rack goes with its input when
           an input before it is removed. */
        if (haveMasterFx)
        {
            const int rackAt = Engine::inputRackAddress (0);
            CHECK (engine.addEffect (rackAt, 0, -1, masterFx, err)); settle();
            auto* rackFx = engine.getPlugin (rackAt, 0, -1, 0);
            CHECK (rackFx != nullptr && engine.isPluginAlive (rackAt, 0, -1, 0));
            const float before = levels (8)[0];
            int levelParam = -1;
            if (rackFx != nullptr)
                for (auto& pi : rackFx->getParameters())
                    if (pi.name.containsIgnoreCase ("output") || pi.name.containsIgnoreCase ("level out")) { levelParam = pi.index; break; }
            if (levelParam >= 0)
            {
                MappingDef m;
                m.source = MappingDef::Source::CC; m.number = 22; m.slot = -1; m.effect = 0;
                m.paramId = rackFx->getParameters()[(size_t) levelParam].id;
                engine.addMapping (rackAt, 0, m);
                engine.injectMidi (0, MidiMessage::controllerEvent (1, 22, 0));
                render (engine, 4); pump (30);
                const float down = levels (8)[0];
                std::printf ("     keyboard through its own effect: %.4f, turned down by CC 22: %.4f\n", before, down);
                CHECK (before > 0.01f && down < before * 0.25f);
            }
            engine.removeEffect (rackAt, 0, -1, 0); settle();
            CHECK (engine.getSetup().inputs[0].rack.effects.empty() && engine.getSetup().inputs[0].rack.mappings.empty());
            CHECK (levels (8)[0] > 0.01f);
        }

        /* A send effect: the setup's one, fed by each sound's own level, its
           plugin loaded once and kept across sound changes; a pedal switches
           the sound's send. */
        if (haveMasterFx)
        {
            const int k = engine.addSend ("Reverb");
            CHECK (k == 0 && engine.getSetup().sends.size() == 1);
            CHECK (Engine::isSendAddress (Engine::sendAddress (k)) && ! Engine::isInputRackAddress (Engine::sendAddress (k))
                   && ! Engine::isOutputAddress (Engine::sendAddress (k)));
            CHECK (engine.addEffect (Engine::sendAddress (k), 0, -1, masterFx, err)); settle();
            auto* sendFx = engine.getPlugin (Engine::sendAddress (k), 0, -1, 0);
            CHECK (sendFx != nullptr && engine.isPluginAlive (Engine::sendAddress (k), 0, -1, 0));
            const float dry = levels (8)[0];
            SendLevel half; half.gainDb = 0.0f;
            engine.setProgramSend (0, 70, k, half);
            const float wet = levels (8)[0];
            std::printf ("     send at 0 dB to Reverb: %.4f (dry %.4f)\n", wet, dry);
            CHECK (wet > dry * 1.5f);

            MappingDef m;
            m.source = MappingDef::Source::CC; m.number = 23; m.slot = MappingDef::sendTarget (k); m.effect = -1; m.paramId = "#on";
            engine.addMapping (0, 70, m);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 23, 0));
            render (engine, 4); pump (30);
            const float off = levels (8)[0];
            std::printf ("     send switched off by CC 23: %.4f\n", off);
            CHECK (std::abs (off - dry) < dry * 0.2f);
            CHECK (! engine.getSetup().inputs[0].programs[70].sendLevel (k).on);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 23, 127));
            render (engine, 4); pump (30);
            CHECK (engine.getSetup().inputs[0].programs[70].sendLevel (k).on && levels (8)[0] > dry * 1.5f);

            // Its level from a knob, in the fader's travel.
            m.number = 24; m.paramId = "#level";
            engine.addMapping (0, 70, m);
            engine.injectMidi (0, MidiMessage::controllerEvent (1, 24, 0));
            render (engine, 4); pump (30);
            CHECK (! engine.getSetup().inputs[0].programs[70].sendLevel (k).isUsed());
            CHECK (std::abs (levels (8)[0] - dry) < dry * 0.2f);

            // Another sound: the send's plugin is the same one, nothing loads.
            engine.selectProgram (0, 71); settle();
            CHECK (engine.getPlugin (Engine::sendAddress (k), 0, -1, 0) == sendFx);
            CHECK (engine.captureSetup().sends.size() == 1 && engine.captureSetup().neededFormatVersion() == 4);
            engine.selectProgram (0, 70); settle();

            // Removed: every sound forgets it, and the pedals that worked it.
            engine.removeSend (k); settle();
            CHECK (engine.getSetup().sends.empty());
            CHECK (engine.getSetup().inputs[0].programs[70].sends.empty());
            bool anyLeft = false;
            for (auto& mm : engine.getSetup().inputs[0].programs[70].mappings) anyLeft = anyLeft || MappingDef::sendOf (mm.slot) >= 0;
            CHECK (! anyLeft);
            CHECK (levels (8)[0] > 0.01f);
        }

        /* A part's fade: an instrument's level glides to where it is going
           over the time asked for, instead of jumping; without one it is
           there in a moment. */
        {
            const float full = levels (8)[0];
            engine.setSlotLive (0, 70, 0, false, 0.0f, 1.0f);            // off, over a second
            const double rate = engine.getSampleRate();
            const int blocksInHalf = (int) (rate * 0.5 / kBlock);
            for (int b = 0; b < blocksInHalf - 1; ++b) levels (1);
            const float half = levels (1)[0];
            for (int b = 0; b < blocksInHalf + 2; ++b) levels (1);
            const float gone = levels (2)[0];
            std::printf ("     fading out over 1 s: %.4f, halfway %.4f, after %.5f\n", full, half, gone);
            CHECK (full > 0.01f && half > full * 0.3f && half < full * 0.7f && gone < full * 0.01f);
            CHECK (! engine.slotEnabledNow (0, 70, 0));
            engine.setSlotLive (0, 70, 0, true, 0.0f);                   // back, at once
            CHECK (levels (8)[0] > full * 0.8f);
        }

        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        render (engine, 30);
    }

    // --- the built-in MIDI effects ----------------------------------------------------------
    {
        auto notesOn = [] (const MidiBuffer& b) { StringArray out; for (const auto m : b) if (m.getMessage().isNoteOn()) out.add (String (m.getMessage().getNoteNumber())); return out.joinIntoString (" "); };
        // Chord: a C becomes C E G, and letting go lets all three go.
        {
            EffectDef d; d.kind = EffectDef::Kind::chord; d.chordType = 0;
            auto fx = MidiFx::create (d);
            CHECK (fx != nullptr);
            MidiBuffer in, out;
            in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            fx->process (in, out, 512, 48000.0, 120.0);
            std::printf ("     chord of C: %s\n", notesOn (out).toRawUTF8());
            CHECK (notesOn (out) == "60 64 67");
            in.clear(); out.clear();
            in.addEvent (MidiMessage::noteOff (1, 60), 0);
            fx->process (in, out, 512, 48000.0, 120.0);
            int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs;
            CHECK (offs == 3);
        }
        // Scale: C# in C major goes down to C; E stays.
        {
            EffectDef d; d.kind = EffectDef::Kind::scale; d.scaleRoot = 0; d.scaleMode = 0;
            auto fx = MidiFx::create (d);
            MidiBuffer in, out;
            in.addEvent (MidiMessage::noteOn (1, 61, (uint8) 100), 0);
            in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 10);
            fx->process (in, out, 512, 48000.0, 120.0);
            std::printf ("     C# and E in C major: %s\n", notesOn (out).toRawUTF8());
            CHECK (notesOn (out) == "60 64");
            // C and C# both land on C: letting go of C# must not cut the C that is still held.
            in.clear(); out.clear();
            in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            fx->process (in, out, 512, 48000.0, 120.0);
            in.clear(); out.clear();
            in.addEvent (MidiMessage::noteOff (1, 61), 0);
            fx->process (in, out, 512, 48000.0, 120.0);
            int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs;
            in.clear(); out.clear();
            in.addEvent (MidiMessage::noteOff (1, 60), 0);
            fx->process (in, out, 512, 48000.0, 120.0);
            int offs2 = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs2;
            std::printf ("     release C# then C: note-offs %d then %d\n", offs, offs2);
            CHECK (offs == 0 && offs2 == 1);
        }
        // Big band: in C major each key plays the chord on its step; a tap on C is C6, on D is Dm7, on G is G7, on C# a diminished 7th.
        {
            EffectDef d; d.kind = EffectDef::Kind::bigBand; d.scaleRoot = 0; d.scaleMode = 0;
            auto fx = MidiFx::create (d);
            auto chordFor = [&] (int key)
            {
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, key, (uint8) 90), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                std::vector<int> ons;
                for (const auto m : out) if (m.getMessage().isNoteOn()) ons.push_back (m.getMessage().getNoteNumber());
                in.clear(); out.clear();
                in.addEvent (MidiMessage::noteOff (1, key), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs;
                CHECK (offs == (int) ons.size());
                return ons;
            };
            CHECK (chordFor (60) == (std::vector<int> { 60, 64, 67, 69 }));     // C6
            CHECK (chordFor (62) == (std::vector<int> { 62, 65, 69, 72 }));     // Dm7
            CHECK (chordFor (67) == (std::vector<int> { 67, 71, 74, 77 }));     // G7
            CHECK (chordFor (71) == (std::vector<int> { 71, 74, 77, 81 }));     // Bm7b5
            CHECK (chordFor (61) == (std::vector<int> { 61, 64, 67, 70 }));     // C# dim7, the passing chord
            std::printf ("     big band in C: C6, Dm7, G7, Bm7b5, C#dim7 as expected\n");
            // The backing track starting mid-chord restarts timing only: the held chord still lets go with its key.
            {
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 90), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                fx->restartTiming();
                in.clear(); out.clear();
                in.addEvent (MidiMessage::noteOff (1, 60), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs;
                CHECK (offs == 4);
            }

            // Shared notes: C6 and Am7 share C, E and G. Hold C, add A, let go of C: the band is still playing.
            {
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 90), 0);
                in.addEvent (MidiMessage::noteOn (1, 57, (uint8) 90), 10);
                fx->process (in, out, 64, 48000.0, 120.0);
                in.clear(); out.clear();
                in.addEvent (MidiMessage::noteOff (1, 60), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs;
                in.clear(); out.clear();
                in.addEvent (MidiMessage::noteOff (1, 57), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int offs2 = 0; for (const auto m : out) if (m.getMessage().isNoteOff()) ++offs2;
                std::printf ("     C6 then Am7, C let go: %d note-off (the A, theirs alone), then A let go: %d\n", offs, offs2);
                CHECK (offs == 1 && offs2 == 4);     // C E G are shared and keep sounding; only the A above lifts
            }

            // The song's key: in A minor the chords are C major's, so A is Am7 and C is C6; in F major, F is F6 and C is C7.
            d.scaleRoot = 9; d.scaleMode = 1; fx->configure (d);
            CHECK (chordFor (57) == (std::vector<int> { 57, 60, 64, 67 }));     // Am7
            CHECK (chordFor (60) == (std::vector<int> { 60, 64, 67, 69 }));     // C6
            d.scaleRoot = 5; d.scaleMode = 0; fx->configure (d);
            CHECK (chordFor (65) == (std::vector<int> { 65, 69, 72, 74 }));     // F6
            CHECK (chordFor (60) == (std::vector<int> { 60, 64, 67, 70 }));     // C7, the V
            // A blank step: the key alone. The player's own voicing: the II as a 9th, with the root below.
            d.scaleRoot = 0; d.bandChords[1].clear(); d.bandChords[2] = { -12, 0, 3, 7, 10, 14 }; fx->configure (d);
            CHECK (chordFor (61) == (std::vector<int> { 61 }));
            CHECK (chordFor (62) == (std::vector<int> { 50, 62, 65, 69, 72, 76 }));
            std::printf ("     keys and own voicings follow\n");

            // Reading the chords a player types: as notes or as names.
            std::vector<int> o;
            CHECK (MidiFx::parseBandChord ("C E G A", 0, o) && o == (std::vector<int> { 0, 4, 7, 9 }));
            CHECK (MidiFx::parseBandChord ("D F A C", 2, o) && o == (std::vector<int> { 0, 3, 7, 10 }));
            CHECK (MidiFx::parseBandChord ("Dm7", 2, o) && o == (std::vector<int> { 0, 3, 7, 10 }));
            CHECK (MidiFx::parseBandChord ("G7", 7, o) && o == (std::vector<int> { 0, 4, 7, 10 }));
            CHECK (MidiFx::parseBandChord ("Bm7b5", 11, o) && o == (std::vector<int> { 0, 3, 6, 10 }));
            CHECK (MidiFx::parseBandChord ("C#dim7", 1, o) && o == (std::vector<int> { 0, 3, 6, 9 }));
            CHECK (MidiFx::parseBandChord ("Db7", 7, o) && o == (std::vector<int> { -6, -2, 1, 4 }));     // a tritone substitute on the V
            CHECK (MidiFx::parseBandChord ("A C E G", 0, o) && o == (std::vector<int> { -3, 0, 4, 7 }));  // Am7 under the tonic, A below
            CHECK (MidiFx::parseBandChord ("Cmaj7", 0, o) && o == (std::vector<int> { 0, 4, 7, 11 }));
            CHECK (MidiFx::parseBandChord ("C6/9", 0, o) && o == (std::vector<int> { 0, 4, 7, 9, 14 }));
            CHECK (MidiFx::parseBandChord ("", 0, o) && o.empty());
            CHECK (! MidiFx::parseBandChord ("Hm7", 0, o));
            CHECK (! MidiFx::parseBandChord ("C E G nope", 0, o));
            CHECK (MidiFx::bandChordName (2, { 0, 3, 7, 10 }, false) == "Dm7");
            CHECK (MidiFx::bandChordName (0, { 0, 4, 7, 9 }, false) == "C6");
            CHECK (MidiFx::bandChordName (10, { 0, 4, 7, 10 }, true) == "Bb7");
            CHECK (MidiFx::bandChordName (7, { -6, -2, 1, 4 }, true) == "Db7");
            CHECK (MidiFx::bandChordName (0, { 0, 1, 2 }, false) == "C4 C#4 D4");             // no name for it: its notes
            CHECK (MidiFx::bandChordNotes (2, { 0, 3, 7, 10 }, false, false) == "D F A C");
            CHECK (MidiFx::bandChordNotes (2, { 0, 3, 7, 10 }, false) == "D4 F4 A4 C5");
            CHECK (MidiFx::bandChordNotes (7, { -12, 0, 4, 10, 14 }, false) == "G3 G4 B4 F5 A5");
            // Octaves place notes exactly, so a voicing reads back as it was written: the key under, the key on top, two octaves wide.
            CHECK (MidiFx::parseBandChord ("G3 C4 E4 A4", 0, o) && o == (std::vector<int> { -5, 0, 4, 9 }));
            CHECK (MidiFx::parseBandChord ("E3 G3 A3 C4", 0, o) && o == (std::vector<int> { -8, -5, -3, 0 }));
            CHECK (MidiFx::parseBandChord ("D3 D4 F#4 C5 E5", 2, o) && o == (std::vector<int> { -12, 0, 4, 10, 14 }));
            CHECK (MidiFx::parseBandChord ("C3 E4 G4 A5", 0, o) && o == (std::vector<int> { -12, 4, 7, 21 }));
            CHECK (MidiFx::parseBandChord ("G3 G4 B4 F5 A5", 7, o) && o == (std::vector<int> { -12, 0, 4, 10, 14 }));
            CHECK (MidiFx::parseBandChord ("Bb3 D4 F4", 10, o) && o == (std::vector<int> { -12, -8, -5 }));          // the key is Bb4: this whole chord sits under it
            CHECK (MidiFx::parseBandChord ("C4 E G A", 0, o) && o == (std::vector<int> { 0, 4, 7, 9 }));            // placed, then climbing
            CHECK (MidiFx::parseBandChord ("C6/E", 0, o) && o == (std::vector<int> { -8, 0, 4, 7, 9 }));            // slash bass under
            CHECK (MidiFx::parseBandChord ("G7/B", 7, o) && o == (std::vector<int> { -8, 0, 4, 7, 10 }));
            CHECK (! MidiFx::parseBandChord ("C4 E4 G4 A4 C5 E5 G5 A5 C6", 0, o));                               // nine: too many
            CHECK (! MidiFx::parseBandChord ("C9 E9", 0, o));                                                  // out of reach
            for (const auto& written : { "G3 C4 E4 A4", "E3 G3 A3 C4", "D3 D4 F#4 C5 E5", "C4 E4 G4 A4" })
            {
                std::vector<int> back;
                CHECK (MidiFx::parseBandChord (written, written[0] == 'D' ? 2 : 0, o) && MidiFx::parseBandChord (MidiFx::bandChordNotes (written[0] == 'D' ? 2 : 0, o, false), written[0] == 'D' ? 2 : 0, back) && back == o);
            }
            std::printf ("     voicings with octaves read back as written\n");
            // Review fixes: a slash bass under a chord off its own row, CM is major, a minor 6/9, Cb4 below C4.
            CHECK (MidiFx::parseBandChord ("F/C", 0, o) && o == (std::vector<int> { 0, 5, 9, 12 }));
            CHECK (MidiFx::parseBandChord ("Am7/C", 0, o) && o.front() == -12 + 0 + 0 && o[1] == -3);
            CHECK (MidiFx::parseBandChord ("CM", 0, o) && o == (std::vector<int> { 0, 4, 7 }));
            CHECK (MidiFx::parseBandChord ("CM6", 0, o) && o == (std::vector<int> { 0, 4, 7, 9 }));
            CHECK (MidiFx::parseBandChord ("Cm6/9", 0, o) && o == (std::vector<int> { 0, 3, 7, 9, 14 }));
            CHECK (MidiFx::parseBandChord ("Cb4 Eb4", 0, o) && o == (std::vector<int> { -1, 3 }));
            CHECK (MidiFx::parseBandChord ("B#3", 0, o) && o == (std::vector<int> { 0 }));
            CHECK (MidiFx::bandMajorRoot (9, 1) == 0 && MidiFx::bandMajorRoot (2, 3) == 0 && MidiFx::bandMajorRoot (7, 4) == 0 && MidiFx::bandMajorRoot (0, 0) == 0);
            EffectDef dd; dd.kind = EffectDef::Kind::bigBand; dd.scaleRoot = 0; dd.scaleMode = 0;
            CHECK (MidiFx::describe (dd) == "C major: C6 Dm7 Em7 F6 G7 Am7 Bm7b5");
            dd.scaleRoot = 9; dd.scaleMode = 1;
            CHECK (MidiFx::describe (dd) == "A natural minor: C6 Dm7 Em7 F6 G7 Am7 Bm7b5");
            std::printf ("     chords read and named: %s\n", MidiFx::describe (dd).toRawUTF8());
        }
        testVoice();
        testVoiceSection();
        // Humanize: every note lands within the window, never early; its off follows by the note's own length; velocity stays within the band.
        {
            EffectDef d; d.kind = EffectDef::Kind::humanize; d.humanTimingMs = 25; d.humanVelocity = 10;
            auto fx = MidiFx::create (d);
            const int window = (int) (48000.0 * 0.025);
            std::map<int, int> onAt, offAt, velAt;
            int block = 0, maxDelay = 0, velSpread = 0, lateOffs = 0;
            auto run = [&] (MidiBuffer& in)
            {
                MidiBuffer out;
                fx->process (in, out, 256, 48000.0, 120.0);
                for (const auto m : out)
                {
                    const auto msg = m.getMessage();
                    const int t = block * 256 + m.samplePosition;
                    if (msg.isNoteOn()) { onAt[msg.getNoteNumber()] = t; velAt[msg.getNoteNumber()] = msg.getVelocity(); }
                    else if (msg.isNoteOff()) offAt[msg.getNoteNumber()] = t;
                }
                ++block;
                in.clear();
            };
            // 60 notes, one every 3 blocks (16 ms), each held 2 blocks: ons and offs interleave across blocks.
            std::map<int, int> keyDown;
            for (int n = 0; n < 60; ++n)
            {
                MidiBuffer in;
                in.addEvent (MidiMessage::noteOn (1, 30 + n, (uint8) 80), 100);
                keyDown[30 + n] = block * 256 + 100;
                run (in);
                run (in);
                in.addEvent (MidiMessage::noteOff (1, 30 + n), 100);
                run (in);
            }
            for (int i = 0; i < 20; ++i) { MidiBuffer in; run (in); }
            CHECK ((int) onAt.size() == 60 && (int) offAt.size() == 60);
            for (auto& [note, t] : onAt)
            {
                const int delay = t - keyDown[note];
                CHECK (delay >= 0 && delay <= window);
                maxDelay = jmax (maxDelay, delay);
                CHECK (offAt[note] - t == 512);                      // held two blocks, exactly, whatever the delay
                CHECK (velAt[note] >= 70 && velAt[note] <= 90);
                velSpread = jmax (velSpread, std::abs (velAt[note] - 80));
                if (offAt[note] < t) ++lateOffs;
            }
            std::printf ("     humanize: 60 notes, latest %d ms late (window 25), velocity spread %d (band 10), %d offs before their on\n", maxDelay * 1000 / 48000, velSpread, lateOffs);
            CHECK (maxDelay > window / 4 && velSpread > 2 && lateOffs == 0);        // it does something, and nothing impossible
            // The same pitch pressed twice while the first is still waiting: nothing passes anything, nothing is left on.
            {
                auto h = MidiFx::create (d);
                std::vector<std::pair<int, bool>> seen;      // (time, on)
                int b = 0;
                for (int round = 0; round < 40; ++round)
                {
                    MidiBuffer in, out;
                    if (round == 0) { in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 80), 0); in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 80), 10);
                                      in.addEvent (MidiMessage::noteOff (1, 64), 20); in.addEvent (MidiMessage::noteOff (1, 64), 30); }
                    h->process (in, out, 256, 48000.0, 120.0);
                    for (const auto m : out) if (m.getMessage().isNoteOnOrOff()) seen.push_back ({ b * 256 + m.samplePosition, m.getMessage().isNoteOn() });
                    ++b;
                }
                int depth = 0; bool ordered = true;
                for (auto& e : seen) { depth += e.second ? 1 : -1; if (depth < 0) ordered = false; }
                std::printf ("     humanize, one pitch twice: %d events, %s\n", (int) seen.size(), ordered && depth == 0 ? "in order, all let go" : "OUT OF ORDER");
                CHECK (seen.size() == 4 && ordered && depth == 0 && seen.back().second == false);
            }
            // Switched to "on time, as played": straight through.
            d.humanTimingMs = 0; d.humanVelocity = 0; fx->configure (d);
            MidiBuffer in, out;
            in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 77), 5);
            fx->process (in, out, 256, 48000.0, 120.0);
            int straight = 0; for (const auto m : out) if (m.getMessage().isNoteOn() && m.samplePosition == 5 && m.getMessage().getVelocity() == 77) ++straight;
            CHECK (straight == 1);
        }
        // Phrase: a three-note MIDI file (C D E, a beat each), imported and played from G: G A B at 0, 0.5 and 1.0 s at 120.
        {
            MidiMessageSequence seq;
            const int tpq = 480;
            for (int i = 0; i < 3; ++i)
            {
                seq.addEvent (MidiMessage::noteOn (1, 60 + 2 * i, (uint8) 100), 960 + tpq * i);     // the file starts after two silent beats
                seq.addEvent (MidiMessage::noteOff (1, 60 + 2 * i), 960 + tpq * i + tpq / 2);      // half-beat notes
            }
            seq.updateMatchedPairs();
            MidiFile mf; mf.setTicksPerQuarterNote (tpq); mf.addTrack (seq);
            TemporaryFile tmp (".mid");
            { FileOutputStream os (tmp.getFile()); mf.writeTo (os, 1); }
            EffectDef d; d.kind = EffectDef::Kind::phrase;
            String error;
            CHECK (MidiFx::importPhrase (tmp.getFile(), d, error));
            CHECK (d.phraseNotes.size() == 3 && std::abs (d.phraseNotes[0].beat) < 1e-5f && std::abs (d.phraseNotes[1].beat - 1.0f) < 1e-5f
                   && std::abs (d.phraseNotes[2].length - 0.5f) < 1e-5f && d.phraseNotes[2].note == 64 && std::abs (d.phraseBeats - 3.0f) < 1e-5f);
            std::printf ("     imported %s: %s\n", tmp.getFile().getFileName().toRawUTF8(), MidiFx::describe (d).toRawUTF8());
            CHECK (MidiFx::describe (d).contains ("3 notes over 3 beats, starting on the key"));
            File bad = tmp.getFile().getSiblingFile ("not-midi.mid"); bad.replaceWithText ("hello");
            EffectDef junk; junk.kind = EffectDef::Kind::phrase;
            CHECK (! MidiFx::importPhrase (bad, junk, error) && error.isNotEmpty() && junk.phraseNotes.empty());
            bad.deleteFile();

            auto play = [&] (const EffectDef& def, int key, int keyUpBlock, int blocks)
            {
                auto fx = MidiFx::create (def);
                std::vector<std::pair<double, String>> events;
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, key, (uint8) 100), 0);
                for (int b = 0; b < blocks; ++b)
                {
                    if (b == keyUpBlock) in.addEvent (MidiMessage::noteOff (1, key), 0);
                    out.clear();
                    fx->process (in, out, 480, 48000.0, 120.0);     // 10 ms blocks
                    in.clear();
                    for (const auto m : out)
                    {
                        const auto msg = m.getMessage();
                        events.push_back ({ (b * 480 + m.samplePosition) / 48000.0, (msg.isNoteOn() ? "on " : msg.isNoteOff() ? "off " : "? ") + String (msg.getNoteNumber()) });
                    }
                }
                return events;
            };
            auto text = [] (const std::vector<std::pair<double, String>>& ev) { StringArray a; for (auto& e : ev) a.add (e.second + "@" + String (e.first, 2)); return a.joinIntoString (" "); };
            // A tap (key up after 30 ms): the whole phrase still plays, moved to G.
            auto ev = play (d, 67, 3, 200);
            std::printf ("     phrase from G, tapped: %s\n", text (ev).toRawUTF8());
            CHECK (text (ev) == "on 67@0.00 off 67@0.25 on 69@0.50 off 69@0.75 on 71@1.00 off 71@1.25");
            // Stop with the key: let go at 0.6 s, the A is cut and the B never comes.
            d.phraseStop = true;
            ev = play (d, 67, 60, 200);
            std::printf ("     phrase stopped at 0.6 s: %s\n", text (ev).toRawUTF8());
            CHECK (text (ev) == "on 67@0.00 off 67@0.25 on 69@0.50 off 69@0.60");
            // Repeat while held: round again at 1.5 s, until the key lifts at 2.0 s (the second pass's A plays through to its end; nothing after the end of the pass).
            d.phraseStop = false; d.phraseLoop = true;
            ev = play (d, 67, 200, 400);
            std::printf ("     phrase repeating, key up at 2.0 s: %s\n", text (ev).toRawUTF8());
            CHECK (text (ev) == "on 67@0.00 off 67@0.25 on 69@0.50 off 69@0.75 on 71@1.00 off 71@1.25 on 67@1.50 off 67@1.75 on 69@2.00 off 69@2.25 on 71@2.50 off 71@2.75");
            // As written: the key C4 plays the file as it is; the velocity of the key scales the file's.
            d.phraseLoop = false; d.phraseRoot = 60;
            ev = play (d, 60, 3, 200);
            CHECK (text (ev) == "on 60@0.00 off 60@0.25 on 62@0.50 off 62@0.75 on 64@1.00 off 64@1.25");
            {
                auto fx = MidiFx::create (d);
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 62, (uint8) 50), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int vel = -1, note = -1; for (const auto m : out) if (m.getMessage().isNoteOn()) { vel = m.getMessage().getVelocity(); note = m.getMessage().getNoteNumber(); }
                CHECK (note == 62 && vel == 50);     // file velocity 100 at a key velocity of 50
            }
            // Two keys at once share no notes here, and each voice ends on its own.
            {
                auto fx = MidiFx::create (d);
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
                in.addEvent (MidiMessage::noteOn (1, 67, (uint8) 100), 0);
                int ons = 0, offs = 0;
                for (int b = 0; b < 200; ++b)
                {
                    out.clear();
                    fx->process (in, out, 480, 48000.0, 120.0);
                    in.clear();
                    for (const auto m : out) { if (m.getMessage().isNoteOn()) ++ons; if (m.getMessage().isNoteOff()) ++offs; }
                }
                CHECK (ons == 6 && offs == 6);
            }
            // Fixed pitch (drums): every key plays it as written, at the key's velocity.
            {
                d.phraseRoot = -2;
                auto fx = MidiFx::create (d);
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 40, (uint8) 100), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int note = -1; for (const auto m : out) if (m.getMessage().isNoteOn()) note = m.getMessage().getNoteNumber();
                CHECK (note == 60);
                CHECK (MidiFx::describe (d).contains ("as written whatever the key"));
            }
            // The built-in library: found from the build tree, every file reads, each folder has some.
            {
                const auto folder = MidiFx::phraseLibraryFolder();
                CHECK (folder.isDirectory());
                int files = 0, groups = 0;
                for (const auto& g : folder.findChildFiles (File::findDirectories, false))
                {
                    ++groups;
                    for (const auto& f : g.findChildFiles (File::findFiles, false, "*.mid"))
                    {
                        EffectDef lib; lib.kind = EffectDef::Kind::phrase;
                        String err;
                        const bool ok = MidiFx::importPhrase (f, lib, err);
                        if (! ok) std::printf ("       %s: %s\n", f.getFileName().toRawUTF8(), err.toRawUTF8());
                        CHECK (ok && ! lib.phraseNotes.empty() && lib.phraseBeats >= 1.0f && lib.phraseBeats <= 4.0f);
                        ++files;
                    }
                }
                std::printf ("     built-in phrases: %d in %d folders at %s\n", files, groups, folder.getFullPathName().toRawUTF8());
                CHECK (groups == 3 && files >= 30);
            }
            // A key that went straight through while nothing was loaded still gets its note-off after a file is loaded.
            {
                EffectDef empty; empty.kind = EffectDef::Kind::phrase;
                auto fx = MidiFx::create (empty);
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                fx->configure (d);
                in.clear(); out.clear();
                in.addEvent (MidiMessage::noteOff (1, 64), 0);
                fx->process (in, out, 64, 48000.0, 120.0);
                int offs = 0; for (const auto m : out) if (m.getMessage().isNoteOff() && m.getMessage().getNoteNumber() == 64) ++offs;
                CHECK (offs == 1);
            }
            // Nothing loaded: the keys pass straight through.
            {
                EffectDef empty; empty.kind = EffectDef::Kind::phrase;
                auto fx = MidiFx::create (empty);
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 3);
                in.addEvent (MidiMessage::noteOff (1, 60), 40);
                fx->process (in, out, 64, 48000.0, 120.0);
                int n = 0; for (const auto m : out) ++n;
                CHECK (n == 2);
            }
        }
        // Run: E pressed in C major, an octave up in one beat (120 bpm: eight notes across half a second), the last one held.
        {
            EffectDef d; d.kind = EffectDef::Kind::run; d.scaleRoot = 0; d.scaleMode = 0; d.runNotes = 8; d.runBeats = 1.0f; d.runDown = 0; d.runToKey = 0;
            auto fx = MidiFx::create (d);
            MidiBuffer in, out;
            in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 90), 0);
            StringArray played;
            int offs = 0;
            for (int b = 0; b < (int) (1.2 * 48000 / 512); ++b)
            {
                out.clear();
                fx->process (in, out, 512, 48000.0, 120.0);
                in.clear();
                for (const auto m : out) { if (m.getMessage().isNoteOn()) played.add (String (m.getMessage().getNoteNumber())); if (m.getMessage().isNoteOff()) ++offs; }
            }
            std::printf ("     run from E: %s (%d note-offs so far)\n", played.joinIntoString (" ").toRawUTF8(), offs);
            CHECK (played.joinIntoString (" ") == "64 65 67 69 71 72 74 76" && offs == 7);     // the last note is still held
            // The timing: all eight within the beat, the last one landing on it (0.5 s at 120).
            {
                auto fx2 = MidiFx::create (d);
                MidiBuffer in2, out2;
                in2.addEvent (MidiMessage::noteOn (1, 64, (uint8) 90), 0);
                int ons = 0, lastAt = -1, blocks = 0;
                for (int b = 0; b < 60; ++b)
                {
                    out2.clear();
                    fx2->process (in2, out2, 512, 48000.0, 120.0);
                    in2.clear();
                    for (const auto m : out2) if (m.getMessage().isNoteOn()) { ++ons; lastAt = b * 512 + m.samplePosition; }
                    ++blocks;
                }
                std::printf ("     octave in a beat: %d notes, the last at %.3f s\n", ons, lastAt / 48000.0);
                CHECK (ons == 8 && std::abs (lastAt / 48000.0 - 0.5) < 0.012);
            }
            // From the 3rd above the key: C pressed starts the run on E.
            {
                EffectDef d3 = d; d3.runDegree = 2;
                auto fx3 = MidiFx::create (d3);
                MidiBuffer in3, out3;
                in3.addEvent (MidiMessage::noteOn (1, 60, (uint8) 90), 0);
                StringArray got;
                for (int b = 0; b < 60; ++b) { out3.clear(); fx3->process (in3, out3, 512, 48000.0, 120.0); in3.clear(); for (const auto m : out3) if (m.getMessage().isNoteOn()) got.add (String (m.getMessage().getNoteNumber())); }
                std::printf ("     C pressed, from the 3rd: %s\n", got.joinIntoString (" ").toRawUTF8());
                CHECK (got.joinIntoString (" ") == "64 65 67 69 71 72 74 76");
            }
            in.addEvent (MidiMessage::noteOff (1, 64), 0);
            out.clear();
            fx->process (in, out, 512, 48000.0, 120.0);
            int lastOff = -1; for (const auto m : out) if (m.getMessage().isNoteOff()) lastOff = m.getMessage().getNoteNumber();
            CHECK (lastOff == 76);
            // Up to the key: the same eight notes land on E.
            d.runToKey = 1;
            fx->configure (d);
            in.clear(); out.clear(); played.clear();
            in.addEvent (MidiMessage::noteOn (1, 76, (uint8) 90), 0);
            for (int b = 0; b < (int) (1.2 * 48000 / 512); ++b)
            {
                out.clear();
                fx->process (in, out, 512, 48000.0, 120.0);
                in.clear();
                for (const auto m : out) if (m.getMessage().isNoteOn()) played.add (String (m.getMessage().getNoteNumber()));
            }
            std::printf ("     run up to E: %s\n", played.joinIntoString (" ").toRawUTF8());
            CHECK (played.joinIntoString (" ") == "64 65 67 69 71 72 74 76");
        }
        // Run, as on the rig: C phrygian, two octaves up from the key in a beat at 90, 128-sample blocks.
        // Every note the run starts must be let go, whether the key is held past the run or released mid-way.
        {
            auto runAndCount = [&] (double releaseAfterSeconds, bool holdLast, int& stuck, StringArray& played, double& lastOffSeconds)
            {
                /* Counted in the order the plugin hears them: a note-off that
                   comes before its note-on (the old build stepped the run at
                   sample 0, ahead of the key that started it) leaves that
                   note sounding, and counts as stuck here too. */
                EffectDef d; d.kind = EffectDef::Kind::run; d.scaleRoot = 0; d.scaleMode = 6; d.runNotes = 15; d.runBeats = 1.0f; d.runDown = 0; d.runToKey = 0; d.runHoldLast = holdLast;
                auto fx = MidiFx::create (d);
                lastOffSeconds = -1.0;
                int held[128] = {};
                MidiBuffer in, out;
                in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 37);
                const int blocks = (int) (3.0 * 48000 / 128);
                const int releaseBlock = (int) (releaseAfterSeconds * 48000 / 128);
                for (int b = 0; b < blocks; ++b)
                {
                    if (b == releaseBlock) in.addEvent (MidiMessage::noteOff (1, 60), 5);
                    out.clear();
                    fx->process (in, out, 128, 48000.0, 90.0);
                    in.clear();
                    for (const auto m : out)
                    {
                        const auto msg = m.getMessage();
                        if (msg.isNoteOn()) { ++held[msg.getNoteNumber()]; played.add (String (msg.getNoteNumber())); }
                        else if (msg.isNoteOff() && held[msg.getNoteNumber()] > 0) { --held[msg.getNoteNumber()]; lastOffSeconds = (b * 128 + m.samplePosition) / 48000.0; }
                        else if (msg.isNoteOff()) held[msg.getNoteNumber()] = 1000;   // let go before it began: it will never be let go
                    }
                }
                stuck = 0;
                for (int n = 0; n < 128; ++n) if (held[n] != 0) ++stuck;
            };
            // The run takes a beat at 90: 0.667 s, a step of 0.048 s. The last note lifts with the key, or a step after landing.
            int stuck = -1; StringArray played; double lastOff = 0.0;
            runAndCount (2.0, true, stuck, played, lastOff);
            std::printf ("     rig run (key held 2 s): %s -> %d note(s) left sounding, last lifted at %.3f s\n", played.joinIntoString (" ").toRawUTF8(), stuck, lastOff);
            CHECK (played.size() == 15 && stuck == 0 && lastOff > 1.9);
            played.clear();
            runAndCount (2.0, false, stuck, played, lastOff);
            std::printf ("     rig run (key held 2 s, not holding the last): %d notes played, %d left sounding, last lifted at %.3f s\n", played.size(), stuck, lastOff);
            CHECK (played.size() == 15 && stuck == 0 && lastOff > 0.65 && lastOff < 0.8);
            played.clear();
            runAndCount (0.2, true, stuck, played, lastOff);
            std::printf ("     rig run (key let go at 0.2 s): %d notes played, %d left sounding, last lifted at %.3f s\n", played.size(), stuck, lastOff);
            CHECK (played.size() == 15 && stuck == 0 && lastOff > 0.65 && lastOff < 0.8);       // a tap plays the whole run
            played.clear();
            runAndCount (0.01, true, stuck, played, lastOff);
            std::printf ("     rig run (key let go at once): %d notes played, %d left sounding, last lifted at %.3f s\n", played.size(), stuck, lastOff);
            CHECK (played.size() == 15 && stuck == 0 && lastOff > 0.65 && lastOff < 0.8);
        }
        // Arpeggiator: C and E held, eighths at 120 (a step every 0.25 s): four notes a second, alternating.
        {
            EffectDef d; d.kind = EffectDef::Kind::arpeggio; d.arpRate = 1; d.arpMode = 0; d.arpOctaves = 1; d.arpGate = 50;
            auto fx = MidiFx::create (d);
            MidiBuffer in, out;
            in.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            in.addEvent (MidiMessage::noteOn (1, 64, (uint8) 100), 0);
            StringArray played;
            int offs = 0;
            for (int b = 0; b < 48000 / 512; ++b)
            {
                out.clear();
                fx->process (in, out, 512, 48000.0, 120.0);
                in.clear();
                for (const auto m : out) { if (m.getMessage().isNoteOn()) played.add (String (m.getMessage().getNoteNumber())); if (m.getMessage().isNoteOff()) ++offs; }
            }
            std::printf ("     arpeggio over a second: %s (%d note-offs)\n", played.joinIntoString (" ").toRawUTF8(), offs);
            CHECK (played.size() == 4 && played[0] == "60" && played[1] == "64" && played[2] == "60" && offs >= 3);
        }
    }

    // --- stretching a recording: longer without changing its pitch, higher without its length --
    {
        auto tone = [] (double freq, double seconds, double rate)
        {
            std::vector<int16_t> v ((size_t) (seconds * rate));
            for (size_t i = 0; i < v.size(); ++i) v[i] = (int16_t) (20000.0 * std::sin (MathConstants<double>::twoPi * freq * (double) i / rate));
            return v;
        };
        auto hzOf = [] (const std::vector<int16_t>& v, double rate)
        {
            // Zero crossings over the middle half, where the stretch has settled.
            int crossings = 0;
            const size_t a = v.size() / 4, b = v.size() * 3 / 4;
            for (size_t i = a + 1; i < b; ++i) if ((v[i - 1] < 0) != (v[i] < 0)) ++crossings;
            return crossings * rate / (2.0 * (double) (b - a));
        };
        const double rate = 48000.0;
        auto l = tone (440.0, 2.0, rate), r = l;
        stretchAndShift (l, r, 1.5, 0.0, rate);
        std::printf ("     stretched x1.5: %.3f s, %.1f Hz\n", l.size() / rate, hzOf (l, rate));
        CHECK (std::abs (l.size() / rate - 3.0) < 0.01 && std::abs (hzOf (l, rate) - 440.0) < 5.0);
        l = tone (440.0, 2.0, rate); r = l;
        stretchAndShift (l, r, 1.0, 12.0, rate);
        std::printf ("     up an octave: %.3f s, %.1f Hz\n", l.size() / rate, hzOf (l, rate));
        CHECK (std::abs (l.size() / rate - 2.0) < 0.01 && std::abs (hzOf (l, rate) - 880.0) < 10.0);
        l = tone (440.0, 2.0, rate); r = l;
        stretchAndShift (l, r, 0.8, -2.0, rate);
        std::printf ("     shorter and down two: %.3f s, %.1f Hz\n", l.size() / rate, hzOf (l, rate));
        CHECK (std::abs (l.size() / rate - 1.6) < 0.01 && std::abs (hzOf (l, rate) - 392.0) < 6.0);
    }

    // --- recording the gig: every output to WAV, the keyboards to MIDI ----------------------
    {
        engine.setSetupFile (scratchDir.getChildFile ("rec.stagerig.json"));
        String err;
        CHECK (engine.startRecording (err));
        CHECK (engine.isRecording());
        const auto take = engine.getRecordingFolder();
        std::printf ("     recording into %s\n", take.getFullPathName().toRawUTF8());
        CHECK (take.isDirectory() && take.getParentDirectory().getFileName() == "rec.stagerig.recordings");
        engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
        AudioBuffer<float> rec (2, kBlock);
        for (int b = 0; b < 40; ++b) { rec.clear(); engine.renderBlockForTesting (rec.getArrayOfWritePointers(), 2, kBlock); }
        engine.injectMidi (0, MidiMessage::noteOff (1, 60));
        for (int b = 0; b < 10; ++b) { rec.clear(); engine.renderBlockForTesting (rec.getArrayOfWritePointers(), 2, kBlock); }
        pump (600);                                                      // the MIDI queue is drained twice a second
        engine.stopRecording();
        CHECK (! engine.isRecording());

        const auto wav = take.getChildFile ("Main.wav");
        const auto mid = take.getChildFile ("keyboards.mid");
        CHECK (wav.existsAsFile() && mid.existsAsFile());
        AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (wav));
        CHECK (reader != nullptr);
        if (reader != nullptr)
        {
            AudioBuffer<float> got (2, (int) reader->lengthInSamples);
            reader->read (&got, 0, got.getNumSamples(), 0, true, true);
            std::printf ("     take: %lld samples at %.0f Hz, peak %.3f\n", (long long) reader->lengthInSamples, reader->sampleRate, got.getMagnitude (0, got.getNumSamples()));
            CHECK (reader->lengthInSamples == 50 * kBlock && reader->numChannels == 2 && got.getMagnitude (0, got.getNumSamples()) > 0.01f);
        }
        MidiFile mf;
        FileInputStream in (mid);
        CHECK (mf.readFrom (in) && mf.getNumTracks() >= 1);
        int notes = 0;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (const auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) ++notes;
        std::printf ("     MIDI file: %d tracks, %d note-ons\n", mf.getNumTracks(), notes);
        CHECK (notes == 1);
        engine.setSetupFile (File());
    }

    // --- Ableton Link: the tempo shared with a peer ----------------------------------------
    {
        engine.setLinkEnabled (true);
        CHECK (engine.isLinkEnabled());
        engine.setTempoBpm (100.0);
        // Link resets its session on its own thread as it comes on: the rig's tempo must survive that.
        for (int i = 0; i < 40 && std::abs (engine.getLinkTempoForTesting() - 100.0) > 0.01; ++i) pump (50);
        const double sessionTempo = engine.getLinkTempoForTesting();
        std::printf ("     Link on: session tempo %.3f\n", sessionTempo);
        CHECK (std::abs (sessionTempo - 100.0) < 0.01);

        /* A second Link in this process is another app on the network. It
           needs multicast on the loopback, which not every machine allows;
           without it there is nothing to test but no fault either. */
        ableton::Link peer (120.0);
        peer.enable (true);
        for (int i = 0; i < 120 && engine.getLinkPeers() == 0; ++i) pump (50);
        if (engine.getLinkPeers() > 0)
        {
            auto st = peer.captureAppSessionState();
            st.setTempo (95.0, peer.clock().micros());
            peer.commitAppSessionState (st);
            for (int i = 0; i < 100 && std::abs (engine.getTempoBpm() - 95.0) > 0.01; ++i) pump (50);
            std::printf ("     a peer set 95: the rig is at %.1f\n", engine.getTempoBpm());
            CHECK (std::abs (engine.getTempoBpm() - 95.0) < 0.01);
            engine.setTempoBpm (110.0);
            for (int i = 0; i < 100 && std::abs (peer.captureAppSessionState().tempo() - 110.0) > 0.01; ++i) pump (50);
            std::printf ("     the rig set 110: the peer is at %.1f\n", peer.captureAppSessionState().tempo());
            CHECK (std::abs (peer.captureAppSessionState().tempo() - 110.0) < 0.01);
        }
        else
            std::printf ("     (no Link peer found on this machine's loopback: skipping the two-way check)\n");
        peer.enable (false);
        engine.setLinkEnabled (false);
        engine.setTempoBpm (120.0);
    }

    // --- MIDI clock out: 24 ticks a beat at the rig's tempo ---------------------------------
    {
        /* No device need be open for the ticks to be made; a port that is not
           there just drops them. 120 bpm is 48 ticks a second; 60 bpm, 24. */
        AudioBuffer<float> out2 (2, kBlock);
        const int blocksPerSecond = roundToInt (engine.getSampleRate() / kBlock);
        auto second = [&]
        {
            const int before = engine.getClockTicksForTesting();
            for (int b = 0; b < blocksPerSecond; ++b)
            {
                out2.clear();
                engine.renderBlockForTesting (out2.getArrayOfWritePointers(), 2, kBlock);
            }
            return engine.getClockTicksForTesting() - before;
        };
        CHECK (second() == 0);                                           // nothing asked for: no ticks
        engine.setTempoBpm (120.0);
        engine.setClockTo ({ "Nowhere", "test:nowhere" }, true);
        CHECK (engine.sendsClockTo ("test:nowhere") && engine.getClockOut().size() == 1);
        const int at120 = second();
        engine.setTempoBpm (60.0);
        const int at60 = second();
        const double seconds = blocksPerSecond * kBlock / engine.getSampleRate();
        std::printf ("     MIDI clock: %d ticks in %.3f s at 120 bpm, %d at 60\n", at120, seconds, at60);
        CHECK (std::abs (at120 - 48.0 * seconds) <= 1.0 && std::abs (at60 - 24.0 * seconds) <= 1.0);
        engine.setClockTo ({ "Nowhere", "test:nowhere" }, false);
        CHECK (second() == 0 && engine.getClockOut().empty());
        engine.setTempoBpm (120.0);
    }

    // --- finding the tempo of a recording -------------------------------------------------
    {
        /* A drum pattern at an awkward tempo with a lead-in before the first
           downbeat: kick on 1 and 3, snare on 2 and 4, hats on the eighths,
           a little noise under it all. The detector should find the tempo
           to within a fraction of a bpm and the first downbeat to within a
           frame or two. */
        auto drumWav = [&] (const File& f, double bpm, double leadIn, double seconds, double rate)
        {
            f.deleteFile();
            WavAudioFormat wav;
            std::unique_ptr<OutputStream> os (f.createOutputStream().release());
            std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 16, {}, 0));
            if (w == nullptr) return false;
            os.release();
            AudioBuffer<float> b (2, (int) (seconds * rate));
            b.clear();
            Random rng (7);
            const double beat = 60.0 / bpm;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float noise = 0.02f * (rng.nextFloat() * 2.0f - 1.0f);
                b.addSample (0, i, noise); b.addSample (1, i, noise);
            }
            auto hit = [&] (double t, double freq, double len, float amp, bool noise)
            {
                const int s = (int) (t * rate), n = (int) (len * rate);
                for (int i = 0; i < n && s + i < b.getNumSamples(); ++i)
                {
                    const float env = std::exp (-6.0f * (float) i / (float) n);
                    const float v = amp * env * (noise ? (rng.nextFloat() * 2.0f - 1.0f) : (float) std::sin (MathConstants<double>::twoPi * freq * i / rate));
                    b.addSample (0, s + i, v); b.addSample (1, s + i, v);
                }
            };
            for (int k = 0; leadIn + k * beat < seconds; ++k)
            {
                const double t = leadIn + k * beat;
                if (k % 4 == 0)      hit (t, 60.0, 0.15, 0.9f, false);       // a heavy kick on 1
                else if (k % 2 == 0) hit (t, 60.0, 0.15, 0.6f, false);       // a lighter one on 3
                else                 hit (t, 0.0, 0.10, 0.5f, true);         // snare on 2 and 4
                hit (t, 0.0, 0.03, 0.2f, true);                              // hats
                hit (t + beat / 2, 0.0, 0.03, 0.2f, true);
            }
            return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        };
        AudioFormatManager fm;
        fm.registerBasicFormats();
        for (auto [bpm, leadIn, rate] : { std::tuple { 123.4, 0.37, 44100.0 }, std::tuple { 97.0, 1.21, 48000.0 }, std::tuple { 168.0, 0.0, 48000.0 } })
        {
            const auto f = scratchDir.getChildFile ("drums.wav");
            CHECK (drumWav (f, bpm, leadIn, 40.0, rate));
            std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
            CHECK (reader != nullptr);
            const auto t0 = Time::getMillisecondCounterHiRes();
            const auto est = detectTempo (*reader, 4);
            std::printf ("     %.1f bpm, first beat %.3f s: found %.2f bpm, first beat %.3f s, confidence %.2f, in %.0f ms\n",
                         bpm, leadIn, est.bpm, est.firstBeat, est.confidence, Time::getMillisecondCounterHiRes() - t0);
            CHECK (est.ok);
            /* Half or double the tempo is the one honest ambiguity -- a
               backbeat at 168 is also a slow 84 -- so either octave passes,
               and the downbeat must then fall on one of the heavy kicks. */
            const double ratio = est.bpm / bpm;
            const bool octave = std::abs (ratio - 1.0) < 0.003 || std::abs (ratio - 0.5) < 0.0015 || std::abs (ratio - 2.0) < 0.006;
            CHECK (octave);
            /* At the true tempo the downbeat must be a heavy kick, which
               comes round every four beats; heard at half the tempo the grid
               may sit on the snares instead, so any beat will do there. */
            const double heavy = (std::abs (ratio - 1.0) < 0.003 ? 4.0 : 1.0) * 60.0 / bpm;
            const double off = std::fmod (est.firstBeat - leadIn + 100.0 * heavy, heavy);
            CHECK (jmin (off, heavy - off) < 0.025);
            CHECK (est.confidence > 0.3);
        }
        // Too short to say anything about.
        {
            const auto f = scratchDir.getChildFile ("short.wav");
            CHECK (drumWav (f, 120.0, 0.0, 2.0, 48000.0));
            std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
            CHECK (reader != nullptr && ! detectTempo (*reader, 4).ok);
        }
    }

    // --- backing tracks: stems from disk onto their outputs, a count-in, stop, end ----------
    {
        // A setup file of our own, so the track's folder is a scratch one.
        const auto setupFile = scratchDir.getChildFile ("tracks.stagerig.json");
        engine.setSetupFile (setupFile);
        const auto folder = engine.getChartsFolder();
        folder.createDirectory();

        // A one-second 440 Hz stem at 44.1 kHz, so the player has to resample to the engine's rate.
        auto writeTone = [] (const File& f, double seconds, double rate, float amp)
        {
            f.deleteFile();
            WavAudioFormat wav;
            std::unique_ptr<OutputStream> os (f.createOutputStream().release());
            std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 1, 16, {}, 0));
            if (w == nullptr) return false;
            os.release();
            AudioBuffer<float> b (1, (int) (seconds * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, amp * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / rate));
            return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        };
        CHECK (writeTone (folder.getChildFile ("stem.wav"), 1.0, 44100.0, 0.5f));

        const int click = engine.addOutput ("Click", 2, 3);
        const int song = engine.addSong ("Backing");
        engine.addSongStem (song, { "stem.wav", "Tone", 0, 0.0f });
        auto waitReady = [&]
        {
            for (int i = 0; i < 200 && ! engine.isTrackReady(); ++i) pump (25);
            return engine.isTrackReady();
        };
        engine.selectSong (song);
        CHECK (engine.getTrackSong() == song && engine.hasTrack());
        CHECK (waitReady());
        CHECK (! engine.isTrackRunning());
        std::printf ("     track length %.2f s\n", engine.getTrackLength());
        CHECK (std::abs (engine.getTrackLength() - 1.0) < 0.01);

        AudioBuffer<float> out4 (4, kBlock);
        auto levels = [&] (int blocks)
        {
            std::array<float, 4> peak {};
            for (int b = 0; b < blocks; ++b)
            {
                out4.clear();
                engine.renderBlockForTesting (out4.getArrayOfWritePointers(), 4, kBlock);
                for (int c = 0; c < 4; ++c) peak[(size_t) c] = jmax (peak[(size_t) c], out4.getMagnitude (c, 0, kBlock));
            }
            return peak;
        };

        CHECK (levels (4)[0] < 1e-4f);                                   // armed, not playing: silent
        engine.startTrack();
        CHECK (engine.isTrackRunning());
        const auto playing = levels (8);
        std::printf ("     playing: main %.3f click %.3f\n", playing[0], playing[2]);
        CHECK (playing[0] > 0.4f && playing[1] > 0.4f && playing[2] < 1e-4f);   // mono stem on both sides of Main
        CHECK (engine.getTrackPosition() > 0.05);
        CHECK (engine.getQuietMs() < 1000);                              // a track playing: the autosave leaves the plugins alone

        // A level change takes effect while it plays.
        engine.setSongStem (song, 0, { "stem.wav", "Tone", 0, -6.0f });
        levels (1);
        const auto quieter = levels (4);
        std::printf ("     at -6 dB: main %.3f\n", quieter[0]);
        CHECK (std::abs (quieter[0] - 0.25f) < 0.03f);

        engine.stopTrack();
        levels (4);                                                      // the fade
        pump (50);
        CHECK (! engine.isTrackRunning());
        CHECK (levels (4)[0] < 1e-4f);
        {
            const int before = engine.getQuietMs();                      // stopped, blocks still going by: quiet, and for longer and longer
            Thread::sleep (60); levels (4);
            CHECK (engine.getQuietMs() >= before + 50);
        }

        // Count-in: two beats at 120 bpm on the click output, then the stem on Main.
        engine.setSongTempo (song, 120.0);
        engine.setSongCountIn (song, 2, click);
        engine.selectSong (song);
        CHECK (waitReady());
        engine.startTrack();
        levels (1);                                                      // the first block begins the count-in
        CHECK (engine.isTrackCountingIn());
        const auto countIn = levels (40);                                // 0.43 s at 48 kHz: inside the count-in
        std::printf ("     count-in: main %.3f click %.3f\n", countIn[0], countIn[2]);
        CHECK (countIn[2] > 0.2f && countIn[0] < 1e-4f);
        const auto after = levels (80);                                  // past the second beat
        std::printf ("     after the count-in: main %.3f\n", after[0]);
        CHECK (after[0] > 0.1f);

        // It ends by itself at the end of the file.
        levels (120);
        pump (50);
        std::printf ("     ended: running %d\n", (int) engine.isTrackRunning());
        CHECK (! engine.isTrackRunning());

        /* The click through the song: at 120 bpm a beat is 24000 samples, a
           click 1440, so of 47 blocks of 512 (one beat) the first three carry
           the click and the rest are silent. Without the count-in it starts
           on beat 1 of the file. */
        engine.setSongCountIn (song, 0, click);
        engine.setSongClick (song, true, 4);
        CHECK (engine.hasTrack());
        engine.startTrack();
        const auto onBeat = levels (3), offBeat = levels (40), nextBeat = levels (6);
        std::printf ("     click through the song: on the beat %.3f, between %.3f, next beat %.3f\n", onBeat[2], offBeat[2], nextBeat[2]);
        CHECK (onBeat[2] > 0.2f && offBeat[2] < 1e-4f && nextBeat[2] > 0.2f);
        CHECK (onBeat[0] > 0.2f);                                        // the stem plays too (at -6 dB from above)
        engine.stopTrack();
        levels (4);
        pump (50);

        /* The click in an in-ear mix: the song's click on Main, the other output an
           in-ear mix (with no backing track in it). It hears no click until the mix
           asks for some, then hears it at the mix's own level. */
        {
            engine.setSongCountIn (song, 0, 0);
            engine.setOutputMonitor (click, true);
            engine.setMonitorLevel (click, Engine::monitorTrack, -60.0f);
            levels (1);
            engine.startTrack();
            const auto none = levels (3);
            engine.stopTrack(); levels (4); pump (50);
            engine.setMonitorLevel (click, Engine::monitorClick, 0.0f);
            engine.startTrack();
            const auto full = levels (3);
            engine.stopTrack(); levels (4); pump (50);
            engine.setMonitorLevel (click, Engine::monitorClick, -6.0f);
            engine.startTrack();
            const auto half = levels (3);
            engine.stopTrack(); levels (4); pump (50);
            std::printf ("     the click in an in-ear mix: none %.4f, at 0 dB %.3f, at -6 dB %.3f\n", none[2], full[2], half[2]);
            CHECK (none[2] < 1e-4f && full[2] > 0.2f && std::abs (half[2] - full[2] * 0.5f) < full[2] * 0.05f);
            engine.setMonitorLevel (click, Engine::monitorClick, -60.0f);
            engine.setMonitorLevel (click, Engine::monitorTrack, 0.0f);
            // With the backing track up in that mix, the count-in on Main still does not come along with it.
            engine.setSongCountIn (song, 2, 0);
            engine.startTrack();
            levels (1);
            const auto counted = levels (40);
            engine.stopTrack(); levels (4); pump (50);
            std::printf ("     the count-in on Main, track up in the in-ear mix: main %.3f, the mix %.4f\n", counted[0], counted[2]);
            CHECK (counted[0] > 0.2f && counted[2] < 1e-4f);
            engine.setOutputMonitor (click, false);
            engine.setSongCountIn (song, 0, click);
        }

        // Moving the first beat moves the click: a quarter of a second in, the first click comes 23 blocks later.
        engine.setSongFirstBeat (song, 0.25);
        engine.startTrack();
        const auto early = levels (20), onFirst = levels (6);
        std::printf ("     first beat at 0.25 s: before %.3f, on it %.3f\n", early[2], onFirst[2]);
        CHECK (early[2] < 1e-4f && onFirst[2] > 0.2f);
        engine.stopTrack();
        levels (4);
        pump (50);
        engine.setSongFirstBeat (song, 0.0);
        engine.setSongClick (song, false, 4);
        engine.setSongCountIn (song, 2, click);                          // as the save below expects

        /* A file with silence at its head starts at its first sound: half a
           second of nothing, then the tone, and Play is loud at once. A start
           point of the song's own wins over that. */
        {
            auto writeLeadIn = [&] (const File& f)
            {
                f.deleteFile();
                WavAudioFormat wav;
                std::unique_ptr<OutputStream> os (f.createOutputStream().release());
                std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 1, 16, {}, 0));
                if (w == nullptr) return false;
                os.release();
                AudioBuffer<float> b (1, 72000);
                b.clear();
                for (int i = 24000; i < 72000; ++i) b.setSample (0, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 48000.0));
                return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            CHECK (writeLeadIn (folder.getChildFile ("leadin.wav")));
            const int lead = engine.addSong ("Lead-in");
            engine.addSongStem (lead, { "leadin.wav", {}, 0, 0.0f });
            engine.selectSong (lead);
            CHECK (waitReady());
            std::printf ("     lead-in: cue %.3f s\n", engine.getTrackCue());
            CHECK (std::abs (engine.getTrackCue() - 0.49) < 0.02);
            engine.startTrack();
            const auto atOnce = levels (3);
            std::printf ("     lead-in: at once %.3f, position %.3f\n", atOnce[0], engine.getTrackPosition());
            CHECK (atOnce[0] > 0.4f && engine.getTrackPosition() > 0.5);
            engine.stopTrack();
            levels (4);
            pump (50);
            engine.setSongStart (lead, 1.0);
            CHECK (std::abs (engine.getTrackCue() - 1.0) < 0.01);
            engine.startTrack();
            levels (1);
            std::printf ("     start point 1.0: position %.3f\n", engine.getTrackPosition());
            CHECK (engine.getTrackPosition() >= 1.0);
            engine.stopTrack();
            levels (4);
            pump (50);
            engine.selectSong (song);
            CHECK (waitReady());
        }

        /* Files that know their tempo follow the song's: the one-second
           stem, made "at 120", plays for two seconds when the song is at 60,
           and every time on the panel still reads in the file's seconds. */
        {
            const int slow = engine.addSong ("Half speed");
            engine.addSongStem (slow, { "stem.wav", "Tone", 0, 0.0f });
            engine.setSongTrackBpm (slow, 120.0);
            engine.setSongTempo (slow, 60.0);
            engine.selectSong (slow);
            CHECK (waitReady());
            std::printf ("     stretched song: time scale %.2f, length reads %.2f s\n", engine.getTrackTimeScale(), engine.getTrackLength());
            CHECK (std::abs (engine.getTrackTimeScale() - 2.0) < 1e-6 && std::abs (engine.getTrackLength() - 1.0) < 0.02);
            engine.startTrack();
            levels (150);                                                 // 1.6 s: past where the file would have ended
            CHECK (engine.isTrackRunning());
            std::printf ("     still playing at 1.6 s: position reads %.2f s (file time)\n", engine.getTrackPosition());
            CHECK (engine.getTrackPosition() > 0.7 && engine.getTrackPosition() < 1.0);
            engine.stopTrack();
            levels (4);
            pump (50);
            engine.selectSong (song);
            CHECK (waitReady());
        }

        // A song with no files but a click is a metronome: Play runs until stopped.
        {
            const int metro = engine.addSong ("Metronome");
            engine.setSongTempo (metro, 120.0);
            engine.setSongCountIn (metro, 0, click);
            engine.setSongClick (metro, true, 4);
            engine.selectSong (metro);
            CHECK (engine.hasTrack());
            CHECK (waitReady());
            engine.startTrack();
            const auto m1 = levels (3), m2 = levels (40), m3 = levels (6);
            std::printf ("     metronome: %.3f %.3f %.3f, running %d\n", m1[2], m2[2], m3[2], (int) engine.isTrackRunning());
            CHECK (m1[2] > 0.2f && m2[2] < 1e-4f && m3[2] > 0.2f && engine.isTrackRunning());
            CHECK (m1[0] < 1e-4f);                                       // nothing on Main
            // Its click turned off mid-play: nothing left to play, so it stops rather than sit "playing".
            engine.setSongClick (metro, false, 4);
            levels (2);
            pump (50);
            std::printf ("     click off while playing: running %d\n", (int) engine.isTrackRunning());
            CHECK (! engine.isTrackRunning());
            engine.setSongClick (metro, true, 4);
            CHECK (waitReady());
            engine.startTrack();
            levels (2);
            CHECK (engine.isTrackRunning());
            engine.stopTrack();
            levels (4);
            pump (50);
            CHECK (! engine.isTrackRunning());
            engine.selectSong (song);
            CHECK (waitReady());
        }

        // Sections: a three-second stem whose level steps up each second -- A 0.2, B 0.5, C 0.8.
        {
            const auto f = folder.getChildFile ("sections.wav");
            f.deleteFile();
            WavAudioFormat wav;
            std::unique_ptr<OutputStream> os (f.createOutputStream().release());
            std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 1, 16, {}, 0));
            CHECK (w != nullptr);
            os.release();
            AudioBuffer<float> b (1, 3 * 48000);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float amp = i < 48000 ? 0.2f : (i < 96000 ? 0.5f : 0.8f);
                b.setSample (0, i, amp * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 48000.0));
            }
            CHECK (w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()));
        }
        const int secSong = engine.addSong ("Sections");
        engine.addSongStem (secSong, { "sections.wav", {}, 0, 0.0f });
        /* Section B carries a cue sheet: Upper goes to program 3 when the
           track enters it; nothing happens again while the vamp goes round. */
        {
            ActionDef toThree; toThree.kind = ActionDef::Kind::program; toThree.input = 0; toThree.program = 3;
            std::vector<MarkerDef> ms = { { "A", 0.0, false }, { "B", 1.0, true }, { "C", 2.0, false } };
            ms[1].actions = { toThree };
            engine.setSongMarkers (secSong, ms);
        }
        engine.selectProgram (0, 0);
        engine.selectSong (secSong);
        CHECK (waitReady());
        CHECK (engine.getTrackSectionCount() == 3 && engine.getTrackSectionName (1) == "B" && engine.isTrackSectionVamp (1));

        auto peakFor = [&] (double seconds) { return levels ((int) (seconds * 48000.0 / kBlock))[0]; };
        engine.startTrack();
        peakFor (1.4);                                                   // into B
        CHECK (engine.getTrackSection() == 1 && engine.isTrackVamping());
        const auto inVamp = peakFor (1.5);                               // B's end has come and gone: still B
        std::printf ("     vamping: section %d, level %.2f, position %.2f s\n", engine.getTrackSection(), inVamp, engine.getTrackPosition());
        CHECK (engine.getTrackSection() == 1 && std::abs (inVamp - 0.5f) < 0.05f && engine.getTrackPosition() < 2.0);
        pump (30);
        std::printf ("     entering B put Upper on program %d\n", engine.getSetup().inputs[0].currentProgram);
        CHECK (engine.getSetup().inputs[0].currentProgram == 3);
        engine.selectProgram (0, 0);
        levels (100);                                                    // the vamp goes round again: no second firing
        pump (30);
        CHECK (engine.getSetup().inputs[0].currentProgram == 0);

        engine.advanceTrack();                                           // the pedal: release
        peakFor (1.1);                                                   // to the end of this pass, then C
        CHECK (engine.getTrackSection() == 2);
        std::printf ("     released into C: section %d, level %.2f\n", engine.getTrackSection(), levels (4)[0]);

        engine.queueTrackSection (0);                                    // at C's end, back to A instead of stopping
        peakFor (1.1);
        std::printf ("     queued A: section %d, running %d\n", engine.getTrackSection(), (int) engine.isTrackRunning());
        CHECK (engine.isTrackRunning() && engine.getTrackSection() == 0);
        CHECK (std::abs (levels (4)[0] - 0.2f) < 0.05f);

        engine.stopTrack();
        levels (4); pump (50);
        CHECK (! engine.isTrackRunning());

        // Cued while stopped: Play starts at C.
        engine.queueTrackSection (2);
        engine.startTrack();
        levels (2);
        std::printf ("     cued C: section %d, position %.2f s\n", engine.getTrackSection(), engine.getTrackPosition());
        CHECK (engine.getTrackSection() == 2 && engine.getTrackPosition() >= 2.0);
        engine.stopTrack();
        levels (4); pump (50);

        /* When a part asked for lands. At 240 bpm in 2/4 a beat is 0.25 s and a
           bar 0.5 s, the first beat at 0:00. Asked for C early in A: at the end
           of the part it waits for A's end (1 s); on the next bar it lands at
           0.5 s; on the next beat at 0.25 s, mid-bar. */
        engine.setSongTempoAndFiles (secSong, 240.0, 0.0, 0.0);
        engine.setSongClick (secSong, false, 2);
        for (const auto mode : { SongDef::JumpAt::endOfPart, SongDef::JumpAt::nextBar, SongDef::JumpAt::nextBeat })
        {
            engine.setSongJumpAt (secSong, mode);
            engine.selectSong (secSong);
            CHECK (waitReady());
            engine.queueTrackSection (0);                                // from the top
            engine.startTrack();
            peakFor (0.1);
            engine.queueTrackSection (2);
            peakFor (0.2);                                               // ~0.3 s: past the beat, before the bar
            const int atBeat = engine.getTrackSection();
            peakFor (0.3);                                               // ~0.6 s: past the bar, before A's end
            const int atBar = engine.getTrackSection();
            peakFor (0.5);                                               // ~1.1 s: past A's end
            const int atEnd = engine.getTrackSection();
            std::printf ("     jump at %s: section %d at 0.3 s, %d at 0.6 s, %d at 1.1 s\n",
                         mode == SongDef::JumpAt::endOfPart ? "the end" : mode == SongDef::JumpAt::nextBar ? "the bar" : "the beat", atBeat, atBar, atEnd);
            if (mode == SongDef::JumpAt::endOfPart) CHECK (atBeat == 0 && atBar == 0 && atEnd == 2);
            if (mode == SongDef::JumpAt::nextBar)   CHECK (atBeat == 0 && atBar == 2);
            if (mode == SongDef::JumpAt::nextBeat)  CHECK (atBeat == 2);
            engine.stopTrack();
            levels (4); pump (50);
        }
        // Next part on a vamp with jumps on the bar: it leaves the vamp on the bar, not at the end of its pass.
        engine.setSongJumpAt (secSong, SongDef::JumpAt::nextBar);
        engine.queueTrackSection (1);
        engine.startTrack();
        peakFor (0.1);
        CHECK (engine.getTrackSection() == 1 && engine.isTrackVamping());
        engine.advanceTrack();
        peakFor (0.5);                                                   // past B's first bar line (1.5 s), well before its end (2 s)
        std::printf ("     vamp left on the bar: section %d\n", engine.getTrackSection());
        CHECK (engine.getTrackSection() == 2);
        engine.stopTrack();
        levels (4); pump (50);

        /* A program change, with the keyboards' program changes picking the part:
           the number counts the song's parts, not the stretch before the first.
           Here A starts at 0.5 s, so the track has a Start before it; program 3
           (2 on the wire) is C, the third part. */
        {
            auto ms = engine.getSongs()[(size_t) secSong].markers;
            ms[0].seconds = 0.5;
            engine.setSongMarkers (secSong, ms);
            engine.setSongJumpAt (secSong, SongDef::JumpAt::nextBeat);
            engine.setProgramChangesPick (Setup::PcPicks::part);
            engine.selectSong (secSong);
            CHECK (waitReady());
            CHECK (engine.getTrackSectionCount() == 4 && engine.getTrackSectionMarker (0) == -1);
            engine.queueTrackSection (0);
            engine.startTrack();
            peakFor (0.05);
            engine.injectMidi (0, MidiMessage::programChange (1, 2));
            pump (20);
            peakFor (0.3);
            std::printf ("     program 3 from the keyboard: part %d\n", engine.getTrackSectionMarker (engine.getTrackSection()) + 1);
            CHECK (engine.getTrackSectionMarker (engine.getTrackSection()) == 2);
            engine.stopTrack();
            levels (4); pump (50);
            engine.setProgramChangesPick (Setup::PcPicks::sound);
            ms[0].seconds = 0.0;
            engine.setSongMarkers (secSong, ms);
        }
        engine.setSongJumpAt (secSong, SongDef::JumpAt::endOfPart);
        engine.selectProgram (0, 0);                                     // B's cue put Upper on program 3: back, as the tests after expect
        pump (30);

        /* A MIDI file plays into the backing-track input. The first file
           makes that input, and gives the song a program there named after
           it, with the General MIDI player: the file plays as it is. */
        {
            MidiMessageSequence seq;
            seq.addEvent (MidiMessage::noteOn  (1, 60, (uint8) 100), 0);       // ticks; 960 per quarter, 120 bpm
            seq.addEvent (MidiMessage::noteOff (1, 60), 960 * 3);              // held for 1.5 s
            seq.addEvent (MidiMessage::programChange (1, 5), 10);              // for the GM player only
            seq.updateMatchedPairs();
            MidiFile mf;
            mf.setTicksPerQuarterNote (960);
            mf.addTrack (seq);
            const auto f = folder.getChildFile ("part.mid");
            f.deleteFile();
            FileOutputStream os (f);
            CHECK (os.openedOk() && mf.writeTo (os));
        }
        CHECK (engine.getTrackInput() < 0);
        const int midiSong = engine.addSong ("MIDI part");
        StemDef part; part.file = "part.mid";
        engine.addSongStem (midiSong, part);
        const int track = engine.getTrackInput();
        CHECK (track >= 0 && engine.getSetup().inputs[(size_t) track].isTrack() && engine.getSetup().inputs[(size_t) track].channel == 0);
        const int trackProg = engine.getSongs()[(size_t) midiSong].programFor (track);
        CHECK (trackProg >= 0);
        auto trackProgram = [&]() -> const ProgramDef& { return engine.getSetup().inputs[(size_t) track].programs[(size_t) trackProg]; };
        CHECK (trackProgram().name == "MIDI part" && trackProgram().slots.size() == 1 && trackProgram().slots[0].isGm() && trackProgram().slots[0].hearsAll());

        const int programBefore = engine.getSetup().inputs[0].currentProgram;
        engine.selectSong (midiSong);
        CHECK (waitReady() && engine.hasTrack());
        CHECK (engine.getSetup().inputs[(size_t) track].currentProgram == trackProg);
        settle();                                                        // the GM player reads its soundfont
        std::printf ("     MIDI track length %.2f s\n", engine.getTrackLength());
        CHECK (std::abs (engine.getTrackLength() - 1.5) < 0.05);

        /* A section that mutes a part does so for the song as it plays: the
           next start from the top finds the part as the sound has it, where
           the mute used to be written into the sound and stay. */
        {
            const auto markersBefore = engine.getSongs()[(size_t) midiSong].markers;
            MarkerDef verse;
            verse.name = "Verse"; verse.seconds = 0.2;
            ActionDef mute; mute.kind = ActionDef::Kind::part; mute.channel = 1; mute.on = false;
            verse.actions.push_back (mute);
            engine.setSongMarkers (midiSong, { verse });
            CHECK (waitReady());
            CHECK (! engine.isPartMuted (track, trackProg, 1));
            engine.startTrack();
            levels (48); pump (50); levels (4); pump (50);
            const bool mutedBySection = engine.isPartMuted (track, trackProg, 1);
            engine.stopTrack();
            levels (4); pump (50); levels (60);
            engine.startTrack();
            const bool mutedFromTheTop = engine.isPartMuted (track, trackProg, 1);
            levels (2);
            engine.stopTrack();
            levels (4); pump (50); levels (60);
            std::printf ("     a section's part mute: muted in the section %d, at the next start %d\n", (int) mutedBySection, (int) mutedFromTheTop);
            CHECK (mutedBySection && ! mutedFromTheTop);
            engine.setSongMarkers (midiSong, markersBefore);
            CHECK (waitReady());
            CHECK (! engine.isPartMuted (track, trackProg, 1));
        }

        // A chart or track file is one in the setup's own folder, by name: nothing a setup names elsewhere.
        CHECK (engine.chartFile ("song.mid") == engine.getChartsFolder().getChildFile ("song.mid"));
        CHECK (engine.chartFile ("../outside.txt") == File() && engine.chartFile ("/etc/passwd") == File()
               && engine.chartFile (".hidden") == File() && engine.chartFile ("a/b.txt") == File() && engine.chartFile ({}) == File());

        auto playAndStop = [&] (int blocks)
        {
            engine.startTrack();
            const float l = levels (blocks)[0];                          // about a quarter of a second in
            engine.stopTrack();
            levels (4); pump (50); levels (60);
            return l;
        };

        const bool gmAvailable = GmSynth::unavailableReason().isEmpty();
        if (! gmAvailable)
            std::printf ("     skip General MIDI check (%s)\n", GmSynth::unavailableReason().toRawUTF8());
        else
        {
            CHECK (engine.isPluginAlive (track, trackProg, 0));
            const float gmLevel = playAndStop (24);
            std::printf ("     General MIDI player (%s): %.3f\n", GmSynth::findSoundfont().getFileName().toRawUTF8(), gmLevel);
            CHECK (gmLevel > 0.01f);
            const float gmAfter = levels (8)[0];
            std::printf ("     after stopping the GM player: %.5f\n", gmAfter);
            CHECK (gmAfter < 1e-3f);

            /* A soundfont of this player's own: it is read in place of the
               rig's and sounds different; one that is not on this computer
               gives way to the rig's and still plays; none again is as before. */
            File other;
            for (const auto& f : GmSynth::installedSoundfonts ({}))
                if (f.getSize() != GmSynth::findSoundfont().getSize() && f.getFileName().containsIgnoreCase ("GM")) { other = f; break; }   // not a link to the usual one
            if (other == File())
                std::printf ("     skip own-soundfont check (only one General MIDI soundfont here)\n");
            else
            {
                engine.setGmSlotSoundfont (track, trackProg, 0, other);
                CHECK (trackProgram().slots[0].gmSoundfont == other.getFullPathName());
                CHECK (waitReady()); settle();
                const float own = playAndStop (24);
                std::printf ("     its own soundfont (%s): %.3f\n", other.getFileName().toRawUTF8(), own);
                CHECK (own > 0.01f && std::abs (own - gmLevel) > 1e-4f);

                engine.setGmSlotSoundfont (track, trackProg, 0, File ("/nowhere/Not Here.sf2"));
                CHECK (waitReady()); settle();
                const float fallback = playAndStop (24);
                std::printf ("     a soundfont that is not here: %.3f\n", fallback);
                CHECK (engine.isPluginAlive (track, trackProg, 0) && std::abs (fallback - gmLevel) < 1e-4f);
                CHECK (trackProgram().slots[0].gmSoundfont == "/nowhere/Not Here.sf2");      // kept, for the computer that has it

                engine.setGmSlotSoundfont (track, trackProg, 0, File());
                CHECK (waitReady()); settle();
                CHECK (trackProgram().slots[0].gmSoundfont.isEmpty() && std::abs (playAndStop (24) - gmLevel) < 1e-4f);
            }
        }
        CHECK (engine.getSetup().inputs[0].currentProgram == programBefore);    // the file's program change is not Upper's business

        /* A sampled instrument: an SFZ file of one recorded tone, with one
           control its maker named. It is a plugin in everything: it runs in
           its own process and plays; its control is a parameter, moved from
           here and from the keyboard; what the control was set to is kept and
           comes back when it is started again; and an instrument that is not
           on this computer says so. */
        {
            const auto dir = folder.getChildFile ("sampler-test");
            dir.createDirectory();
            {
                WavAudioFormat wav;
                std::unique_ptr<OutputStream> os (dir.getChildFile ("tone.wav").createOutputStream().release());
                std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 1, 16, {}, 0));
                CHECK (w != nullptr);
                os.release();
                AudioBuffer<float> b (1, 48000);
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.6f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 48000.0));
                CHECK (w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()));
            }
            const auto sfzFile = dir.getChildFile ("Test Tone.sfz");
            CHECK (sfzFile.replaceWithText ("<control> label_cc20=Loudness set_cc20=127\n"
                                            "<region> sample=tone.wav pitch_keycenter=69 lokey=0 hikey=127 loop_mode=loop_continuous loop_start=0 loop_end=47999 "
                                            "amplitude_oncc20=100\n"));
            const auto desc = SamplerPluginFormat::describe (sfzFile);
            CHECK (desc.name == "Test Tone" && desc.pluginFormatName == "SFZ" && desc.isInstrument);

            const int sp = 41;
            engine.selectProgram (0, sp);
            settle();
            String samplerErr;
            CHECK (engine.addSlot (0, sp, desc, samplerErr));
            settle();
            const int ss = (int) engine.getSetup().inputs[0].programs[(size_t) sp].slots.size() - 1;
            CHECK (engine.isPluginAlive (0, sp, ss));
            auto played = [&]
            {
                engine.injectMidi (0, MidiMessage::noteOn (1, 69, (uint8) 110));
                const float l = levels (12)[0];
                engine.injectMidi (0, MidiMessage::noteOff (1, 69));
                levels (40);
                return l;
            };
            auto* sampler = engine.getPlugin (0, sp, ss);
            CHECK (sampler != nullptr && sampler->isAlive());
            if (sampler != nullptr && sampler->isAlive())
            {
                /* Its parameters are its named controls: the three every instrument
                   answers to (volume, pan, expression) and the one its maker named. */
                int volume = -1, expression = -1, loudness = -1;
                for (const auto& prm : sampler->getParameters())
                {
                    if (prm.name == "Volume") volume = prm.index;
                    if (prm.name == "Expression") expression = prm.index;
                    if (prm.name == "Loudness") loudness = prm.index;
                }
                std::printf ("     sampled instrument: %d controls\n", (int) sampler->getParameters().size());
                CHECK (volume >= 0 && expression >= 0 && loudness >= 0);
                float v = -1.0f;
                CHECK (sampler->fetchParameterValue (loudness, v) && std::abs (v - 1.0f) < 0.01f);     // set_cc20=127
                const float loud = played();
                std::printf ("     played: %.3f\n", loud);
                CHECK (loud > 0.01f);
                CHECK (levels (8)[0] < 1e-3f);                                   // the key let go

                // A control moved from here, as a knob or the tablet moves it.
                CHECK (sampler->setParameterValue (volume, 0.0f));
                levels (4);
                const float quiet = played();
                std::printf ("     its volume at nothing: %.5f\n", quiet);
                CHECK (quiet < loud * 0.05f);
                CHECK (sampler->setParameterValue (volume, 1.0f));
                levels (4);

                // And from the keyboard: the controller itself. The parameter follows.
                engine.injectMidi (0, MidiMessage::controllerEvent (1, 11, 0));
                levels (4); pump (200);
                const float squeezed = played();
                std::printf ("     expression pedal at nothing: %.5f\n", squeezed);
                CHECK (squeezed < loud * 0.05f);
                CHECK (sampler->fetchParameterValue (expression, v) && v < 0.05f);
                engine.injectMidi (0, MidiMessage::controllerEvent (1, 11, 127));
                levels (4); pump (200);
                CHECK (sampler->fetchParameterValue (expression, v) && v > 0.95f);

                // Kept with the program, and there when the instrument is started again.
                CHECK (sampler->setParameterValue (volume, 0.0f));
                levels (4);
                engine.captureSetup (-1, true);
                engine.reloadPlugin (0, sp, ss);
                settle();
                sampler = engine.getPlugin (0, sp, ss);
                CHECK (sampler != nullptr && sampler->isAlive());
                if (sampler != nullptr && sampler->isAlive())
                {
                    CHECK (sampler->fetchParameterValue (volume, v) && v < 0.1f);
                    CHECK (played() < loud * 0.05f);
                }
            }

            /* Sorting by kind of sound: one rule for every library, from the
               instrument words in a name; VCSL files its pianos under Zithers. */
            {
                const std::pair<const char*, const char*> kinds[] = {
                    { "Grand Piano, Steinway B", "Pianos & Keys" }, { "SalamanderGrandPianoV3", "Pianos & Keys" },
                    { "Harpsichord, Flemish", "Pianos & Keys" }, { "Pipe Organ", "Organs" }, { "Bass Drum 1", "Drums & Percussion" },
                    { "Baroque Bass Recorder", "Woodwinds" }, { "Fretless Bass", "Bass" }, { "Bass Guitar", "Bass" },
                    { "Acoustic Guitar", "Guitars" }, { "Concert Harp", "Strings" }, { "Tenor Saxophone", "Woodwinds" },
                    { "French Horn", "Brass" }, { "English Horn", "Woodwinds" }, { "Marimba", "Mallets & Bells" },
                    { "Steel Drum", "Mallets & Bells" }, { "Cowbells", "Drums & Percussion" }, { "Legacy Toms", "Drums & Percussion" },
                    { "Snare Drum, Modern 1", "Drums & Percussion" }, { "TX81Z", "Synths" }, { "Atomic Bomb", "Other" },
                    { "Custom Sound", "Other" } };
                for (const auto& k : kinds)
                {
                    const bool right = SfzSynth::categoryOf (k.first) == k.second;
                    if (! right) std::printf ("     %s: %s, not %s\n", k.first, SfzSynth::categoryOf (k.first).toRawUTF8(), k.second);
                    CHECK (right);
                }
                String family, style;
                SfzSynth::splitStyle ("Baroque Alto Recorder - Staccato", family, style);
                CHECK (family == "Baroque Alto Recorder" && style == "Staccato");
                SfzSynth::splitStyle ("Balafon - Hard Mallet", family, style);
                CHECK (family == "Balafon" && style == "Hard Mallet");
                SfzSynth::splitStyle ("TX81Z - FM Piano", family, style);              // a sound of its own
                CHECK (family == "TX81Z - FM Piano" && style.isEmpty());
                SfzSynth::splitStyle ("Renaissance Organ - 4'+8'", family, style);    // its stops
                CHECK (family == "Renaissance Organ" && style == "4'+8'");
                SfzSynth::splitStyle ("Marimba", family, style);
                CHECK (family == "Marimba" && style.isEmpty());

                /* A library chosen in StageRig, read where it is: its instruments
                   are found, sorted, their styles together with the plain one first. */
                const auto settingsDir = dir.getChildFile ("settings");     // a settings folder of the test's own
                CHECK (settingsDir.createDirectory());
                {
                    const auto lib = dir.getChildFile ("My Library");
                    const auto sub = lib.getChildFile ("Keys").getChildFile ("Recorders");
                    CHECK (sub.createDirectory());
                    for (const char* n : { "Alto Recorder - Staccato", "Alto Recorder - Keyswitch", "Alto Recorder - Sustain", "Alto Recorder" })
                        CHECK (sub.getChildFile (String (n) + ".sfz").replaceWithText ("<region> sample=../../../tone.wav\n"));
                    CHECK (SfzSynth::addLibrary (settingsDir, lib));
                    CHECK (SfzSynth::libraries (settingsDir).contains (lib));
                    const auto all = SfzSynth::installedInstruments (settingsDir);
                    StringArray order;
                    for (const auto& i : all)
                        if (i.file.isAChildOf (lib))
                        {
                            CHECK (i.category == "Woodwinds" && i.family == "Alto Recorder" && i.library == "My Library");
                            order.add (i.style);
                        }
                    std::printf ("     a chosen library: %s\n", order.joinIntoString (", ").toRawUTF8());
                    CHECK (order.size() == 4 && order[0].isEmpty() && order[3] == "Keyswitch");
                    SfzSynth::removeLibrary (settingsDir, lib);
                    CHECK (! SfzSynth::libraries (settingsDir).contains (lib));
                    // Two libraries with an instrument of one name: the sound's own library is the one found
                    {
                        const auto felt = dir.getChildFile ("Quiet Felt"), hall = dir.getChildFile ("Concert Hall");
                        CHECK (felt.getChildFile ("Close").createDirectory() && hall.getChildFile ("Mics").getChildFile ("Close").createDirectory());
                        CHECK (felt.getChildFile ("Close/Piano.sfz").replaceWithText ("<region> sample=../../tone.wav\n"));
                        CHECK (hall.getChildFile ("Mics/Close/Piano.sfz").replaceWithText ("<region> sample=../../../tone.wav\n"));
                        CHECK (SfzSynth::addLibrary (settingsDir, felt) && SfzSynth::addLibrary (settingsDir, hall));
                        String feltPlace, hallPlace;
                        for (const auto& i : SfzSynth::installedInstruments (settingsDir))
                            if (i.name == "Piano") (i.file.isAChildOf (felt) ? feltPlace : hallPlace) = SfzSynth::placeOf (i);
                        CHECK (feltPlace == "Quiet Felt/Close/Piano.sfz" && hallPlace == "Concert Hall/Mics/Close/Piano.sfz");
                        CHECK (SfzSynth::find (settingsDir, "Piano", feltPlace) == felt.getChildFile ("Close/Piano.sfz"));
                        CHECK (SfzSynth::find (settingsDir, "Piano", hallPlace) == hall.getChildFile ("Mics/Close/Piano.sfz"));
                        // As a downloaded sound names it (under the folder it was saved in), and as a library that was moved
                        CHECK (SfzSynth::find (settingsDir, "Piano", "/home/x/.config/StageRig/My sounds/Community/" + hallPlace) == hall.getChildFile ("Mics/Close/Piano.sfz"));
                        CHECK (SfzSynth::find (settingsDir, "Piano", "/old/place/Quiet Felt/Close/Piano.sfz") == felt.getChildFile ("Close/Piano.sfz"));
                        // No place given, or one that fits neither: still found by its name
                        CHECK (SfzSynth::find (settingsDir, "Piano", {}) != File() && SfzSynth::find (settingsDir, "Piano", "Elsewhere/Piano.sfz") != File());
                        SfzSynth::removeLibrary (settingsDir, felt);
                        SfzSynth::removeLibrary (settingsDir, hall);
                        std::printf ("     two libraries with one instrument name: the one the sound names is found\n");
                    }
                }
            }

            // Not on this computer: it does not start, and says where to put it.
            auto elsewhere = desc;
            elsewhere.name = "Not Here";
            elsewhere.fileOrIdentifier = "/another/computer/Not Here.sfz";
            CHECK (engine.addSlot (0, sp, elsewhere, samplerErr));
            settle();
            CHECK (! engine.isPluginAlive (0, sp, ss + 1));
            std::printf ("     an instrument that is not here: %s\n", engine.getPluginLoadError (0, sp, ss + 1).toRawUTF8());
            CHECK (engine.getPluginLoadError (0, sp, ss + 1).contains ("not on this computer"));

            /* Exchanged for one that is here, in place (Sounds, on the tablet):
               it starts, with that instrument's controls, and the row keeps its level. */
            const auto plainFile = dir.getChildFile ("Plain Tone.sfz");
            CHECK (plainFile.replaceWithText ("<region> sample=tone.wav pitch_keycenter=69 lokey=0 hikey=127\n"));
            engine.setSlotGainDb (0, sp, ss + 1, -6.0f);
            CHECK (engine.replaceSlotPlugin (0, sp, ss + 1, SamplerPluginFormat::describe (plainFile)).isEmpty());
            settle();
            {
                const auto& now = engine.getSetup().inputs[0].programs[(size_t) sp].slots[(size_t) ss + 1];
                CHECK (now.plugin.name == "Plain Tone" && std::abs (now.gainDb + 6.0f) < 0.01f);
                CHECK (engine.isPluginAlive (0, sp, ss + 1));
                bool named = false;
                if (auto* other = engine.getPlugin (0, sp, ss + 1))
                    for (const auto& prm : other->getParameters()) named = named || prm.name == "Loudness";
                CHECK (! named);
                CHECK (engine.replaceSlotPlugin (0, sp, ss + 5, desc).isNotEmpty());      // no such row
            }

            /* A Decent Sampler instrument: played as the SFZ it is turned
               into. Its knobs that move the envelope or a volume are its
               controls, where its maker set them; one that is only drawing
               is not offered, and a library packed as .dslibrary is unpacked. */
            {
                const auto ds = dir.getChildFile ("Decent Tone.dspreset");
                CHECK (ds.replaceWithText (R"(<?xml version="1.0" encoding="UTF-8"?>
<DecentSampler>
  <ui><tab>
    <labeled-knob label="Release" minValue="0" maxValue="10" value="2"><binding type="amp" level="instrument" position="0" parameter="ENV_RELEASE"/></labeled-knob>
    <labeled-knob label="Room Mic" minValue="0" maxValue="1" value="0.5"><binding type="amp" level="tag" identifier="room" parameter="AMP_VOLUME"/></labeled-knob>
    <labeled-knob label="Body" minValue="0" maxValue="1" value="1"><binding type="amp" level="group" position="0" parameter="AMP_VOLUME" translationOutputMin="0.25" translationOutputMax="1"/></labeled-knob>
    <labeled-knob label="Tone" minValue="0" maxValue="1" value="1"><binding type="effect" level="instrument" position="0" parameter="FX_FILTER_FREQUENCY"/></labeled-knob>
  </tab></ui>
  <groups attack="0" release="0.4" volume="-3dB">
    <group tags="close"><sample path="tone.wav" rootNote="69" loNote="0" hiNote="127" loopEnabled="1" loopStart="0" loopEnd="47999"/></group>
    <group tags="room" groupTuning="12"><sample path="tone.wav" rootNote="69" loNote="0" hiNote="127" volume="0.5"/></group>
    <group enabled="false"><sample path="tone.wav" rootNote="69"/></group>
    <group><sample path="tone.wav" rootNote="69" trigger="continuous"/></group>
  </groups>
  <effects><effect type="lowpass" frequency="22000"/></effects>
</DecentSampler>)"));
                String dsErr;
                const auto sfz = DecentSampler::toSfz (ds, dsErr);
                CHECK (dsErr.isEmpty());
                CHECK (sfz.contains ("label_cc102=Release") && sfz.contains ("label_cc103=Room Mic") && sfz.contains ("label_cc104=Body")
                       && ! sfz.contains ("label_cc105"));     // Tone moves an effect: not a control
                // A volume knob multiplies the gain; one that stops short of nothing goes by a curve.
                CHECK (! sfz.contains ("amplitude=0") && sfz.contains ("amplitude_curvecc104=104") && sfz.contains ("<curve>curve_index=104 v000=0.25 v127=1"));
                CHECK (sfz.contains ("ampeg_release=0 ") && sfz.contains ("ampeg_release_oncc102=10"));
                CHECK (sfz.contains ("amplitude_oncc103=100") && sfz.contains ("amplitude_oncc104=100") && sfz.contains ("transpose=12"));
                CHECK (sfz.contains ("loop_mode=loop_continuous loop_start=0 loop_end=47999"));     // "1" is as good as "true"
                int regions = 0;
                for (const auto& l : StringArray::fromLines (sfz)) regions += l.startsWith ("sample=") ? 1 : 0;
                CHECK (regions == 2);       // not the group switched off, nor the background sound
                std::printf ("     a Decent Sampler instrument: %d regions\n", regions);

                const int dsAt = (int) engine.getSetup().inputs[0].programs[(size_t) sp].slots.size();
                CHECK (engine.addSlot (0, sp, SamplerPluginFormat::describe (ds), samplerErr));
                settle();
                CHECK (engine.isPluginAlive (0, sp, dsAt));
                if (auto* p = engine.getPlugin (0, sp, dsAt); p != nullptr && p->isAlive())
                {
                    int release = -1, room = -1;
                    for (const auto& prm : p->getParameters())
                    {
                        if (prm.name == "Release") release = prm.index;
                        if (prm.name == "Room Mic") room = prm.index;
                    }
                    CHECK (release >= 0 && room >= 0);
                    float v = -1.0f;
                    CHECK (p->fetchParameterValue (release, v) && std::abs (v - 0.2f) < 0.01f);     // 2 of 10 seconds
                    CHECK (p->fetchParameterValue (room, v) && std::abs (v - 0.5f) < 0.01f);
                    for (int i = 0; i < dsAt; ++i) engine.setSlotEnabled (0, sp, i, false);
                    levels (8);
                    const float heard = played();
                    std::printf ("     played: %.3f\n", heard);
                    CHECK (heard > 0.01f);
                    for (int i = 0; i < dsAt; ++i) engine.setSlotEnabled (0, sp, i, true);
                }

                /* AIFF samples play (sfizz's reader read every AIFF as 0 Hz,
                   so silent, until built without strict aliasing). */
                {
                    const auto aif = dir.getChildFile ("tone.aif");
                    {
                        AiffAudioFormat format;
                        std::unique_ptr<OutputStream> os (aif.createOutputStream().release());
                        std::unique_ptr<AudioFormatWriter> w (format.createWriterFor (os.get(), 48000.0, 1, 16, {}, 0));
                        CHECK (w != nullptr);
                        os.release();
                        AudioBuffer<float> b (1, 24000);
                        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.6f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 48000.0));
                        CHECK (w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()));
                    }
                    const auto aifSfz = dir.getChildFile ("Aiff Tone.sfz");
                    CHECK (aifSfz.replaceWithText ("<region> sample=tone.aif pitch_keycenter=69\n"));
                    String aifErr;
                    auto synth = SfzSynth::create (48000.0, 512, aifSfz, aifErr);
                    CHECK (synth != nullptr);
                    float peak = 0.0f;
                    if (synth != nullptr)
                    {
                        AudioBuffer<float> out (2, 512);
                        out.clear();
                        MidiBuffer on;
                        on.addEvent (MidiMessage::noteOn (1, 69, (uint8) 110), 0);
                        synth->renderAdding (on, out.getWritePointer (0), out.getWritePointer (1), 512);
                        for (int i = 0; i < 8; ++i)
                        {
                            peak = jmax (peak, out.getMagnitude (0, 512));
                            out.clear();
                            synth->renderAdding ({}, out.getWritePointer (0), out.getWritePointer (1), 512);
                        }
                    }
                    std::printf ("     an AIFF sample: %.3f\n", peak);
                    CHECK (peak > 0.01f);
                }

                const auto settingsDir = dir.getChildFile ("settings");
                CHECK (settingsDir.createDirectory());
                const auto lib = dir.getChildFile ("DS Library");
                CHECK (lib.getChildFile ("Felt Keys").createDirectory());
                CHECK (dir.getChildFile ("tone.wav").copyFileTo (lib.getChildFile ("Felt Keys/tone.wav")));
                CHECK (ds.copyFileTo (lib.getChildFile ("Felt Keys/Felt Piano.dspreset")));
                CHECK (lib.getChildFile ("Felt Keys/Felt Piano.sfz").replaceWithText ("<region> sample=tone.wav\n"));     // the same, as SFZ
                CHECK (lib.getChildFile ("Felt Keys/Drawing.dspreset").replaceWithText ("<DecentSampler><ui/><groups/></DecentSampler>"));
                {
                    // Packed: a .dslibrary is a zip of the library's folder.
                    ZipFile::Builder zip;
                    zip.addFile (dir.getChildFile ("tone.wav"), 0, "Packed Bells/tone.wav");
                    zip.addFile (ds, 0, "Packed Bells/Tubular Bells.dspreset");
                    FileOutputStream os (lib.getChildFile ("Packed Bells.dslibrary"));
                    CHECK (os.openedOk() && zip.writeToStream (os, nullptr));
                }
                CHECK (DecentSampler::unpackLibraries (lib).size() == 1);
                CHECK (DecentSampler::unpackLibraries (lib).isEmpty());          // once
                CHECK (SfzSynth::addLibrary (settingsDir, lib));
                StringArray found;
                for (const auto& i : SfzSynth::installedInstruments (settingsDir))
                    if (i.file.isAChildOf (lib)) found.add (i.file.getFileName());
                std::printf ("     a Decent Sampler library: %s\n", found.joinIntoString (", ").toRawUTF8());
                CHECK (found.size() == 2 && found.contains ("Felt Piano.sfz") && found.contains ("Tubular Bells.dspreset"));
                SfzSynth::removeLibrary (settingsDir, lib);

                // As downloaded: a .zip of one folder, unpacked beside itself as that folder, once.
                {
                    const auto zipFile = dir.getChildFile ("Violin_Library-1.1.zip");
                    {
                        ZipFile::Builder zip;
                        zip.addFile (dir.getChildFile ("tone.wav"), 0, "Violin [Decent Sampler]/Violin.dsbundle/Samples/tone.wav");
                        zip.addFile (ds, 0, "Violin [Decent Sampler]/Violin.dsbundle/Violin.dspreset");
                        FileOutputStream os (zipFile);
                        CHECK (os.openedOk() && zip.writeToStream (os, nullptr));
                    }
                    String zipErr;
                    const auto unpacked = SfzSynth::unpackDownload (zipFile, zipErr);
                    CHECK (unpacked == dir.getChildFile ("Violin [Decent Sampler]") && unpacked.isDirectory());
                    CHECK (unpacked.getChildFile ("Violin.dsbundle/Violin.dspreset").existsAsFile());
                    CHECK (SfzSynth::unpackDownload (zipFile, zipErr) == unpacked);
                    // A .zip whose files would land outside its own folder is refused, and no folder above it is taken for a library.
                    {
                        const auto climbing = dir.getChildFile ("Climbing.zip");
                        {
                            ZipFile::Builder zip;
                            zip.addFile (ds, 0, "../Climbed/Violin.dspreset");
                            FileOutputStream os (climbing);
                            CHECK (os.openedOk() && zip.writeToStream (os, nullptr));
                        }
                        String climbErr;
                        CHECK (SfzSynth::unpackDownload (climbing, climbErr) == File() && climbErr.contains ("outside"));
                        CHECK (! dir.getParentDirectory().getChildFile ("Climbed").exists());
                    }
                    CHECK (dir.getChildFile ("notazip.zip").replaceWithText ("partial download"));
                    CHECK (SfzSynth::unpackDownload (dir.getChildFile ("notazip.zip"), zipErr) == File() && zipErr.contains ("finished downloading"));
                }
            }

            /* A ready sound: a program in a file of its own, opened into
               another program. Its sampled instrument travels with it (written
               relative to the file, so the pack can move); an effect missing
               here takes its first stand-in that is here, one with none is left
               out with its mappings, and the mappings after it still point
               at the same effect. */
            {
                const auto settingsDir = dir.getChildFile ("settings");
                const auto pack = dir.getChildFile ("Sound Pack"), moved = dir.getChildFile ("Moved Pack");
                pack.deleteRecursively();
                moved.deleteRecursively();
                CHECK (pack.getChildFile ("Felt").createDirectory());
                const auto inst = pack.getChildFile ("Felt/Felt Piano.sfz");
                CHECK (inst.replaceWithText ("<region> sample=../../tone.wav pitch_keycenter=69 lokey=0 hikey=127 loop_mode=loop_continuous loop_start=0 loop_end=47999\n"));
                ProgramDef p;
                p.name = "Felt Room";
                SlotDef s;
                s.plugin = SamplerPluginFormat::describe (inst);
                s.gainDb = -3.0f;
                p.slots.push_back (s);
                EffectDef gone, wanted;
                gone.plugin.name = "Missing Delay";   gone.plugin.pluginFormatName = "LV2";   gone.plugin.fileOrIdentifier = "urn:nowhere:delay";
                wanted.plugin.name = "Missing Reverb"; wanted.plugin.pluginFormatName = "LV2"; wanted.plugin.fileOrIdentifier = "urn:nowhere:reverb";
                p.effects = { gone, wanted };
                MappingDef onGone, onWanted;
                onGone.slot = -1;   onGone.effect = 0;   onGone.number = 91;
                onWanted.slot = -1; onWanted.effect = 1; onWanted.number = 93;
                p.mappings = { onGone, onWanted };
                const auto file = pack.getChildFile (String ("Felt Room") + SoundFiles::extension);
                String soundErr;
                CHECK (SoundFiles::write (file, p, "Pianos & Keys", "A felt piano in a room", soundErr));
                CHECK (file.loadFileAsString().contains ("file=\\\"Felt/Felt Piano.sfz\\\""));   // relative to the sound
                {
                    // The reverb's stand-in: here, one that is on this computer (the test's instrument stands in for a plugin).
                    auto v = JSON::parse (file.loadFileAsString());
                    EffectDef standIn;
                    standIn.plugin = SamplerPluginFormat::describe (inst);
                    Array<var> alts { standIn.toVar() };
                    v.getProperty ("program", var()).getProperty ("effects", var()).getArray()->getReference (1).getDynamicObject()->setProperty ("orElse", alts);
                    CHECK (file.replaceWithText (JSON::toString (v)));
                }

                // The pack moved: it still finds its instrument.
                CHECK (pack.moveFileTo (moved));
                const auto movedFile = moved.getChildFile (file.getFileName());
                CHECK (SfzSynth::addLibrary (settingsDir, moved));
                const auto found = SoundFiles::installed (settingsDir, engine.getPluginHost());
                int at = -1;
                for (int i = 0; i < found.size(); ++i) if (found[i].file == movedFile) at = i;
                CHECK (at >= 0 && found[at].name == "Felt Room" && found[at].kind == "Pianos & Keys" && found[at].needs.isEmpty()
                       && found[at].library == "Moved Pack");
                CHECK (at >= 0 && found[at].engine == "sampled" && found[at].title() == "Felt Room (sampled)");

                /* A sound whose file says "first" heads its kind, whatever its name; the rest stay by name.
                   The packs on this computer may have leaders of their own, which stand beside it. */
                {
                    auto v = JSON::parse (movedFile.loadFileAsString());
                    v.getDynamicObject()->setProperty ("name", "Zed Room");
                    v.getDynamicObject()->setProperty ("first", true);
                    const auto leader = moved.getChildFile (String ("Zed Room") + SoundFiles::extension);
                    CHECK (leader.replaceWithText (JSON::toString (v)));
                    const auto now = SoundFiles::installed (settingsDir, engine.getPluginHost());
                    int zed = -1, felt = -1, firstOther = -1;
                    for (int i = 0; i < now.size(); ++i)
                    {
                        if (now[i].kind == "Pianos & Keys" && ! now[i].first && firstOther < 0) firstOther = i;
                        if (now[i].file == leader) zed = i;
                        if (now[i].file == movedFile) felt = i;
                    }
                    CHECK (zed >= 0 && now[zed].first && zed < firstOther && felt >= firstOther && ! now[felt].first);
                    leader.deleteFile();
                }

                // A pack's small update: the zip unchanged, only the update's sum to catch up with.
                {
                    using namespace SoundsPacks;
                    const auto pack19 = packs().front();
                    const String z (String::repeatedString ("a", 64)), u1 (String::repeatedString ("b", 64)), u2 (String::repeatedString ("c", 64));
                    const auto sums = parseSums (z + "  " + pack19.zip() + "\n" + u2 + "  " + pack19.update() + "\n");
                    CHECK (sums.size() == 2);
                    bool small = false;
                    CHECK (compare (pack19, z, u2, sums, &small) == State::current && ! small);
                    CHECK (compare (pack19, z, u1, sums, &small) == State::outOfDate && small);
                    CHECK (compare (pack19, z, {}, sums, &small) == State::outOfDate && small);
                    CHECK (compare (pack19, u1, u2, sums, &small) == State::outOfDate && ! small);       // another zip: the whole pack
                    CHECK (compare (pack19, z, u1, parseSums (z + "  " + pack19.zip()), &small) == State::current);   // no update in the release
                    CHECK (compare (pack19, z, {}, {}, &small) == State::unknown);
                }

                /* Hundreds of ready sounds (the free-plugins pack brings ~780): the
                   Add menu scans on every open, so a scan after the first reads
                   only what changed. A real pack sound when there is one (115 KB,
                   mostly plugin state), else this test's. */
                {
                    const auto many = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-many-sounds");
                    many.deleteRecursively();
                    many.createDirectory();
                    auto source = File::getSpecialLocation (File::userHomeDirectory)
                                      .getChildFile (".local/share/stagerig/StageRig Plugins/Sounds/Clavinet.stagerig-sound");
                    if (! source.existsAsFile()) source = movedFile;
                    for (int n = 0; n < 782; ++n) source.copyFileTo (many.getChildFile ("Sound " + String (n) + SoundFiles::extension));
                    CHECK (SfzSynth::addLibrary (settingsDir, many));
                    auto t0 = Time::getMillisecondCounterHiRes();
                    const auto first = SoundFiles::installed (settingsDir, engine.getPluginHost());
                    auto t1 = Time::getMillisecondCounterHiRes();
                    const auto again = SoundFiles::installed (settingsDir, engine.getPluginHost());
                    auto t2 = Time::getMillisecondCounterHiRes();
                    int inMany = 0;
                    for (const auto& f : again) if (f.file.isAChildOf (many)) ++inMany;
                    std::printf ("     782 ready sounds of %lld bytes: first scan %.0f ms, again %.0f ms\n",
                                 (long long) source.getSize(), t1 - t0, t2 - t1);
                    CHECK (inMany == 782 && first.size() == again.size());
                    CHECK (t2 - t1 < 300.0);
                    SfzSynth::removeLibrary (settingsDir, many);
                    many.deleteRecursively();
                }

                ProgramDef opened;
                StringArray left;
                CHECK (SoundFiles::read (movedFile, settingsDir, engine.getPluginHost(), opened, left, soundErr));
                std::printf ("     a ready sound: %d effect(s), left out: %s\n", (int) opened.effects.size(), left.joinIntoString ("; ").toRawUTF8());
                CHECK (opened.name == "Felt Room" && opened.slots.size() == 1 && std::abs (opened.slots[0].gainDb + 3.0f) < 0.001f);
                CHECK (File (opened.slots[0].plugin.fileOrIdentifier) == moved.getChildFile ("Felt/Felt Piano.sfz"));
                CHECK (opened.effects.size() == 1 && opened.effects[0].plugin.name == "Felt Piano");        // the stand-in
                CHECK (left.size() == 1 && left[0].startsWith ("Missing Delay"));
                CHECK (opened.mappings.size() == 1 && opened.mappings[0].number == 93 && opened.mappings[0].effect == 0);

                /* An instrument the sound names that is not here, when the same
                   library is, under another name (a word they share): it stands
                   in, and the sound says so. Nothing in common: not here, and said so. */
                {
                    SlotDef want;
                    want.plugin.name = "MovedFeltPianoV2";
                    want.plugin.pluginFormatName = SamplerPluginFormat::getFormatName();
                    want.plugin.fileOrIdentifier = "/nowhere/MovedFeltPianoV2.sfz";
                    ProgramDef q;
                    q.name = "Stand In";
                    q.slots.push_back (want);
                    const auto qFile = moved.getChildFile (String ("Stand In") + SoundFiles::extension);
                    CHECK (SoundFiles::write (qFile, q, "Pianos & Keys", "", soundErr));
                    ProgramDef got;
                    StringArray left2, standIns;
                    CHECK (SoundFiles::read (qFile, settingsDir, engine.getPluginHost(), got, left2, soundErr, nullptr, &standIns));
                    CHECK (left2.isEmpty() && standIns.size() == 1 && standIns[0] == "Felt Piano (Felt, Moved Pack) plays in place of MovedFeltPianoV2");
                    CHECK (got.slots.size() == 1 && File (got.slots[0].plugin.fileOrIdentifier) == moved.getChildFile ("Felt/Felt Piano.sfz"));
                    want.plugin.name = "Bosendorfer290";
                    q.slots[0] = want;
                    left2.clear();
                    standIns.clear();
                    CHECK (SoundFiles::write (qFile, q, "Pianos & Keys", "", soundErr));
                    CHECK (SoundFiles::read (qFile, settingsDir, engine.getPluginHost(), got, left2, soundErr, nullptr, &standIns));
                    CHECK (left2.size() == 1 && left2[0].startsWith ("Bosendorfer290") && standIns.isEmpty());

                    // Chosen once, for this name: the next sound that names it opens with that, and says so
                    SoundFiles::rememberStandIn (settingsDir, want.plugin, SamplerPluginFormat::describe (moved.getChildFile ("Felt/Felt Piano.sfz")));
                    left2.clear(); standIns.clear();
                    CHECK (SoundFiles::read (qFile, settingsDir, engine.getPluginHost(), got, left2, soundErr, nullptr, &standIns));
                    CHECK (left2.isEmpty() && standIns.size() == 1 && standIns[0] == "Felt Piano plays in place of Bosendorfer290, as you chose"
                           && File (got.slots[0].plugin.fileOrIdentifier) == moved.getChildFile ("Felt/Felt Piano.sfz"));
                    PluginDescription back;
                    CHECK (SoundFiles::rememberedStandIn (settingsDir, want.plugin, back) && back.name == "Felt Piano");
                    SoundFiles::standInsFile (settingsDir).deleteFile();

                    /* As the sounds package lays it out: the library a folder down inside a
                       pack, under a shared folder (the Instruments folder beside the settings
                       is one). The wanted name's telling word is in that inner folder's name. */
                    const auto pianos = settingsDir.getChildFile ("Instruments/StageRig Pianos/Accurate-Salamander Grand Piano");
                    pianos.createDirectory();
                    for (const auto* n : { "Grand Piano", "Bright Grand Piano", "Grand Piano - Lite" })
                        pianos.getChildFile (String (n) + ".sfz").replaceWithText ("<region> sample=*sine\n");
                    settingsDir.getChildFile ("Instruments/StageRig Pianos/Upright/Upright Piano.sfz").create();
                    settingsDir.getChildFile ("Instruments/StageRig Pianos/Upright/Upright Piano.sfz").replaceWithText ("<region> sample=*sine\n");
                    String standIn;
                    /* The real StageRig Pianos may be installed on this computer too, under
                       ~/.local/share/sounds/sfz, ahead of the test's copy: either is right. */
                    const bool realPack = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/sounds/sfz/StageRig Pianos").isDirectory()
                                          || File ("/usr/share/stagerig/instruments/StageRig Pianos").isDirectory();
                    auto isGrand = [&] (const File& f) { return realPack ? f.getFileName() == "Grand Piano.sfz" : f == pianos.getChildFile ("Grand Piano.sfz"); };
                    CHECK (isGrand (SfzSynth::find (settingsDir, "SalamanderGrandPianoV3", "SalamanderGrandPianoV3.sfz", &standIn)));
                    CHECK (realPack ? standIn.startsWith ("Grand Piano (") : standIn == "Grand Piano (Accurate-Salamander Grand Piano, StageRig Pianos)");
                    // No telling word, but the same kind and two words of the name: still a stand-in
                    // (the real pack has a Yamaha grand of its own, which is the better answer there)
                    const auto forYamaha = SfzSynth::find (settingsDir, "YamahaGrandPiano", "x.sfz", &standIn);
                    CHECK (realPack ? forYamaha.getFileName().contains ("Grand Piano") : isGrand (forYamaha));
                    // One shared word is too little to choose by: nothing, and the player is asked
                    CHECK (SfzSynth::find (settingsDir, "Bosendorfer Piano", "x.sfz", &standIn) == File());
                    CHECK (SfzSynth::find (settingsDir, "Flugelhorn", "x.sfz", &standIn) == File());
                    // A telling word in another kind of instrument is not a stand-in: a French horn is no French harpsichord
                    settingsDir.getChildFile ("Instruments/Old Keys/Harpsichord, French.sfz").create();
                    settingsDir.getChildFile ("Instruments/Old Keys/Harpsichord, French.sfz").replaceWithText ("<region> sample=*sine\n");
                    // (StageRig Orchestra, when installed here, has a real French Horn: that one is fine)
                    CHECK (! SfzSynth::find (settingsDir, "French Horn", "x.sfz", &standIn).getFileName().containsIgnoreCase ("Harpsichord"));
                    settingsDir.getChildFile ("Instruments").deleteRecursively();
                }

                // Opened into a program, it plays; saved back out of it, it is the same program.
                opened.effects.clear();
                opened.mappings.clear();
                const int rp = 43;
                engine.selectProgram (0, rp);
                settle();
                engine.replaceProgram (0, rp, opened);
                settle();
                CHECK (engine.getSetup().inputs[0].programs[(size_t) rp].name == "Felt Room");
                CHECK (engine.isPluginAlive (0, rp, 0));
                const float sound = played();
                std::printf ("     the ready sound played: %.3f\n", sound);
                CHECK (sound > 0.01f);
                const auto again = engine.captureProgram (0, rp);
                CHECK (again.slots.size() == 1 && again.slots[0].plugin.fileOrIdentifier == opened.slots[0].plugin.fileOrIdentifier);
                SfzSynth::removeLibrary (settingsDir, moved);
                engine.clearProgram (0, rp);
            }

            engine.selectProgram (0, programBefore);
            settle();
        }

        /* The part to Upper's sounds instead -- an instrument that hands the
           notes to that keyboard's program -- and the GM player stops
           hearing it: one instrument per part, as the editor assigns them. */
        CHECK (engine.addInputSlot (track, trackProg, 0));
        engine.assignPart (track, trackProg, 1, 1);
        CHECK (! trackProgram().slots[0].hears (1) && trackProgram().slots[1].hears (1) && trackProgram().slots[1].isInput()
               && trackProgram().slots[1].targetInputName == "Upper" && trackProgram().slots[1].displayName() == "Upper's sounds");
        CHECK (engine.partInstrument (track, trackProg, 1) == 1 && engine.partInstrument (track, trackProg, 2) == 0);
        engine.startTrack();
        const float viaKeys = levels (24)[0];
        std::printf ("     channel 1 to Upper's sounds: %.3f\n", viaKeys);
        CHECK (viaKeys > 0.01f);
        CHECK (engine.getSetup().inputs[0].currentProgram == programBefore);    // its program change was dropped on the way
        engine.stopTrack();                                              // with the note still held
        levels (4); pump (50);
        levels (120);                                                    // the synth's release
        const float afterStop = levels (8)[0];
        std::printf ("     after stopping with a note held: %.5f\n", afterStop);
        CHECK (afterStop < 1e-3f);

        /* The part on one of Upper's programs by name -- program 6, "Pad",
           which Upper itself is not on. It is loaded for the part and plays
           beside Upper's own program; Upper's keys still play that one. */
        {
            engine.clearProgram (0, 6);
            engine.setProgramName (0, 6, "Pad");
            CHECK (engine.addSlot (0, 6, synth, err));
            CHECK (! engine.isProgramLoaded (0, 6));
            CHECK (engine.addInputSlot (track, trackProg, 0, 6));
            const int padSlot = (int) trackProgram().slots.size() - 1;
            CHECK (trackProgram().slots[(size_t) padSlot].targetProgram == 6 && trackProgram().slots[(size_t) padSlot].displayName() == "Upper: Pad");
            engine.assignPart (track, trackProg, 1, padSlot);
            CHECK (engine.isProgramLoaded (0, 6));                      // named by a current program: kept loaded
            settle();
            CHECK (engine.isPluginAlive (0, 6, 0));
            CHECK (engine.getSetup().inputs[0].currentProgram == programBefore);
            engine.startTrack();
            const float viaPad = levels (24)[0];
            std::printf ("     channel 1 to Upper: Pad (Upper on another program): %.3f\n", viaPad);
            CHECK (viaPad > 0.01f);
            CHECK (engine.getSetup().inputs[0].currentProgram == programBefore);
            engine.stopTrack();
            levels (4); pump (50); levels (120);
            const float padQuiet = levels (8)[0];
            std::printf ("     after stopping: %.5f\n", padQuiet);
            CHECK (padQuiet < 1e-3f);
            // Renamed, the part follows; housekeeping leaves the program loaded while a part plays it.
            engine.setProgramName (0, 6, "Big pad");
            CHECK (trackProgram().slots[(size_t) padSlot].displayName() == "Upper: Big pad");
            pump (900);
            CHECK (engine.isProgramLoaded (0, 6));
            // Nothing names it any more: it is let go like any idle program.
            engine.removeSlot (track, trackProg, padSlot);
            pump (900);
            CHECK (! engine.isProgramLoaded (0, 6));
        }

        // Nothing plays the part: silence.
        engine.assignPart (track, trackProg, 1, -1);
        CHECK (engine.partInstrument (track, trackProg, 1) < 0);
        const float nobody = playAndStop (24);
        std::printf ("     no instrument on channel 1: %.5f\n", nobody);
        CHECK (nobody < 1e-3f);

        if (gmAvailable)
        {
            // Back on the GM player, with its mixer: volume 0 or mute silences the part; an instrument of our choosing still sounds.
            engine.assignPart (track, trackProg, 1, 0);
            auto quietWith = [&] (SlotDef::GmChannel c) { engine.setGmChannel (track, trackProg, 0, 1, c); return playAndStop (24); };
            SlotDef::GmChannel atZeroC; atZeroC.volume = 0;
            SlotDef::GmChannel mutedC; mutedC.muted = true;
            SlotDef::GmChannel stringsC; stringsC.program = 48;          // String Ensemble 1, over the file's
            const float atZero = quietWith (atZeroC), muted = quietWith (mutedC), strings = quietWith (stringsC), asFile = quietWith ({});
            std::printf ("     GM mixer: volume 0 %.4f, muted %.4f, strings %.3f, as the file has it %.3f\n", atZero, muted, strings, asFile);
            CHECK (atZero < 3e-3f && muted < 3e-3f && strings > 0.005f && asFile > 0.01f);
            engine.setGmChannel (track, trackProg, 0, 1, stringsC);

            // Saved and read back: the track input, the song's program there, the GM mixer and the keyboard instrument.
            TemporaryFile gf (".stagerig.json");
            CHECK (engine.captureSetup().saveToFile (gf.getFile()).wasOk());
            Setup gback;
            CHECK (Setup::loadFromFile (gf.getFile(), gback).wasOk());
            CHECK (gback.trackInput() == track && gback.songs[(size_t) midiSong].programFor (track) == trackProg);
            const auto& tp = gback.inputs[(size_t) track].programs[(size_t) trackProg];
            CHECK (tp.slots.size() == 2 && tp.slots[0].isGm() && tp.slots[0].gmChannels[0].program == 48 && tp.slots[0].hears (1)
                   && tp.slots[1].isInput() && tp.slots[1].targetInput == 0 && ! tp.slots[1].hears (1) && tp.slots[1].listensToText() == "No channel");
            CHECK (gback.songs[(size_t) midiSong].stems[0].isMidi() && ! gback.songs[(size_t) midiSong].stems[0].hasLegacyRoutes);

            // The editor's file round trip: a note added and saved, the first version kept, the tempo and program change intact.
            {
                const auto f = folder.getChildFile ("part.mid");
                MidiDoc doc;
                String err;
                CHECK (doc.load (f, err));
                CHECK (doc.notes.size() == 1 && doc.notes[0].key == 60 && doc.firstProgram (1) == 5);
                const int before = (int) doc.notes.size();
                MidiDoc::Note n; n.channel = 1; n.key = 67; n.velocity = 90; n.start = 960; n.end = 1920; n.track = doc.trackFor (1);
                doc.notes.push_back (n);
                doc.notes[0].velocity = 55;
                CHECK (doc.save (f, err));
                CHECK (f.getSiblingFile ("part.orig.mid").existsAsFile());
                MidiDoc back;
                CHECK (back.load (f, err));
                bool found = false;
                for (auto& x : back.notes) if (x.key == 67 && x.start == 960 && x.end == 1920 && x.velocity == 90) found = true;
                CHECK ((int) back.notes.size() == before + 1 && found && back.firstProgram (1) == 5);
                CHECK (std::abs (back.tickToSeconds (960) - 0.5) < 1e-6);          // 120 bpm: a quarter is half a second
                engine.reloadTrack (midiSong);
                CHECK (waitReady());
                std::printf ("     edited MIDI file: %d notes, length %.2f s\n", (int) back.notes.size(), engine.getTrackLength());
            }
        }

        // --- one keyboard layering the other, both ways: a layer, never an echo -------------------
        {
            engine.selectProgram (0, 0); settle();                      // Upper on its synth
            engine.clearProgram (1, 7);
            engine.selectProgram (1, 7); settle();
            CHECK (engine.addInputSlot (1, 7, 0));                      // Lower's program plays Upper's sounds
            CHECK (engine.addInputSlot (0, 0, 1));                      // and Upper's plays Lower's: a cycle
            const int upperSlots = (int) engine.getSetup().inputs[0].programs[0].slots.size();
            CHECK (engine.isPluginAlive (1, 7, 0) && engine.getSetup().inputs[1].programs[7].slots[0].displayName() == "Upper's sounds");
            engine.injectMidi (1, MidiMessage::noteOn (2, 64, (uint8) 100));   // played on Lower
            const float layered = levels (8)[0];
            std::printf ("     Lower's note through Upper's sounds: %.3f\n", layered);
            CHECK (layered > 0.01f);
            engine.injectMidi (1, MidiMessage::noteOff (2, 64));
            levels (120);
            const float quiet = levels (8)[0];
            std::printf ("     after letting go, with both keyboards layering each other: %.5f\n", quiet);
            CHECK (quiet < 1e-3f);

            /* The channel it arrives on: Upper's own ("Same channel"), so it
               plays as Upper's keys would -- or the one the row names. Upper
               on channel 1, its synth listening to channel 3 only. */
            {
                const int upperChannel = engine.getSetup().inputs[0].channel;
                const int synthListens = engine.getSetup().inputs[0].programs[0].slots[0].listensTo;
                engine.setInputChannel (0, 1);
                engine.setSlotListensTo (0, 0, 0, 1 << 2);
                auto lowerPlays = [&]
                {
                    engine.injectMidi (1, MidiMessage::noteOn (2, 64, (uint8) 100));
                    const float l = levels (8)[0];
                    engine.injectMidi (1, MidiMessage::noteOff (2, 64));
                    levels (120);
                    return l;
                };
                const float onUppers = lowerPlays();
                engine.setSlotOutChannel (1, 7, 0, 3);
                const float onThree = lowerPlays();
                std::printf ("     Lower to Upper's sounds, Upper's synth on channel 3: same channel %.5f, channel 3 named %.3f\n", onUppers, onThree);
                CHECK (onUppers < 1e-3f && onThree > 0.01f);
                engine.setSlotListensTo (0, 0, 0, synthListens);
                engine.setInputChannel (0, upperChannel);
            }

            /* Lower changes sound while Upper's player holds a note of their
               own: what Lower's old sound lets go of on Upper's is its own
               notes -- not every note on every channel, which cut the other
               player off. */
            {
                engine.setHoldAcrossChange (false);
                engine.clearProgram (1, 9);
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));    // Upper's own key, on Upper's own sound
                levels (8);
                engine.selectProgram (1, 9); settle();                              // Lower goes to another sound
                const float still = levels (24)[0];
                std::printf ("     Upper's held note after Lower changed sound: %.3f\n", still);
                CHECK (still > 0.01f);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                levels (160);
                engine.selectProgram (1, 7); settle();
                engine.setHoldAcrossChange (true);
            }

            /* Hold across a change: Lower holds a note on Upper's sound of
               the moment, Upper changes sound (the old one is kept for the
               held note), Lower lets go. The release is addressed to Upper's
               current sound, which is the new one now -- the old one must
               hear it too, or it holds the note until Panic. */
            {
                engine.injectMidi (1, MidiMessage::noteOn (2, 64, (uint8) 100));
                levels (8);
                engine.selectProgram (0, 1); settle();                              // Upper to an empty sound
                const float heldOver = levels (24)[0];
                engine.injectMidi (1, MidiMessage::noteOff (2, 64));
                levels (160);
                const float letGo = levels (8)[0];
                std::printf ("     Lower's note on Upper's sound across Upper's change: held %.3f, after letting go %.5f\n", heldOver, letGo);
                CHECK (heldOver > 0.01f && letGo < 1e-3f);
                engine.selectProgram (0, 0); settle();
                levels (8);
            }

            engine.removeSlot (0, 0, upperSlots - 1);
            engine.clearProgram (1, 7);
        }

        // --- shared instruments: one plugin, played from many sounds, each on a channel ---------
        {
            for (int p : { 20, 21, 22 }) engine.clearProgram (0, p);
            const int k = engine.addSharedInstrument (0, 20, synth);
            CHECK (k == 0 && engine.getSetup().shared.size() == 1 && engine.getSetup().shared[0].name == synth.name);
            CHECK (engine.addSharedSlot (0, 21, k, 2));
            settle();
            const auto& rows20 = engine.getSetup().inputs[0].programs[20].slots;
            const auto& rows21 = engine.getSetup().inputs[0].programs[21].slots;
            CHECK (rows20.size() == 1 && rows20[0].isShared() && rows20[0].outChannel == 1);
            CHECK (rows21.size() == 1 && rows21[0].displayName() == synth.name + " (shared), channel 2");
            CHECK (engine.getSetup().sharedUses (k) == 2);
            CHECK (engine.isPluginAlive (0, 20, 0) && engine.isPluginAlive (0, 21, 0));   // a row is as alive as its shared instrument
            CHECK (engine.isPluginAlive (Engine::sharedAddress, k, 0));
            CHECK (engine.getPluginLoadError (0, 21, 0).isEmpty());

            auto playOn = [&] (int program)
            {
                engine.selectProgram (0, program);
                pump (30);
                const bool nothingLoads = ! engine.hasPendingLoads();
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 100));
                const float on = levels (8)[0];
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                levels (120);
                const float off = levels (8)[0];
                std::printf ("     shared, sound %d: %.3f, after: %.5f%s\n", program, on, off, nothingLoads ? "" : " (something loaded)");
                return std::array<float, 2> { nothingLoads ? on : -1.0f, off };
            };
            const auto a20 = playOn (20), a21 = playOn (21), b20 = playOn (20);
            CHECK (a20[0] > 0.01f && a21[0] > 0.01f && b20[0] > 0.01f);      // both play it, and switching loads nothing
            CHECK (a20[1] < 1e-3f && a21[1] < 1e-3f && b20[1] < 1e-3f);

            // Switched off with a key down, the row lets go of its notes in the shared instrument.
            engine.injectMidi (0, MidiMessage::noteOn (1, 62, (uint8) 100));
            levels (8);
            engine.setSlotEnabled (0, 20, 0, false);
            levels (120);
            const float offWhileHeld = levels (8)[0];
            std::printf ("     shared row switched off with a key held: %.5f\n", offWhileHeld);
            CHECK (offWhileHeld < 1e-3f);
            engine.injectMidi (0, MidiMessage::noteOff (1, 62));
            engine.setSlotEnabled (0, 20, 0, true);
            levels (8);

            // A shared row is never on "the same channel".
            engine.setSlotOutChannel (0, 21, 0, 0);
            CHECK (rows21[0].outChannel == 1);
            engine.setSlotOutChannel (0, 21, 0, 2);

            // Saved and read back.
            {
                TemporaryFile f (".stagerig.json");
                CHECK (engine.captureSetup().saveToFile (f.getFile()).wasOk());
                Setup back;
                CHECK (Setup::loadFromFile (f.getFile(), back).wasOk());
                CHECK (back.loadedFormatVersion == 3 && back.shared.size() == 1 && back.shared[0].slots.size() == 1
                       && back.shared[0].slots[0].plugin.fileOrIdentifier == synth.fileOrIdentifier && ! back.shared[0].slots[0].state.isEmpty());
                const auto& r = back.inputs[0].programs[21].slots;
                CHECK (r.size() == 1 && r[0].isShared() && r[0].sharedIndex == 0 && r[0].outChannel == 2 && r[0].sharedName == synth.name);
            }

            // Kept outside the setup (a file, the library), it is its own plugin again, on its channel.
            const auto own = engine.captureProgram (0, 21);
            CHECK (own.slots.size() == 1 && own.slots[0].isPlugin() && own.slots[0].outChannel == 2
                   && own.slots[0].plugin.fileOrIdentifier == synth.fileOrIdentifier && ! own.slots[0].state.isEmpty());

            // A sound's own plugin shared as it is: running on, nothing reloaded, the row on channel 1.
            CHECK (engine.addSlot (0, 22, synth, err));
            settle();
            engine.selectProgram (0, 22); settle();
            const int k2 = engine.shareSlot (0, 22, 0);
            CHECK (k2 == 1 && engine.getSetup().shared[1].name == synth.name + " (2)");
            CHECK (! engine.hasPendingLoads());
            const auto& rows22 = engine.getSetup().inputs[0].programs[22].slots;
            CHECK (rows22.size() == 1 && rows22[0].isShared() && rows22[0].sharedIndex == 1 && rows22[0].outChannel == 1);
            CHECK (engine.isPluginAlive (0, 22, 0));
            const auto c22 = playOn (22);
            CHECK (c22[0] > 0.01f && c22[1] < 1e-3f);

            // Gone from every sound, the first can go; the second becomes the first, and still plays.
            engine.removeSlot (0, 20, 0);
            engine.removeSlot (0, 21, 0);
            CHECK (engine.getSetup().sharedUses (0) == 0);
            engine.removeSharedInstrument (0);
            CHECK (engine.getSetup().shared.size() == 1 && rows22[0].sharedIndex == 0 && engine.getSetup().sharedUses (0) == 1);
            engine.removeSharedInstrument (0);                           // still played: stays
            CHECK (engine.getSetup().shared.size() == 1);
            CHECK (engine.isPluginAlive (0, 22, 0));
            const auto d22 = playOn (22);
            CHECK (d22[0] > 0.01f && d22[1] < 1e-3f);
            // The desk reaches it: its channel muted, it is silent; down 6 dB, it is at half.
            engine.setInputMuted (0, true);
            const auto muted22 = playOn (22);
            engine.setInputMuted (0, false);
            engine.setInputLevelDb (0, -6.0f);
            const auto half22 = playOn (22);
            engine.setInputLevelDb (0, 0.0f);
            std::printf ("     a shared instrument on the desk: %.3f, channel muted %.4f, at -6 dB %.3f\n", d22[0], muted22[0], half22[0]);
            CHECK (muted22[0] < 1e-4f && half22[0] < d22[0] * 0.75f && half22[0] > d22[0] * 0.3f);
            engine.removeSlot (0, 22, 0);
            engine.removeSharedInstrument (0);
            CHECK (engine.getSetup().shared.empty());
            for (int p : { 20, 21, 22 }) engine.clearProgram (0, p);
            engine.selectProgram (0, 0); settle();
        }

        // Removing an input: every song's programs shift with the inputs that are left.
        {
            const int extra = engine.addInput ("Extra");
            const int shifted = engine.addSong ("Shifted");
            engine.setSongProgram (shifted, 0, 3);
            engine.setSongProgram (shifted, extra, 9);
            CHECK (engine.getSongs()[(size_t) shifted].programFor (extra) == 9);
            engine.removeInput (extra);
            CHECK (engine.getSongs()[(size_t) shifted].programFor (0) == 3 && (int) engine.getSongs()[(size_t) shifted].programs.size() == extra);
            engine.removeSong (shifted);
        }

        // A song with no stems arms nothing.
        const int bare = engine.addSong ("No track");
        engine.selectSong (bare);
        CHECK (! engine.hasTrack());

        // Round trip through the setup file.
        TemporaryFile tf (".stagerig.json");
        CHECK (engine.captureSetup().saveToFile (tf.getFile()).wasOk());
        Setup back;
        CHECK (Setup::loadFromFile (tf.getFile(), back).wasOk());
        CHECK (back.songs[(size_t) song].stems.size() == 1 && back.songs[(size_t) song].stems[0].file == "stem.wav");
        CHECK (back.songs[(size_t) song].countInBeats == 2 && back.songs[(size_t) song].countInOutput == click);
        // The output gone, the song's count-in and its file do not land on whatever took its number: they move to the first.
        engine.removeOutput (click);
        CHECK (engine.getSongs()[(size_t) song].countInOutput == 0);
        for (const auto& st : engine.getSongs()[(size_t) song].stems) CHECK (st.output >= 0 && st.output < (int) engine.getSetup().outputs.size());
    }

    // --- routing: per-slot receive channel, and an external instrument on a MIDI port ----------
    {
        struct Catcher : public MidiInputCallback
        {
            std::mutex m;
            std::vector<MidiMessage> got;
            void handleIncomingMidiMessage (MidiInput*, const MidiMessage& msg) override { std::lock_guard<std::mutex> l (m); got.push_back (msg); }
            std::vector<MidiMessage> take() { std::lock_guard<std::mutex> l (m); auto r = got; got.clear(); return r; }
        } catcher;
        /* ALSA's Midi Through port gives back whatever is sent to it: send to
           its output side, listen on its input side. (A virtual port of our
           own would do, but JUCE does not list a process's own ports.) */
        MidiDeviceInfo port;
        std::unique_ptr<MidiInput> virt;
        for (const auto& d : MidiOutput::getAvailableDevices())
            if (d.name.containsIgnoreCase ("Midi Through")) port = d;
        if (port.identifier.isNotEmpty())
            for (const auto& d : MidiInput::getAvailableDevices())
                if (d.name == port.name) { virt = MidiInput::openDevice (d.identifier, &catcher); break; }
        if (virt == nullptr) port = {};
        else { virt->start(); std::printf ("     looping through %s (%s)\n", port.name.toRawUTF8(), port.identifier.toRawUTF8()); }
        if (port.identifier.isEmpty())
        {
            std::printf ("     skip external-instrument check (no Midi Through port here)\n");
        }
        else
        {
            const int oldChannel = engine.getSetup().inputs[0].channel;
            engine.setInputChannel (0, 0);                                   // Omni: the slot sorts the channels
            engine.clearProgram (0, 90);
            engine.selectProgram (0, 90); settle();
            CHECK (engine.addExternalSlot (0, 90, port));
            CHECK (engine.isPluginAlive (0, 90, 0));
            engine.setSlotPatch (0, 90, 0, 0, 3, 17);                        // playing: sent at once
            auto renderAndWait = [&] { AudioBuffer<float> b (2, kBlock); for (int i = 0; i < 6; ++i) { b.clear(); engine.renderBlockForTesting (b.getArrayOfWritePointers(), 2, kBlock); } Thread::sleep (150); return catcher.take(); };
            auto has = [] (const std::vector<MidiMessage>& v, std::function<bool (const MidiMessage&)> f) { for (auto& m : v) if (f (m)) return true; return false; };

            auto patch = renderAndWait();
            CHECK (has (patch, [] (const MidiMessage& m) { return m.isProgramChange() && m.getProgramChangeNumber() == 17 && m.getChannel() == 1; }));
            CHECK (has (patch, [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 32 && m.getControllerValue() == 3; }));

            engine.injectMidi (0, MidiMessage::noteOn (5, 64, (uint8) 90));   // plays on channel 1, as the slot is set
            auto notes = renderAndWait();
            std::printf ("     external instrument received %d messages\n", (int) notes.size());
            CHECK (has (notes, [] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == 64 && m.getChannel() == 1; }));
            engine.injectMidi (0, MidiMessage::noteOff (5, 64));
            renderAndWait();

            /* Switched off with a key and the pedal down: the device is let
               go at once -- its sound is not ours to fade -- and only what it
               was given. Back on, the key's late release is not sent twice. */
            {
                engine.injectMidi (0, MidiMessage::noteOn (5, 65, (uint8) 90));
                engine.injectMidi (0, MidiMessage::controllerEvent (5, 64, 127));
                renderAndWait();
                engine.setSlotLive (0, 90, 0, false, 0.0f);
                const auto off = renderAndWait();
                int offs = 0;
                for (auto& m : off) if (m.isNoteOff() || m.isAllNotesOff()) ++offs;
                std::printf ("     a device's row switched off mid-note: %d messages\n", (int) off.size());
                CHECK (offs == 1 && has (off, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 65 && m.getChannel() == 1; }));
                CHECK (has (off, [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 64 && m.getControllerValue() == 0 && m.getChannel() == 1; }));
                engine.injectMidi (0, MidiMessage::noteOff (5, 65));
                engine.injectMidi (0, MidiMessage::controllerEvent (5, 64, 0));
                engine.injectMidi (0, MidiMessage::noteOn (5, 67, (uint8) 90));       // nothing new while it is off
                CHECK (renderAndWait().empty());
                engine.injectMidi (0, MidiMessage::noteOff (5, 67));
                engine.setSlotLive (0, 90, 0, true, 0.0f);
                renderAndWait();
            }

            /* A chord effect switched off with a key down: the notes it added
               are let go, not left on the instrument. */
            {
                CHECK (engine.addBuiltInMidiEffect (0, 90, 0, EffectDef::Kind::chord));
                renderAndWait();
                engine.injectMidi (0, MidiMessage::noteOn (5, 60, (uint8) 90));
                const auto on = renderAndWait();
                std::vector<int> struck;
                for (auto& m : on) if (m.isNoteOn()) struck.push_back (m.getNoteNumber());
                CHECK (struck.size() > 1);
                engine.setEffectLive (0, 90, ProgramDef::midiChainOf (0), 0, false);
                const auto off = renderAndWait();
                size_t released = 0;
                for (int n : struck) if (has (off, [n] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == n; })) ++released;
                std::printf ("     a chord effect switched off mid-note: %d notes struck, %d let go\n", (int) struck.size(), (int) released);
                CHECK (released == struck.size());
                engine.injectMidi (0, MidiMessage::noteOff (5, 60));
                renderAndWait();
                engine.removeEffect (0, 90, ProgramDef::midiChainOf (0), 0);
                renderAndWait();
            }

            /* A change of sound with a key down lets go of that key on the
               device, on its channel -- not all-notes-off on all sixteen,
               which silenced whatever else was playing that device. */
            {
                engine.setHoldAcrossChange (false);
                engine.injectMidi (0, MidiMessage::noteOn (5, 72, (uint8) 90));
                renderAndWait();
                engine.selectProgram (0, 1); settle();
                const auto off = renderAndWait();
                int blanket = 0, elsewhere = 0;
                for (auto& m : off) { if (m.isAllNotesOff() || m.isAllSoundOff()) ++blanket; if (m.getChannel() > 1) ++elsewhere; }
                std::printf ("     a change of sound with a key down on a device: %d messages, %d all-notes-off, %d on other channels\n", (int) off.size(), blanket, elsewhere);
                CHECK (has (off, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 72 && m.getChannel() == 1; }));
                CHECK (blanket == 0 && elsewhere == 0);
                engine.injectMidi (0, MidiMessage::noteOff (5, 72));
                engine.selectProgram (0, 90); settle();
                engine.setHoldAcrossChange (true);
                renderAndWait();
            }

            /* The looper, closed with a key and the pedal still down: their
               release came after the press that closed it, so it is not in
               the loop -- each pass must let them go itself, and a stopped
               loop leaves nothing down. */
            {
                engine.setTempoBpm (240.0);                                     // a bar is one second
                const int perBar = (int) std::ceil (engine.getSampleRate() / kBlock);
                auto run = [&] (int blocks) { AudioBuffer<float> b (2, kBlock); for (int i = 0; i < blocks; ++i) { b.clear(); engine.renderBlockForTesting (b.getArrayOfWritePointers(), 2, kBlock); } };
                engine.loopPedal (0); run (1);                                  // record
                run (perBar / 2);
                engine.injectMidi (0, MidiMessage::noteOn (5, 74, (uint8) 90));
                engine.injectMidi (0, MidiMessage::controllerEvent (5, 64, 127));
                run (perBar / 2 - 2);
                engine.loopPedal (0); run (1);                                  // closed: one bar, the key and the pedal still down
                CHECK (engine.getLoopState (0) == Engine::LoopState::playing && engine.getLoopBars (0) == 1);
                engine.injectMidi (0, MidiMessage::noteOff (5, 74));            // the player lets go, after the loop closed
                engine.injectMidi (0, MidiMessage::controllerEvent (5, 64, 0));
                run (4); Thread::sleep (150); catcher.take();
                run (perBar * 2); Thread::sleep (200);                          // two passes, nothing played
                const auto passes = catcher.take();
                int ons = 0, offs = 0, down = 0, up = 0;
                for (auto& m : passes)
                {
                    if (m.isNoteOn() && m.getNoteNumber() == 74) ++ons;
                    if (m.isNoteOff() && m.getNoteNumber() == 74) ++offs;
                    if (m.isController() && m.getControllerNumber() == 64) { if (m.getControllerValue() >= 64) ++down; else ++up; }
                }
                std::printf ("     a loop closed with a key and the pedal down, two passes: %d on, %d off, pedal %d down, %d up\n", ons, offs, down, up);
                CHECK (ons >= 1 && offs >= ons - 1 && offs >= 1 && down >= 1 && up >= down - 1 && up >= 1);
                /* Stopped in the middle of the third pass, its key and pedal
                   down: the stop lets them go. (Counted, not ordered: rendered
                   faster than time, messages of different blocks arrive mixed.) */
                run (perBar / 2 + 10);
                engine.loopStop (0);
                run (4); Thread::sleep (200);
                for (auto& m : catcher.take())
                {
                    if (m.isNoteOn() && m.getNoteNumber() == 74) ++ons;
                    if (m.isNoteOff() && m.getNoteNumber() == 74) ++offs;
                    if (m.isController() && m.getControllerNumber() == 64) { if (m.getControllerValue() >= 64) ++down; else ++up; }
                }
                std::printf ("     ...and stopped mid-pass: %d on, %d off, pedal %d down, %d up\n", ons, offs, down, up);
                CHECK (ons == 3 && offs == ons && down == 3 && up == down);
                run (perBar); Thread::sleep (150);
                CHECK (catcher.take().empty());                                 // stopped: it plays nothing more
                engine.loopClear (0); run (1);
                engine.setTempoBpm (120.0);
                renderAndWait();
            }

            // Listens to channel 2 only.
            engine.setSlotListensTo (0, 90, 0, 1 << 1);
            engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 90));
            CHECK (! has (renderAndWait(), [] (const MidiMessage& m) { return m.isNoteOn(); }));
            engine.injectMidi (0, MidiMessage::noteOn (2, 62, (uint8) 90));
            CHECK (has (renderAndWait(), [] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == 62; }));

            // PANIC reaches the hardware too.
            engine.panic();
            CHECK (has (renderAndWait(), [] (const MidiMessage& m) { return m.isAllNotesOff() || (m.isController() && m.getControllerNumber() == 123); }));

            // Its sound back through an interface input joins the program's mix.
            engine.setSlotReturn (0, 90, 0, 0, -1);
            AudioBuffer<float> tone (1, kBlock), outBuf (2, kBlock);
            for (int i = 0; i < kBlock; ++i) tone.setSample (0, i, 0.4f * (float) std::sin (MathConstants<double>::twoPi * 330.0 * i / 48000.0));
            float back = 0.0f;
            for (int i = 0; i < 4; ++i)
            {
                outBuf.clear();
                engine.renderBlockForTesting (tone.getArrayOfReadPointers(), 1, outBuf.getArrayOfWritePointers(), 2, kBlock);
                back = jmax (back, outBuf.getMagnitude (0, 0, kBlock));
            }
            std::printf ("     audio return in the mix: %.3f (input peak 0.4)\n", back);
            CHECK (std::abs (back - 0.4f) < 0.05f);

            // Saved and read back.
            TemporaryFile ef (".stagerig.json");
            CHECK (engine.captureSetup().saveToFile (ef.getFile()).wasOk());
            Setup back2;
            CHECK (Setup::loadFromFile (ef.getFile(), back2).wasOk());
            const auto& sd = back2.inputs[0].programs[90].slots[0];
            CHECK (sd.isExternal() && sd.midiOutIdentifier == port.identifier && sd.patch == 17 && sd.bankLsb == 3
                   && sd.hears (2) && ! sd.hears (1) && sd.listensToText() == "Channel 2" && sd.returnLeft == 0 && sd.returnRight == -1);

            engine.clearProgram (0, 90);

            // --- a sound's MIDI messages: as it is chosen, after its patch, and as it is left ---
            {
                engine.clearProgram (0, 92);
                engine.clearProgram (0, 93);
                CHECK (engine.addExternalSlot (0, 92, port));
                engine.setSlotPatch (0, 92, 0, 5, -1, 20);                   // the instrument's own patch recall
                SoundMessage vol; vol.slot = 0; vol.data1 = 7; vol.data2 = 99;
                SoundMessage off; off.whenLeft = true; off.portIdentifier = port.identifier; off.portName = port.name; off.channel = 6; off.data1 = 80; off.data2 = 0;
                engine.setSoundMessages (0, 92, { vol, off });              // the sound's actions, kept as given
                const auto& d92 = engine.getSetup().inputs[0].programs[92];
                CHECK (d92.slots[0].bankMsb == 5 && d92.slots[0].patch == 20 && d92.messages.size() == 2);
                const auto shown = engine.soundMessages (0, 92);
                CHECK (shown.size() == 2 && shown[0].data1 == 7 && shown[1].whenLeft);
                SoundMessage pedal; pedal.portIdentifier = port.identifier; pedal.portName = port.name; pedal.channel = 6; pedal.data1 = 81; pedal.data2 = 127;
                engine.setSoundMessages (0, 93, { pedal });                   // a sound with nothing but a message
                renderAndWait();

                engine.selectProgram (0, 92);
                auto chosen = renderAndWait();
                int pcAt = -1, volAt = -1;
                for (int i = 0; i < (int) chosen.size(); ++i)
                {
                    if (chosen[(size_t) i].isProgramChange() && chosen[(size_t) i].getProgramChangeNumber() == 20) pcAt = i;
                    if (chosen[(size_t) i].isController() && chosen[(size_t) i].getControllerNumber() == 7 && chosen[(size_t) i].getControllerValue() == 99) volAt = i;
                }
                std::printf ("     sound chosen: %d messages, program at %d, volume at %d\n", (int) chosen.size(), pcAt, volAt);
                CHECK (pcAt >= 0 && volAt > pcAt);                            // the volume lands on the patch
                CHECK (! has (chosen, [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 80; }));

                engine.selectProgram (0, 93);
                auto left = renderAndWait();
                CHECK (has (left, [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 80 && m.getControllerValue() == 0 && m.getChannel() == 6; }));
                CHECK (has (left, [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 81 && m.getChannel() == 6; }));
                int offAt = -1, onAt = -1;
                for (int i = 0; i < (int) left.size(); ++i)
                {
                    if (left[(size_t) i].isController() && left[(size_t) i].getControllerNumber() == 80) offAt = i;
                    if (left[(size_t) i].isController() && left[(size_t) i].getControllerNumber() == 81) onAt = i;
                }
                CHECK (offAt >= 0 && onAt > offAt);                           // the sound left goes first
                CHECK (! has (left, [] (const MidiMessage& m) { return m.isProgramChange(); }));

                engine.selectProgram (0, 93);                                 // the same sound again: nothing is left
                CHECK (! has (renderAndWait(), [] (const MidiMessage& m) { return m.isController() && m.getControllerNumber() == 80; }));

                // A note is a press, let go a moment later.
                SoundMessage tap; tap.portIdentifier = port.identifier; tap.portName = port.name; tap.channel = 2; tap.type = SoundMessage::Type::note; tap.data1 = 40; tap.data2 = 90;
                engine.sendSoundMessageNow (0, 93, tap);
                auto pressed = renderAndWait();
                CHECK (has (pressed, [] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == 40 && m.getChannel() == 2; }));
                CHECK (has (pressed, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 40; }));

                // Saved and read back; the instrument removed takes its messages with it.
                TemporaryFile mf (".stagerig.json");
                CHECK (engine.captureSetup().saveToFile (mf.getFile()).wasOk());
                Setup back3;
                CHECK (Setup::loadFromFile (mf.getFile(), back3).wasOk());
                CHECK (back3.inputs[0].programs[92].messages.size() == 2 && back3.inputs[0].programs[92].slots[0].patch == 20
                       && back3.inputs[0].programs[93].messages.size() == 1);
                engine.removeSlot (0, 92, 0);
                CHECK (d92.messages.size() == 1 && d92.messages[0].whenLeft && ! d92.messages[0].ownDevice());
                engine.clearProgram (0, 92);
                engine.clearProgram (0, 93);
            }

            // --- a slot's MIDI chain: a processor plugin and a send, before the sound ---
            perf::ClapPluginFormat clapFmt;
            OwnedArray<PluginDescription> found;
            clapFmt.findAllTypesForFile (found, STAGERIG_TEST_NOTE_EFFECT);
            CHECK (found.size() == 1);
            if (found.size() == 1)
            {
                const int midiChain = ProgramDef::midiChainOf (0);
                engine.clearProgram (0, 91);
                engine.selectProgram (0, 91); settle();
                CHECK (engine.addExternalSlot (0, 91, port));               // the sound: plays on channel 1
                String fxErr;
                CHECK (engine.addEffect (0, 91, midiChain, *found[0], fxErr));
                settle();
                auto* octave = engine.getPlugin (0, 91, midiChain, 0);
                CHECK (octave != nullptr && octave->isAlive());
                renderAndWait();

                auto noteOn = [] (int n, int ch) { return [n, ch] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == n && m.getChannel() == ch; }; };
                auto play = [&] (int note) { engine.injectMidi (0, MidiMessage::noteOn (1, note, (uint8) 90)); auto got = renderAndWait();
                                             engine.injectMidi (0, MidiMessage::noteOff (1, note)); renderAndWait(); return got; };

                // Through the processor: the sound hears the octave, not the key.
                auto got = play (60);
                std::printf ("     MIDI processor -> external: %d messages\n", (int) got.size());
                CHECK (has (got, noteOn (72, 1)));
                CHECK (! has (got, noteOn (60, 1)));

                /* It changes its own "Last note" as it renders. The host hears of
                   it -- noted on the plugin's audio thread, sent by the host
                   process's timer -- so the sound counts as changed, and is
                   saved before a program change rather than lost (PR #8). */
                {
                    MemoryBlock st;
                    octave->getState (st);
                    CHECK (! octave->stateMayHaveChanged());
                    play (64);
                    bool heard = false;
                    for (int i = 0; i < 40 && ! heard; ++i) { Thread::sleep (25); heard = octave->stateMayHaveChanged(); }
                    CHECK (heard);
                    std::printf ("     a CLAP plugin's own change on its audio thread: %s, Last note = %.3f\n",
                                 heard ? "heard" : "NOT heard", octave->getCachedParameterValue (0) * 127.0f);
                    CHECK (std::abs (octave->getCachedParameterValue (0) * 127.0f - 64.0f) < 0.01f);
                }

                /* A sound given to a CLAP plugin is what it plays: the settings
                   queued when it was prepared to play (its defaults on a first
                   load, the old sound's after the audio device changed) are not
                   sent over it at the next block. Run in this process, so what is
                   checked is the plugin's own state, not the host's cached copy,
                   which reads right either way (PR #9). */
                {
                    String err;
                    auto clap = perf::ClapPluginFormat::createInstance (*found[0], 48000.0, kBlock, err);
                    CHECK (clap != nullptr);
                    if (clap != nullptr)
                    {
                        auto sound = [] (double note) { MemoryBlock m; m.append (&note, sizeof (note)); return m; };
                        auto lastNote = [&] { MemoryBlock m; clap->getStateInformation (m); double v = -1.0;
                                              if (m.getSize() == sizeof (v)) std::memcpy (&v, m.getData(), sizeof (v)); return v; };
                        AudioBuffer<float> b (2, kBlock);
                        MidiBuffer none;
                        auto block = [&] { b.clear(); clap->processBlock (b, none); };

                        // First load: prepared, given a sound, then played.
                        clap->prepareToPlay (48000.0, kBlock);
                        const auto first = sound (50.0);
                        clap->setStateInformation (first.getData(), (int) first.getSize());
                        block();
                        std::printf ("     a CLAP sound loaded before its first block: Last note = %.0f\n", lastNote());
                        CHECK (lastNote() == 50.0);

                        // The audio device changes (prepared again), then another sound, then played.
                        clap->releaseResources();
                        clap->prepareToPlay (44100.0, kBlock);
                        const auto second = sound (70.0);
                        clap->setStateInformation (second.getData(), (int) second.getSize());
                        block();
                        std::printf ("     a CLAP sound loaded after the device changed: Last note = %.0f\n", lastNote());
                        CHECK (lastNote() == 70.0);

                        // And a device change alone keeps the sound it has.
                        clap->releaseResources();
                        clap->prepareToPlay (48000.0, kBlock);
                        block();
                        CHECK (lastNote() == 70.0);
                        clap->releaseResources();
                    }
                }

                // Bypassed, the notes go past it.
                engine.setEffectBypassed (0, 91, midiChain, 0, true);
                got = play (60);
                CHECK (has (got, noteOn (60, 1)) && ! has (got, noteOn (72, 1)));
                engine.setEffectBypassed (0, 91, midiChain, 0, false);

                // A send after it gets the octave too, on its own channel; the sound still plays.
                CHECK (engine.addMidiSend (0, 91, 0, port));
                engine.setMidiSendChannel (0, 91, 0, 1, 5);
                CHECK (engine.isPluginAlive (0, 91, midiChain, 1));
                got = play (62);
                CHECK (has (got, noteOn (74, 5)) && has (got, noteOn (74, 1)));

                // Moved ahead of the processor, the send hears the key as played.
                engine.moveEffect (0, 91, midiChain, 1, 0);
                got = play (62);
                CHECK (has (got, noteOn (62, 5)) && has (got, noteOn (74, 1)) && ! has (got, noteOn (74, 5)));

                // The send recalls a patch on its channel.
                engine.setMidiSendPatch (0, 91, 0, 0, -1, -1, 9);
                got = renderAndWait();
                CHECK (has (got, [] (const MidiMessage& m) { return m.isProgramChange() && m.getProgramChangeNumber() == 9 && m.getChannel() == 5; }));

                // PANIC gets past the processor to the sound.
                engine.panic();
                CHECK (has (renderAndWait(), [] (const MidiMessage& m) { return m.getChannel() == 1 && (m.isAllNotesOff() || (m.isController() && m.getControllerNumber() == 123)); }));

                /* The transpose shifts the keys on the way in -- the send hears
                   62, the sound 74 through the octave -- and a note held across
                   a change is let go at the key it started on. */
                engine.setTranspose (2);
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 90));
                got = renderAndWait();
                CHECK (has (got, noteOn (62, 5)) && has (got, noteOn (74, 1)) && ! has (got, noteOn (60, 5)));
                engine.setTranspose (0);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                got = renderAndWait();
                CHECK (has (got, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 62 && m.getChannel() == 5; }));
                CHECK (has (got, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 74 && m.getChannel() == 1; }));
                CHECK (engine.getTranspose() == 0);

                TemporaryFile cf (".stagerig.json");
                CHECK (engine.captureSetup().saveToFile (cf.getFile()).wasOk());
                Setup back3;
                CHECK (Setup::loadFromFile (cf.getFile(), back3).wasOk());
                const auto& chainBack = back3.inputs[0].programs[91].slots[0].midiEffects;
                CHECK (chainBack.size() == 2 && chainBack[0].isSend() && chainBack[0].channel == 5 && chainBack[0].patch == 9
                       && chainBack[0].portIdentifier == port.identifier && ! chainBack[1].isSend()
                       && chainBack[1].plugin.name == found[0]->name);

                // Removing the slot takes its chain with it.
                engine.removeSlot (0, 91, 0);
                CHECK (engine.getPlugin (0, 91, midiChain, 0) == nullptr);
                engine.clearProgram (0, 91);
            }
            // --- a velocity curve drawn by points: an external synth is sent what the curve says ---
            {
                engine.clearProgram (0, 93);
                engine.selectProgram (0, 93); settle();
                CHECK (engine.addExternalSlot (0, 93, port));
                renderAndWait();
                std::vector<SlotDef::VelocityPoint> pts;
                CHECK (SlotDef::parseVelocityPoints ("0,0;10,10;60,60;80,75;100,85;127,100", pts));
                engine.setSlotVelocityPoints (0, 93, 0, pts);
                auto sentAs = [&] (int played)
                {
                    engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) played));
                    int vel = -1;
                    for (const auto& m : renderAndWait()) if (m.isNoteOn() && m.getNoteNumber() == 60) vel = m.getVelocity();
                    engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                    renderAndWait();
                    return vel;
                };
                const int a = sentAs (127), b = sentAs (90), c = sentAs (40);
                std::printf ("     drawn velocity curve: played 127 -> %d, 90 -> %d, 40 -> %d\n", a, b, c);
                CHECK (a == 100 && b == 80 && c == 40);
                engine.setSlotVelocityCurve (0, 93, 0, -0.5f);              // the bar bends the drawn curve
                const int d = sentAs (127), f = sentAs (90);
                std::printf ("     ... bent softer by the bar: played 127 -> %d, 90 -> %d\n", d, f);
                CHECK (d == Engine::curveVelocity (100, -0.5f) && f == Engine::curveVelocity (80, -0.5f) && d < 100);
                engine.setSlotVelocityCurve (0, 93, 0, 0.0f);
                engine.setSlotVelocityPoints (0, 93, 0, {});                // back to the bar: as played
                CHECK (sentAs (127) == 127 && engine.getSetup().inputs[0].programs[93].slots[0].velocityPoints.empty());
                engine.clearProgram (0, 93);
            }
            // --- a built-in run before the sound, as on a rig: the last note holds while the key is held ---
            {
                engine.clearProgram (0, 92);
                engine.selectProgram (0, 92); settle();
                CHECK (engine.addExternalSlot (0, 92, port));
                CHECK (engine.addBuiltInMidiEffect (0, 92, 0, EffectDef::Kind::run));
                EffectDef rd; rd.kind = EffectDef::Kind::run; rd.scaleRoot = 0; rd.scaleMode = 0; rd.runNotes = 15; rd.runBeats = 1.0f; rd.runHoldLast = true;
                engine.setBuiltInMidiEffect (0, 92, 0, 0, rd);
                const bool linkWasOn = engine.isLinkEnabled();
                engine.setLinkEnabled (false);
                engine.setTempoBpm (90.0);
                renderAndWait();
                catcher.take();
                const double sr = engine.getSampleRate();
                /* Rendered at the pace of real time: the port's sender orders
                   what it is handed by the clock, as a device needs, so blocks
                   rendered in a burst would reach it out of order. */
                auto renderSeconds = [&] (double seconds)
                {
                    AudioBuffer<float> b (2, kBlock);
                    const double t0 = Time::getMillisecondCounterHiRes(), blockMs = 1000.0 * kBlock / sr;
                    for (int i = 0, n = (int) (seconds * sr / kBlock); i < n; ++i)
                    {
                        b.clear();
                        engine.renderBlockForTesting (b.getArrayOfWritePointers(), 2, kBlock);
                        while (Time::getMillisecondCounterHiRes() < t0 + (i + 1) * blockMs) Thread::sleep (1);
                    }
                    Thread::sleep (200);
                    return catcher.take();
                };
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 90));
                auto held = renderSeconds (2.0);                              // the key stays down well past the beat
                int ons = 0, lastOn = -1; String order;
                for (auto& m : held) { if (m.isNoteOn()) { ++ons; lastOn = m.getNoteNumber(); order << m.getNoteNumber() << " "; } else if (m.isNoteOff()) order << "-" << m.getNoteNumber() << " "; }
                const bool lastLetGo = has (held, [lastOn] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == lastOn; });
                std::printf ("     run to the sound, key held: %s\n", order.toRawUTF8());
                CHECK (ons == 15 && lastOn == 84 && ! lastLetGo);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                auto released = renderAndWait();
                CHECK (has (released, [] (const MidiMessage& m) { return m.isNoteOff() && m.getNoteNumber() == 84; }));

                /* The song's key: a run that follows it plays in it. C pressed in
                   D major starts from B, the scale note below; with the keyboards
                   down a tone the key moves too (C major), and the C arrives as
                   Bb, so the run starts from A. Its own key again when the song
                   has none. */
                auto noteOn = [] (int n, int ch) { return [n, ch] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == n && m.getChannel() == ch; }; };
                const int keyed = engine.addSong ("Keyed");
                engine.setSongProgram (keyed, 0, 92);
                engine.setSongKey (keyed, 2, 0);
                const int keySet = engine.addSet ("Keys");
                engine.setSetSongs (keySet, { keyed });
                engine.selectSet (keySet);
                engine.selectSongInSet (0); settle();
                CHECK (engine.currentSongIndex() == keyed);
                int kr = -1, km = -1;
                CHECK (engine.keyInPlay (kr, km) && kr == 2 && km == 0);
                {
                    // A song tapped outside the set list is the song in play, key and all; the set keeps its place.
                    const int outside = engine.addSong ("Outside the set");
                    engine.setSongKey (outside, 9, 1);
                    engine.selectSong (outside);
                    CHECK (engine.currentSongIndex() == outside && engine.getCurrentSongInSet() == 0);
                    CHECK (engine.keyInPlay (kr, km) && kr == 9 && km == 1);
                    engine.selectSongInSet (0);
                    CHECK (engine.currentSongIndex() == keyed && engine.keyInPlay (kr, km) && kr == 2);
                    engine.removeSong (outside);
                    CHECK (engine.currentSongIndex() == keyed);
                }
                {
                    /* Scenes: a song with no track steps through its sections by
                       hand, each firing its actions at once. Added scenes hold the
                       programs loaded now; entering the song enters the first. */
                    const int staged = engine.addSong ("Staged");
                    CHECK (! engine.songHasScenes (staged));
                    engine.selectProgram (0, 92);
                    const int verse = engine.addScene (staged, "Verse");
                    engine.selectProgram (0, 93);
                    const int chorus = engine.addScene (staged, "Chorus");
                    engine.selectProgram (0, 94);
                    const int solo = engine.addScene (staged, {});
                    CHECK (verse == 0 && chorus == 1 && solo == 2 && engine.songHasScenes (staged));
                    const auto& sg = engine.getSongs()[(size_t) staged];
                    CHECK (sg.markers.size() == 3 && sg.markers[2].name == "Part 3");
                    CHECK (sg.markers[0].actions.size() >= 1 && sg.markers[0].actions[0].kind == ActionDef::Kind::program && sg.markers[0].actions[0].input == 0 && sg.markers[0].actions[0].program == 92);
                    CHECK (sg.markers[1].actions[0].program == 93 && sg.markers[2].actions[0].program == 94);
                    engine.selectSong (staged); settle();
                    CHECK (engine.currentSongIndex() == staged && engine.getScene() == 0 && engine.getSceneCount() == 3);
                    CHECK (engine.getSetup().inputs[0].currentProgram == 92);          // the first scene, on entering the song
                    engine.advanceTrack(); settle();                                   // the Next button, the section pedal
                    CHECK (engine.getScene() == 1 && engine.getSetup().inputs[0].currentProgram == 93);
                    engine.queueTrackSection (2); settle();                            // the tablet's tap: at once, no track to wait for
                    CHECK (engine.getScene() == 2 && engine.getSetup().inputs[0].currentProgram == 94);
                    engine.advanceTrack(); settle();
                    CHECK (engine.getScene() == 2);                                    // the last one stays
                    engine.selectScene (0); settle();
                    CHECK (engine.getScene() == 0 && engine.getSetup().inputs[0].currentProgram == 92);
                    // Capture: the scene takes what is loaded now; other actions stay.
                    {
                        auto m = sg.markers;
                        ActionDef cue; cue.kind = ActionDef::Kind::midi; cue.portName = "Lights"; cue.data1 = 5;
                        m[1].actions.push_back (cue);
                        engine.setSongMarkers (staged, m);
                    }
                    engine.selectProgram (0, 95);
                    engine.captureScene (staged, 1);
                    {
                        // One program action per keyboard (the track input aside), each followed by its instruments, then the cue, kept.
                        int expected = 1;
                        for (const auto& in : engine.getSetup().inputs)
                            if (! in.isTrack() && in.currentProgram >= 0) expected += 1 + (int) in.programs[(size_t) in.currentProgram].slots.size();
                        const auto& acts = sg.markers[1].actions;
                        CHECK ((int) acts.size() == expected && acts[0].kind == ActionDef::Kind::program && acts[0].input == 0 && acts[0].program == 95
                               && acts.back().kind == ActionDef::Kind::midi);
                    }
                    engine.moveScene (staged, 2, 0);
                    CHECK (sg.markers[0].name == "Part 3" && sg.markers[1].name == "Verse" && engine.getScene() == 1);   // the scene in play moved with it
                    {
                        // A scene removed before the one in play: it stays the one in play.
                        auto m = sg.markers;
                        m.erase (m.begin());
                        engine.setSongMarkers (staged, m);
                        CHECK (engine.getScene() == 0 && sg.markers[0].name == "Verse");
                        // Going straight to a scene of another song fires that scene, not the first one's too.
                        engine.selectSongInSet (0); settle();
                        engine.selectSong (staged, 1); settle();
                        CHECK (engine.getScene() == 1 && engine.getSetup().inputs[0].currentProgram == 95);
                    }
                    // A click makes it a timed song again: sections on the clock, no scenes.
                    engine.setSongClick (staged, true, 4);
                    CHECK (! engine.songHasScenes (staged));
                    engine.setSongClick (staged, false, 4);
                    CHECK (engine.songHasScenes (staged));
                    std::printf ("     scenes: three by hand, entered, stepped, tapped, captured, moved\n");

                    /* A scene's variation: one program, two instruments, the pad off in
                       the outro and the piano down in the verse. Built by setting the
                       program up and adding a scene; played back live, the program as
                       saved untouched, and picked by itself it plays as saved. */
                    {
                        ProgramDef two;
                        two.name = "Piano and pad";
                        SlotDef piano; piano.kind = SlotDef::Kind::external; piano.midiOutName = "Piano";
                        SlotDef pad = piano; pad.midiOutName = "Pad";
                        two.slots = { piano, pad };
                        engine.replaceProgram (0, 96, two);
                        engine.selectProgram (0, 96); settle();
                        const int varied = engine.addSong ("Varied");
                        engine.setSlotEnabled (0, 96, 1, false);
                        const int outro = engine.addScene (varied, "Outro");
                        engine.setSlotEnabled (0, 96, 1, true);
                        engine.setSlotGainDb (0, 96, 0, -6.0f);
                        const int verseV = engine.addScene (varied, "Verse");
                        const auto& vs = engine.getSongs()[(size_t) varied];
                        auto find = [&] (int scene, int slot) -> const ActionDef*
                        {
                            for (const auto& a : vs.markers[(size_t) scene].actions)
                                if (a.kind == ActionDef::Kind::instrument && a.input == 0 && a.program == 96 && a.slot == slot) return &a;
                            return nullptr;
                        };
                        CHECK (find (outro, 0) != nullptr && find (outro, 0)->on && std::abs (find (outro, 0)->gainDb) < 0.01f);
                        CHECK (find (outro, 1) != nullptr && ! find (outro, 1)->on);
                        CHECK (find (verseV, 0) != nullptr && std::abs (find (verseV, 0)->gainDb + 6.0f) < 0.01f && find (verseV, 1)->on);
                        CHECK (engine.describeAction (*find (outro, 1)).contains ("Turn off") && engine.describeAction (*find (verseV, 0)).contains ("-6.0 dB"));

                        const auto& saved = engine.getSetup().inputs[0].programs[96].slots;
                        engine.selectSong (varied); settle();                     // the outro first
                        CHECK (engine.getScene() == outro && ! engine.slotEnabledNow (0, 96, 1) && std::abs (engine.slotGainDbNow (0, 96, 0)) < 0.01f);
                        CHECK (saved[1].enabled && std::abs (saved[0].gainDb) < 0.01f);      // edits for the parts stayed out of the sound
                        engine.selectScene (verseV); settle();
                        CHECK (engine.slotEnabledNow (0, 96, 1) && std::abs (engine.slotGainDbNow (0, 96, 0) + 6.0f) < 0.01f);
                        engine.selectScene (outro); settle();
                        CHECK (! engine.slotEnabledNow (0, 96, 1));
                        engine.selectProgram (0, 96); settle();                   // picked by itself: as saved
                        CHECK (engine.slotEnabledNow (0, 96, 1) && std::abs (engine.slotGainDbNow (0, 96, 0)) < 0.01f);
                        engine.selectScene (outro); settle();
                        const auto kept = engine.captureSetup (-1, false);
                        CHECK (kept.inputs[0].programs[96].slots[1].enabled);    // a scene's setting is never saved into the program

                        /* An effect, the same way: the amp on the organ, on in the chorus and
                           bypassed in the verse, captured with the scene and live only. */
                        {
                            EffectDef amp; amp.kind = EffectDef::Kind::humanize;      // built in: no plugin to find
                            auto withAmp = engine.captureProgram (0, 96);
                            withAmp.slots[0].midiEffects.push_back (amp);
                            engine.replaceProgram (0, 96, withAmp);
                            engine.selectProgram (0, 96); settle();
                            const int chain = ProgramDef::midiChainOf (0);
                            engine.setEffectBypassed (0, 96, chain, 0, true);
                            engine.captureScene (varied, verseV);
                            engine.setEffectBypassed (0, 96, chain, 0, false);
                            engine.setSlotEnabled (0, 96, 1, false);              // the outro keeps its pad off, as first captured
                            engine.captureScene (varied, outro);
                            engine.setSlotEnabled (0, 96, 1, true);
                            auto effectIn = [&] (int scene) -> const ActionDef*
                            {
                                for (const auto& a : vs.markers[(size_t) scene].actions)
                                    if (a.kind == ActionDef::Kind::effect && a.input == 0 && a.program == 96 && a.chain == chain && a.effect == 0) return &a;
                                return nullptr;
                            };
                            CHECK (effectIn (verseV) != nullptr && ! effectIn (verseV)->on && effectIn (outro) != nullptr && effectIn (outro)->on);
                            engine.selectScene (verseV); settle();
                            CHECK (engine.effectBypassedNow (0, 96, chain, 0));
                            CHECK (! engine.getSetup().inputs[0].programs[96].slots[0].midiEffects[0].bypassed);   // as saved: on
                            engine.selectScene (outro); settle();
                            CHECK (! engine.effectBypassedNow (0, 96, chain, 0));
                            engine.selectScene (verseV); settle();
                            engine.selectProgram (0, 96); settle();                   // picked by itself: as saved
                            CHECK (! engine.effectBypassedNow (0, 96, chain, 0));

                            /* Another effect put in front of it, then taken out: the parts' switches follow
                               the amp to its new place and back, and never land on the other effect. */
                            auto switchAt = [&] (int scene, int place) -> const ActionDef*
                            {
                                for (const auto& a : vs.markers[(size_t) scene].actions)
                                    if (a.kind == ActionDef::Kind::effect && a.input == 0 && a.program == 96 && a.chain == chain && a.effect == place) return &a;
                                return nullptr;
                            };
                            CHECK (engine.addBuiltInMidiEffect (0, 96, 0, EffectDef::Kind::chord));
                            engine.moveEffect (0, 96, chain, 1, 0);
                            CHECK (switchAt (verseV, 1) != nullptr && ! switchAt (verseV, 1)->on && switchAt (verseV, 0) == nullptr);
                            engine.removeEffect (0, 96, chain, 0);
                            CHECK (switchAt (verseV, 0) != nullptr && ! switchAt (verseV, 0)->on && switchAt (verseV, 1) == nullptr);
                            CHECK (switchAt (outro, 0) != nullptr && switchAt (outro, 0)->on);
                            settle();
                        }

                        /* A keyboard's program change picks the scene, when asked for: number 1
                           (0 on the wire) is the first scene; past the last it does nothing; and
                           with the switch off, or no song with scenes up, the program as ever. */
                        {
                            engine.setProgramChangesPick (Setup::PcPicks::part);
                            engine.selectScene (outro); settle();
                            engine.injectMidi (0, MidiMessage::programChange (1, verseV)); settle();
                            CHECK (engine.getScene() == verseV && engine.getSetup().inputs[0].currentProgram == 96);
                            engine.injectMidi (0, MidiMessage::programChange (1, 50)); settle();
                            CHECK (engine.getScene() == verseV && engine.getSetup().inputs[0].currentProgram == 96);    // past the last: nothing
                            engine.setProgramChangesPick (Setup::PcPicks::sound);
                            engine.injectMidi (0, MidiMessage::programChange (1, 95)); settle();
                            CHECK (engine.getSetup().inputs[0].currentProgram == 95);
                            engine.selectProgram (0, 96); settle();

                            /* Picking the song: number 1 is the first song of the set list being
                               played (or of the song list, with none); past the last, nothing. */
                            engine.setProgramChangesPick (Setup::PcPicks::song);
                            const auto& su = engine.getSetup();
                            const bool inSet = su.currentSet >= 0 && su.currentSet < (int) su.sets.size() && ! su.sets[(size_t) su.currentSet].songs.empty();
                            const int count = inSet ? (int) su.sets[(size_t) su.currentSet].songs.size() : (int) su.songs.size();
                            const int pick = count > 1 ? 1 : 0;
                            const int expect = inSet ? su.sets[(size_t) su.currentSet].songs[(size_t) pick] : pick;
                            engine.injectMidi (0, MidiMessage::programChange (1, pick)); settle();
                            std::printf ("     program %d with the song picked: song %d (expected %d, %s)\n", pick + 1,
                                         engine.currentSongIndex(), expect, inSet ? "set list" : "song list");
                            CHECK (engine.currentSongIndex() == expect);
                            engine.injectMidi (0, MidiMessage::programChange (1, 127)); settle();
                            CHECK (engine.currentSongIndex() == expect);                                                // past the last: nothing
                            engine.setProgramChangesPick (Setup::PcPicks::sound);
                            engine.selectSong (varied); settle();
                            engine.selectProgram (0, 96); settle();
                            engine.selectScene (outro); settle();
                        }

                        /* Hand-made actions: a level typed in, a tempo for one part (the
                           others go back to the song's), a plugin preset; all read back. */
                        {
                            engine.setSongTempo (varied, 100.0);
                            auto markers = vs.markers;
                            ActionDef lv; lv.kind = ActionDef::Kind::instrument; lv.input = 0; lv.program = 96; lv.slot = 1; lv.gainDb = -12.0f;
                            ActionDef tp; tp.kind = ActionDef::Kind::tempo; tp.bpm = 132.0;
                            markers[(size_t) verseV].actions.push_back (lv);
                            markers[(size_t) verseV].actions.push_back (tp);
                            engine.setSongMarkers (varied, markers);
                            engine.selectScene (verseV); settle();
                            CHECK (std::abs (engine.getTempoBpm() - 132.0) < 0.01 && std::abs (engine.slotGainDbNow (0, 96, 1) + 12.0f) < 0.01f);
                            engine.selectScene (outro); settle();
                            CHECK (std::abs (engine.getTempoBpm() - 100.0) < 0.01);
                            CHECK (engine.describeAction (tp) == "Tempo to 132 BPM");
                            ActionDef pr; pr.kind = ActionDef::Kind::preset; pr.input = 0; pr.program = 96; pr.slot = 0; pr.data1 = 4; pr.presetName = "Warm";
                            const auto back = ActionDef::fromVar (pr.toVar()), tback = ActionDef::fromVar (tp.toVar());
                            CHECK (back.kind == ActionDef::Kind::preset && back.data1 == 4 && back.slot == 0 && back.program == 96 && back.presetName == "Warm");
                            CHECK (tback.kind == ActionDef::Kind::tempo && std::abs (tback.bpm - 132.0) < 0.01);
                            CHECK (engine.describeAction (pr).contains ("preset 5 Warm"));
                            // An edit while a part plays is the part's: the sound in other songs is unchanged.
                            CHECK (engine.editIsForThePart (0, 96));
                            engine.setSlotGainDb (0, 96, 1, -3.0f);
                            CHECK (std::abs (engine.slotGainDbNow (0, 96, 1) + 3.0f) < 0.01f && std::abs (saved[1].gainDb) < 0.01f);
                            engine.selectScene (outro); settle();
                        }

                        // The piano taken out: the scenes' actions for it go, the pad's follow it down.
                        engine.removeSlot (0, 96, 0);
                        CHECK (find (outro, 1) == nullptr && find (outro, 0) != nullptr && ! find (outro, 0)->on);
                        engine.removeSong (varied);
                        engine.clearProgram (0, 96);
                        std::printf ("     scenes: an instrument off in one, down in another, live only, the program as saved\n");
                    }
                    engine.selectSongInSet (0); settle();
                    CHECK (engine.currentSongIndex() == keyed && engine.getSceneCount() == 0);
                    engine.removeSong (staged);
                }
                {
                    /* Where the show is: written, read back, and returned to,
                       as a StageRig restarted after a crash does. */
                    engine.selectSongInSet (0); settle();
                    const auto before = engine.getLivePosition();
                    CHECK (Engine::LivePosition::fromString (before.toString()) == before);
                    CHECK (Engine::LivePosition::fromString ("nonsense").set == -1);
                    auto moved = before;
                    moved.programs[0] = before.programs[0] == 5 ? 6 : 5;
                    moved.tempoBpm = 133.0;
                    engine.selectProgram (0, 7); engine.setTempoBpm (90.0); settle();
                    engine.restoreLivePosition (moved); settle();
                    CHECK (engine.getSetup().inputs[0].currentProgram == moved.programs[0]);
                    CHECK (std::abs (engine.getSetup().tempoBpm - 133.0) < 0.01);
                    CHECK (engine.getCurrentSet() == before.set && engine.getCurrentSongInSet() == before.songInSet);
                    CHECK (engine.currentSongIndex() == before.song);
                    engine.restoreLivePosition (before); settle();
                    CHECK (engine.getLivePosition() == before);
                    // Kept with another set of inputs (the file has been replaced by one of the same name): their sounds and tempo stay as they are.
                    auto others = moved; others.programs.push_back (0);
                    engine.restoreLivePosition (others); settle();
                    CHECK (engine.getLivePosition() == before);

                    /* The pre-show check. Headless, so no audio interface: that
                       is the first thing it says. A song in the set whose
                       track file has gone is named; put back, it is not. */
                    auto has = [&engine] (Engine::CheckItem::Level l, const String& part)
                    {
                        for (auto& i : engine.showCheck()) if (i.level == l && i.text.contains (part)) return true;
                        return false;
                    };
                    const auto first = engine.showCheck();
                    CHECK (! first.empty() && first.front().level == Engine::CheckItem::problem);
                    CHECK (has (Engine::CheckItem::problem, "No audio interface"));
                    CHECK (has (Engine::CheckItem::good, "plugin"));
                    const int song = engine.currentSongIndex();
                    StemDef gone; gone.file = "not-there-at-all.wav";
                    engine.addSongStem (song, gone);
                    CHECK (has (Engine::CheckItem::problem, "not-there-at-all.wav is missing"));
                    engine.removeSongStem (song, (int) engine.getSetup().songs[(size_t) song].stems.size() - 1);
                    CHECK (! has (Engine::CheckItem::problem, "not-there-at-all.wav"));
                    {
                        // A CLAP is named "<bundle>|<plugin id>": installed while the bundle is there, missing once it is not.
                        TemporaryFile bundle (".clap");
                        CHECK (bundle.getFile().create().wasOk());
                        ProgramDef clapProg;
                        SlotDef clapSlot;
                        clapSlot.plugin.name = "Clap Check";
                        clapSlot.plugin.pluginFormatName = "CLAP";
                        clapSlot.plugin.fileOrIdentifier = bundle.getFile().getFullPathName() + "|org.example.clap-check";
                        clapProg.slots.push_back (clapSlot);
                        engine.clearProgram (0, 94);
                        engine.replaceProgram (0, 94, clapProg);
                        CHECK (engine.getSetup().inputs[0].programs[94].slots.size() == 1);
                        CHECK (! has (Engine::CheckItem::problem, "Plugin not installed: Clap Check"));
                        bundle.getFile().deleteFile();
                        CHECK (has (Engine::CheckItem::problem, "Plugin not installed: Clap Check"));
                        engine.clearProgram (0, 94);
                    }
                    for (auto& i : engine.showCheck())
                        std::printf ("       check: %s %s\n", i.level == Engine::CheckItem::problem ? "[fix]" : i.level == Engine::CheckItem::warning ? "[look]" : "[ok] ", i.text.toRawUTF8());
                }
                {
                    // The Stage view's front panel: the parameters it picks by name, and the ones chosen by hand saved with the instrument.
                    ParamInfoList ps;
                    auto add = [&ps] (const char* n, bool boolean = false, int steps = 0, int cc = -1)
                    { ParamInfo p; p.index = (int) ps.size(); p.id = String (p.index); p.name = n; p.boolean = boolean; p.numSteps = steps; p.midiController = cc; ps.push_back (p); };
                    add ("Master Volume"); add ("Osc 1 Wave", false, 8); add ("Filter Cutoff"); add ("Filter Resonance"); add ("Amp Attack"); add ("Amp Release");
                    add ("Bypass"); add ("Mod Wheel", false, 0, 1); add ("Reverb Mix"); add ("Legato", true); add ("Osc Sync", false, 2);
                    CHECK (perf::pickPanelParams (ps, 4) == (std::vector<int> { 2, 3, 4, 5 }));
                    CHECK (perf::pickPanelParams (ps, 8) == (std::vector<int> { 2, 3, 4, 5, 8, 0, 1 }));     // then by order; no bypass, no CC stand-in, no switch
                    CHECK (perf::pickPanelParams ({}, 4).empty());
                    // An organ: its drawbars first, as many as fit; an effect section's attack is not the envelope's.
                    ParamInfoList organ;
                    auto addO = [&organ] (const char* n) { ParamInfo p; p.index = (int) organ.size(); p.id = String (p.index); p.name = n; organ.push_back (p); };
                    addO ("Compressor Attack"); addO ("Compressor Release"); addO ("Overscream Drive");
                    for (const char* d : { "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'" }) addO ((String ("Upper Drawbar ") + d).toRawUTF8());
                    addO ("Leslie Speed"); addO ("Percussion Level"); addO ("Amp Attack");
                    CHECK (perf::pickPanelParams (organ, 8) == (std::vector<int> { 3, 4, 5, 6, 7, 8, 9, 10 }));
                    CHECK (perf::pickPanelParams (organ, 12) == (std::vector<int> { 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 }));   // then the Leslie, percussion, the real attack
                    engine.setSlotPanelParams (0, 92, 0, { "3", "2" });
                    CHECK (engine.getSetup().inputs[0].programs[92].slots[0].panelParams == (std::vector<String> { "3", "2" }));
                    engine.setSlotPanelParams (0, 92, 0, {});
                    CHECK (engine.getSetup().inputs[0].programs[92].slots[0].panelParams.empty());
                    std::printf ("     front panel: cutoff, resonance, attack, release picked first\n");
                }
                CHECK (engine.effectiveEffectDef (rd).scaleRoot == 2 && engine.effectiveEffectDef (rd).scaleMode == 0);
                renderAndWait();
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 90));
                auto inD = renderSeconds (0.3);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                renderSeconds (0.2);
                String firstNotes;
                for (auto& m : inD) if (m.isNoteOn()) firstNotes << m.getNoteNumber() << " ";
                std::printf ("     run in the song's key (D major) from C: %s\n", firstNotes.toRawUTF8());
                CHECK (has (inD, noteOn (59, 1)) && has (inD, noteOn (61, 1)) && ! has (inD, noteOn (60, 1)));
                engine.setTranspose (-2);
                CHECK (engine.keyInPlay (kr, km) && kr == 0 && engine.effectiveEffectDef (rd).scaleRoot == 0);
                engine.injectMidi (0, MidiMessage::noteOn (1, 60, (uint8) 90));
                auto shifted = renderSeconds (0.3);
                engine.injectMidi (0, MidiMessage::noteOff (1, 60));
                renderSeconds (0.2);
                CHECK (has (shifted, noteOn (57, 1)) && has (shifted, noteOn (59, 1)));
                engine.setTranspose (0);
                {
                    /* Played in another key than it is written in: D, played in F
                       (+3). Moving the keyboards shifts the notes and the chart
                       stays in D; moving the chart leaves the notes alone and shows
                       it in F. Either way the run plays in F, the key that sounds. */
                    engine.setSongShift (keyed, 3, false);
                    const auto& ks = engine.getSongs()[(size_t) keyed];
                    CHECK (engine.getTranspose() == 3 && ks.chartRoot() == 2 && ks.playRoot() == 5);
                    CHECK (engine.keyInPlay (kr, km) && kr == 5 && engine.effectiveEffectDef (rd).scaleRoot == 5);
                    engine.setSongShift (keyed, 3, true);
                    CHECK (engine.getTranspose() == 0 && ks.movesChart() && ks.chartRoot() == 5 && ks.keyboardShift() == 0);
                    CHECK (engine.keyInPlay (kr, km) && kr == 5 && engine.effectiveEffectDef (rd).scaleRoot == 5);
                    engine.captureSong (keyed, true);                  // a capture keeps the shift: the keyboards are still on purpose
                    CHECK (engine.getSongs()[(size_t) keyed].transpose == 3 && engine.getSongs()[(size_t) keyed].movesChart());
                    engine.selectSongInSet (0); settle();              // coming back to it: the keyboards stay still
                    CHECK (engine.getTranspose() == 0 && engine.keyInPlay (kr, km) && kr == 5);
                    CHECK (! engine.songChartCanMove (keyed));          // no chord chart, so nothing to move but the keyboards
                    engine.setSongTranspose (keyed, -1);                // the old setter keeps what the shift moves
                    CHECK (engine.getTranspose() == 0 && engine.getSongs()[(size_t) keyed].chartRoot() == 1);
                    engine.setSongShift (keyed, 0, false);
                    CHECK (engine.getTranspose() == 0 && engine.keyInPlay (kr, km) && kr == 2);
                }
                EffectDef own = rd; own.followSongKey = false; own.scaleRoot = 7;
                CHECK (engine.effectiveEffectDef (own).scaleRoot == 7);
                engine.setSongKey (keyed, -1, 0);
                CHECK (! engine.keyInPlay (kr, km) && engine.effectiveEffectDef (rd).scaleRoot == rd.scaleRoot);
                engine.removeSet (keySet);
                engine.removeSong (keyed);

                engine.clearProgram (0, 92);
                engine.setLinkEnabled (linkWasOn);
            }

            // --- a chord chart moved to the song's key: the chords, never the words -------------------
            {
                CHECK (transposeChordName ("Am7", 2, false) == "Bm7");
                CHECK (transposeChordName ("F#m/C#", 3, true) == "Am/E");
                CHECK (transposeChordName ("Bb", 2, false) == "C" && transposeChordName ("E", 1, true) == "F");
                CHECK (transposeChordName ("N.C.", 5, false) == "N.C." && transposeChordName ("|", 5, false) == "|");
                CHECK (transposeChordName ("D/F#", 7, true) == "A/C#" && transposeChordName ("Bb7", 1, false) == "B7" && transposeChordName ("Ab", 1, false) == "A");   // sharp stays sharp, flat stays flat
                CHECK (noteNameFor (10, true) == "Bb" && noteNameFor (10, false) == "A#" && pitchClassOf ("Ebmaj7") == 3 && pitchClassOf ("x") == -1);
                const String cho = "{title: X}\n{key: G}\n[G]Hel[D/F#]lo [Em7]there\nno chords here [Bm]\n";
                CHECK (chordProKeyRoot (cho) == 7 && chordProKeyRoot ("{title: Y}\n[C]x") == -1 && chordProKeyRoot ("{key: Am}") == 9);
                const String inBb = transposeChordPro (cho, 10, true);
                std::printf ("     chart in Bb:\n%s", inBb.toRawUTF8());
                CHECK (inBb == "{title: X}\n{key: Bb}\n[Bb]Hel[F/A]lo [Gm7]there\nno chords here [Dm]\n");
                CHECK (transposeChordPro (cho, 7, true) == cho);                                  // already in G
                CHECK (transposeChordPro ("[C]no key named", 2, false) == "[C]no key named");    // nowhere to move from
                CHECK (transposeChordPro ("{key: Am}\n[Am]x [E7]y", 11, false) == "{key: Bm}\n[Bm]x [F#7]y");
                CHECK (MidiFx::keyPrefersFlats (10, 0) && MidiFx::keyPrefersFlats (7, 1) && ! MidiFx::keyPrefersFlats (7, 0) && ! MidiFx::keyPrefersFlats (9, 1));
                CHECK (MidiFx::keyName (2, 1) == "D natural minor" && MidiFx::keyIsMinor (1) && ! MidiFx::keyIsMinor (0));
                CHECK (MidiFx::numScaleModes() == 19 && MidiFx::keyName (9, 16) == "A double harmonic minor (gypsy)" && MidiFx::keyIsMinor (16)
                       && ! MidiFx::keyIsMinor (15) && MidiFx::bandMajorRoot (9, 16) == 0);
            }
            // --- a MIDI file part to a MIDI device: an instrument in the track's program listens to the file's channel ---
            {
                const auto folder = engine.getChartsFolder();
                folder.createDirectory();
                MidiMessageSequence seq;
                seq.addEvent (MidiMessage::noteOn  (5, 67, (uint8) 100), 0);      // the file's channel 5
                seq.addEvent (MidiMessage::noteOff (5, 67), 960 * 2);
                seq.addEvent (MidiMessage::programChange (5, 40), 5);             // the file's idea of a sound: not the synth's business
                seq.updateMatchedPairs();
                MidiFile mf;
                mf.setTicksPerQuarterNote (960);
                mf.addTrack (seq);
                const auto f = folder.getChildFile ("strings.mid");
                f.deleteFile();
                { FileOutputStream os (f); CHECK (os.openedOk() && mf.writeTo (os)); }

                const int song = engine.addSong ("Strings to the synth");
                StemDef st; st.file = "strings.mid";
                engine.addSongStem (song, st);
                const int track = engine.getTrackInput();
                const int tp = engine.getSongs()[(size_t) song].programFor (track);
                CHECK (track >= 0 && tp >= 0);
                CHECK (engine.addExternalSlot (track, tp, port));                 // slot 1; slot 0 is the GM player
                engine.setSlotOutChannel (track, tp, 1, 3);                       // the synth listens on 3
                engine.assignPart (track, tp, 5, 1);                              // the file's channel 5 is its part
                engine.selectSong (song);
                for (int i = 0; i < 400 && ! engine.isTrackReady(); ++i) pump (10);
                CHECK (engine.isTrackReady());
                settle();
                CHECK (engine.getSetup().inputs[(size_t) track].currentProgram == tp);
                renderAndWait();
                engine.startTrack();
                auto got = renderAndWait();
                std::printf ("     MIDI file channel 5 to the synth on channel 3: %d messages\n", (int) got.size());
                CHECK (has (got, [] (const MidiMessage& m) { return m.isNoteOn() && m.getNoteNumber() == 67 && m.getChannel() == 3; }));
                CHECK (! has (got, [] (const MidiMessage& m) { return m.isProgramChange(); }));
                engine.stopTrack();
                renderAndWait(); pump (50);

                // The song up 3 with "Shift the files too": the file's notes move; a file that stays in key does not.
                auto playedNote = [&]
                {
                    for (int i = 0; i < 400 && ! engine.isTrackReady(); ++i) pump (10);
                    settle(); renderAndWait();
                    engine.startTrack();
                    int n = -1;
                    for (const auto& m : renderAndWait()) if (m.isNoteOn() && m.getChannel() == 3) n = m.getNoteNumber();
                    engine.stopTrack();
                    renderAndWait(); pump (50);
                    return n;
                };
                engine.setSongShift (song, 3, false);
                engine.setSongTransposeTrack (song, true);
                const int moved = playedNote();
                auto stayDef = engine.getSongs()[(size_t) song].stems[0];
                stayDef.followsKey = false;
                engine.setSongStem (song, 0, stayDef);
                const int stayed = playedNote();
                std::printf ("     the files shifted +3: a file that moves plays %d, one that stays in key %d\n", moved, stayed);
                CHECK (moved == 70 && stayed == 67);
                stayDef.followsKey = true;
                engine.setSongStem (song, 0, stayDef);
                engine.setSongTransposeTrack (song, false);
                engine.setSongShift (song, 0, false);
                for (int i = 0; i < 400 && ! engine.isTrackReady(); ++i) pump (10);

                TemporaryFile sf (".stagerig.json");
                CHECK (engine.captureSetup().saveToFile (sf.getFile()).wasOk());
                Setup back4;
                CHECK (Setup::loadFromFile (sf.getFile(), back4).wasOk());
                const auto& tpd = back4.inputs[(size_t) track].programs[(size_t) tp];
                CHECK (tpd.slots.size() == 2 && tpd.slots[1].isExternal() && tpd.slots[1].hears (5) && ! tpd.slots[1].hears (1)
                       && tpd.slots[0].isGm() && ! tpd.slots[0].hears (5) && tpd.slots[0].hears (1)
                       && back4.songs[(size_t) song].programFor (track) == tp);
                engine.removeSong (song);
            }
            engine.setInputChannel (0, oldChannel);
            virt->stop();
        }
    }


    // ---- keyboards: knobs, buttons, a screen and lights ----------------------
    {
        struct FakeSurface : public ControlSurface
        {
            std::vector<SurfaceView> views;
            std::vector<Touch> queued;
            String getName() const override             { return "Fake"; }
            String getKeysPortName() const override     { return "Fake keys"; }
            String getLanguage() const override         { return "a test's"; }
            bool isConnected() const override           { return true; }
            bool hasScreen() const override             { return true; }
            void show (const SurfaceView& v) override   { views.push_back (v); }
            void takeTouches (std::vector<Touch>& out) override { out.insert (out.end(), queued.begin(), queued.end()); queued.clear(); }
        };
        ControlMapLibrary library (scratchDir.getChildFile ("Controller setups"));
        {
            // A layout file that arrives in the folder from elsewhere (dropped in, edited by hand) is seen without a restart.
            ControlMap dropped;
            dropped.name = "Dropped in"; dropped.pluginName = synth.name; dropped.pluginManufacturer = synth.manufacturerName;
            ControlPage pg; pg.name = "Only"; dropped.pages.push_back (pg);
            CHECK (! library.reloadIfChanged());                                      // nothing changed since it was loaded
            CHECK (dropped.saveToFile (library.getFolder().getChildFile ("Dropped in.stagerig-controls")).wasOk());
            CHECK (library.find (synth, "Dropped in") == nullptr);                   // not until it looks
            CHECK (library.reloadIfChanged() && library.find (synth, "Dropped in") != nullptr);
            CHECK (! library.reloadIfChanged());
            library.getFolder().getChildFile ("Dropped in.stagerig-controls").deleteFile();
            CHECK (library.reloadIfChanged() && library.find (synth, "Dropped in") == nullptr);
        }
        SurfaceHub hub (engine, library, settings, /*lookForKeyboards*/ false);
        auto owned = std::make_unique<FakeSurface>();
        auto* fake = owned.get();
        hub.addSurfaceForTesting (std::move (owned));
        auto button = [] (const String& id, bool down) { ControlSurface::Touch t; t.type = ControlSurface::Touch::button; t.id = id; t.down = down; return t; };

        const int keepProgram = engine.getSetup().inputs[0].currentProgram;
        const int ch = jmax (1, engine.getSetup().inputs[0].channel);
        String err;
        for (int p : { 100, 101, 102, 103, 110 }) engine.clearProgram (0, p);
        engine.selectProgram (0, 103); settle();
        CHECK (engine.addSlot (0, 103, synth, err)); settle();
        CHECK (engine.addSlot (0, 103, synth, err)); settle();
        engine.setSlotKeyRange (0, 103, 0, 0, 59);
        engine.setSlotKeyRange (0, 103, 1, 60, 127);
        engine.selectProgram (0, 100); settle();
        CHECK (engine.addSlot (0, 100, synth, err)); settle();
        engine.setProgramName (0, 100, "Lead");
        for (int i = 0; i < 100 && ! engine.isPluginAlive (0, 100, 0); ++i) pump (20);

        hub.tick();
        CHECK (! fake->views.empty());
        if (! fake->views.empty())
        {
            const auto v = fake->views.back();
            std::printf ("     screen: %s | %s | %s | page %s (%d of %d) | knob 1 %s = %s\n", v.inputName.toRawUTF8(), v.programName.toRawUTF8(),
                         v.instrument.toRawUTF8(), v.pageName.toRawUTF8(), v.page + 1, v.pageCount, v.knobNames[0].toRawUTF8(), v.knobValues[0].toRawUTF8());
            CHECK (v.program == 100 && v.programName == "Lead" && v.instrument == synth.name);
            CHECK (v.pageCount >= 1 && v.pageName == "Front panel" && v.knobNames[0].isNotEmpty() && v.knobValues[0].isNotEmpty());
            // One instrument on every key: the whole keyboard in its colour, dimly.
            CHECK (v.keyColours[0] != 0 && v.keyColours[0] == v.keyColours[127] && v.keyColours[60] == v.keyColours[0]);
        }
        const auto before = fake->views.size();
        hub.tick();
        CHECK (fake->views.size() == before);      // nothing changed: nothing sent

        // A maker's NKS pages, for an instrument with no setup of ours: the keyboard's knobs take them.
        if (auto* live = engine.getPlugin (0, 100, 0); live != nullptr && live->getParameters().size() >= 3)
        {
            using Bytes = std::vector<uint8>;
            auto str = [] (const String& t) { Bytes b; const auto u = t.toStdString(); b.push_back (0xd9); b.push_back ((uint8) u.size()); b.insert (b.end(), u.begin(), u.end()); return b; };
            auto cat = [] (uint8 head, std::vector<Bytes> parts) { Bytes b { head }; for (auto& p : parts) b.insert (b.end(), p.begin(), p.end()); return b; };
            const auto& ps = live->getParameters();
            const auto knobs = cat (0x92, { cat (0x83, { str ("id"), Bytes { 0xce, 0x70, 0, 0, 1 }, str ("name"), str (ps[2].name), str ("section"), str ("Tone") }),
                                            cat (0x82, { str ("id"), Bytes { 0xce, 0x70, 0, 0, 2 }, str ("name"), str (ps[1].name) }) });
            auto chunk = [] (const char* id, const Bytes& data)
            {
                Bytes c { (uint8) id[0], (uint8) id[1], (uint8) id[2], (uint8) id[3] };
                const auto n = data.size() + 4;
                for (int i = 0; i < 4; ++i) c.push_back ((uint8) (n >> (8 * i)));
                c.insert (c.end(), { 1, 0, 0, 0 });
                c.insert (c.end(), data.begin(), data.end());
                if (n & 1) c.push_back (0);
                return c;
            };
            Bytes body { 'N', 'I', 'K', 'S' };
            for (const auto& c : { chunk ("NISI", cat (0x83, { str ("name"), str ("Init"), str ("vendor"), str (synth.manufacturerName), str ("bankchain"), cat (0x91, { str (synth.name) }) })),
                                   chunk ("NICA", cat (0x81, { str ("ni8"), cat (0x91, { knobs }) })) })
                body.insert (body.end(), c.begin(), c.end());
            Bytes file { 'R', 'I', 'F', 'F' };
            for (int i = 0; i < 4; ++i) file.push_back ((uint8) (body.size() >> (8 * i)));
            file.insert (file.end(), body.begin(), body.end());
            const auto nksDir = scratchDir.getChildFile ("NKS presets");
            nksDir.createDirectory();
            CHECK (nksDir.getChildFile ("Init.nksf").replaceWithData (file.data(), file.size()));

            ControlMapLibrary withNks (scratchDir.getChildFile ("Controller setups (NKS)"));
            withNks.startNksSearch ({ nksDir });
            CHECK (withNks.waitForNks (10000));
            SurfaceHub nksHub (engine, withNks, settings, /*lookForKeyboards*/ false);
            const auto layout = nksHub.layoutFor (0, 100, 0);
            CHECK (layout.fromNks && ! layout.map.has_value() && layout.pages.size() == 1 && layout.pages[0].name == "Tone");
            if (! layout.pages.empty())
                CHECK (layout.pages[0].knobs[0].paramIndex == ps[2].index && layout.pages[0].knobs[1].paramIndex == ps[1].index
                       && layout.pages[0].knobs[2].paramIndex < 0);
            CHECK (! hub.layoutFor (0, 100, 0).fromNks);      // a library without them: the front panel, as before
            nksDir.deleteRecursively();
        }

        // The programs around this one, for a keyboard that names them; choosing one, and an instrument, from it.
        {
            const auto v = fake->views.back();
            CHECK (v.bankFirst == 96 && v.bankNames[4] == "Lead" && v.bankNames[7] == "Sound 103" && v.bankNames[5].isEmpty());
            CHECK (v.programAfter && v.pluginNames.size() == 1 && v.focusPlugin == 0 && v.knobLevels[0] >= 0.0f);
            ControlSurface::Touch t;
            t.type = ControlSurface::Touch::program; t.index = 7;
            fake->queued.push_back (t);
            hub.tick(); settle();
            CHECK (engine.getSetup().inputs[0].currentProgram == 103);
            t.type = ControlSurface::Touch::instrument; t.index = 1;
            fake->queued.push_back (t);
            hub.tick();
            CHECK (hub.getFocusSlot (0) == 1 && fake->views.back().focusPlugin == 1 && fake->views.back().pluginNames.size() == 2);
            t.type = ControlSurface::Touch::action; t.index = SurfaceControls::programDown;
            fake->queued.push_back (t);
            hub.tick(); settle();
            CHECK (engine.getSetup().inputs[0].currentProgram == 100);     // past the empty 101 and 102

            // Eight at a time: 108 is empty, so the first of 104..111 with something in it; and back among 96..103.
            engine.selectProgram (0, 110); settle();
            CHECK (engine.addSlot (0, 110, synth, err)); settle();
            engine.selectProgram (0, 100); settle();
            hub.tick();
            CHECK (fake->views.back().bankAfter);
            t.type = ControlSurface::Touch::action; t.index = SurfaceControls::programBankUp;
            fake->queued.push_back (t);
            hub.tick(); settle();
            CHECK (engine.getSetup().inputs[0].currentProgram == 110);
            hub.tick();
            CHECK (fake->views.back().bankFirst == 104 && fake->views.back().bankBefore && ! fake->views.back().bankAfter);
            hub.doAction (0, SurfaceControls::programBankUp); settle();
            CHECK (engine.getSetup().inputs[0].currentProgram == 110);     // nothing further on
            hub.doAction (0, SurfaceControls::programBankDown); settle();
            {
                const auto& in = engine.getSetup().inputs[0];
                CHECK (in.currentProgram >= 96 && in.currentProgram < 104 && ! in.programs[(size_t) in.currentProgram].isEmpty());
            }
            engine.selectProgram (0, 100); settle();
            for (int i = 0; i < 100 && ! engine.isPluginAlive (0, 100, 0); ++i) pump (20);
            hub.tick();
        }

        // A knob of the keyboard moves the parameter it shows.
        const auto layout = hub.layoutFor (0, 100, 0);
        CHECK (! layout.pages.empty() && ! layout.map.has_value());
        auto* plug = engine.getPlugin (0, 100, 0);
        const int p0 = layout.pages.empty() ? -1 : layout.pages[0].knobs[0].paramIndex;
        const int p1 = layout.pages.empty() ? -1 : layout.pages[0].knobs[1].paramIndex;
        CHECK (p0 >= 0 && p1 >= 0 && plug != nullptr);
        if (p0 >= 0 && p1 >= 0 && plug != nullptr)
        {
            CHECK (plug->setParameterValue (p0, 0.5f)); render (engine, 2); pump (50);
            ControlSurface::Touch t; t.type = ControlSurface::Touch::knob; t.index = 0; t.amount = 0.1f;
            fake->queued.push_back (t); fake->queued.push_back (t);
            hub.tick(); render (engine, 2); pump (50);
            float got = -1.0f; plug->fetchParameterValue (p0, got);
            std::printf ("     knob 1 turned twice by a tenth from 0.5: %.3f\n", got);
            CHECK (std::abs (got - 0.7f) < 0.02f);

            // A knob taught on the input, sending where it is: CC 74 at the top puts knob 2 at the top.
            SurfaceControls c; c.knobCC[1] = 74;
            engine.setInputControls (0, c);
            engine.injectMidi (0, MidiMessage::controllerEvent (ch, 74, 127)); pump (60);
            hub.tick(); render (engine, 2); pump (50);
            got = -1.0f; plug->fetchParameterValue (p1, got);
            std::printf ("     knob 2 taught as CC 74, sent 127: %.3f\n", got);
            CHECK (got > 0.98f);
            // ... and endless: steps around 64.
            c.knobsRelative = true;
            engine.setInputControls (0, c);
            for (int i = 0; i < 10; ++i) engine.injectMidi (0, MidiMessage::controllerEvent (ch, 74, 63));    // ten steps to the left
            pump (60); hub.tick(); render (engine, 2); pump (50);
            got = -1.0f; plug->fetchParameterValue (p1, got);
            std::printf ("     ten steps to the left: %.3f\n", got);
            CHECK (std::abs (got - 0.9f) < 0.02f);
        }

        // Buttons are taught by pressing them: a controller, and a keyboard's own button.
        String taughtAs;
        hub.learn (0, 100 + SurfaceControls::programUp, [&taughtAs] (const String& w) { taughtAs = w; });
        CHECK (hub.isLearning());
        engine.injectMidi (0, MidiMessage::controllerEvent (ch, 105, 127)); pump (60);
        CHECK (taughtAs == "CC 105" && ! hub.isLearning());
        CHECK (engine.getSetup().inputs[0].controls.buttons[SurfaceControls::programUp] == "cc:105");
        CHECK (engine.getSetup().inputs[0].controls.knobCC[1] == 74);       // the knob is still taught
        hub.learn (0, 100 + SurfaceControls::programDown, [&taughtAs] (const String& w) { taughtAs = w; });
        fake->queued.push_back (button ("fk:7", true));
        hub.tick();
        CHECK (engine.getSetup().inputs[0].controls.buttons[SurfaceControls::programDown] == "fk:7" && taughtAs == "fk:7");

        // Next program passes over the empty ones; the release does nothing.
        engine.injectMidi (0, MidiMessage::controllerEvent (ch, 105, 127)); pump (60);
        engine.injectMidi (0, MidiMessage::controllerEvent (ch, 105, 0)); pump (60);
        settle();
        CHECK (engine.getSetup().inputs[0].currentProgram == 103);
        for (int i = 0; i < 100 && ! (engine.isPluginAlive (0, 103, 0) && engine.isPluginAlive (0, 103, 1)); ++i) pump (20);
        hub.tick();
        CHECK (hub.getFocusSlot (0) == 0);
        {
            const auto v = fake->views.back();
            // A split: each half in its instrument's colour.
            CHECK (v.program == 103 && v.keyColours[30] != 0 && v.keyColours[90] != 0 && v.keyColours[30] != v.keyColours[90]);
        }
        hub.doAction (0, SurfaceControls::instrumentNext);
        CHECK (hub.getFocusSlot (0) == 1);
        hub.doAction (0, SurfaceControls::instrumentNext);
        CHECK (hub.getFocusSlot (0) == 0);
        const int pages = (int) hub.layoutFor (0, 103, 0).pages.size();
        hub.doAction (0, SurfaceControls::pageUp);
        CHECK (hub.getFocusPage (0) == (pages > 1 ? 1 : 0));
        hub.doAction (0, SurfaceControls::pageDown); hub.doAction (0, SurfaceControls::pageDown);
        CHECK (hub.getFocusPage (0) == 0);
        // The keyboard's own button, taught as Previous program: back to 100.
        fake->queued.push_back (button ("fk:7", true));
        fake->queued.push_back (button ("fk:7", false));
        hub.tick(); settle();
        CHECK (engine.getSetup().inputs[0].currentProgram == 100);

        // A controller setup: its page, its names, its keys.
        if (plug != nullptr && p0 >= 0)
        {
            ControlMap m;
            m.pluginName = synth.name; m.pluginManufacturer = synth.manufacturerName; m.name = "Bright lead";
            ControlPage page; page.name = "Mine";
            page.knobs.push_back ({ plug->getParameters()[(size_t) p0].id, plug->getParameters()[(size_t) p0].name, "Brightness" });
            page.knobs.push_back ({ {}, plug->getParameters()[(size_t) p1].name, {} });     // found by its name
            m.pages.push_back (page);
            m.keys.push_back ({ 36, 40, 0xff3c3c, "Keyswitches" });
            CHECK (library.save (m).wasOk());
            hub.libraryChanged();
            hub.tick();
            auto v = fake->views.back();
            std::printf ("     with a setup: %s | page %s | knob 1 %s, knob 2 %s\n", v.instrument.toRawUTF8(), v.pageName.toRawUTF8(), v.knobNames[0].toRawUTF8(), v.knobNames[1].toRawUTF8());
            CHECK (v.instrument == synth.name + ": Bright lead" && v.pageName == "Mine" && v.pageCount == 1);
            CHECK (v.knobNames[0] == "Brightness" && v.knobNames[1] == plug->getParameters()[(size_t) p1].name && v.knobNames[2].isEmpty());
            CHECK (hub.layoutFor (0, 100, 0).pages[0].knobs[1].paramIndex == p1);
            CHECK (v.keyColours[36] == 0xff3c3c && v.keyColours[40] == 0xff3c3c && v.keyColours[41] != 0xff3c3c && v.keyColours[35] != 0xff3c3c);
            // The transpose moves the key that plays a keyswitch: the lights move with it.
            engine.setTranspose (2);
            hub.tick();
            v = fake->views.back();
            CHECK (v.keyColours[34] == 0xff3c3c && v.keyColours[38] == 0xff3c3c && v.keyColours[39] != 0xff3c3c);
            engine.setTranspose (0);
            // "-": no setup for this instrument, though there is one for the plugin.
            engine.setSlotControlMap (0, 100, 0, "-");
            hub.tick();
            CHECK (fake->views.back().pageName == "Front panel");
            engine.setSlotControlMap (0, 100, 0, {});
            hub.tick();
            CHECK (fake->views.back().pageName == "Mine");

            // The Learn window hears a keyboard's own knobs and buttons, and they do nothing else meanwhile.
            int heardKnob = -1; String heardButton;
            const int before = engine.getSetup().inputs[0].currentProgram;
            hub.caught = [&] (int, int k, const String& b) { if (k >= 0) heardKnob = k; else heardButton = b; };
            { ControlSurface::Touch t; t.type = ControlSurface::Touch::knob; t.index = 2; t.amount = 0.3f; fake->queued.push_back (t); }
            fake->queued.push_back (button ("fk:7", true));
            fake->queued.push_back (button ("fk:7", false));
            hub.tick(); settle();
            CHECK (heardKnob == 2 && heardButton == "fk:7");
            CHECK (engine.getSetup().inputs[0].currentProgram == before);
            hub.caught = nullptr;

            // It puts a setting on that knob in the setup in use, and leaves the other knobs alone.
            const ControlKnob body { plug->getParameters()[(size_t) p1].id, plug->getParameters()[(size_t) p1].name, "Body" };
            CHECK (hub.putOnKnob (0, 100, 0, 2, body).isEmpty());
            hub.tick();
            v = fake->views.back();
            CHECK (v.pageName == "Mine" && v.knobNames[0] == "Brightness" && v.knobNames[2] == "Body");
            CHECK (hub.layoutFor (0, 100, 0).pages[0].knobs[2].paramIndex == p1);
            CHECK (library.find (synth, "Bright lead") != nullptr && library.find (synth, "Bright lead")->pages[0].knobs[2].label == "Body");
            CHECK (hub.putOnKnob (0, 100, 0, 99, body).isNotEmpty() && hub.putOnKnob (0, 100, 50, 2, body).isNotEmpty());
        }

        // The Launchkey's messages, from Novation's guide.
        {
            const auto open = LaunchkeyMk4::openingMessages (false);
            CHECK (open.size() >= 4 && open[0].getRawDataSize() == 3 && open[0].getRawData()[0] == 0x9f && open[0].getRawData()[1] == 0x0c && open[0].getRawData()[2] == 0x7f);
            CHECK (LaunchkeyMk4::closingMessages()[0].getRawData()[2] == 0x00);
            SurfaceView v; v.inputName = "Upper"; v.program = 7; v.programName = "Strings"; v.instrument = "Synth";
            v.pageName = "Sound"; v.pageCount = 1; v.knobNames[0] = "Cutoff"; v.knobValues[0] = "50%";
            const auto first = LaunchkeyMk4::screenMessages (v, nullptr, false);
            bool allSysEx = ! first.empty(), titled = false;
            for (const auto& m : first)
            {
                const auto* d = m.getRawData();
                allSysEx = allSysEx && m.isSysEx() && d[1] == 0x00 && d[2] == 0x20 && d[3] == 0x29 && d[4] == 0x02 && d[5] == 0x14 && d[6] == 0x06;
                if (d[7] == 0x20 && d[8] == 0x00) titled = String::fromUTF8 ((const char*) d + 9, m.getRawDataSize() - 10) == "Upper  007";
            }
            CHECK (allSysEx && titled);
            auto moved = v; moved.knobValues[0] = "51%";
            const auto next = LaunchkeyMk4::screenMessages (moved, &v, false);
            CHECK (next.size() == 1 && next[0].getRawData()[7] == 0x15 && next[0].getRawData()[8] == 0x01);    // knob 1's value, and nothing else
            CHECK (LaunchkeyMk4::screenMessages (v, nullptr, true)[0].getRawData()[5] == 0x13);               // a Mini
            ControlSurface::Touch t;
            CHECK (LaunchkeyMk4::parse (MidiMessage::controllerEvent (16, 0x16, 66), t) && t.type == ControlSurface::Touch::knob && t.index == 1 && std::abs (t.amount - 0.02f) < 1e-6f);
            CHECK (LaunchkeyMk4::parse (MidiMessage::controllerEvent (15, 0x55, 127), t) && t.type == ControlSurface::Touch::knobTouch && t.index == 0 && t.down);
            CHECK (LaunchkeyMk4::parse (MidiMessage::controllerEvent (16, 0x66, 127), t) && t.type == ControlSurface::Touch::button && t.id == "lk:102" && t.down);
            CHECK (! LaunchkeyMk4::parse (MidiMessage::controllerEvent (16, 0x06, 50), t));        // a fader
            CHECK (LaunchkeyMk4::parse (MidiMessage::noteOn (1, 40, (uint8) 100), t) && t.id == "lk:n40" && t.down);
        }

        // Native Instruments' DAW protocol (S MK2/MK3, A, M), as ReaKontrol speaks it.
        {
            String keys;
            CHECK (KompleteKontrolDaw::modelFor ("Komplete Kontrol DAW - 1", keys) == "Komplete Kontrol (DAW)" && keys == "KOMPLETE KONTROL");
            CHECK (KompleteKontrolDaw::modelFor ("Native Instruments - KONTROL S61 MK3 - DAW", keys) == "Komplete Kontrol S61 MK3" && keys == "S61 MK3");
            CHECK (KompleteKontrolDaw::modelFor ("MIDIIN2 (KONTROL S49 MK3)", keys) == "Komplete Kontrol S49 MK3");
            CHECK (KompleteKontrolDaw::modelFor ("MIDIOUT2 (KONTROL S49 MK3)", keys) == "Komplete Kontrol S49 MK3");
            CHECK (KompleteKontrolDaw::modelFor ("Komplete Kontrol A DAW", keys) == "Komplete Kontrol A" && KompleteKontrolDaw::modelFor ("Komplete Kontrol M DAW", keys) == "Komplete Kontrol M");
            CHECK (KompleteKontrolDaw::modelFor ("KOMPLETE KONTROL - 1", keys).isEmpty());      // an MK2's keys, beside its DAW port
            CHECK (KompleteKontrolDaw::modelFor ("KONTROL S88 MK3", keys).isEmpty());          // its keys, not its DAW port
            CHECK (KompleteKontrolDaw::modelFor ("KOMPLETE KONTROL S88", keys).isEmpty());     // an MK1
            const auto h = KompleteKontrolDaw::hello();
            CHECK (h.getRawDataSize() == 3 && h.getRawData()[0] == 0xbf && h.getRawData()[1] == 0x01 && h.getRawData()[2] == 4);
            CHECK (KompleteKontrolDaw::goodbye().getRawData()[1] == 0x02);
            // Answered, the keyboard is told the tracks run across; an S MK3 (version 4) is asked for high-resolution knob turns too.
            {
                const uint8 orientation[] = { 0xf0, 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00, 0x03, 0x01, 0x00,
                                              't', 'r', 'a', 'c', 'k', '_', 'o', 'r', 'i', 'e', 'n', 't', 'a', 't', 'i', 'o', 'n', 0xf7 };
                const auto mk2 = KompleteKontrolDaw::connectedMessages (2), mk3 = KompleteKontrolDaw::connectedMessages (4);
                CHECK (mk2.size() == 1 && mk2[0].getRawDataSize() == (int) sizeof (orientation) && std::memcmp (mk2[0].getRawData(), orientation, sizeof (orientation)) == 0);
                CHECK (mk3.size() == 2 && std::memcmp (mk3[0].getRawData(), orientation, sizeof (orientation)) == 0
                       && mk3[1].getRawDataSize() == 3 && mk3[1].getRawData()[0] == 0xbf && mk3[1].getRawData()[1] == 0x06 && mk3[1].getRawData()[2] == 1);
            }

            SurfaceView v; v.program = 9; v.programName = "Strings"; v.bankFirst = 8;
            v.bankNames[0] = "Piano"; v.bankNames[1] = "Strings"; v.programBefore = true; v.bankAfter = true;
            v.pluginNames.add ("Synth"); v.focusPlugin = 0; v.pageName = "Sound"; v.pageCount = 2;
            v.knobNames[0] = "Cutoff"; v.knobValues[0] = "50%"; v.knobLevels[0] = 0.5f;
            auto find = [] (const std::vector<MidiMessage>& ms, int command, int index) -> const MidiMessage*
            {
                for (const auto& m : ms)
                    if (m.isSysEx() && m.getSysExDataSize() >= 12 && m.getSysExData()[9] == command && m.getSysExData()[11] == index) return &m;
                return nullptr;
            };
            auto text = [] (const MidiMessage* m) { return m == nullptr ? String ("<none>") : String::fromUTF8 ((const char*) m->getSysExData() + 12, m->getSysExDataSize() - 12); };
            const auto first = KompleteKontrolDaw::screenMessages (v, nullptr, { 2, true });
            const uint8 header[] = { 0xf0, 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00 };
            CHECK (find (first, 0x48, 1) != nullptr && std::memcmp (find (first, 0x48, 1)->getRawData(), header, sizeof (header)) == 0);
            CHECK (text (find (first, 0x48, 0)) == "Piano" && text (find (first, 0x48, 1)) == "Strings");       // the programs, by name
            CHECK (find (first, 0x40, 2) != nullptr && find (first, 0x40, 2)->getSysExData()[10] == 0);          // an empty one: no track
            const auto* sel = find (first, 0x42, 1);
            CHECK (sel != nullptr && sel->getSysExData()[10] == 1);
            CHECK (text (find (first, 0x72, 0)) == "Cutoff" && text (find (first, 0x73, 0)) == "50%" && text (find (first, 0x75, 0)) == "Sound");
            CHECK (find (first, 0x72, 1) != nullptr && find (first, 0x72, 1)->getSysExDataSize() == 12 && find (first, 0x75, 1) == nullptr);   // an empty knob: no name, no section
            CHECK (find (first, 0x71, 0) == nullptr && find (first, 0x76, 0) == nullptr);                        // plugin names and the preset: an S MK3's only
            bool presetLit = false;
            for (const auto& m : first) presetLit = presetLit || (m.isController() && m.getControllerNumber() == 0x36);
            CHECK (! presetLit);
            const auto mk3 = KompleteKontrolDaw::screenMessages (v, nullptr, { 4, true });
            CHECK (text (find (mk3, 0x76, 0)) == "Strings" && text (find (mk3, 0x71, 0)) == "Synth" && find (mk3, 0x70, 0) != nullptr);
            for (const auto& m : mk3) presetLit = presetLit || (m.isController() && m.getControllerNumber() == 0x36 && m.getControllerValue() == 1);
            CHECK (presetLit);
            bool navTracks = false;
            for (const auto& m : first)
                if (m.isController() && m.getChannel() == 16 && m.getControllerNumber() == 0x30) navTracks = m.getControllerValue() == 1;   // previous only
            CHECK (navTracks);
            // The bank arrows: lit for the next eight programs in the mixer view, for the next knob page in the plugin view.
            auto banksLit = [] (const std::vector<MidiMessage>& ms)
            {
                int lit = -1;
                for (const auto& m : ms)
                    if (m.isController() && m.getChannel() == 16 && m.getControllerNumber() == 0x31) lit = m.getControllerValue();
                return lit;
            };
            CHECK (banksLit (first) == 2);
            v.bankAfter = false;
            CHECK (banksLit (KompleteKontrolDaw::screenMessages (v, nullptr, { 2, true })) == 0);
            CHECK (banksLit (KompleteKontrolDaw::screenMessages (v, nullptr, { 2, false })) == 2);     // page 1 of 2
            CHECK (find (KompleteKontrolDaw::screenMessages (v, nullptr, { 4, true }), 0x71, 0) != nullptr);
            auto turned = v; turned.knobValues[0] = "51%"; turned.knobLevels[0] = 0.51f;
            const auto next = KompleteKontrolDaw::screenMessages (turned, &v, { 2, true });
            CHECK (next.size() == 4 && find (next, 0x48, 0) == nullptr && text (find (next, 0x73, 0)) == "51%");   // the value, nothing more

            ControlSurface::Touch t;
            KompleteKontrolDaw::Heard heard;
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x01, 4), t, heard) && heard.version == 4);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x30, 127), t, heard) && t.type == ControlSurface::Touch::action && t.index == SurfaceControls::programDown);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x30, 1), t, heard) && t.index == SurfaceControls::programUp);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x31, 1), t, heard) && t.index == SurfaceControls::programBankUp);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x31, 127), t, heard) && t.index == SurfaceControls::programBankDown);
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x05, 1), t, heard) && ! heard.banksForPrograms);   // the plugin view
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x31, 1), t, heard) && t.index == SurfaceControls::pageUp);
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x05, 0), t, heard) && heard.banksForPrograms);     // the mixer view
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x42, 3), t, heard) && t.type == ControlSurface::Touch::program && t.index == 3);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x52, 125), t, heard) && t.type == ControlSurface::Touch::knob && t.index == 2
                   && std::abs (t.amount + 3.0f / 1016.0f) < 1e-6f);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x10, 1), t, heard) && t.type == ControlSurface::Touch::button && t.id == "ni:16" && t.down);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x14, 0), t, heard) && t.id == "ni:20" && t.down);   // a press whatever the value: no release is sent
            // The mute and solo buttons say which track in the value; the 4D encoder's up, down and turns say a direction.
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x43, 0), t, heard) && t.type == ControlSurface::Touch::button && t.id == "ni:mute0" && t.down);
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x44, 3), t, heard) && t.id == "ni:solo3");
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x44, 8), t, heard));
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x32, 1), t, heard) && t.id == "ni:50+");
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x32, 127), t, heard) && t.id == "ni:50-");
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x34, 1), t, heard) && t.id == "ni:52+");
            CHECK (KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x64, 127), t, heard) && t.id == "ni:100-");
            CHECK (SurfaceHub::describeControl ("ni:mute0") == "Komplete Kontrol mute button 1 (DAW)" && SurfaceHub::describeControl ("ni:solo3") == "Komplete Kontrol solo button 4 (DAW)"
                   && SurfaceHub::describeControl ("ni:50-") == "Komplete Kontrol wheel 50 back (DAW)" && SurfaceHub::describeControl ("ni:16") == "Komplete Kontrol button 16 (DAW)");
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (16, 0x58, 1), t, heard));        // shift and a knob: a pan, not the knobs'
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::controllerEvent (1, 0x30, 1), t, heard));         // another channel: not the protocol
            // A knob's turn at high resolution: the value says what it was over (0 a volume, 1 a pan, 2 a plugin's parameter).
            const uint8 hi[] = { 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00, 0x7f, 0x02, 0x05, 0x7f, 0x7f };   // knob 6, one step back
            CHECK (KompleteKontrolDaw::parse (MidiMessage::createSysExMessage (hi, (int) sizeof (hi)), t, heard) && t.type == ControlSurface::Touch::knob
                   && t.index == 5 && t.amount < 0.0f && t.amount > -0.001f);
            const uint8 hiVolume[] = { 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00, 0x7f, 0x00, 0x03, 0x01, 0x00 };   // knob 4 in the mixer view, one step on
            CHECK (KompleteKontrolDaw::parse (MidiMessage::createSysExMessage (hiVolume, (int) sizeof (hiVolume)), t, heard) && t.type == ControlSurface::Touch::knob
                   && t.index == 3 && std::abs (t.amount - 1.0f / 8191.0f) < 1e-7f);
            const uint8 hiPan[] = { 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00, 0x7f, 0x01, 0x03, 0x01, 0x00 };      // its pan: not the knobs'
            CHECK (! KompleteKontrolDaw::parse (MidiMessage::createSysExMessage (hiPan, (int) sizeof (hiPan)), t, heard));
            const uint8 plugin[] = { 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00, 0x70, 0x00, 0x02 };                 // the third plugin chosen
            CHECK (KompleteKontrolDaw::parse (MidiMessage::createSysExMessage (plugin, (int) sizeof (plugin)), t, heard) && t.type == ControlSurface::Touch::instrument && t.index == 2);
        }

        // The Komplete Kontrol MK1's light guide and controls, as the keyboard showed them.
        {
            const auto* s88 = KompleteKontrolMk1::modelFor (0x1410);
            CHECK (s88 != nullptr && s88->keys == 88 && s88->lowestNote == 21 && KompleteKontrolMk1::modelFor (0x1630) == nullptr);
            std::array<uint32, 128> colours {};
            colours[21] = 0xff0000; colours[108] = 0x0000ff; colours[60] = 0x808080;
            const auto r = KompleteKontrolMk1::lightReport (colours, *s88);
            CHECK (r.size() == 265 && r[0] == 0x82 && r[1] == 127 && r[2] == 0 && r[3] == 0);
            CHECK (r[1 + 87 * 3 + 2] == 127 && r[1 + 39 * 3] == 64);
            uint8 a[37] = {}, b[37] = {};
            a[6] = (uint8) (990 & 0xff); a[7] = (uint8) (990 >> 8);
            b[6] = 5; b[7] = 0;                          // knob 1 round past 999: fifteen steps on
            b[0] = 0x08;                                 // button 3 pressed
            b[3] = 0x01;                                 // knob 1 touched (bit 24)
            std::vector<ControlSurface::Touch> found;
            KompleteKontrolMk1::compareReports (a, b, 37, found);
            bool press = false, touch = false, turn = false;
            for (const auto& t : found)
            {
                press = press || (t.type == ControlSurface::Touch::button && t.id == "kk:b3" && t.down);
                touch = touch || (t.type == ControlSurface::Touch::knobTouch && t.index == 0 && t.down);
                turn  = turn  || (t.type == ControlSurface::Touch::knob && t.index == 0 && std::abs (t.amount - 0.015f) < 1e-6f);
            }
            CHECK (press && touch && turn && found.size() == 3);

            // Its nine screens, as the S88 showed them: a line across all nine a report.
            CHECK (KompleteKontrolMk1::fitWords ("Filter Cutoff", 8) == "FltrCtff" && KompleteKontrolMk1::fitWords ("Reverb Mix", 8) == "Revrb Mx"
                   && KompleteKontrolMk1::fitWords ("  Bass ", 8) == "Bass" && KompleteKontrolMk1::fitWords ("1234.5 Hz", 8) == "1234.5Hz");
            SurfaceView sv;
            sv.program = 7; sv.programName = "Grand Piano Ballad";
            sv.knobNames[0] = "Filter Cutoff"; sv.knobValues[0] = String (CharPointer_UTF8 ("\xc3\xa9t\xc3\xa9")); sv.knobLevels[0] = 1.0f;
            sv.knobLevels[1] = 0.0f;
            const auto lines = KompleteKontrolMk1::screenReports (sv);
            auto glyphAt = [&] (int line, int screen, int letter)
            {
                const auto* p = lines[(size_t) line].data() + 9 + screen * 16 + letter * 2;
                return p[0] | (p[1] << 8);
            };
            const uint8 head[] = { 0xe0, 0x00, 0x00, 0x02, 0x00, 0x48, 0x00, 0x01, 0x00 };
            CHECK (lines[0].size() == 249 && std::memcmp (lines[2].data(), head, sizeof (head)) == 0 && lines[0][3] == 0 && lines[1][3] == 1);
            CHECK (glyphAt (1, 0, 0) == 0x10fb && glyphAt (2, 0, 0) == 0x523f);       // "Grand Pn" over "Ballad"
            CHECK (glyphAt (1, 1, 0) == 0x18c3 && glyphAt (2, 1, 0) == 0x2860);       // "FltrCtff" over "ete": accents dropped
            CHECK (lines[0][9 + 16] == 0x07 && lines[0][9 + 16 + 15] == 0x03);        // a full knob: every bar
            CHECK (lines[0][9 + 32] == 0x04 && lines[0][9 + 34] == 0x00);             // at the bottom: only the frame
            CHECK (lines[0][9] == 0x00 && glyphAt (1, 3, 0) == 0);                    // one page; no knob 3
            sv.programName = "Program 007"; sv.pageCount = 3; sv.page = 2; sv.pageName = "Effects";
            const auto paged = KompleteKontrolMk1::screenReports (sv);
            CHECK (paged[2][9] == 0xff && paged[2][10] == 0x24 && paged[0][9] == 0x07);   // "007" below "Program"; the last page's bars
            sv.programName = "Organ";
            CHECK (KompleteKontrolMk1::screenReports (sv)[2][9] == 0xf3);        // a short name leaves room for "Effects"
        }

        checkMidiCi();

        engine.setInputControls (0, {});
        engine.selectProgram (0, keepProgram); settle();
        for (int p : { 100, 101, 102, 103, 110 }) engine.clearProgram (0, p);
        settle();
    }

    // CLAP has to be loadable by the synchronous API, because that is the one
    // the out-of-process host calls. A format claiming it needs an unblocked
    // message thread is refused outright by JUCE with "cannot be instantiated
    // synchronously", which silently broke every CLAP plugin once already.
    {
        perf::ClapPluginFormat clap;
        PluginDescription anyClap;
        anyClap.pluginFormatName = perf::ClapPluginFormat::getFormatName();
        CHECK (! clap.requiresUnblockedMessageThreadDuringCreation (anyClap));

        // The format must be registered where the host looks for it, by name.
        AudioPluginFormatManager fm;
        addDefaultFormatsToManager (fm);
        fm.addFormat (new perf::ClapPluginFormat());
        bool foundClap = false;
        for (auto* f : fm.getFormats())
            if (f->getName() == perf::ClapPluginFormat::getFormatName())
                foundClap = true;
        CHECK (foundClap);

        // An identifier carries both path and plugin id, since one bundle can
        // hold several plugins; round-tripping it must not lose either.
        const auto id = perf::ClapPluginFormat::makeIdentifier ("/a/b/Thing.clap", "com.x.thing");
        CHECK (perf::ClapPluginFormat::pathFromIdentifier (id) == "/a/b/Thing.clap");
        CHECK (perf::ClapPluginFormat::pluginIdFromIdentifier (id) == "com.x.thing");
    }

    // Where distributions put plugins beside the places the formats name: Debian's multiarch folder, Fedora's lib64
    {
        const File root = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigDistroTest-" + String (Time::currentTimeMillis()));
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { root };
        const auto lib = root.getChildFile ("lib");
        lib.getChildFile ("x86_64-linux-gnu/lv2/calf.lv2").createDirectory();
        lib.getChildFile ("x86_64-linux-gnu/vst3").createDirectory();
        root.getChildFile ("lib64/lv2").createDirectory();
        lib.getChildFile ("lv2").createDirectory();                                  // the place the format names: not this function's
        const auto lv2 = perf::PluginHost::distributionPluginFolders ("LV2", { lib });
        CHECK (lv2.size() == 2 && lv2.contains (root.getChildFile ("lib64/lv2")) && lv2.contains (lib.getChildFile ("x86_64-linux-gnu/lv2")));
        const auto vst3 = perf::PluginHost::distributionPluginFolders ("VST3", { lib });
        CHECK (vst3.size() == 1 && vst3[0] == lib.getChildFile ("x86_64-linux-gnu/vst3"));
        CHECK (perf::PluginHost::distributionPluginFolders ("CLAP", { lib }).isEmpty() && perf::PluginHost::distributionPluginFolders ("SFZ", { lib }).isEmpty());
    }

    /* The watch on the plugin folders: a scan is wanted only for a plugin file
       never looked at, of the folder's format (a bridge's .dll link is not one);
       a folder of them one level down counts; a rig set up before the watch
       existed counts every plugin in its list as looked at. */
    {
        const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("StageRigWatchTest-" + String (Time::currentTimeMillis()));
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { dir };
        const auto vst3 = dir.getChildFile (".vst3"), clap = dir.getChildFile (".clap");
        vst3.getChildFile ("yabridge/Dexed.vst3").createDirectory();
        vst3.getChildFile ("Native.vst3").createDirectory();
        clap.createDirectory();
        clap.getChildFile ("Surge.clap").replaceWithText ("x");
        clap.getChildFile ("Surge.dll").replaceWithText ("x");
        Array<perf::PluginWatch::Folder> folders;
        folders.add (perf::PluginWatch::Folder { vst3, "VST3", ".vst3" });
        folders.add (perf::PluginWatch::Folder { clap, perf::ClapPluginFormat::getFormatName(), ".clap" });
        folders.add (perf::PluginWatch::Folder { dir.getChildFile (".vst"), "VST", ".so" });
        CHECK (perf::PluginWatch::pluginFiles (folders[0]).size() == 2 && perf::PluginWatch::pluginFiles (folders[1]).size() == 1);
        var empty (new DynamicObject());
        CHECK (perf::PluginWatch::formatsToScan (empty, folders) == StringArray ({ "VST3", "CLAP" }));
        CHECK (perf::PluginWatch::newFiles (empty, folders[1]) == StringArray (clap.getChildFile ("Surge.clap").getFullPathName()));
        // A rig that already knows its plugins: they count as looked at, and only what it does not know is new
        KnownPluginList list;
        PluginDescription d;
        d.name = "Dexed"; d.pluginFormatName = "VST3"; d.fileOrIdentifier = vst3.getChildFile ("yabridge/Dexed.vst3").getFullPathName(); d.uniqueId = 1;
        list.addType (d);
        list.addToBlacklist (vst3.getChildFile ("Native.vst3").getFullPathName());
        const auto seeded = perf::PluginWatch::recordFromList (list, folders);
        CHECK (perf::PluginWatch::formatsToScan (seeded, folders) == StringArray ({ "CLAP" }));
        clap.getChildFile ("Surge.clap").deleteFile();
        CHECK (perf::PluginWatch::formatsToScan (seeded, folders).isEmpty());        // a file gone is not a reason
        vst3.getChildFile ("New.vst3").createDirectory();
        CHECK (perf::PluginWatch::formatsToScan (seeded, folders) == StringArray ({ "VST3" }));
    }

    if (onlyPart.isEmpty())
    {
        checkOrganControls();
        checkLoudness();
    }
    return finished();
}
