/* The community library client. Offline: the API's JSON both ways and what a
   sound file says it plays through. With STAGERIG_LIBRARY_EMULATOR=1 and the
   library's Worker up here (stagerig.org/library/worker: wrangler dev, with
   DEV_FAKE_GOOGLE=1), the whole round: sign in, share, list, download, star,
   report. */
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Library.h"
#include "OpenOutside.h"
#include "PluginInstall.h"
#include "UpdateCheck.h"
#include "PluginRatings.h"
#include "SoundsPacks.h"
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

    // --- Google's reply on the loopback page --------------------------------------------
    {
        String code, state;
        // Exactly what a browser sent back once, with the code and scope percent-encoded as Google sends them
        const String line = "GET /?state=fhbye58ozajs71u7&iss=https%3A%2F%2Faccounts.google.com&code=4%2F0AUn6Hd_La4PB248NCoFYRGU5rGvpNVsZz-I1wNdcbW2K4Rx1KDfqf3RK5KepMH49HLF8ww"
                            "&scope=email+profile+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fuserinfo.profile+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fuserinfo.email+openid&authuser=0&prompt=consent HTTP/1.1";
        CHECK (Library::codeFromRequestLine (line, "fhbye58ozajs71u7", code, state).isEmpty());
        CHECK (code == "4/0AUn6Hd_La4PB248NCoFYRGU5rGvpNVsZz-I1wNdcbW2K4Rx1KDfqf3RK5KepMH49HLF8ww" && state == "fhbye58ozajs71u7");
        CHECK (Library::codeFromRequestLine (line, "someoneelse", code, state).contains ("not for this sign-in"));
        CHECK (Library::codeFromRequestLine ("", "x", code, state).contains ("nothing back"));
        CHECK (Library::codeFromRequestLine ("GET /?error=access_denied&state=x HTTP/1.1", "x", code, state).contains ("access_denied"));
        CHECK (Library::codeFromRequestLine ("GET /favicon.ico HTTP/1.1", "x", code, state).contains ("no sign-in code"));
    }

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

    // --- the API's JSON, both ways --------------------------------------------------------
    {
        Library::Entry e;
        e.name = "Rhodes with Bass"; e.kind = "Pianos & Keys"; e.about = "Split at C3"; e.size = 1234;
        e.plugins.add ({ "Surge XT", "LV2", "Surge Synth Team", "https://surge-synthesizer.github.io/lv2/surge-xt" });
        e.plugins.add ({ "Old entry", "LV2", "Nobody", "" });
        const auto body = Library::shareBody (e, "{\"stagerigSound\":1}", "0.1.108");
        {
            Library::Entry named;
            named.name = "Listed Name"; named.kind = "Organs"; named.about = "Words";
            const auto t = JSON::parse (Library::fileTextFor ("{\"stagerigSound\":1,\"name\":\"Old\",\"kind\":\"Synths\",\"about\":\"x\",\"program\":{\"name\":\"Old\",\"slots\":[]}}", named));
            CHECK (t.getProperty ("name", "").toString() == "Listed Name" && t.getProperty ("kind", "").toString() == "Organs" && t.getProperty ("about", "").toString() == "Words"
                   && t.getProperty ("program", var()).getProperty ("name", "").toString() == "Listed Name");
            named.about = {};
            // A knob's learned controller is the sharer's; the wheel and the pedals are everybody's
            const String knobs = "\"panel\":[{\"name\":\"A\",\"cc\":21,\"latch\":true},{\"name\":\"B\",\"cc\":1},{\"name\":\"C\",\"cc\":64,\"latch\":true}],"
                                 "\"mappings\":[{\"source\":0,\"number\":74},{\"source\":0,\"number\":64},{\"source\":1,\"number\":74},{\"source\":0,\"number\":21}]";
            for (const auto& [text, where] : { std::pair<String, int> { "{\"program\":{" + knobs + "}}", 0 }, { "{" + knobs + "}", 1 }, { "{\"programs\":[{" + knobs + "}]}", 2 } })
            {
                const auto shared = JSON::parse (Library::fileTextFor (text, named));
                const auto holder = where == 0 ? shared["program"] : where == 1 ? shared : shared["programs"][0];
                const auto panel = holder["panel"], maps = holder["mappings"];
                CHECK (maps.size() == 2 && (int) maps[0]["number"] == 64 && (int) maps[1]["source"] == 1);      // the pedal and the pitch bend
                CHECK (panel.size() == 3 && ! panel[0].hasProperty ("cc") && ! panel[0].hasProperty ("latch") && panel[0]["name"] == var ("A"));
                CHECK ((int) panel[1]["cc"] == 1 && (int) panel[2]["cc"] == 64 && (bool) panel[2]["latch"]);
            }
            CHECK (! JSON::parse (Library::fileTextFor ("{\"stagerigSound\":1,\"about\":\"x\",\"program\":{}}", named)).hasProperty ("about"));
            CHECK (Library::fileTextFor ("not json", named) == "not json");

            // The plugins' paths are the sharer's: the file's name goes, a CLAP's plugin id with it
            const String withPaths = "{\"stagerigSound\":1,\"program\":{\"slots\":[{\"plugin\":\"<PLUGIN name=\\\"Dexed\\\" format=\\\"VST3\\\" file=\\\"/home/someone/.vst3/yabridge/Dexed.vst3\\\"/>\","
                                     "\"effects\":[{\"plugin\":\"<PLUGIN name=\\\"Surge XT\\\" format=\\\"CLAP\\\" file=\\\"/usr/lib/clap/Surge XT.clap|org.surge-synth-team.surge-xt\\\"/>\"}]}],"
                                     "\"effects\":[{\"plugin\":\"<PLUGIN name=\\\"Calf Reverb\\\" format=\\\"LV2\\\" file=\\\"http://calf.sourceforge.net/plugins/Reverb\\\"/>\"}]}}";
            const auto stripped = JSON::parse (Library::fileTextFor (withPaths, named)).getProperty ("program", var());
            auto pluginFile = [] (const var& holder) { auto xml = parseXML (holder.getProperty ("plugin", var()).toString()); return xml != nullptr ? xml->getStringAttribute ("file") : String ("(no plugin)"); };
            const auto slot0 = stripped.getProperty ("slots", var())[0];
            CHECK (pluginFile (slot0) == "Dexed.vst3");
            {
                // And the rest that names a folder of the sharer's: a MIDI plugin, a preset file, a soundfont, and the home folder wherever else it turns up
                const auto home = File::getSpecialLocation (File::userHomeDirectory).getFullPathName();
                const String more = "{\"stagerigSound\":1,\"note\":\"kept in " + home + "/Sounds\",\"program\":{\"slots\":[{\"soundFile\":\"" + home + "/NKS/Pad.nksf\",\"soundfont\":\"/opt/sf/Grand.sf2\","
                                    "\"midiEffects\":[{\"plugin\":\"<PLUGIN name=\\\"Arp\\\" format=\\\"VST3\\\" file=\\\"" + home + "/.vst3/Arp.vst3\\\"/>\"}]}]}}";
                const auto text = Library::fileTextFor (more, named);
                const auto s0 = JSON::parse (text).getProperty ("program", var()).getProperty ("slots", var())[0];
                CHECK (s0.getProperty ("soundFile", var()).toString() == "Pad.nksf" && s0.getProperty ("soundfont", var()).toString() == "Grand.sf2");
                CHECK (pluginFile (s0.getProperty ("midiEffects", var())[0]) == "Arp.vst3");
                CHECK (! text.contains (home) && JSON::parse (text).getProperty ("note", var()).toString() == "kept in ~/Sounds");
            }
            CHECK (pluginFile (slot0.getProperty ("effects", var())[0]) == "Surge XT.clap|org.surge-synth-team.surge-xt");
            CHECK (pluginFile (stripped.getProperty ("effects", var())[0]) == "http://calf.sourceforge.net/plugins/Reverb");

            // A Windows plugin is marked, so the library can point at VST Environment
            Library::Entry bridged;
            bridged.name = "Win"; bridged.kind = "Synths";
            bridged.plugins.add ({ "Kontakt", "VST3", "Native Instruments", "Kontakt.vst3", true, "vst3:5653544b6f6e74" });
            bridged.plugins.add ({ "Calf Reverb", "LV2", "Calf", "http://calf.sourceforge.net/plugins/Reverb" });
            const auto bb = Library::shareBody (bridged, "{}", "t");
            const auto* bp = bb.getProperty ("plugins", var()).getArray();
            CHECK (bp != nullptr && bp->size() == 2 && (bool) (*bp)[0].getProperty ("bridged", false) && ! (*bp)[1].hasProperty ("bridged"));
            CHECK (bp != nullptr && (*bp)[0].getProperty ("stableId", "").toString() == "vst3:5653544b6f6e74" && ! (*bp)[1].hasProperty ("stableId"));
            const auto back = Library::entryFromJson (JSON::parse (JSON::toString (bb)));
            CHECK (back.plugins[0].bridged && ! back.plugins[1].bridged && back.plugins[0].stableId == "vst3:5653544b6f6e74" && back.plugins[1].stableId.isEmpty());
        }
        {
            // A sampled instrument says which library it is from, where to get it, and its place in it
            Library::Entry sampled;
            sampled.name = "Felt"; sampled.kind = "Pianos & Keys";
            sampled.plugins.add ({ "Felt Piano", "SFZ", "Sampled instrument", "Quiet Felt/Close/Felt Piano.dspreset", false, {}, "Quiet Felt", "https://example.org/quiet-felt" });
            sampled.plugins.add ({ "Grand Piano", "SFZ", "Sampled instrument", "StageRig Pianos/Accurate-Salamander Grand Piano/sfz_live/Grand Piano.sfz", false, {}, "StageRig Pianos", {} });
            const auto sb = Library::shareBody (sampled, "{}", "t");
            const auto* sp = sb.getProperty ("plugins", var()).getArray();
            CHECK (sp != nullptr && sp->size() == 2 && (*sp)[0].getProperty ("library", "").toString() == "Quiet Felt" && (*sp)[0].getProperty ("source", "").toString() == "https://example.org/quiet-felt"
                   && (*sp)[1].getProperty ("library", "").toString() == "StageRig Pianos" && ! (*sp)[1].hasProperty ("source"));
            const auto sback = Library::entryFromJson (JSON::parse (JSON::toString (sb)));
            CHECK (sback.plugins[0].library == "Quiet Felt" && sback.plugins[0].source == "https://example.org/quiet-felt" && sback.plugins[1].source.isEmpty());
            {
                bool can = false;
                const auto ns = Library::notesFromJson (JSON::parse (R"x({"canReply":true,"notes":[{"id":"n1","name":"Bob","text":"Nice","createdAt":"2026-12-05T10:00:00.000Z","mine":true,"bySharer":false,"reply":{"id":"n2","name":"Alice B.","text":"Thanks","mine":false,"bySharer":true}},{"id":"n3","name":"Carol D.","text":"Loud"},{"name":"no id"}]})x"), can);
                CHECK (can && ns.size() == 2 && ns[0].mine && ns[0].answerId == "n2" && ns[0].answer == "Thanks" && ns[0].answerName == "Alice B." && ! ns[0].answerMine && ns[1].answerId.isEmpty() && ns[1].text == "Loud");
            }
            // An address that is not a web page is not kept: it is opened in a browser
            CHECK (Library::entryFromJson (JSON::parse (R"x({"plugins":[{"name":"X","format":"SFZ","source":"javascript:alert(1)"},{"name":"Y","format":"SFZ","source":"file:///etc/passwd"}]})x")).plugins[0].source.isEmpty());
            CHECK (Library::entryFromJson (JSON::parse (R"x({"plugins":[{"name":"X","format":"SFZ","source":"javascript:alert(1)"},{"name":"Y","format":"SFZ","source":"file:///etc/passwd"}]})x")).plugins[1].source.isEmpty());
            CHECK (Library::tidyAddress ("  pianobook.co.uk/packs/felt  ") == "https://pianobook.co.uk/packs/felt" && Library::tidyAddress ("http://a.example/x") == "http://a.example/x");
            // An address is opened on other players' computers: nothing a shell could run, here or as it is opened.
            CHECK (Library::tidyAddress ("https://a.example/$(touch${IFS}x)").isEmpty() && Library::tidyAddress ("https://a.example/`id`").isEmpty()
                   && Library::tidyAddress ("https://a.example/x;id").isEmpty() && Library::tidyAddress ("https://a.example/x'y").isEmpty());
            CHECK (! perf::OpenOutside::isWebAddress ("https://a.example/$(id)") && ! perf::OpenOutside::isWebAddress ("file:///etc/passwd")
                   && ! perf::OpenOutside::isWebAddress ("https://a.example/a b") && ! perf::OpenOutside::isWebAddress ("-https://a.example")
                   && perf::OpenOutside::isWebAddress ("https://pianobook.co.uk/packs/felt?x=1&y=2%20z#top"));
            {
                // Opening a file says whether anything opened it: the desktop's opener says nothing, it only
                // leaves with an error. Stand-ins for it here, so nothing opens on this screen.
                const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-opener-" + String (Time::currentTimeMillis()));
                dir.createDirectory();
                const auto opener = dir.getChildFile ("xdg-open");
                const auto thing = dir.getChildFile ("tab.gp3");
                thing.replaceWithText ("x");
                const String pathWas (::getenv ("PATH"));
                ::setenv ("PATH", dir.getFullPathName().toRawUTF8(), 1);   // only here: a stand-in that cannot start must not fall through to the real one
                opener.replaceWithText ("#!/bin/sh\nexit 4\n", false, false, "\n");   opener.setExecutePermission (true);
                CHECK (! perf::OpenOutside::file (thing));
                opener.replaceWithText ("#!/bin/sh\nexit 0\n", false, false, "\n");   opener.setExecutePermission (true);
                CHECK (perf::OpenOutside::file (thing));
                opener.replaceWithText ("#!/bin/sh\n/bin/sleep 3\n", false, false, "\n");  opener.setExecutePermission (true);   // the program itself, still open
                const auto t0 = Time::getMillisecondCounter();
                CHECK (perf::OpenOutside::file (thing) && Time::getMillisecondCounter() - t0 < 2000);
                CHECK (! perf::OpenOutside::file (dir.getChildFile ("gone.gp3")));
                ::setenv ("PATH", pathWas.toRawUTF8(), 1);
                dir.deleteRecursively();
            }
            CHECK (Library::tidyAddress ("not an address").isEmpty() && Library::tidyAddress ("felt").isEmpty() && Library::tidyAddress ("ftp://a.example/x").isEmpty() && Library::tidyAddress ("").isEmpty());
            CHECK (Library::isSoundsPack ("StageRig Pianos") && Library::isSoundsPack ("stagerig orchestra") && ! Library::isSoundsPack ("Quiet Felt"));
            // The file sent names the instrument's place in its library, never the sharer's path
            const String withSample = "{\"stagerigSound\":1,\"program\":{\"slots\":[{\"plugin\":\"<PLUGIN name=\\\"Felt Piano\\\" format=\\\"SFZ\\\" file=\\\"/home/someone/Downloads/Quiet Felt/Close/Felt Piano.dspreset\\\"/>\"},"
                                      "{\"plugin\":\"<PLUGIN name=\\\"Other\\\" format=\\\"SFZ\\\" file=\\\"/home/someone/x/Other.sfz\\\"/>\"}]}}";
            const auto sent = JSON::parse (Library::fileTextFor (withSample, sampled)).getProperty ("program", var()).getProperty ("slots", var());
            auto fileOf = [] (const var& holder) { auto xml = parseXML (holder.getProperty ("plugin", var()).toString()); return xml != nullptr ? xml->getStringAttribute ("file") : String(); };
            CHECK (fileOf (sent[0]) == "Quiet Felt/Close/Felt Piano.dspreset" && fileOf (sent[1]) == "Other.sfz");
        }
        CHECK (body.getProperty ("name", var()).toString() == "Rhodes with Bass");
        CHECK (body.getProperty ("file", var()).toString() == "{\"stagerigSound\":1}");
        CHECK (body.getProperty ("stagerigVersion", var()).toString() == "0.1.108");
        auto* ps = body.getProperty ("plugins", var()).getArray();
        CHECK (ps != nullptr && ps->size() == 2 && ps->getReference (0).getProperty ("id", var()).toString().startsWith ("https://"));
        CHECK (ps != nullptr && ! ps->getReference (1).hasProperty ("id"));

        const auto listed = JSON::parse (R"({"id":"abcdefghijklmnopqrst","name":"Rhodes with Bass","kind":"Pianos & Keys","about":"Split at C3",
            "plugins":[{"name":"Surge XT","format":"LV2","maker":"Surge Synth Team","id":"https://x"},{"name":"Old","format":"LV2","maker":"Nobody"}],
            "size":1234,"uploaderName":"Pat Q.","licence":"CC0-1.0","stagerigVersion":"0.1.108","createdAt":"2026-11-28T01:02:03.456Z",
            "downloads":7,"stars":2,"starred":true,"mine":false})");
        const auto back = Library::entryFromJson (listed);
        CHECK (back.id == "abcdefghijklmnopqrst" && back.name == e.name && back.kind == e.kind && back.about == e.about);
        CHECK (back.size == 1234 && back.downloads == 7 && back.stars == 2 && back.starred && ! back.mine && ! back.hidden && back.uploaderName == "Pat Q.");
        CHECK (back.plugins.size() == 2 && back.plugins[0].id == "https://x" && back.plugins[1].id.isEmpty());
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

    // --- StageRig Sounds: the packs as install.sh knows them, and the release's sums -----------
    {
        const auto& packs = SoundsPacks::packs();
        CHECK (packs.size() == 8 && String (packs.back().id) == "plugins" && packs.back().plugins && packs.back().zip() == "StageRig-Plugins.zip");
        CHECK (String (packs[0].id) == "pianos" && packs[0].zip() == "StageRig-Pianos.zip" && String (packs[0].folder) == "StageRig Pianos");
        const auto sums = SoundsPacks::parseSums ("abc  not-a-sum\n"
                                                  "318830ddbf99e4c54f50a57d0b7063ab5dedac853f314d294b0b231d332705bd  StageRig-Pianos.zip\n"
                                                  "B10001C28A2B7A06A7E416984F91568A844AFA3DA29C67C602A64E7D5ACBFFA1 *StageRig-Plugins.zip\n");
        CHECK (sums.size() == 2 && sums.at ("StageRig-Pianos.zip").startsWith ("318830") && sums.at ("StageRig-Plugins.zip") == "b10001c28a2b7a06a7e416984f91568a844afa3da29c67c602a64e7d5acbffa1");
        CHECK (SoundsPacks::userFolder (packs.back()).getFullPathName().endsWith ("/.local/share/stagerig/StageRig Plugins")
               && SoundsPacks::systemFolder (packs[0]) == File ("/usr/share/stagerig/instruments/StageRig Pianos"));
        CHECK (SoundsPacks::releaseUrl().startsWith ("https://github.com/dguedry/stagerig-sounds/releases/") || SystemStats::getEnvironmentVariable ("STAGERIG_SOUNDS_URL", {}).isNotEmpty());
        // A pack newer than this StageRig, from its zip's name, as install.sh names them.
        const auto strings = SoundsPacks::packFromZip ("StageRig-Solo-Strings.zip");
        CHECK (strings.id == "solo-strings" && strings.folder == "StageRig Solo Strings" && strings.name == "Solo Strings" && strings.megabytes == 0 && ! strings.plugins);
        CHECK (SoundsPacks::packFromZip ("StageRig-Pianos.zip").megabytes == packs[0].megabytes);       // a known one is itself
        const auto news = SoundsPacks::whatsNew ({ { "StageRig-Solo-Strings.zip", String::repeatedString ("a", 64) }, { "install.sh", String::repeatedString ("b", 64) } });
        bool listed = false;
        for (const auto& p : news.toDownload) listed = listed || p.id == "solo-strings";
        CHECK (listed && news.key.contains ("StageRig-Solo-Strings.zip=") && ! news.key.contains ("install.sh"));
        const auto cmd = SoundsPacks::installCommand (File ("/tmp/x/install.sh"), { "pianos", "plugins" });
        CHECK (cmd.size() == 4 && cmd[0] == "/bin/sh" && cmd[1] == "/tmp/x/install.sh" && cmd[3] == "plugins");
    }

    // --- the update check: the packs it names are ids, as the server takes them
    CHECK (UpdateCheck::installedPacks().containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-,"));

    // --- the update check: which version is newer ------------------------------------------
    CHECK (UpdateCheck::isNewer ("0.1.101", "0.1.100") && UpdateCheck::isNewer ("0.1.100", "0.1.99") && UpdateCheck::isNewer ("v0.2", "0.1.115"));
    CHECK (! UpdateCheck::isNewer ("0.1.100", "0.1.100") && ! UpdateCheck::isNewer ("0.1.99", "0.1.100") && ! UpdateCheck::isNewer ("nightly", "0.1.100"));

    // --- plugin ratings: formats, texts, the saved copy --------------------------------------
    {
        PluginDescription vst3, vst2, own;
        vst3.name = "Surge XT"; vst3.pluginFormatName = "VST3";
        vst2.name = "Old Delay"; vst2.pluginFormatName = "VST";
        own.name = "Grand Piano"; own.pluginFormatName = "Sampler";
        CHECK (PluginRatings::formatOf (vst3) == "VST3" && PluginRatings::formatOf (vst2) == "VST2" && ! PluginRatings::canRate (own));
        CHECK (PluginRatings::shortText ({ 4.25, 3 }) == "4.3/5" || PluginRatings::shortText ({ 4.25, 3 }) == "4.2/5");
        CHECK (PluginRatings::shortText ({}) .isEmpty());
        CHECK (PluginRatings::longText ({ 4.0, 1 }) == "Rated 4.0 of 5 by 1 player" && PluginRatings::longText ({ 3.5, 2 }) == "Rated 3.5 of 5 by 2 players");
        const auto file = dir.getFile().getChildFile ("Plugin ratings.json");
        {
            PluginRatings r (file);
            CHECK (r.of (vst3).count == 0 && r.mine (vst3) == 0);
            r.setTable (JSON::parse (R"({"ratings":[{"format":"VST3","name":"surge xt","stars":4.5,"ratings":2},{"format":"VST2","name":"Old Delay","stars":2,"ratings":1}]})"), 123);
            CHECK (r.of (vst3).count == 2 && r.of (vst3).stars == 4.5 && r.of (vst2).count == 1);
            CHECK (r.of (own).count == 0);
            // Best rated: many good ratings before one perfect one; unknown (the mean) before many poor ones
            const double m = 3.5;
            CHECK (PluginRatings::score ({ 4.8, 50 }, m) > PluginRatings::score ({ 5.0, 1 }, m));
            CHECK (PluginRatings::score ({ 5.0, 1 }, m) > PluginRatings::score ({}, m) && PluginRatings::score ({}, m) > PluginRatings::score ({ 2.0, 40 }, m));
            CHECK (std::abs (r.mean() - (4.5 * 2 + 2.0) / 3.0) < 1e-9);
            // The Plugins window's Rating column: best rated first, the unrated at the mean, equal ones as they were
            PluginDescription unrated, unrated2; unrated.name = "Nobody A"; unrated.pluginFormatName = "VST3"; unrated2 = unrated; unrated2.name = "Nobody B";
            const auto order = r.bestFirst ({ vst2, unrated, vst3, unrated2 });
            CHECK (order == std::vector<int> ({ 2, 1, 3, 0 }));
            // The Add menus' Best rated: only the well rated, best first; nobody rated, or rated poorly, left out
            CHECK (r.bestRated ({ vst2, unrated, vst3, unrated2 }) == std::vector<int> ({ 2 }));
            CHECK (r.bestRated ({ vst2, unrated }).empty());
            bool said = false; String why;
            r.rate (vst3, 4, "not an id", "0.1.203", [&] (const String& e) { said = true; why = e; });
            CHECK (said && why.contains ("update check"));          // nothing sent without the update check's number
        }
    }

    // --- the whole round, against a Worker running here -----------------------------------
    const bool emulator = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_EMULATOR", "").isNotEmpty();
    if (emulator)
    {
        const auto host = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_URL", "http://127.0.0.1:8787");
        const URL u (host);
        StreamingSocket probe;
        if (! probe.connect (u.getDomain(), u.getPort() > 0 ? u.getPort() : 80, 2000))
        {
            std::printf ("LibraryTest: STAGERIG_LIBRARY_EMULATOR is set but nothing answers at %s -- run wrangler dev in stagerig.org/library/worker\n", host.toRawUTF8());
            return 1;
        }
        CHECK (Library::isConfigured() && Library::usingEmulator());
        {
            // The update check, as StageRig asks it: answered with a version and a page, and counted.
            String latest, page;
            UpdateCheck::fetchLatest ("0.1.115", Uuid().toString(), latest, page, host + "/v1/latest", "pianos,orchestra");
            CHECK (latest.isNotEmpty() && latest.containsOnly ("0123456789.") && page.startsWith ("https://github.com/"));
            std::printf ("LibraryTest: the update check says the newest is %s (%s)\n", latest.toRawUTF8(), page.toRawUTF8());
        }
        {
            // Ratings: refused before this computer checked in, taken after, averaged, taken back.
            PluginDescription d;
            d.name = "LibraryTest Synth " + String (Time::currentTimeMillis() % 100000); d.pluginFormatName = "VST3"; d.manufacturerName = "Test Maker";
            PluginRatings r (dir.getFile().getChildFile ("Ratings round.json"));
            r.server = host + "/v1/ratings";
            auto rate = [&] (const String& id, int stars)
            {
                bool done = false; String error;
                r.rate (d, stars, id, "0.1.203", [&] (const String& e) { error = e; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                return done ? error : String ("no answer");
            };
            const auto unknown = Uuid().toString();
            CHECK (rate (unknown, 5).contains ("does not know this computer"));
            const auto a = Uuid().toString(), b = Uuid().toString();
            String latest, page;
            UpdateCheck::fetchLatest ("0.1.203", a, latest, page, host + "/v1/latest");
            UpdateCheck::fetchLatest ("0.1.203", b, latest, page, host + "/v1/latest");
            CHECK (rate (a, 5).isEmpty() && r.mine (d) == 5 && r.of (d).count == 1);
            CHECK (rate (b, 2).isEmpty() && r.of (d).count == 2 && r.of (d).stars == 3.5);
            CHECK (rate (b, 4).isEmpty() && r.of (d).count == 2 && r.of (d).stars == 4.5);   // changed, not added
            CHECK (rate (b, 0).isEmpty() && r.of (d).count == 1 && r.mine (d) == 0);
            bool changed = false;
            r.onChange = [&] { changed = true; };
            r.refresh ("0.1.203", true);
            pumpUntil ([&] { return changed; }, 15000);
            CHECK (changed && r.of (d).count == 1 && r.of (d).stars == 5.0);
            PluginRatings again (dir.getFile().getChildFile ("Ratings round.json"));
            CHECK (again.of (d).count == 1 && again.mine (d) == 0);                // kept for menus with no network
            CHECK (rate (a, 0).isEmpty());                                        // the library keeps no test rating
        }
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
        CHECK (lib.isSignedIn() && lib.signedInName() == "Test P." && lib.signedInUid() == "test-player");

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
            // The file went with the listed name written in, so its size is that text's
            const auto sent = Library::fileTextFor (soundFile.loadFileAsString(), entry);
            CHECK (e.name == entry.name && e.kind == "Synths" && e.uploaderName == "Test P." && e.plugins.size() == 3 && e.size == (int) sent.getNumBytesAsUTF8());
            CHECK (e.createdAt.toMilliseconds() > 0 && e.downloads == 0 && e.mine && ! e.starred && e.stagerigVersion == "test");
            const auto dest = dir.getFile().getChildFile ("down").getChildFile ("got.stagerig-sound");
            done = false;
            lib.download (e, dest, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk() && dest.loadFileAsString() == sent);
            if (got.failed()) std::printf ("  download: %s\n", got.getErrorMessage().toRawUTF8());

            done = false;
            lib.star (id, true, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk());

            done = false;
            lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (entries.size() > 0 && entries[0].id == id && entries[0].downloads == 1 && entries[0].stars == 1 && entries[0].starred);

            done = false;
            lib.report (id, "testing the report", [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk());
            if (got.failed()) std::printf ("  report: %s\n", got.getErrorMessage().toRawUTF8());

            // Notes: one written, read back as mine; the sharer (the same account here) answers it; removed, its answer goes too
            {
                Array<Library::Note> notes;
                bool canAnswer = false;
                auto read = [&] { done = false; lib.notes (id, [&] (Result r, Array<Library::Note> n, bool c) { got = r; notes = n; canAnswer = c; done = true; }); pumpUntil ([&] { return done; }, 15000); };
                read();
                CHECK (done && got.wasOk() && notes.isEmpty() && canAnswer);
                done = false;
                lib.addNote (id, "Lovely with the mod wheel up", {}, [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.wasOk());
                if (got.failed()) std::printf ("  note: %s\n", got.getErrorMessage().toRawUTF8());
                read();
                CHECK (notes.size() == 1 && notes[0].text == "Lovely with the mod wheel up" && notes[0].mine && notes[0].bySharer && notes[0].answerId.isEmpty() && notes[0].createdAt.toMilliseconds() > 0);
                const auto noteId = notes.size() == 1 ? notes[0].id : String();
                done = false;
                lib.addNote (id, "Thank you", noteId, [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.wasOk());
                read();
                CHECK (notes.size() == 1 && notes[0].answer == "Thank you" && notes[0].answerMine && notes[0].answerId.isNotEmpty());
                done = false;
                lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (entries.size() > 0 && entries[0].id == id && entries[0].notes == 2);
                done = false;
                lib.reportNote (noteId, "testing", [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.wasOk());
                done = false;
                lib.removeNote (noteId, [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.wasOk());
                read();
                CHECK (notes.isEmpty());
            }

            // A newer version in its place: the entry changes, its id, star and download stay
            auto newer = entry;
            newer.id = id;
            newer.name = entry.name + " v2";
            newer.kind = "Organs";
            newer.about = "Now an organ";
            done = false;
            lib.replace (soundFile, newer, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 20000);
            CHECK (done && got.wasOk());
            if (got.failed()) std::printf ("  replace: %s\n", got.getErrorMessage().toRawUTF8());
            done = false;
            lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (entries.size() > 0 && entries[0].id == id && entries[0].name == newer.name && entries[0].kind == "Organs" && entries[0].about == "Now an organ"
                   && entries[0].downloads == 1 && entries[0].stars == 1 && entries[0].mine);
            done = false;
            lib.download (entries[0], dest, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk() && JSON::parse (dest.loadFileAsString()).getProperty ("name", "").toString() == newer.name);   // the file carries the listed name

            // Someone else's cannot be replaced: a made-up id is nobody's
            done = false;
            newer.id = "nothere00000000000000";
            lib.replace (soundFile, newer, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 20000);
            CHECK (done && got.failed());
        }

        // Signing in with a code by email, when this library sends mail (wrangler dev --var DEV_FAKE_MAIL:1 says the code back)
        done = false; bool offersEmail = false;
        lib.signInWays ([&] (bool g, bool e) { offersEmail = g && e; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done);
        if (offersEmail)
        {
            lib.signOut();
            done = false; String requestId, devCode; int minutes = 0;
            lib.emailStart ("someone@example.org", "Em Player", [&] (Result r, String req, int m, String dev) { got = r; requestId = req; minutes = m; devCode = dev; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk() && requestId.isNotEmpty() && minutes > 0);
            if (got.failed()) std::printf ("  email start: %s\n", got.getErrorMessage().toRawUTF8());
            if (devCode.isNotEmpty())
            {
                done = false;
                lib.emailFinish (requestId, "000 000", [&] (Result r) { got = r; done = true; });      // a wrong code: refused, with a sentence
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.failed() && got.getErrorMessage().isNotEmpty() && ! lib.isSignedIn());
                done = false;
                lib.emailFinish (requestId, " " + devCode.substring (0, 3) + " " + devCode.substring (3) + " ", [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                CHECK (done && got.wasOk() && lib.isSignedIn() && lib.signedInName() == "Em P." && lib.signedInUid().startsWith ("e"));
                if (got.failed()) std::printf ("  email finish: %s\n", got.getErrorMessage().toRawUTF8());
            }
            else std::printf ("  (the library sent a real mail: the code step was not run)\n");
            done = false;
            lib.emailStart ("not an address", "", [&] (Result r, String, int, String) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.failed());
        }
        else std::printf ("  (this library does not offer the email sign-in: skipped)\n");

        lib.signOut();
        CHECK (! lib.isSignedIn());
        done = false;
        lib.report (id, "signed out", [&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.failed());                         // sharing and reporting need a sign-in
        done = false;
        lib.remove (id, [&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.failed() && got.getErrorMessage() == "Sign in first");
        done = false;
        lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (got.wasOk() && entries.size() > 0 && entries[0].id == id && ! entries[0].mine);   // listed as anyone

        // Signed back in, the sharer takes it out
        done = false;
        lib.signIn ([&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.wasOk());
        done = false;
        lib.remove (id, [&] (Result r) { got = r; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        CHECK (done && got.wasOk());
        if (got.failed()) std::printf ("  remove: %s\n", got.getErrorMessage().toRawUTF8());
        done = false;
        lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
        pumpUntil ([&] { return done; }, 15000);
        bool still = false;
        for (const auto& e : entries) still = still || e.id == id;
        CHECK (got.wasOk() && ! still);

        // A set of effects: shared beside the sounds, listed apart from them, fetched as it went
        {
            const auto fxFile = File::getSpecialLocation (File::tempDirectory).getChildFile ("librarytest-" + String (Time::currentTimeMillis()) + ".stagerig-effects");
            fxFile.replaceWithText ("{\"stagerigEffects\":1,\"name\":\"Bright\",\"kind\":\"EQ and tone\",\"effects\":[{\"plugin\":\"<PLUGIN name=\\\"Calf Exciter\\\" format=\\\"LV2\\\" file=\\\"/home/someone/lv2/calf.lv2\\\"/>\"}],\"mappings\":[],\"panel\":[]}");
            Result fr = Result::ok();
            auto fx = Library::describe (fxFile, fr);
            CHECK (fr.wasOk() && fx.effects && fx.kind == "EQ and tone" && fx.plugins.size() == 1 && fx.plugins[0].name == "Calf Exciter" && fx.plugins[0].id == "calf.lv2");
            CHECK (! Library::fileTextFor (fxFile.loadFileAsString(), fx).contains ("/home/someone"));
            fx.name = "Bright " + String (Time::currentTimeMillis() % 100000);
            done = false; String fxId;
            lib.share (fxFile, fx, [&] (Result r, String newId) { got = r; fxId = newId; done = true; });
            pumpUntil ([&] { return done; }, 20000);
            CHECK (done && got.wasOk() && fxId.length() == 20);
            if (got.failed()) std::printf ("  share effects: %s\n", got.getErrorMessage().toRawUTF8());
            done = false;
            lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            bool amongSounds = false;
            for (const auto& e : entries) amongSounds = amongSounds || e.id == fxId || e.effects;
            CHECK (got.wasOk() && ! amongSounds);
            done = false;
            lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; }, Library::What::effects);
            pumpUntil ([&] { return done; }, 15000);
            const Library::Entry* mineFx = nullptr;
            bool allFx = true;
            for (const auto& e : entries) { allFx = allFx && e.effects; if (e.id == fxId) mineFx = &e; }
            CHECK (got.wasOk() && allFx && mineFx != nullptr && mineFx->name == fx.name && mineFx->mine);
            if (mineFx != nullptr)
            {
                const auto back = fxFile.getSiblingFile ("librarytest-back.stagerig-effects");
                done = false;
                lib.download (*mineFx, back, [&] (Result r) { got = r; done = true; });
                pumpUntil ([&] { return done; }, 15000);
                const auto v = JSON::parse (back.loadFileAsString());
                CHECK (got.wasOk() && (int) v.getProperty ("stagerigEffects", 0) == 1 && v.getProperty ("name", var()).toString() == fx.name);
                back.deleteFile();
            }
            done = false;
            lib.remove (fxId, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk());
            fxFile.deleteFile();
        }

        // A song: listed apart, its charts with it, made into its file again when fetched
        {
            const auto songFolder = dir.getFile().getChildFile ("song");
            songFolder.createDirectory();
            MemoryBlock pdf ("%PDF\0\xff\x01", 7);
            pdf.append (soundJson, 4000);
            songFolder.getChildFile (CharPointer_UTF8 ("\xc3\x9c" "ber & so (1).pdf")).replaceWithData (pdf.getData(), pdf.getSize());
            songFolder.getChildFile ("Chords.cho").replaceWithText ("[C]One [F]two");
            const StringArray names { String (CharPointer_UTF8 ("\xc3\x9c" "ber & so (1).pdf")), "Chords.cho" };
            auto v = JSON::parse ("{\"stagerigSong\":1,\"name\":\"T\",\"main\":0,\"song\":{\"name\":\"T\",\"tempoBpm\":125,\"key\":2,\"keyMode\":0,\"markers\":[{\"name\":\"Intro\"},{\"name\":\"Solo\"}],\"charts\":[]}}");
            for (const auto& n : names)
            {
                auto* c = new DynamicObject();
                c->setProperty ("file", n);
                if (n == "Chords.cho") c->setProperty ("title", "Chords");
                v.getProperty ("song", var()).getProperty ("charts", var()).getArray()->add (var (c));
            }
            auto* kb = new DynamicObject();
            kb->setProperty ("name", "Upper");
            kb->setProperty ("start", 0);
            kb->setProperty ("sounds", Array<var> { JSON::parse (soundJson).getProperty ("program", var()) });
            v.getDynamicObject()->setProperty ("keyboards", Array<var> { var (kb) });
            const auto songFile = songFolder.getChildFile ("T.stagerig-song");
            CHECK (Library::writeSongFile (songFile, JSON::toString (v), songFolder, names));
            Result sr = Result::ok();
            auto song = Library::describe (songFile, sr);
            CHECK (sr.wasOk() && song.song && ! song.effects && song.plugins.size() == 3 && song.charts.size() == 2 && song.charts[1].title == "Chords");
            song.name = "Song " + String (Time::currentTimeMillis() % 100000);
            song.kind = "Pop"; song.artist = "The Testers";
            auto find = [&] (const String& wanted)
            {
                done = false;
                lib.list ([&] (Result r, Array<Library::Entry> es) { got = r; entries = es; done = true; }, Library::What::songs);
                pumpUntil ([&] { return done; }, 15000);
                for (const auto& e : entries) { CHECK (e.song); if (e.id == wanted) return e; }
                return Library::Entry();
            };
            done = false; String songId;
            lib.share (songFile, song, [&] (Result r, String newId) { got = r; songId = newId; done = true; });
            pumpUntil ([&] { return done; }, 30000);
            CHECK (done && got.wasOk() && songId.length() == 20);
            if (got.failed()) std::printf ("  share song: %s\n", got.getErrorMessage().toRawUTF8());
            auto listed = find (songId);
            CHECK (listed.mine && listed.artist == "The Testers" && listed.tempo == 125.0 && listed.keyRoot == 2 && listed.parts.size() == 2
                   && listed.keyboards.size() == 1 && listed.keyboards[0].sounds[0] == "Test Pad" && listed.charts.size() == 2);
            const auto back = songFolder.getChildFile ("back.stagerig-song");
            auto fetch = [&] { done = false; lib.download (listed, back, [&] (Result r) { got = r; done = true; }); pumpUntil ([&] { return done; }, 20000); CHECK (got.wasOk()); };
            fetch();
            {
                ZipFile zip (back);
                const auto bv = JSON::parse (Library::textOf (back));
                CHECK (bv.getProperty ("name", "").toString() == song.name && bv.getProperty ("libraryId", "").toString() == songId && bv.getProperty ("artist", "").toString() == "The Testers");
                CHECK (bv.getProperty ("song", var()).getProperty ("charts", var()).size() == 2);
                MemoryBlock got2;
                if (const auto* e = zip.getEntry ("charts/" + names[0])) { std::unique_ptr<InputStream> in (zip.createStreamForEntry (*e)); in->readIntoMemoryBlock (got2); }
                CHECK (got2 == pdf);                              // byte for byte
            }
            // Updated with its charts left out: the library has none, and the fetched song names none
            done = false;
            auto without = song;
            without.id = songId;
            without.charts.clear();
            lib.replace (songFile, without, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 20000);
            CHECK (done && got.wasOk());
            listed = find (songId);
            CHECK (listed.charts.isEmpty());
            fetch();
            CHECK (JSON::parse (Library::textOf (back)).getProperty ("song", var()).getProperty ("charts", var()).size() == 0);
            // A chart that cannot go takes the whole share with it
            auto broken = song;
            broken.name = "Broken " + song.name;
            broken.charts.add ({ {}, "Not in the file.pdf", {}, 1 });
            done = false;
            lib.share (songFile, broken, [&] (Result r, String) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 30000);
            CHECK (done && got.failed() && got.getErrorMessage().contains ("Not in the file.pdf"));
            find (songId);
            for (const auto& e : entries) CHECK (e.name != broken.name);
            done = false;
            lib.remove (songId, [&] (Result r) { got = r; done = true; });
            pumpUntil ([&] { return done; }, 15000);
            CHECK (done && got.wasOk());
        }
        lib.signOut();
    }
    else std::printf ("LibraryTest: no STAGERIG_LIBRARY_EMULATOR; the live round was not run\n");

    std::printf ("LibraryTest: %d ok, %d failed\n", passes, failures);
    if (failures == 0) std::printf ("LibraryTest: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
