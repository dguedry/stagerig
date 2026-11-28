/* The community library client. Offline: Firestore's JSON both ways and what a
   sound file says it plays through. With STAGERIG_LIBRARY_EMULATOR=1 and the
   Firebase emulator up (stagerig.org/library: firebase emulators:start), the
   whole round: sign in, share, list, download, report. */
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Library.h"
#include "PluginInstall.h"
#include <cstdio>

using namespace juce;
using namespace perf;

static int failures = 0, passes = 0;
#define CHECK(cond) do { if (cond) ++passes; else { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (false)

static void pumpUntil (const std::function<bool()>& done, int timeoutMs)
{
    const auto end = Time::getMillisecondCounter() + (uint32) timeoutMs;
    while (! done() && Time::getMillisecondCounter() < end)
        MessageManager::getInstance()->runDispatchLoopUntil (20);
}

static const char* soundJson = R"({"stagerigSound":1,"name":"Test Pad","kind":"Synths","about":"A test","program":{"name":"Test Pad","slots":[
 {"plugin":"<?xml version=\"1.0\" encoding=\"UTF-8\"?> <PLUGIN name=\"Surge XT\" format=\"LV2\" category=\"Instrument\" manufacturer=\"Surge Synth Team\" version=\"\" file=\"https://surge-synthesizer.github.io/lv2/surge-xt\" uniqueId=\"1\" isInstrument=\"1\" fileTime=\"0\" infoUpdateTime=\"0\" numInputs=\"0\" numOutputs=\"2\" isShell=\"0\" hasARAExtension=\"0\" uid=\"1\"/>",
  "state":"","enabled":true,"gainDb":0,"lowKey":0,"highKey":127,"midiEffects":[],
  "effects":[{"plugin":"<?xml version=\"1.0\" encoding=\"UTF-8\"?> <PLUGIN name=\"Calf Reverb\" format=\"LV2\" category=\"Reverb\" manufacturer=\"Calf Studio Gear\" version=\"\" file=\"http://calf.sourceforge.net/plugins/Reverb\" uniqueId=\"2\" isInstrument=\"0\" fileTime=\"0\" infoUpdateTime=\"0\" numInputs=\"2\" numOutputs=\"2\" isShell=\"0\" hasARAExtension=\"0\" uid=\"2\"/>","state":"","bypassed":false}]}],
 "effects":[{"plugin":"<?xml version=\"1.0\" encoding=\"UTF-8\"?> <PLUGIN name=\"Dragonfly Hall Reverb\" format=\"LV2\" category=\"Reverb\" manufacturer=\"Michael Willis\" version=\"\" file=\"https://github.com/michaelwillis/dragonfly-reverb\" uniqueId=\"3\" isInstrument=\"0\" fileTime=\"0\" infoUpdateTime=\"0\" numInputs=\"2\" numOutputs=\"2\" isShell=\"0\" hasARAExtension=\"0\" uid=\"3\"/>","state":"","bypassed":false,
   "orElse":[{"plugin":"<?xml version=\"1.0\" encoding=\"UTF-8\"?> <PLUGIN name=\"Calf Reverb\" format=\"LV2\" category=\"Reverb\" manufacturer=\"Calf Studio Gear\" version=\"\" file=\"http://calf.sourceforge.net/plugins/Reverb\" uniqueId=\"2\" isInstrument=\"0\" fileTime=\"0\" infoUpdateTime=\"0\" numInputs=\"2\" numOutputs=\"2\" isShell=\"0\" hasARAExtension=\"0\" uid=\"2\"/>","state":"","bypassed":false}]}],
 "mappings":[]}})";

