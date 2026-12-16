/*  The makers' sounds (NKS presets) on real plugins: found for the right
    plugin, and loaded into it -- the plugin's state afterwards holds that
    sound. Needs the plugins installed (yabridge VST3s); a plugin that is not
    is skipped. Run by hand: it starts Wine, inside this process, where a
    plugin now and then hangs loading; name one plugin to run it alone
    ("PresetTest SWAM"). */
#include "ControlMaps.h"
#include "ClapPluginFormat.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <iostream>

using namespace juce;
using namespace perf;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok) ++failures;
}

/** One part of a JUCE VST3 state. */
static MemoryBlock part (const MemoryBlock& state, const char* name)
{
    MemoryBlock m;
    if (auto xml = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
    {
        if (auto* c = xml->getChildByName (name)) m.fromBase64Encoding (c->getAllSubText());
        return m;
    }
    return state;       // a CLAP or LV2 state: all of it
}

/** The plugin in a bundle, or null (said why). `named`: the one plugin wanted
    from a bundle that holds several (Surge XT's holds its effects too). */
static std::unique_ptr<PluginDescription> findPlugin (AudioPluginFormat& fmt, const File& bundle, const String& named)
{
    if (! bundle.exists()) { std::cout << "  (not installed: skipped)" << std::endl; return nullptr; }
    OwnedArray<PluginDescription> types;
    if (fmt.getName() == "LV2")
    {
        // LV2 plugins are named by address, not by file.
        for (const auto& id : fmt.searchPathsForPlugins (fmt.getDefaultLocationsToSearch(), true, false))
        {
            OwnedArray<PluginDescription> found;
            fmt.findAllTypesForFile (found, id);
            while (! found.isEmpty())
                if (auto* d = found.removeAndReturn (0); d->name == named) types.add (d); else delete d;
        }
    }
    else
    {
        fmt.findAllTypesForFile (types, bundle.getFullPathName());
        for (int i = types.size(); --i >= 0;)
            if (named.isNotEmpty() && types[i]->name != named) types.remove (i);
    }
    if (types.isEmpty()) { check (false, "the plugin is found in its bundle"); return nullptr; }
    return std::unique_ptr<PluginDescription> (types.removeAndReturn (0));
}

/** The share of bytes that differ between two states. */
static double apart (const MemoryBlock& x, const MemoryBlock& y)
{
    const auto n = jmax (x.getSize(), y.getSize());
    if (n == 0) return 0.0;
    size_t diff = n - jmin (x.getSize(), y.getSize());
    for (size_t i = 0; i < jmin (x.getSize(), y.getSize()); ++i) diff += (size_t) (x[i] != y[i]);
    return (double) diff / (double) n;
}

/** `libraryOptional`: the plugin's maker ships no NKS sounds, so they come
    only from a library someone made, which this computer need not have. */
static void tryPlugin (ControlMapLibrary& lib, AudioPluginFormat& fmt, const File& bundle, const String& named = {}, bool libraryOptional = false)
{
    std::cout << "\n" << bundle.getFileNameWithoutExtension() << " (" << fmt.getName() << ")" << std::endl;
    const auto found = findPlugin (fmt, bundle, named);
    if (found == nullptr) return;
    const auto& desc = *found;

    const auto sounds = lib.soundsFor (desc);
    if (sounds.empty() && libraryOptional)
    {
        std::cout << "  (no NKS library for " << desc.name << " in ~/.config/StageRig/Sounds: skipped)" << std::endl;
        return;
    }
    check (sounds.size() >= 2, String ((int) sounds.size()) + " sounds found for " + desc.name);
    if (sounds.size() < 2) return;
    for (const auto& s : sounds)
        if (s.matches (desc) == 0) { check (false, s.file.getFullPathName() + " is not this plugin's"); return; }
    std::cout << "  e.g. " << sounds.front().name << " (" << sounds.front().bank << ") "
              << sounds.front().tags.joinIntoString (", ") << std::endl;

    String err;
    auto inst = fmt.createInstanceFromDescription (desc, 48000, 256, err);
    if (inst == nullptr) { check (false, "the plugin loads: " + err); return; }

    MemoryBlock before;
    inst->getStateInformation (before);

    auto load = [&] (const NksSound& s, MemoryBlock& after) -> bool
    {
        MemoryBlock state;
        const auto r = nksStateFor (s.file, before, state);
        check (r.wasOk(), "a state is made for " + s.name + (r.failed() ? ": " + r.getErrorMessage() : String()));
        if (r.failed()) return false;
        inst->setStateInformation (state.getData(), (int) state.getSize());
        inst->getStateInformation (after);
        return true;
    };

    /* A plugin keeps a sound in a newer form of its own than the file's
       (Super 8 and SWAM do), and some let a setting drift a hair between
       reads (SWAM's room): loaded twice, the sound reads back all but the
       same, and far nearer itself than another sound. */
    MemoryBlock first, second, again;
    const auto& a = sounds.front();
    const auto& b = sounds.back();
    if (! load (a, first) || ! load (b, second) || ! load (a, again)) return;
    check (first != before || second != before, "the plugin's sound changed");
    check (first != second, a.name + " and " + b.name + " are different sounds in the plugin");
    const auto same = apart (part (first, "IComponent"), part (again, "IComponent"));
    const auto other = apart (part (first, "IComponent"), part (second, "IComponent"));
    std::cout << "    " << a.name << " twice: " << String (same * 100.0, 2) << "% apart; from " << b.name << ": " << String (other * 100.0, 2) << "%" << std::endl;
    check (same < 0.01 && same * 10.0 < other, a.name + " loaded twice is the same sound");
    /* Not closed: a Wine plugin closed in this process can hang (Super 8 did,
       now and then). StageRig runs each in a process of its own, ended when
       it will not close; the test ends its process at the finish instead. */
    /* A VST3 preset inside the NKS file (SWAM's are): saved out as a
       .vstpreset, it gives the plugin the same state as the NKS file does. */
    /* A CLAP state is the plugin's own, to be read: the sound it names is the one asked for. */
    if (fmt.getName() == "CLAP" && desc.name == "Surge XT")
        check (String::fromUTF8 ((const char*) first.getData() + 32, (int) jmin ((size_t) 400, first.getSize() - 32)).contains ("name=\"" + a.name + "\""),
               "the plugin says it is playing " + a.name);
    if (fmt.getName() == "VST3")
    {
        MemoryBlock file;
        a.file.loadFileAsData (file);
        const auto* d = static_cast<const uint8*> (file.getData());
        for (size_t at = 12; at + 8 <= file.getSize();)
        {
            const uint32 len = (uint32) d[at + 4] | ((uint32) d[at + 5] << 8) | ((uint32) d[at + 6] << 16) | ((uint32) d[at + 7] << 24);
            if (len > file.getSize() - at - 8) break;
            if (std::memcmp (d + at, "PCHK", 4) == 0 && len > 8 && std::memcmp (d + at + 12, "VST3", 4) == 0)
            {
                const auto preset = File::createTempFile (".vstpreset");
                preset.replaceWithData (d + at + 12, len - 4);
                MemoryBlock fromPreset, fromNks;
                check (vst3PresetState (preset, fromPreset).wasOk(), "a .vstpreset is read");
                nksStateFor (a.file, before, fromNks);
                check (fromPreset == fromNks, "and gives the same state as its NKS file");
                preset.deleteFile();
            }
            at += 8 + len + (len & 1);
        }
    }
    (void) inst.release();
}

/* The maker's own patch files (Surge XT's .fxp, installed with it): found for
   the plugin, and loaded into it -- two patches are two sounds, and one
   loaded twice is the same sound. */
static void tryFxp (AudioPluginFormat& fmt, const File& bundle, const String& named)
{
    std::cout << "\n" << bundle.getFileNameWithoutExtension() << " (" << fmt.getName() << ", .fxp patches)" << std::endl;
    const auto found = findPlugin (fmt, bundle, named);
    if (found == nullptr) return;
    const auto& desc = *found;

    const auto patches = fxpPatchFilesFor (desc);
    check (patches.size() >= 2, String ((int) patches.size()) + " patch files found for " + desc.name);
    if (patches.size() < 2) return;
    std::cout << "  e.g. " << patches.front().file.getFileNameWithoutExtension() << " (" << patches.front().group.joinIntoString (" > ") << ")" << std::endl;

    String err;
    auto inst = fmt.createInstanceFromDescription (desc, 48000, 256, err);
    if (inst == nullptr) { check (false, "the plugin loads: " + err); return; }
    MemoryBlock before;
    inst->getStateInformation (before);

    auto load = [&] (const File& f, MemoryBlock& after) -> bool
    {
        MemoryBlock state;
        const auto r = fxpState (f, before, state);
        check (r.wasOk(), "a state is made for " + f.getFileNameWithoutExtension() + (r.failed() ? ": " + r.getErrorMessage() : String()));
        if (r.failed()) return false;
        inst->setStateInformation (state.getData(), (int) state.getSize());
        inst->getStateInformation (after);
        return true;
    };
    MemoryBlock first, second, again;
    const auto& a = patches.front().file;
    const auto& b = patches.back().file;
    if (! load (a, first) || ! load (b, second) || ! load (a, again)) return;
    check (first != before || second != before, "the plugin's sound changed");
    check (first != second, a.getFileNameWithoutExtension() + " and " + b.getFileNameWithoutExtension() + " are different sounds in the plugin");
    const auto same = apart (first, again), other = apart (first, second);
    std::cout << "    " << a.getFileNameWithoutExtension() << " twice: " << String (same * 100.0, 2) << "% apart; from "
              << b.getFileNameWithoutExtension() << ": " << String (other * 100.0, 2) << "%" << std::endl;
    check (same < 0.01 && same * 10.0 < other, a.getFileNameWithoutExtension() + " loaded twice is the same sound");
    (void) inst.release();
}

static String only;

static int run()
{
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-presettest");
    dir.createDirectory();
    ControlMapLibrary lib (dir);
    auto folders = ControlMapLibrary::defaultNksFolders();
    // The libraries people share, where StageRig keeps them.
    if (const auto own = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".config/StageRig/Sounds"); own.isDirectory())
        folders.add (own);
    lib.startNksSearch (folders);
    check (lib.waitForNks (300000), "the NKS search finishes");

    const auto vst3 = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3/yabridge");
    for (const char* b : { "Super 8.vst3", "SWAM/Trumpets/SWAM Trumpet.vst3", "BBC Symphony Orchestra (64 Bit).vst3" })
        if (only.isEmpty() || String (b).containsIgnoreCase (only))
        {
            VST3PluginFormat fmt;
            tryPlugin (lib, fmt, vst3.getChildFile (b));
        }
    /* A sound library made for a plugin's VST3 version, in its CLAP and LV2
       versions too: Surge XT keeps one form of its sound in all three. */
    if (only.isEmpty() || String ("Surge XT").containsIgnoreCase (only))
    {
        VST3PluginFormat v;
        tryPlugin (lib, v, File ("/usr/lib/vst3/Surge XT.vst3"), "Surge XT", true);
        ClapPluginFormat c;
        tryPlugin (lib, c, File ("/usr/lib/clap/Surge XT.clap"), "Surge XT", true);
        LV2PluginFormat l;
        tryPlugin (lib, l, File ("/usr/lib/lv2/Surge XT.lv2"), "Surge XT", true);
        // Its own patches, which every Surge XT has: the same files in each version.
        tryFxp (v, File ("/usr/lib/vst3/Surge XT.vst3"), "Surge XT");
        tryFxp (c, File ("/usr/lib/clap/Surge XT.clap"), "Surge XT");
        tryFxp (l, File ("/usr/lib/lv2/Surge XT.lv2"), "Surge XT");
    }
    dir.deleteRecursively();
    std::cout << "\nPresetTest: " << (failures == 0 ? String ("all checks passed") : String (failures) + " check(s) failed") << std::endl;
    std::_Exit (failures == 0 ? 0 : 1);     // the plugins left open, and Wine with them
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc > 1) only = argv[1];     // one plugin, by part of its name
    int result = 1;
    // Plugins in Wine answer through the message loop: the checks run inside it.
    MessageManager::callAsync ([&] { result = run(); MessageManager::getInstance()->stopDispatchLoop(); });
    MessageManager::getInstance()->runDispatchLoop();
    return result;
}