int main()
{
    ScopedJuceInitialiser_GUI init;
    TemporaryFile dir;
    dir.getFile().createDirectory();
    const auto soundFile = dir.getFile().getChildFile ("Test Pad.stagerig-sound");
    soundFile.replaceWithText (soundJson);

    // --- what a sound plays through -------------------------------------------------------
    {
        Result r = Result::ok();
        const auto e = Library::describe (soundFile, r);
        CHECK (r.wasOk());
        CHECK (e.name == "Test Pad" && e.kind == "Synths" && e.about == "A test");
        CHECK (e.plugins.size() == 3);           // Surge, Calf (slot effect), Dragonfly; the orElse Calf is the same plugin, once
        bool surge = false, dragonfly = false;
        for (const auto& p : e.plugins)
        {
            surge |= p.name == "Surge XT" && p.format == "LV2" && p.maker == "Surge Synth Team" && p.id == "https://surge-synthesizer.github.io/lv2/surge-xt";
            dragonfly |= p.name == "Dragonfly Hall Reverb" && p.id == "https://github.com/michaelwillis/dragonfly-reverb";
        }
        CHECK (surge && dragonfly);
        const auto bad = dir.getFile().getChildFile ("x.stagerig-sound");
        bad.replaceWithText ("{\"nope\":1}");
        Library::describe (bad, r);
        CHECK (r.failed());
    }

    // --- Firestore's JSON, both ways ------------------------------------------------------
    {
        Library::Entry e;
        e.name = "Rhodes with Bass"; e.kind = "Pianos & Keys"; e.about = "Split at C3"; e.filePath = "sounds/abc.stagerig-sound"; e.size = 1234;
        e.plugins.add ({ "Surge XT", "LV2", "Surge Synth Team", "https://surge-synthesizer.github.io/lv2/surge-xt" });
        e.plugins.add ({ "Old entry", "LV2", "Nobody", "" });
        const auto fields = Library::fieldsFromEntry (e, "uid1", "Pat Q.", "0.1.108");
        CHECK (fields.getProperty ("name", var()).getProperty ("stringValue", var()).toString() == "Rhodes with Bass");
        CHECK (fields.getProperty ("downloads", var()).getProperty ("integerValue", var()).toString() == "0");
        CHECK (fields.getProperty ("licence", var()).getProperty ("stringValue", var()).toString() == "CC0-1.0");
        CHECK ((bool) fields.getProperty ("hidden", var()).getProperty ("booleanValue", true) == false);
        auto* doc = new DynamicObject();
        doc->setProperty ("name", "projects/p/databases/(default)/documents/sounds/abc");
        doc->setProperty ("fields", fields);
        auto* created = new DynamicObject(); created->setProperty ("timestampValue", "2026-11-28T01:02:03.456Z");
        fields.getDynamicObject()->setProperty ("createdAt", var (created));
        const auto back = Library::entryFromDocument (var (doc));
        CHECK (back.id == "abc" && back.name == e.name && back.kind == e.kind && back.about == e.about);
        CHECK (back.size == 1234 && back.downloads == 0 && ! back.hidden && back.uploaderName == "Pat Q.");
        CHECK (back.plugins.size() == 2 && back.plugins[0].maker == "Surge Synth Team" && back.plugins[0].id.startsWith ("https://"));
        CHECK (back.plugins[1].id.isEmpty());        // an entry without one reads back without one
        CHECK (! fields.getProperty ("plugins", var()).getProperty ("arrayValue", var()).getProperty ("values", var())[1]
                   .getProperty ("mapValue", var()).getProperty ("fields", var()).hasProperty ("id"));
        CHECK (back.createdAt.getYear() == 2026 && back.createdAt.getMonth() == 10);
    }

    // --- the packages a plugin comes in ---------------------------------------------------
    {
        CHECK (PluginInstall::lookup ("Dragonfly Hall Reverb", "Michael Willis") != nullptr);
        CHECK (PluginInstall::lookup ("Kontakt", "Native Instruments") == nullptr);
        CHECK (String (PluginInstall::lookup ("Calf Reverb", "Calf Studio Gear")->deb) == "calf-plugins");
        CHECK (String (PluginInstall::lookup ("LSP Compressor Stereo", "LSP")->rpm) == "lsp-plugins-lv2");
        CHECK (String (PluginInstall::lookup ("Surge XT", "Surge Synth Team")->deb).isEmpty());   // not in Debian: the site
        CHECK (PluginInstall::siteFor ("Surge XT", "Surge Synth Team").startsWith ("https://"));
        const auto cmd = PluginInstall::installCommand ({ "calf-plugins" });
        CHECK (cmd.isEmpty() || (cmd[0] == "/usr/bin/pkexec" && cmd.contains ("calf-plugins")));
    }

    // --- the whole round, against the emulator --------------------------------------------
    const bool emulator = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_EMULATOR", "").isNotEmpty();
    if (emulator)
    {
        const auto fsHost = SystemStats::getEnvironmentVariable ("FIRESTORE_EMULATOR_HOST", "127.0.0.1:8080");
        StreamingSocket probe;
        if (! probe.connect (fsHost.upToLastOccurrenceOf (":", false, false), fsHost.fromLastOccurrenceOf (":", false, false).getIntValue(), 2000))
        {
            std::printf ("LibraryTest: STAGERIG_LIBRARY_EMULATOR is set but nothing listens on %s -- start the emulator\n", fsHost.toRawUTF8());
            return 1;
        }
        CHECK (Library::isConfigured() && Library::usingEmulator());
        PropertiesFile::Options o;
        o.applicationName = "LibraryTest"; o.filenameSuffix = "settings"; o.folderName = dir.getFile().getFullPathName();
        PropertiesFile settings (dir.getFile().getChildFile ("LibraryTest.settings"), o);
        Library lib (settings);

        CHECK (! lib.isSignedIn());
        bool done = false; Result got = Result::ok();
        lib.signIn ([&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.wasOk());
        if (got.failed()) std::printf ("  sign-in: %s\n", got.getErrorMessage().toRawUTF8());
        CHECK (lib.isSignedIn() && lib.signedInName() == "Test P." && lib.signedInUid().isNotEmpty());

        Result dr = Result::ok();
        auto entry = Library::describe (soundFile, dr);
        entry.name = "Test Pad " + String (Time::currentTimeMillis() % 100000);
        done = false; String id;
        lib.share (soundFile, entry, [&] (Result r, String newId) { got = r; id = newId; done = true; });
        pumpUntil ([&] { return done; }, 20000);
        CHECK (done && got.wasOk() && id.length() == 20);
        if (got.failed()) std::printf ("  share: %s\n", got.getErrorMessage().toRawUTF8());

        done = false; Array<Library::Entry> entries;
        lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.wasOk());
        if (got.failed()) std::printf ("  list: %s\n", got.getErrorMessage().toRawUTF8());
        int at = -1;
        for (int i = 0; i < entries.size(); ++i) if (entries[i].id == id) at = i;
        CHECK (at == 0);                                       // newest first
        if (at >= 0)
        {
            const auto& e = entries[at];
            CHECK (e.name == entry.name && e.kind == "Synths" && e.uploaderName == "Test P." && e.plugins.size() == 3 && e.size == (int) soundFile.getSize());
            CHECK (e.createdAt.toMilliseconds() > 0 && e.downloads == 0);
            const auto dest = dir.getFile().getChildFile ("down").getChildFile ("got.stagerig-sound");
            done = false;
            lib.download (e, dest, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk() && dest.loadFileAsString() == soundFile.loadFileAsString());
            if (got.failed()) std::printf ("  download: %s\n", got.getErrorMessage().toRawUTF8());

            done = false;
            lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (entries.size() > 0 && entries[0].id == id && entries[0].downloads == 1);

            done = false;
            lib.report (id, "testing the report", [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk());
            if (got.failed()) std::printf ("  report: %s\n", got.getErrorMessage().toRawUTF8());
        }

        lib.signOut();
        CHECK (! lib.isSignedIn());
        done = false;
        lib.report (id, "signed out", [&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.failed());                         // sharing and reporting need a sign-in
    }
    else std::printf ("LibraryTest: no STAGERIG_LIBRARY_EMULATOR; the live round was not run\n");

    std::printf ("LibraryTest: %d ok, %d failed\n", passes, failures);
    if (failures == 0) std::printf ("LibraryTest: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
