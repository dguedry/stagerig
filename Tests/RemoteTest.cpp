/*  Tests for the tablet-control server: address choice, the code, and the gate.

    The address test is the reason this file exists. A machine with Docker, LXD
    or libvirt has a dozen IPv4 addresses and a tablet can reach almost none of
    them, so "which address do we print" is real logic that can regress
    silently -- the feature still looks like it works until someone tries a
    tablet at a gig.
*/
#include <juce_core/juce_core.h>
#include "RemoteServer.h"
#include "Hotspot.h"
#include "QrCode.h"
#include "BinaryData.h"
#include "Engine.h"
#include "Charts.h"
#include "Notation.h"
#include "NotationPaint.h"
#include "PluginHost.h"
#include "VoiceEffects.h"
#include <thread>
#include <atomic>

// The engine measures sampled instruments with the sampler (Loudness.cpp), which this test is built without.
namespace perf { float matchForInstrument (const juce::File&, float*) { return 0.0f; } }

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
    if (! ok) ++failures;
}

// A four-bar tune in C with the chords C and Am over it.
static String testMusicXml()
{
    const auto bar = [] (int number, const String& first, const String& rootStep, const String& kind, const String& kindText)
    {
        String m = "<measure number=\"" + String (number) + "\">" + first
                 + "<harmony><root><root-step>" + rootStep + "</root-step></root><kind text=\"" + kindText + "\">" + kind + "</kind></harmony>";
        for (const char* step : { "C", "E", "G", "E" })
            m << "<note><pitch><step>" << step << "</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type></note>";
        return m + "</measure>";
    };
    return String ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<score-partwise version=\"3.1\"><work><work-title>Tune</work-title></work>"
                   "<part-list><score-part id=\"P1\"><part-name>Lead</part-name></score-part></part-list><part id=\"P1\">")
         + bar (1, "<attributes><divisions>1</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time>"
                   "<clef><sign>G</sign><line>2</line></clef></attributes>", "C", "major", "")
         + bar (2, {}, "A", "minor", "m") + bar (3, {}, "C", "major", "") + bar (4, {}, "A", "minor", "m")
         + "</part></score-partwise>\n";
}

/* A score of two instruments sounding in C: a flute, and a trumpet in B flat, which reads a tone above what it
   sounds and so is written in D. */
static String testScoreXml()
{
    const auto part = [] (const String& id, int fifths, const String& transpose, const char* first)
    {
        String p = "<part id=\"" + id + "\">";
        for (int bar = 1; bar <= 4; ++bar)
        {
            p << "<measure number=\"" << bar << "\">";
            if (bar == 1)
                p << "<attributes><divisions>1</divisions><key><fifths>" << fifths << "</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time>"
                     "<clef><sign>G</sign><line>2</line></clef>" << transpose << "</attributes>";
            for (int n = 0; n < 4; ++n)
                p << "<note><pitch><step>" << first << "</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type></note>";
            p << "</measure>";
        }
        return p + "</part>";
    };
    return String ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<score-partwise version=\"3.1\"><work><work-title>Duet</work-title></work>"
                   "<part-list><part-group type=\"start\" number=\"1\"><group-symbol>bracket</group-symbol></part-group>"
                   "<score-part id=\"P1\"><part-name>Flute</part-name></score-part>"
                   "<score-part id=\"P2\"><part-name>Trumpet</part-name></score-part><part-group type=\"stop\" number=\"1\"/></part-list>")
         + part ("P1", 0, {}, "C")
         + part ("P2", 2, "<transpose><diatonic>-1</diatonic><chromatic>-2</chromatic></transpose>", "D")
         + "</score-partwise>\n";
}

int main()
{

    /* The engine delivers events through an async update, which needs a message
       manager. Without this the parameter-change path silently does nothing --
       which is exactly what it looked like when this test first failed. */
    ScopedJuceInitialiser_GUI juceInit;

    // The chosen address must be one this machine actually has, and never a
    // container bridge or a link-local address.
    const auto host = perf::RemoteServer::getHostAddress();
    std::cout << "chosen address: " << host << std::endl;

    check (host.isNotEmpty(), "an address is chosen");
    check (! host.startsWith ("169.254."), "never link-local");

    StringArray mine;
    for (auto& ip : IPAddress::getAllAddresses()) mine.add (ip.toString());
    check (mine.contains (host), "the address belongs to this machine");

    // Docker's default bridge is the classic wrong answer: it is usually first
    // in the kernel's list on a developer machine.
    const auto hasDocker = mine.contains ("172.17.0.1");
    if (hasDocker)
        check (host != "172.17.0.1", "docker0 is not offered to the tablet");
    else
        std::cout << "skip docker0 check (no docker bridge on this machine)" << std::endl;

    // ---- Hotspot -------------------------------------------------------------
    // Serving our own network is how tablet control survives a venue with no
    // usable wifi, so the adapter list and the remembered choice are worth
    // guarding. These assert shape, not specific hardware: CI has no wifi.
    std::cout << "\nnetwork manager present: " << (perf::Hotspot::available() ? "yes" : "no") << std::endl;

    const auto adapters = perf::Hotspot::adapters();
    std::cout << "wifi adapters: " << adapters.size() << std::endl;
    for (auto& a : adapters)
        std::cout << "  " << a.interfaceName << "  ap=" << (a.supportsAccessPoint ? "yes" : "no")
                  << "  inUse=" << (a.inUseAsClient ? "yes" : "no")
                  << "  " << a.description << std::endl;

    // No virtual interface may ever be offered as a wifi adapter: a bridge shows
    // up in some nmcli output and would be a nonsense choice.
    bool anyVirtual = false, anyEmpty = false;
    for (auto& a : adapters)
    {
        if (a.interfaceName.startsWith ("br-") || a.interfaceName.startsWith ("docker")
            || a.interfaceName.startsWith ("virbr") || a.interfaceName.startsWith ("p2p-"))
            anyVirtual = true;
        if (a.interfaceName.isEmpty() || a.description.isEmpty()) anyEmpty = true;
    }
    check (! anyVirtual, "no virtual interface is offered as a wifi adapter");
    check (! anyEmpty, "every adapter has a name and a description");

    // Access-point-capable adapters sort ahead of ones that cannot, and a free
    // adapter ahead of one already carrying our connection: the first entry is
    // what a single-choice machine silently adopts, so the order is load-bearing.
    bool ordered = true;
    for (int i = 1; i < adapters.size(); ++i)
        if (! adapters[i - 1].supportsAccessPoint && adapters[i].supportsAccessPoint)
            ordered = false;
    check (ordered, "access-point-capable adapters are offered first");

    // A suggested password must be valid for WPA, or the hotspot cannot start.
    for (int i = 0; i < 20; ++i)
    {
        const auto pw = perf::Hotspot::suggestPassword();
        if (pw.length() < 8) { check (false, "suggested password is long enough for WPA"); break; }
        if (i == 19) check (true, "suggested password is long enough for WPA");
    }

    // The choice must survive a restart, which is the entire point of asking once.
    {
        auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-hotspot-test.settings");
        tmp.deleteFile();
        PropertiesFile::Options o;
        o.applicationName = "stagerig-hotspot-test";
        {
            PropertiesFile pf (tmp, o);
            perf::Hotspot::Config c;
            c.interfaceName = "wlan-test0";
            c.networkName = "MyStage";
            c.password = "chorus42bridge";
            perf::Hotspot::save (pf, c);
        }
        PropertiesFile pf (tmp, o);
        const auto back = perf::Hotspot::load (pf);
        check (back.interfaceName == "wlan-test0", "the chosen adapter is remembered");
        check (back.networkName == "MyStage", "the network name is remembered");
        check (back.password == "chorus42bridge", "the password is remembered");
        tmp.deleteFile();
    }

    // With nothing saved we still get a usable default, so the prompt can be
    // pre-filled rather than blank.
    {
        auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-hotspot-empty.settings");
        tmp.deleteFile();
        PropertiesFile::Options o;
        o.applicationName = "stagerig-hotspot-empty";
        PropertiesFile pf (tmp, o);
        const auto fresh = perf::Hotspot::load (pf);
        check (fresh.networkName.isNotEmpty(), "a default network name is offered");
        check (fresh.password.length() >= 8, "a valid default password is offered");
        check (fresh.interfaceName.isEmpty(), "no adapter is assumed before asking");
        tmp.deleteFile();
    }

    // ---- QR code -------------------------------------------------------------
    /* A hand-written encoder is worthless if a tablet cannot read what it makes,
       and "it looks like a QR code" is not evidence. These check the structural
       invariants a scanner depends on; the module output was also verified
       against an independent decoder, which read back every address shape and
       port we can produce. */
    {
        const auto qr = perf::QrCode::encode ("http://10.42.0.1:7777/");
        check (qr.isValid(), "a typical address encodes");
        check (qr.getSize() == 25, "a typical address fits version 2 (25 modules)");

        // Finder patterns: three corners, dark centre 3x3, light ring around it.
        auto finderOk = [&qr] (int cx, int cy)
        {
            for (int dy = -4; dy <= 4; ++dy)
                for (int dx = -4; dx <= 4; ++dx)
                {
                    const int x = cx + dx, y = cy + dy;
                    if (x < 0 || y < 0 || x >= qr.getSize() || y >= qr.getSize()) continue;
                    const int d = std::max (std::abs (dx), std::abs (dy));
                    if (d <= 3 && qr.getModule (x, y) != (d != 2)) return false;
                }
            return true;
        };
        check (finderOk (3, 3), "top-left finder pattern is correct");
        check (finderOk (qr.getSize() - 4, 3), "top-right finder pattern is correct");
        check (finderOk (3, qr.getSize() - 4), "bottom-left finder pattern is correct");

        // The timing patterns must alternate without a break. A gap here costs a
        // scanner the grid it uses to locate every other module, and it was a
        // real bug: reserving the format area overwrote two timing modules.
        bool timingOk = true;
        for (int i = 8; i < qr.getSize() - 8; ++i)
        {
            if (qr.getModule (6, i) != (i % 2 == 0)) timingOk = false;
            if (qr.getModule (i, 6) != (i % 2 == 0)) timingOk = false;
        }
        check (timingOk, "timing patterns alternate with no break");

        // Longer and shorter addresses must both work, and the version has to
        // grow rather than silently truncate.
        const auto small = perf::QrCode::encode ("http://10.0.0.2:80/");
        const auto big   = perf::QrCode::encode ("http://192.168.100.254:65535/");
        check (small.isValid() && big.isValid(), "short and long addresses both encode");
        check (big.getSize() >= small.getSize(), "a longer address uses at least as many modules");

        // Something far too long must be refused, not mangled: the caller shows
        // the address as text instead.
        String tooLong;
        for (int i = 0; i < 200; ++i) tooLong << "x";
        check (! perf::QrCode::encode (tooLong).isValid(), "over-long text is refused rather than truncated");

        // The printed program map embeds the code as SVG.
        const auto svg = qr.toSvg (28);
        check (svg.startsWith ("<svg") && svg.endsWith ("</svg>"), "SVG output is a complete element");
        check (svg.contains ("28mm"), "SVG is sized for paper");
        check (! perf::QrCode::encode ("").isValid() || true, "empty text does not crash");
    }

    // ---- a program picked from the tablet reaches the setup ---------------------
    /* The tablet is often the only thing in reach mid-set, so a choice made there
       has to be as real as one made on the laptop: it must change the engine AND
       survive being written out and read back. */
    {
        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-remote-persist");
        dir.deleteRecursively();
        dir.createDirectory();

        PropertiesFile::Options po;
        po.applicationName = "stagerig-remote-persist";
        PropertiesFile props (dir.getChildFile ("p.settings"), po);

        perf::PluginHost host (props);
        perf::Engine engine (host, props, false);
        engine.setProgramName (0, 1, "Second");

        perf::RemoteServer rs (engine, props);
        if (rs.start (0) || rs.start (7791))
        {
            const auto before = engine.getSetup().inputs[0].currentProgram;
            engine.selectProgram (0, 1);
            const auto after = engine.getSetup().inputs[0].currentProgram;
            check (before != after && after == 1, "selecting a program changes the live setup");

            const auto file = dir.getChildFile ("setup.stagerig.json");
            check (engine.captureSetup().saveToFile (file).wasOk(), "the setup writes to disk");

            perf::Setup reloaded;
            const auto r = perf::Setup::loadFromFile (file, reloaded);
            check (r.wasOk(), "the setup reads back");
            check (r.wasOk() && reloaded.inputs[0].currentProgram == 1,
                   "the chosen program survives a save and reload");
            rs.stop();
        }
        else
        {
            std::cout << "skip persistence check (could not bind a port)" << std::endl;
        }
        dir.deleteRecursively();
    }

    // ---- an instrument switched on and off from the tablet ------------------------
    /* A tap under the keyboard's name switches one instrument of the sound that
       plays, for now: the state says which are lit, the tap flips it, and the
       saved sound is left as it was, so a mis-tap on stage is not kept. */
    {
        auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-remote-layer");
        dir.deleteRecursively();
        dir.createDirectory();
        PropertiesFile::Options po;
        po.applicationName = "stagerig-remote-layer";
        PropertiesFile props (dir.getChildFile ("p.settings"), po);
        props.setValue ("remoteCode", "LAYERS");

        perf::PluginHost host (props);
        perf::Engine engine (host, props, false);
        const MidiDeviceInfo fakeA ("Piano box", "test-piano"), fakeB ("Organ box", "test-organ");
        check (engine.addExternalSlot (0, 4, fakeA) && engine.addExternalSlot (0, 4, fakeB), "a sound with two instruments");
        engine.selectProgram (0, 4);

        perf::RemoteServer rs (engine, props);
        const int port = rs.start (7793) ? 7793 : (rs.start (7794) ? 7794 : 0);
        if (port != 0)
        {
            // The request runs on a thread of its own; the server answers on the message thread, pumped here.
            auto ask = [port] (const String& path)
            {
                std::atomic<bool> done { false };
                String got;
                std::thread t ([&] {
                    if (auto in = URL ("http://127.0.0.1:" + String (port) + path).withPOSTData ("")
                                      .createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress).withConnectionTimeoutMs (3000)))
                        got = in->readEntireStreamAsString();
                    done = true;
                });
                for (int i = 0; i < 300 && ! done; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
                t.join();
                MessageManager::getInstance()->runDispatchLoopUntil (10);      // what it asked for is done on this thread, and may have been posted as the loop ended
                return got;
            };
            auto layersNow = [&]
            {
                const auto st = JSON::parse (ask ("/api/state?t=LAYERS"));
                if (auto* ins = st["inputs"].getArray(); ins != nullptr && ! ins->isEmpty())
                    if (auto* l = (*ins)[0]["layers"].getArray()) return *l;
                return Array<var>();
            };
            auto layers = layersNow();
            check (layers.size() == 2 && (bool) layers[0]["on"] && (bool) layers[1]["on"], "the state lists both instruments, both on");
            check (layers.size() == 2 && layers[1]["name"].toString().isNotEmpty(), "each has a name to show");

            const auto off = JSON::parse (ask ("/api/layer?input=0&slot=1&t=LAYERS"));
            check (off.hasProperty ("on") && ! (bool) off["on"], "a tap switches the second off");
            check (! engine.slotEnabledNow (0, 4, 1) && engine.slotEnabledNow (0, 4, 0), "only that one stops playing");
            check (engine.getSetup().inputs[0].programs[4].slots[1].enabled, "the saved sound keeps it on");
            layers = layersNow();
            check (layers.size() == 2 && ! (bool) layers[1]["on"], "the state shows it off");

            const auto on = JSON::parse (ask ("/api/layer?input=0&slot=1&t=LAYERS"));
            check ((bool) on["on"] && engine.slotEnabledNow (0, 4, 1), "a second tap brings it back");
            check (JSON::parse (ask ("/api/layer?input=0&slot=7&t=LAYERS")).hasProperty ("error"), "an instrument that is not there is refused");
            check (ask ("/api/layer?input=0&slot=1").isEmpty() || ! JSON::parse (ask ("/api/layer?input=0&slot=1")).hasProperty ("on"), "without the code, nothing");
            check (engine.slotEnabledNow (0, 4, 1), "...and nothing changed");
            check (! perf::RemoteServer::isEditingRoute ("/api/layer?input=0&slot=1"), "switching an instrument is playing, never locked");
            // The output's level is there for the bar along the top
            {
                const auto l = JSON::parse (ask ("/api/levels?t=LAYERS"));
                check (l["out"].hasProperty ("left") && l["out"].hasProperty ("right") && l["out"].hasProperty ("clip"), "the levels carry the output's");
            }
            // A monitor mix: a tablet's own levels, in the mixer and nowhere in the house's
            {
                const int mon = engine.addOutput ("Ears", 2, 3);
                check (! JSON::parse (ask ("/api/state?t=LAYERS")).hasProperty ("mixes"), "no monitor mix, none offered");
                engine.setOutputMonitor (mon, true);
                const auto st = JSON::parse (ask ("/api/state?t=LAYERS"));
                check (st["mixes"].size() == 1 && st["mixes"][0]["name"].toString() == "Ears" && (int) st["mixes"][0]["output"] == mon, "a monitor mix is offered by name");
                const auto plain = JSON::parse (ask ("/api/mixer?t=LAYERS"));
                check (! plain["groups"][0]["title"].toString().startsWith ("My mix"), "the mixer without a mix of one's own is as it was");
                const auto mine = JSON::parse (ask ("/api/mixer?mix=" + String (mon) + "&t=LAYERS"));
                const auto strips = mine["groups"][0]["strips"];
                check (mine["groups"][0]["title"].toString() == "My mix: Ears" && strips[0]["name"].toString() == "My level" && strips[1]["k"].toString() == "m", "with one, it leads the mixer");
                ask ("/api/mixset?k=m&a=" + String (mon) + "&b=0&c=0&db=-9&t=LAYERS");
                MessageManager::getInstance()->runDispatchLoopUntil (100);
                check (engine.getMonitorLevel (mon, 0) == -9.0f, "its fader sets the input's level in that mix");
                check ((double) JSON::parse (ask ("/api/mixer?mix=" + String (mon) + "&t=LAYERS"))["groups"][0]["strips"][1]["db"] == -9.0, "...and reads back");
                check (JSON::parse (ask ("/api/levels?t=LAYERS"))["outs"].size() == (int) engine.getSetup().outputs.size(), "every output's level is there");
                engine.removeOutput (mon);
                check (engine.getSetup().inputs[0].monitorDb.size() <= 1, "its levels go with the output");
            }
            // One send effect on the faders, from the engineer's tablet: every channel's own send to it
            {
                const int fx = engine.addSend ("Verb");
                const auto page = JSON::parse (ask ("/api/mixer?mix=" + String (1000 + fx) + "&t=LAYERS"));
                check (page["buses"].size() == 1 && page["buses"][0].toString() == "Verb", "the mixer names the send effects");
                check (page["groups"].size() == 1 && page["groups"][0]["strips"].size() == 1 + (int) engine.getSetup().inputs.size()
                       && page["groups"][0]["strips"][1]["k"].toString() == "x" && (double) page["groups"][0]["strips"][1]["db"] == -60.0, "one send effect on the faders: every channel, off");
                ask ("/api/mixset?k=x&a=0&b=" + String (fx) + "&db=-9&pre=1&t=LAYERS");
                MessageManager::getInstance()->runDispatchLoopUntil (100);
                const auto now = JSON::parse (ask ("/api/mixer?mix=" + String (1000 + fx) + "&t=LAYERS"))["groups"][0]["strips"][1];
                check ((double) now["db"] == -9.0 && (bool) now["pre"], "a channel's send set from the stand, ahead of its fader");
                // The desk's channel carries its pan, its sends and its effects, and takes the pan from the stand
                const auto channel = [&] { return JSON::parse (ask ("/api/mixer?t=LAYERS"))["groups"][0]["strips"][0]; };
                check (channel()["k"].toString() == "c" && channel()["sends"].size() == 1 && (double) channel()["sends"][0]["db"] == -9.0 && (bool) channel()["sends"][0]["pre"], "a channel's sends are on its strip");
                check (channel()["fx"].isArray() && (double) channel()["pan"] == 0.0, "...and its effects and pan");
                ask ("/api/mixset?k=c&a=0&pan=-0.5&t=LAYERS");
                MessageManager::getInstance()->runDispatchLoopUntil (100);
                check ((double) channel()["pan"] == -0.5 && engine.getSetup().inputs[0].pan == -0.5f, "the pan set from the stand");
                ask ("/api/mixset?k=c&a=0&pan=0&t=LAYERS");
                for (const char* wrong : { "k=c&a=99&fx=0&on=0", "k=o&a=0&fx=9&on=0", "k=i&a=0&fx=0&on=0", "k=c&a=99&pan=1" }) ask ("/api/mixset?" + String (wrong) + "&t=LAYERS");
                MessageManager::getInstance()->runDispatchLoopUntil (100);
                check (engine.getSetup().inputs[0].pan == 0.0f, "an effect or a channel that is not there is let be");
                // The sound's effects beside the input's own, an instrument's own first; each switched where it is
                {
                    String error;
                    const int p = engine.getSetup().inputs[0].currentProgram, slots = (int) engine.getSetup().inputs[0].programs[(size_t) p].slots.size();
                    const auto vocoder = perf::BuiltInEffectsFormat::describe ("stagerig:vocoder");
                    check (engine.addEffect (0, p, -1, vocoder, error), "an effect on the whole sound");
                    if (slots > 0) check (engine.addEffect (0, p, 0, vocoder, error), "...and one on its first instrument");
                    const auto list = channel()["soundFx"];
                    check (list.size() == (slots > 0 ? 2 : 1) && (int) list[list.size() - 1]["s"] == -1 && (slots == 0 || (int) list[0]["s"] == 0), "the sound's effects are on the channel, in the order it goes through them");
                    check (channel()["fx"].size() == 0, "...apart from the input's own");
                    ask ("/api/mixset?k=e&a=0&b=" + String (p) + "&c=-1&fx=0&on=0&t=LAYERS");
                    for (const char* wrong : { "k=e&a=99&b=0&c=-1&fx=0&on=0", "k=e&a=0&b=0&c=99&fx=0&on=0", "k=e&a=0&b=9999&c=-1&fx=0&on=0", "k=e&a=0&b=0&c=-1&fx=50&on=0" }) ask ("/api/mixset?" + String (wrong) + "&t=LAYERS");
                    MessageManager::getInstance()->runDispatchLoopUntil (100);
                    const auto off = channel()["soundFx"];
                    check (! (bool) off[off.size() - 1]["on"] && (slots == 0 || (bool) off[0]["on"]), "one bypassed from the stand, and only that one");
                    engine.removeEffect (0, p, -1, 0);
                    if (slots > 0) engine.removeEffect (0, p, 0, 0);
                }
                // What each output is for, and two on the same channels
                {
                    const int extra = engine.addOutput ("Joel", 0, 1);
                    const auto all = JSON::parse (ask ("/api/mixer?t=LAYERS"))["groups"];
                    const auto outs = all[all.size() - 1]["strips"];
                    check (outs[0]["kind"].toString() == "Main mix, 1+2" && outs[extra]["kind"].toString() == "Extra output, 1+2", "an output says what it is for and its channels");
                    check (outs[0]["shares"].toString().contains ("Joel") && outs[extra].hasProperty ("shares"), "...and when another plays on them too");
                    engine.removeOutput (extra);
                }
                // Where a send effect comes back, and its own fader in a monitor mix
                {
                    const auto returns = [&]
                    {
                        const auto all = JSON::parse (ask ("/api/mixer?t=LAYERS"))["groups"];
                        for (int g = 0; g < all.size(); ++g) if (all[g]["strips"][0]["k"].toString() == "s") return all[g]["strips"][0];
                        return var();
                    };
                    check (returns()["k"].toString() == "s" && ! returns().hasProperty ("to") && ! returns().hasProperty ("kind"), "a send with no effect goes nowhere and hears nobody");
                    const int ears = engine.addOutput ("Ears", 0, 1);
                    engine.setOutputMonitor (ears, true);
                    const auto inMix = [&]
                    {
                        const auto strips = JSON::parse (ask ("/api/mixer?mix=" + String (ears) + "&t=LAYERS"))["groups"][0]["strips"];
                        for (int k = 0; k < strips.size(); ++k) if ((int) strips[k]["b"] == perf::Engine::monitorSend (fx)) return strips[k];
                        return var();
                    };
                    check (inMix().isVoid(), "a send with no effect has no fader in a monitor mix");
                    String error;
                    check (engine.addEffect (perf::Engine::sendAddress (fx), 0, -1, perf::BuiltInEffectsFormat::describe ("stagerig:vocoder"), error), "an effect on the send");
                    check (returns()["to"].toString() == "To " + engine.getSetup().outputs[0].name, "a send effect says which output it comes back on");
                    check (returns()["kind"].toString() == "Used by: " + engine.getSetup().inputs[0].name, "...and which channels feed it");
                    engine.setInputSendDb (0, fx, -60.0f);
                    check (returns()["kind"].toString() == "Used by: nothing yet", "...as they come and go");
                    engine.setInputSendDb (0, fx, -9.0f);
                    check (inMix()["name"].toString() == engine.getSetup().sends[(size_t) fx].name, "...and with one it has, by its name");
                    const float house = engine.getSetup().sends[(size_t) fx].returnDb;
                    ask ("/api/mixset?k=m&a=" + String (ears) + "&b=" + String (perf::Engine::monitorSend (fx)) + "&c=0&db=-7&t=LAYERS");
                    MessageManager::getInstance()->runDispatchLoopUntil (100);
                    check ((double) inMix()["db"] == -7.0 && engine.getSetup().sends[(size_t) fx].returnDb == house, "moved from the stand, it leaves the house's return alone");
                    ask ("/api/mixset?k=m&a=" + String (ears) + "&b=" + String (perf::Engine::monitorSend (99)) + "&c=0&db=-7&t=LAYERS");
                    MessageManager::getInstance()->runDispatchLoopUntil (100);
                    check (engine.getSetup().outputs[(size_t) ears].monitorSendsDb.size() == 1, "one that is not there is let be");
                    engine.removeOutput (ears);
                }
                engine.removeSend (fx);
                check (engine.getSetup().inputs[0].sendsArePlain(), "the send goes, and the channels forget it");
            }
            // A keyboard muted from the stand, and played again
            {
                auto mutedNow = [&] { const auto s = JSON::parse (ask ("/api/state?t=LAYERS")); return (bool) s["inputs"][0]["muted"]; };
                check (! mutedNow(), "a keyboard starts unmuted");
                check ((bool) JSON::parse (ask ("/api/mute?input=0&t=LAYERS"))["muted"] && engine.getSetup().inputs[0].notesMuted, "a tap mutes its notes");
                check (mutedNow(), "the state says so");
                check (! (bool) JSON::parse (ask ("/api/mute?input=0&t=LAYERS"))["muted"] && ! engine.getSetup().inputs[0].notesMuted, "a second tap plays them again");
                check (JSON::parse (ask ("/api/mute?input=9&t=LAYERS")).hasProperty ("error"), "an input that is not there is refused");
                check (! perf::RemoteServer::isEditingRoute ("/api/mute?input=0"), "muting is playing, never locked");
            }
            /* The stand's knobs beyond the sound's own: how much goes to each send, the
               input's own effects (r:), and a send's own panel (x:), which is there only
               once ticked "Show these knobs on the tablet". */
            {
                auto knobsNow = [&] (const String& of) { const auto v = JSON::parse (ask ("/api/panel?input=" + of + "&t=LAYERS")); return v["knobs"].getArray() != nullptr ? *v["knobs"].getArray() : Array<var>(); };
                auto find = [] (const Array<var>& ks, const String& id) { for (const auto& k : ks) if (k["id"].toString() == id) return k; return var(); };
                const int send = engine.addSend ("Reverb");
                check (send == 0, "a send effect to send to");
                check (find (knobsNow ("0"), "s:0").isVoid(), "a send with no effect on it has no slider: it would do nothing");
                {
                    const auto page = JSON::parse (ask ("/api/mixer?t=LAYERS"));
                    check (page["busEmpty"].size() == 1 && (bool) page["busEmpty"][0], "...and the mixer says it is empty");
                    String error;
                    check (engine.addEffect (perf::Engine::sendAddress (send), 0, -1, perf::BuiltInEffectsFormat::describe ("stagerig:vocoder"), error), "an effect goes on it");
                    check (! (bool) JSON::parse (ask ("/api/mixer?t=LAYERS"))["busEmpty"][0], "...and it is empty no more");
                    engine.removeEffect (perf::Engine::sendAddress (send), 0, -1, 0);
                    check (engine.getSetup().sends[0].name == "Shared effect 1", "its effect taken off, it is not called a reverb any more");
                    engine.setSendName (send, "Reverb");
                    check (engine.addEffect (perf::Engine::sendAddress (send), 0, -1, perf::BuiltInEffectsFormat::describe ("stagerig:vocoder"), error), "...and it takes an effect again");
                }
                perf::PanelKnob gate; gate.name = "Gate"; gate.value = 0.3f;
                const int rack = perf::Engine::inputRackAddress (0), sendAt = perf::Engine::sendAddress (send);
                engine.setPanel (rack, 0, -1, { gate });
                perf::PanelKnob len; len.name = "Length"; len.value = 0.5f;
                engine.setPanel (sendAt, 0, -1, { len });
                auto ks = knobsNow ("0");
                check (find (ks, "s:0")["name"].toString() == "Reverb amount" && find (ks, "s:0")["text"].toString() == "off", "each send has its slider on the input, off to begin with");
                check (find (ks, "r:0")["name"].toString() == "Gate" && find (ks, "r:0")["group"].toString() == "Input effects", "the input's own effects' knobs are there, under their own heading");
                check (std::abs ((double) find (ks, "r:0")["value"] - 0.3) < 0.01, "...where they stand");
                ask ("/api/knob?input=0&program=4&slot=0&id=s:0&value=0.75&t=LAYERS");
                check (std::abs (engine.getSetup().inputs[0].programs[4].sendLevel (0).gainDb - (-6.0f)) < 0.1f, "the send's slider sets how much this sound sends");
                ask ("/api/knob?input=0&program=4&slot=0&id=r:0&value=0.8&t=LAYERS");
                check (std::abs (engine.getPanel (rack, 0, -1)[0].value - 0.8f) < 0.01f, "an input-effects knob turned on the stand turns it on the computer");
                ask ("/api/knob?input=0&program=3&slot=0&id=r:0&value=0.1&t=LAYERS");
                check (std::abs (engine.getPanel (rack, 0, -1)[0].value - 0.8f) < 0.01f, "...but not from a slider left over from another sound");
                check (engine.panelOnTablet (rack, 0) && ! engine.panelOnTablet (sendAt, 0) && engine.panelOnTablet (0, 4), "unasked: an input's and a sound's knobs are on the tablet, a send's are not");
                check (knobsNow ("sends").isEmpty(), "a send's own knobs stay off the stand until ticked");
                ask ("/api/knob?input=sends&program=-1&slot=0&id=x:0:0&value=0.9&t=LAYERS");
                check (std::abs (engine.getPanel (sendAt, 0, -1)[0].value - 0.5f) < 0.01f, "...and cannot be turned from it");
                engine.setPanelOnTablet (sendAt, 0, true);
                ks = knobsNow ("sends");
                check (ks.size() == 1 && ks[0]["id"].toString() == "x:0:0" && ks[0]["group"].toString() == "Reverb effects", "ticked, they are listed once for the band");
                ask ("/api/knob?input=sends&program=-1&slot=0&id=x:0:0&value=0.9&t=LAYERS");
                check (std::abs (engine.getPanel (sendAt, 0, -1)[0].value - 0.9f) < 0.01f, "...and turn");
                /* STAGERIG_TEST_SERVE=<seconds>: stays up as it stands here, for a look at the page in a browser
                   (http://127.0.0.1:<port>/?t=LAYERS): an input with a send, its own effects' knobs and a send's panel. */
                if (const char* secs = std::getenv ("STAGERIG_TEST_SERVE"); secs != nullptr && *secs != 0)
                {
                    perf::PanelKnob comp; comp.name = "Compress"; comp.value = 0.5f;
                    perf::PanelKnob on; on.name = "Strip"; on.isSwitch = true; on.value = 0.0f;
                    engine.setPanel (rack, 0, -1, { gate, comp, on });
                    engine.setOutputMonitor (engine.addOutput ("Ears", 2, 3), true);
                    std::printf ("serving on %d\n", port); std::fflush (stdout);
                    for (const auto t0 = Time::getMillisecondCounterHiRes(); Time::getMillisecondCounterHiRes() - t0 < 1000.0 * String (secs).getDoubleValue();)
                        MessageManager::getInstance()->runDispatchLoopUntil (20);
                }
                engine.setPanelOnTablet (rack, 0, false);
                check (find (knobsNow ("0"), "r:0").isVoid(), "unticked, an input's knobs leave the stand");
                ask ("/api/knob?input=0&program=4&slot=0&id=r:0&value=0.2&t=LAYERS");
                check (std::abs (engine.getPanel (rack, 0, -1)[0].value - 0.8f) < 0.01f, "...and a request for one does nothing");
                // Kept with the setup, and only once chosen
                const auto saved = engine.getSetup().toVar();
                const auto back = perf::Setup::fromVar (saved);
                check (back.inputs[0].rack.panelOnTablet == 0 && back.sends[0].chain.panelOnTablet == 1 && back.inputs[0].programs[4].panelOnTablet == -1,
                       "the choice is saved with the setup; a sound never asked keeps none");
                check (! JSON::toString (back.inputs[0].programs[4].toVar()).contains ("panelOnTablet"), "...so setups from before are written as they were");
                engine.setPanelOnTablet (rack, 0, true);
                engine.removeSend (send);
            }
            // A hand-made request: a part's channel far out of range is refused quietly, and the server still answers after it.
            ask ("/api/part?ch=2000000000&muted=1&t=LAYERS");
            ask ("/api/part?ch=0&muted=1&t=LAYERS");
            check (JSON::parse (ask ("/api/state?t=LAYERS")).hasProperty ("inputs"), "an out-of-range part channel does no harm");
            // The parts route answers to its own name only, the one the editing lock knows.
            check (perf::RemoteServer::isEditingRoute ("/api/scene?do=add") && perf::RemoteServer::isEditingRoute ("/api/scene"), "adding a part is editing");
            check (! JSON::parse (ask ("/api/scene/?do=add&t=LAYERS")).hasProperty ("scenes"), "no other spelling of the parts route acts");
            // With editing off the stand saves under a new name, never over another setup's file.
            {
                bool askedOver = false;
                rs.onSetupSave = [&] (const String& name, bool over) -> String { askedOver = askedOver || over; return name == "Taken" && ! over ? "exists" : String(); };
                props.setValue ("remoteEditing", false);
                const auto refused = JSON::parse (ask ("/api/setup?do=save&name=Taken&over=1&t=LAYERS"));
                check (refused.hasProperty ("error") && ! askedOver, "editing off: saving over another setup is refused, and never tried");
                check ((bool) JSON::parse (ask ("/api/setup?do=save&name=Fresh&t=LAYERS"))["ok"], "editing off: a new name still saves");
                props.setValue ("remoteEditing", true);
                check ((bool) JSON::parse (ask ("/api/setup?do=save&name=Taken&over=1&t=LAYERS"))["ok"] && askedOver, "editing on: saving over is allowed");
                rs.onSetupSave = nullptr;
            }
            // A chart is found through the message thread; one that is not there is a plain 404, and the server goes on answering.
            ask ("/chart/0/0?t=LAYERS");
            ask ("/chart/999/3/page/2?t=LAYERS");
            check (JSON::parse (ask ("/api/state?t=LAYERS")).hasProperty ("inputs"), "asking for charts that are not there does no harm");
            // Written music follows the song's key: the tablet is told the kind, the key and the pages, and is handed each page drawn.
            {
                engine.setSetupFile (dir.getChildFile ("Show.stagerig.json"));
                engine.getChartsFolder().createDirectory();
                engine.getChartsFolder().getChildFile ("tune.musicxml").replaceWithText (testMusicXml());
                const int song = engine.addSong ("Tune");
                engine.setSongKey (song, 2, 0);         // D major
                engine.addSongChart (song, { "tune.musicxml", "Lead sheet" });
                const auto chartNow = [&] { return JSON::parse (ask ("/api/state?t=LAYERS"))["songs"][song]["charts"][0]; };
                var c = chartNow();
                check (c["kind"].toString() == "musicxml" && c["in"].toString() == "D", "the tablet is told it is written music, in D");
                for (int i = 0; i < 100 && (int) c["pages"] == 0; ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); c = chartNow(); }
                check ((int) c["pages"] == 1, "its pages are drawn when first asked for");
                const auto page = ask (c["url"].toString() + "/page/1?t=LAYERS&in=D");
                check (page.contains ("<svg") && page.contains (">Bm<"), "the page comes as a drawing, in the song's key");
                engine.setSongKey (song, 7, 1);         // G minor: two flats, the tune's C is B flat
                c = chartNow();
                check (c["in"].toString() == "Bb", "the key moved: the tablet is told the new one");
                for (int i = 0; i < 100 && (int) c["pages"] == 0; ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); c = chartNow(); }
                const auto moved = ask (c["url"].toString() + "/page/1?t=LAYERS&in=Bb");
                check ((int) c["pages"] == 1 && moved.contains (">Gm<") && ! moved.contains (">Bm<"), "...and its pages are drawn in it");
                check (ask (c["url"].toString() + "/page/2?t=LAYERS").startsWith ("No such"), "a page past the last is not there");
                check (engine.songChartCanMove (song), "a song with written music has a chart that can move");

                // A Guitar Pro tab is drawn by StageRig, like written music, with pages for each of its parts.
                File (STAGERIG_TEST_DATA).getChildFile ("riff.gp").copyFileTo (engine.getChartsFolder().getChildFile ("riff.gp"));
                engine.addSongChart (song, { "riff.gp", "Riff" });
                const auto tabNow = [&] { return JSON::parse (ask ("/api/state?t=LAYERS"))["songs"][song]["charts"][1]; };
                auto gp = tabNow();
                check (gp["kind"].toString() == "guitarpro" && gp["in"].toString() == "Bb", "the tablet is told a Guitar Pro chart's kind and the key it is drawn in");
                check (gp["from"].isVoid(), "a tab whose key nobody has said is drawn from what the file says");
                for (int i = 0; i < 200 && gp["parts"].size() == 0 && gp["error"].isVoid(); ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); gp = tabNow(); }
                check (gp["parts"].size() == 2 && gp["parts"][0].toString() == "Guitar" && gp["parts"][1].toString() == "Piano"
                         && (int) gp["pagesBy"][0] >= 1 && (int) gp["pagesBy"][1] >= 1, "its parts are named to the tablet, each with its pages");
                const auto guitar = ask (gp["url"].toString() + "/page/1?t=LAYERS&part=0&in=Bb&from=-1");
                const auto piano = ask (gp["url"].toString() + "/page/1?t=LAYERS&part=1&in=Bb&from=-1");
                check (guitar.startsWith ("<svg") && guitar.contains ("Capo") && guitar.contains (">Guitar<") && piano.startsWith ("<svg") && piano.contains (">Piano<") && piano != guitar,
                       "a part's page is its own, in the song's key: the guitar's has a capo");
                check (ask (gp["url"].toString() + "/page/9?t=LAYERS&part=0").startsWith ("No such"), "a page past the last is not there");
                engine.setSongChartWrittenIn (song, 1, 9);
                check ((int) tabNow()["from"] == 9, "the key the player says a tab is written in reaches the tablet");
                engine.setSongChartWrittenIn (song, 1, -1);
                ask ("/api/chartkey?song=" + String (song) + "&c=1&from=4&t=LAYERS");
                for (int i = 0; i < 40 && engine.getSongs()[(size_t) song].charts[1].writtenIn != 4; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
                check (engine.getSongs()[(size_t) song].charts[1].writtenIn == 4, "a tablet says the key a tab is written in");
                engine.setSongChartWrittenIn (song, 1, -1);
                check (tabNow()["from"].isVoid(), "...and is taken back");
                ask ("/api/chartfrets?song=" + String (song) + "&c=1&on=1&t=LAYERS");
                for (int i = 0; i < 40 && ! engine.getSongs()[(size_t) song].charts[1].moveFrets; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
                gp = tabNow();
                check (engine.getSongs()[(size_t) song].charts[1].moveFrets && (bool) gp["frets"], "a tablet asks for the frets to move instead of a capo");
                for (int i = 0; i < 200 && gp["parts"].size() == 0 && gp["error"].isVoid(); ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); gp = tabNow(); }
                check (! ask (gp["url"].toString() + "/page/1?t=LAYERS&part=0&frets=1").contains ("Capo") && gp["parts"].size() == 2, "...and the page it is then sent has none");
                engine.setSongChartMoveFrets (song, 1, false);
                check (ask ("/lib/alphatab.js").length() < 200000 && ! ask ("/chart.html").contains ("alphatab.js"), "the tablet is sent pages, never the library that draws them");
                check (ask ("/chart.html").contains ("function showTab"), "the chart page shows a tab's pages");
                // A score of several instruments: the tablet is told its parts, and a part is drawn when a page of it is asked for
                {
                    engine.getChartsFolder().getChildFile ("duet.musicxml").replaceWithText (testScoreXml());
                    engine.addSongChart (song, { "duet.musicxml", "Duet" });
                    const int at = (int) engine.getSongs()[(size_t) song].charts.size() - 1;
                    engine.setSongChartStand (song, at, "Trumpet 1", 1);
                    const auto duetNow = [&] { return JSON::parse (ask ("/api/state?t=LAYERS"))["songs"][song]["charts"][at]; };
                    auto duet = duetNow();
                    check (duet["parts"].size() == 3 && duet["parts"][0].toString() == "Score" && duet["parts"][2].toString() == "Trumpet"
                             && duet["partStands"].size() == 3 && duet["partStands"][2].toString() == "Trumpet 1" && (int) duet["pagesBy"][2] == 0,
                           "a score's parts reach the tablet, the whole score first, with whose each is");
                    check (ask (duet["url"].toString() + "/page/1?t=LAYERS&part=2").startsWith ("No such"), "a part not drawn yet has no page...");
                    for (int i = 0; i < 200 && (int) duet["pagesBy"][2] == 0 && duet["errorBy"].isVoid(); ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); duet = duetNow(); }
                    check ((int) duet["pagesBy"][2] == 1 && ask (duet["url"].toString() + "/page/1?t=LAYERS&part=2").contains ("<svg"), "...and asking for one has it drawn");
                    engine.removeSongChart (song, at);
                    check (ask ("/chart.html").contains ("function showScore"), "the chart page shows one part of a score");
                }
                // Whose chart it is: the tab's second part is the pianist's, and a tablet is told
                engine.setSongChartStand (song, 1, "Keys", 1);
                engine.setSongChartStand (song, 1, "  Keys ", 1);
                gp = tabNow();
                check (gp["partStands"].size() == 2 && gp["partStands"][0].toString().isEmpty() && gp["partStands"][1].toString() == "Keys" && gp["stand"].isVoid(),
                       "a part of a tab is given to a stand, and the tablets are told whose it is");
                engine.setSongChartStand (song, 1, "Horns");
                check (tabNow()["stand"].toString() == "Horns"
                       && JSON::parse (ask ("/api/state?t=LAYERS"))["stands"].size() == 2, "...a whole chart too, and the stands in use are listed");
                engine.setSongChartStand (song, 1, {});
                engine.setSongChartStand (song, 1, {}, 1);
                check (JSON::parse (ask ("/api/state?t=LAYERS"))["stands"].isVoid(), "...and given back to everyone, no stand is left");
                check (ask ("/chart.html").contains ("function standChart") && ask ("/chart.html").contains ("id=\"stand\""), "the chart page asks which stand the tablet is and opens that stand's chart");
                check (ask ("/chart.html").contains ("id=\"zoomIn\"") && ask ("/chart.html").contains ("function setZoom"), "...and a chart that is a picture can be made larger and smaller");
            }
            // A mistake in a page's script leaves the whole page dead, and nothing above would notice. Needs node; skipped without it.
            {
                ChildProcess version;
                if (version.start (StringArray { "node", "--version" }) && version.waitForProcessToFinish (10000) && version.getExitCode() == 0)
                {
                    for (const String page : { "/", "/chart.html" })
                    {
                        auto rest = ask (page);
                        int scripts = 0;
                        while (rest.contains ("<script>"))
                        {
                            rest = rest.fromFirstOccurrenceOf ("<script>", false, false);
                            const auto file = File::createTempFile (".js");
                            file.replaceWithText (rest.upToFirstOccurrenceOf ("</script>", false, false));
                            ChildProcess node;
                            const bool ran = node.start (StringArray { "node", "--check", file.getFullPathName() });
                            const auto said = node.readAllProcessOutput();
                            node.waitForProcessToFinish (10000);
                            check (ran && node.getExitCode() == 0, "the script of " + page + " can be read by a browser " + said.substring (0, 400));
                            file.deleteFile();
                            ++scripts;
                        }
                        check (scripts > 0, "..." + page + " has its script");
                    }
                }
                else std::cout << "skip page script check (no node here)" << std::endl;
            }
            // Connections that say nothing (a browser's spare ones, or anyone's) hold nobody up.
            {
                std::vector<std::unique_ptr<StreamingSocket>> silent;
                for (int i = 0; i < 8; ++i)
                {
                    silent.push_back (std::make_unique<StreamingSocket>());
                    silent.back()->connect ("127.0.0.1", port, 1000);
                }
                const auto before = Time::getMillisecondCounter();
                const bool answered = JSON::parse (ask ("/api/state?t=LAYERS")).hasProperty ("inputs");
                const auto took = Time::getMillisecondCounter() - before;
                check (answered && took < 1000, "eight silent connections ahead of it: answered at once (" + String (took) + " ms)");
                // Far more than it keeps: still answering, and the oldest were dropped
                for (int i = 0; i < 80; ++i)
                {
                    silent.push_back (std::make_unique<StreamingSocket>());
                    silent.back()->connect ("127.0.0.1", port, 1000);
                }
                check (JSON::parse (ask ("/api/state?t=LAYERS")).hasProperty ("inputs"), "eighty more: still answering");
            }
            rs.stop();
        }
        else std::cout << "skip instrument switch check (could not bind a port)" << std::endl;
        dir.deleteRecursively();
    }

    // ---- tablet control is remembered across a restart --------------------------
    /* Someone who sets a tablet on a stand expects it to still work after a
       restart. The toggle itself has to persist, not just the code: without this
       the app always came up with the server off, which looks like the tablet has
       broken rather than like a setting was forgotten. */
    {
        auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-remoteon.settings");
        tmp.deleteFile();
        PropertiesFile::Options o;
        o.applicationName = "stagerig-remoteon";

        {
            PropertiesFile pf (tmp, o);
            check (! pf.getBoolValue ("remoteOn", false), "tablet control is off until it is turned on");
            pf.setValue ("remoteOn", true);
            pf.setValue ("remotePort", 7777);
            pf.saveIfNeeded();
        }
        {
            PropertiesFile pf (tmp, o);
            check (pf.getBoolValue ("remoteOn", false), "tablet control being on survives a restart");
            check (pf.getIntValue ("remotePort", 0) == 7777, "the port survives a restart");
            pf.setValue ("remoteOn", false);
            pf.saveIfNeeded();
        }
        {
            PropertiesFile pf (tmp, o);
            check (! pf.getBoolValue ("remoteOn", true), "turning it off is remembered too");
        }
        tmp.deleteFile();
    }

    // ---- the manual is embedded and complete ---------------------------------
    /* The in-app help renders docs/MANUAL.md from the binary. If the embedding
       breaks, the Help button opens an empty window -- which is worse than no
       help at all, because it looks like the app is broken. */
    {
        const auto manual = String::createStringFromData (BinaryData::MANUAL_md, BinaryData::MANUAL_mdSize);
        check (manual.isNotEmpty(), "the manual is embedded in the binary");
        check (manual.length() > 10000, "the whole manual is embedded, not a fragment");
        check (manual.contains ("# StageRig user manual"), "the manual starts with its title");

        // The sections someone needs when something is wrong at a venue.
        check (manual.contains ("If the tablet cannot connect"), "the firewall section is present");
        check (manual.contains ("sudo ufw allow from"), "the firewall commands are present");
        check (manual.contains ("When the venue has no usable wifi"), "the hotspot section is present");
        check (manual.contains ("## When something goes wrong"), "the troubleshooting section is present");

        // UTF-8 must survive the round trip through BinaryData: the manual uses
        // typographic punctuation, and mojibake here would be very visible.
        check (! manual.contains ("â€"), "the manual is not mojibake");

        // In other languages: each whole, with as many headings and tables as the English (scripts/manual-check says where they part).
        auto count = [] (const String& text, const char* start)
        {
            int n = 0;
            for (const auto& l : StringArray::fromLines (text)) n += l.startsWith (start) ? 1 : 0;
            return n;
        };
        for (const char* name : { "MANUAL_fr_md", "MANUAL_de_md" })
        {
            int size = 0;
            const auto* data = BinaryData::getNamedResource (name, size);
            const auto other = data != nullptr ? String::fromUTF8 (data, size) : String();
            check (count (manual, "#") > 50 && count (other, "#") == count (manual, "#"), String (name) + " has every heading of the English manual");
            check (count (other, "|") == count (manual, "|"), String (name) + " has every table row of the English manual");
        }
    }

    /* Charts: what the stand can show, and how a PDF's pages are found. */
    {
        check (perf::chartKindFor (File ("/x/lead.PDF")) == "pdf",       "a PDF is a pdf, whatever the case");
        check (perf::chartKindFor (File ("/x/scan.jpeg")) == "image",    "a JPEG is an image");
        check (perf::chartKindFor (File ("/x/song.cho")) == "chordpro",  "a .cho is ChordPro");
        check (perf::chartKindFor (File ("/x/song.txt")) == "text",      "a .txt is text");
        check (perf::chartKindFor (File ("/x/song.musicxml")) == "musicxml" && perf::chartKindFor (File ("/x/song.MXL")) == "musicxml"
                 && perf::chartKindFor (File ("/x/song.xml")) == "musicxml", "MusicXML, compressed or not, is written music");
        check (perf::chartKindFor (File ("/x/song.gp")) == "guitarpro" && perf::chartKindFor (File ("/x/song.GP5")) == "guitarpro"
                 && perf::chartKindFor (File ("/x/song.gpx")) == "guitarpro" && perf::chartKindFor (File ("/x/song.gp3")) == "guitarpro", "Guitar Pro files, old and new, are charts");
        check (! perf::isChartFile (File ("/x/notes.docx")),             "a .docx is refused");
        check (perf::chartContentTypeFor (File ("/x/a.pdf")) == "application/pdf", "PDF content type");
        check (perf::chartContentTypeFor (File ("/x/a.png")) == "image/png",       "PNG content type");
        check (perf::chartContentTypeFor (File ("/x/a.cho")).startsWith ("text/plain"), "ChordPro is served as text");
        check (perf::chartPagesFolder (File ("/x/lead.pdf")).getFullPathName() == "/x/lead.pdf.pages", "pages live beside the PDF");

        // Rendered pages come back in page order even past page 9.
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-charts-test");
        tmp.deleteRecursively();
        const auto pdf = tmp.getChildFile ("score.pdf");
        const auto pages = perf::chartPagesFolder (pdf);
        pages.createDirectory();
        for (int i = 1; i <= 12; ++i)
            pages.getChildFile ("page-" + String (i).paddedLeft ('0', 2) + ".png").replaceWithText ("x");
        pages.getChildFile ("notes.txt").replaceWithText ("not a page");
        const auto found = perf::chartPages (pdf);
        check (found.size() == 12, "twelve rendered pages are found, and nothing else");
        check (found.size() == 12 && found[9].getFileName() == "page-10.png", "page ten comes tenth");
        check (perf::chartPages (File ("/nowhere/none.pdf")).isEmpty(), "an unrendered PDF has no pages");

        // ---- written music (MusicXML), drawn in the song's key --------------------
        check (perf::notationKeyFor (-1, false).isEmpty(), "no key: the music as written");
        check (perf::notationKeyFor (2, false) == "D" && perf::notationKeyFor (10, false) == "Bb" && perf::notationKeyFor (6, false) == "Gb", "a major key is its own signature");
        check (perf::notationKeyFor (11, true) == "D" && perf::notationKeyFor (9, true) == "C" && perf::notationKeyFor (7, true) == "Bb", "a minor key has its relative major's signature");
        check (perf::notationFontFolder() != File(), "the notation fonts are found");
        {
            const auto xml = tmp.getChildFile ("tune.musicxml");
            tmp.createDirectory();
            const auto bad0 = tmp.getChildFile ("not-a-page.svg");
            bad0.replaceWithText ("nothing");
            xml.replaceWithText (testMusicXml());
            const auto count = [] (const File& f, const String& what) { int n = 0; const auto t = f.loadFileAsString(); for (int at = t.indexOf (what); at >= 0; at = t.indexOf (at + 1, what)) ++n; return n; };

            check (perf::notationPages (xml, {}).isEmpty() && perf::notationError (xml, {}).isEmpty(), "not drawn yet: no pages, and no complaint");
            String why;
            check (perf::makeNotationPages (xml, {}, why), "the tune is drawn as written" + (why.isEmpty() ? String() : " (" + why + ")"));
            const auto written = perf::notationPages (xml, {});
            check (written.size() == 1 && written[0].getFileName() == "written-001.svg" && written[0].loadFileAsString().contains ("<svg"), "one page, an SVG, beside the file");
            check (written.size() == 1 && count (written[0], "class=\"keyAccid\"") == 0, "written in C: no sharps or flats in the signature");
            check (written.size() == 1 && ! written[0].loadFileAsString().containsIgnoreCase ("verovio.org"), "no engraver's line at the foot");

            check (perf::makeNotationPages (xml, "D", why), "...and in D");
            const auto inD = perf::notationPages (xml, "D");
            // The signature is written at the start of every line of music, so its signs are counted by the line.
            const auto perLine = [&count] (const File& f) { const int lines = count (f, "class=\"keySig\""); return lines > 0 ? count (f, "class=\"keyAccid\"") / (double) lines : 0.0; };
            check (inD.size() == 1 && perLine (inD[0]) == 2.0, "in D the signature has two sharps");
            check (inD.size() == 1 && inD[0].loadFileAsString().contains (">Bm<") && ! inD[0].loadFileAsString().contains (">Am<"), "the chord symbols move with it: Am is Bm");
            check (perf::makeNotationPages (xml, "Bb", why) && perLine (perf::notationPages (xml, "Bb")[0]) == 2.0, "in B flat, two flats");
            check (perf::notationPages (xml, {}).size() == 1, "each key's pages are kept side by side");

            // The compressed kind (.mxl): a zip holding the score and a note of where in it the score is.
            {
                const auto mxl = tmp.getChildFile ("tune.mxl");
                ZipFile::Builder zip;
                const String where ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><container><rootfiles>"
                                    "<rootfile full-path=\"score.xml\" media-type=\"application/vnd.recordare.musicxml+xml\"/>"
                                    "</rootfiles></container>");
                zip.addEntry (new MemoryInputStream (where.toRawUTF8(), where.getNumBytesAsUTF8(), true), 9, "META-INF/container.xml", Time::getCurrentTime());
                const auto score = testMusicXml();
                zip.addEntry (new MemoryInputStream (score.toRawUTF8(), score.getNumBytesAsUTF8(), true), 9, "score.xml", Time::getCurrentTime());
                { FileOutputStream out (mxl); out.setPosition (0); out.truncate(); zip.writeToStream (out, nullptr); }
                const bool drawn = perf::makeNotationPages (mxl, "D", why);
                check (drawn, "a compressed .mxl is drawn too" + (why.isEmpty() ? String() : " (" + why + ")"));
                const auto pages = perf::notationPages (mxl, "D");
                check (pages.size() == 1 && perLine (pages[0]) == 2.0 && pages[0].loadFileAsString().contains (">Bm<"), "...in the song's key, like the other kind");
            }

            /* A score of several instruments: each part can be drawn alone, and one for a transposing instrument
               is in its own written key for the song's sounding key. */
            {
                const auto score = tmp.getChildFile ("duet.musicxml");
                score.replaceWithText (testScoreXml());
                check (perf::notationParts (score) == StringArray ({ "Flute", "Trumpet" }) && perf::notationParts (xml).isEmpty(),
                       "a score names its instruments; a tune for one has no parts to choose");
                check (perf::makeNotationPages (score, "C", why), "the whole score is drawn" + (why.isEmpty() ? String() : " (" + why + ")"));
                const auto whole = perf::notationPages (score, "C");
                check (whole.size() == 1 && perLine (whole[0]) == 1.0, "in C, where it sounds: the flute has no sharps and the trumpet its two");
                check (perf::makeNotationPages (score, "C", why, 1), "the trumpet's part is drawn alone" + (why.isEmpty() ? String() : " (" + why + ")"));
                const auto trumpet = perf::notationPages (score, "C", 1);
                check (trumpet.size() == 1 && trumpet[0].getFileName() == "C~p02-001.svg" && perLine (trumpet[0]) == 2.0
                         && count (trumpet[0], "class=\"keySig\"") < count (whole[0], "class=\"keySig\""),
                       "one staff, in D: what a B flat trumpet reads for a song in C");
                check (perf::notationPages (score, "C").size() == 1 && perf::notationPages (score, "C", 0).isEmpty(), "the score's pages and each part's are kept apart");
                check (perf::makeNotationPages (score, "D", why, 1) && perLine (perf::notationPages (score, "D", 1)[0]) == 4.0, "the song in D: the trumpet reads E, four sharps");
                check (perf::makeNotationPages (score, "D", why, 0) && perLine (perf::notationPages (score, "D", 0)[0]) == 2.0, "...and the flute D, two");
                check (! perf::makeNotationPages (score, "D", why, 7) && why.isNotEmpty(), "a part the score has not got is refused");

                // With a drummer: the drum staff has no key, and is given none when the score is moved to another
                {
                    const auto trio = tmp.getChildFile ("trio.musicxml");
                    String drums = "<part id=\"P3\">";
                    for (int bar = 1; bar <= 4; ++bar)
                    {
                        drums << "<measure number=\"" << bar << "\">";
                        if (bar == 1) drums << "<attributes><divisions>1</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time>"
                                               "<clef><sign>percussion</sign><line>2</line></clef></attributes>";
                        for (int n = 0; n < 4; ++n)
                            drums << "<note><unpitched><display-step>E</display-step><display-octave>4</display-octave></unpitched><duration>1</duration><type>quarter</type></note>";
                        drums << "</measure>";
                    }
                    trio.replaceWithText (testScoreXml().replace ("<part-group type=\"stop\"", "<score-part id=\"P3\"><part-name>Drums</part-name></score-part><part-group type=\"stop\"")
                                                        .replace ("</score-partwise>", drums + "</part></score-partwise>"));
                    check (perf::notationParts (trio).size() == 3 && perf::makeNotationPages (trio, "D", why), "a score with drums is drawn in another key" + (why.isEmpty() ? String() : " (" + why + ")"));
                    const auto pages = perf::notationPages (trio, "D");
                    check (pages.size() == 1 && count (pages[0], "class=\"keyAccid\"") == 6, "...the flute's two sharps and the trumpet's four, and none under the drums");
                    check (perf::makeNotationPages (trio, "D", why, 2) && count (perf::notationPages (trio, "D", 2)[0], "class=\"keyAccid\"") == 0, "the drum part alone has none either");
                }

                const auto mxl = tmp.getChildFile ("duet.mxl");
                ZipFile::Builder zip;
                const String where ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><container><rootfiles><rootfile full-path=\"in/score.xml\"/></rootfiles></container>");
                zip.addEntry (new MemoryInputStream (where.toRawUTF8(), where.getNumBytesAsUTF8(), true), 9, "META-INF/container.xml", Time::getCurrentTime());
                const auto text = testScoreXml();
                zip.addEntry (new MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 9, "in/score.xml", Time::getCurrentTime());
                { FileOutputStream out (mxl); out.setPosition (0); out.truncate(); zip.writeToStream (out, nullptr); }
                check (perf::notationParts (mxl).size() == 2 && perf::makeNotationPages (mxl, "C", why, 1) && perLine (perf::notationPages (mxl, "C", 1)[0]) == 2.0,
                       "a compressed score gives up its parts the same way" + (why.isEmpty() ? String() : " (" + why + ")"));
            }

            /* The chart window on the computer paints the page itself (JUCE's own SVG reader draws next to
               nothing of it): there must be ink where the staff is, and the page must be mostly paper. */
            {
                const auto image = perf::notationPageImage (inD[0], 700);
                int dark = 0, rowsWithInk = 0;
                for (int y = 0; y < image.getHeight(); ++y)
                {
                    int inRow = 0;
                    for (int x = 0; x < image.getWidth(); ++x) if (image.getPixelAt (x, y).getBrightness() < 0.9f) ++inRow;      // a staff line is thinner than a pixel at this size, so grey
                    dark += inRow;
                    if (inRow > 100) ++rowsWithInk;      // a staff line runs most of the way across
                }
                check (image.isValid() && image.getWidth() == 700 && image.getHeight() > 900, "the page is painted for the chart window, the shape of paper");
                check (rowsWithInk >= 5, "its staff lines are there");
                check (dark > 800 && dark < image.getWidth() * image.getHeight() / 10, "ink on paper, not a black or an empty page");
                check (! perf::notationPageImage (bad0, 700).isValid(), "something that is not a page gives no picture");
            }

            // A changed file is drawn again; until then its old pages are not shown.
            xml.replaceWithText (testMusicXml().replace ("<work-title>Tune</work-title>", "<work-title>Another tune</work-title>"));    // told apart by date and size
            check (perf::notationPages (xml, "D").isEmpty(), "the file changed: its old pages are not shown");
            std::atomic<bool> done { false };
            perf::makeNotationPagesAsync (xml, "D", [&] { done = true; });
            for (int i = 0; i < 500 && ! done; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
            check (done && perf::notationPages (xml, "D").size() == 1, "...and are drawn again, off the message thread");

            // Something that is not music says so, once, and is not tried again every second.
            const auto bad = tmp.getChildFile ("bad.musicxml");
            bad.replaceWithText ("<html><body>not music</body></html>");
            check (! perf::makeNotationPages (bad, "D", why) && why.isNotEmpty(), "a file that is not MusicXML is refused, with a reason");
            check (perf::notationPages (bad, "D").isEmpty() && perf::notationError (bad, "D").isNotEmpty(), "...which is remembered");
            bool again = false;
            perf::makeNotationPagesAsync (bad, "D", [&] { again = true; });
            MessageManager::getInstance()->runDispatchLoopUntil (200);
            check (! again, "...and it is not drawn again until the file changes");

            // ---- Guitar Pro tabs: drawn by alphaTab, which StageRig runs itself -------------------------
            const auto tab = tmp.getChildFile ("riff.gp");
            File (STAGERIG_TEST_DATA).getChildFile ("riff.gp").copyFileTo (tab);        // in G: a guitar with chords C and Am/G, and a piano
            const auto t0 = Time::getMillisecondCounter();
            check (perf::makeTabPages (tab, {}, -1, why), "a Guitar Pro file is drawn with no browser: " + why);
            std::cout << "     a tab drawn in " << (Time::getMillisecondCounter() - t0) << " ms\n";
            check (perf::tabParts (tab, {}, -1) == StringArray ({ "Guitar", "Piano" }), "its parts are known by name");
            const auto asWritten = perf::tabPages (tab, {}, -1, 0);
            check (asWritten.size() == 1 && perf::tabPages (tab, {}, -1, 1).size() == 1 && perf::tabPages (tab, {}, -1, 2).isEmpty(), "each part has pages of its own");
            const auto tabSvg = asWritten.isEmpty() ? String() : asWritten[0].loadFileAsString();
            check (parseXML (tabSvg) != nullptr && tabSvg.contains ("<use ") && tabSvg.contains ("<defs>") && ! tabSvg.contains ("class=\"at\""),
                   "a page is plain SVG: its music signs are outlines, so a tablet needs no font for it");
            check (tabSvg.contains (">C<") && tabSvg.contains (">Am/G<") && ! tabSvg.contains ("Capo"), "as written: its own chords, no capo");

            // Up to the song's key: the frets stay, a capo is marked, and the chords are named in the new key.
            check (perf::makeTabPages (tab, "Bb", -1, why), "drawn in another key: " + why);
            const auto inBb = perf::tabPages (tab, "Bb", -1, 0).isEmpty() ? String() : perf::tabPages (tab, "Bb", -1, 0)[0].loadFileAsString();
            check (inBb.contains ("Capo") && inBb.contains (">Eb<") && inBb.contains (">Cm/Bb<") && ! inBb.contains (">Am/G<"), "in B flat from G: a capo, and the chords moved");
            // The player says the tab is really in A: one step to B flat, not three.
            check (perf::makeTabPages (tab, "Bb", 9, why), "drawn from a key the player names: " + why);
            const auto fromA = perf::tabPages (tab, "Bb", 9, 0).isEmpty() ? String() : perf::tabPages (tab, "Bb", 9, 0)[0].loadFileAsString();
            check (fromA.contains (">Db<") && ! fromA.contains (">Eb<"), "the key it is said to be tabSvg in is the one it moves from");
            check (! perf::tabPages (tab, "Bb", -1, 0).isEmpty(), "...and the pages drawn from the file's own key are still there");
            // Going up with the frets moved instead: no capo, the numbers themselves three higher (the riff's open low string is fret 3).
            check (perf::makeTabPages (tab, "Bb", perf::TabHow (-1, true), why), "drawn with its frets moved: " + why);
            const auto moved = perf::tabPages (tab, "Bb", perf::TabHow (-1, true), 0).isEmpty() ? String() : perf::tabPages (tab, "Bb", perf::TabHow (-1, true), 0)[0].loadFileAsString();
            check (moved.isNotEmpty() && ! moved.contains ("Capo") && moved.contains (">Eb<") && ! moved.contains (">0<") && moved.contains (">6<") && inBb.contains (">0<") && ! inBb.contains (">6<"),
                   "moved frets: no capo, no open strings left, and the chords named the same");
            check (inBb == perf::tabPages (tab, "Bb", -1, 0)[0].loadFileAsString(), "...kept apart from the pages with a capo");

            // The chart window paints a page itself.
            if (! asWritten.isEmpty())
            {
                const auto image = perf::notationPageImage (asWritten[0], 900);
                int dark = 0;
                for (int y = 0; y < image.getHeight(); y += 2) for (int x = 0; x < image.getWidth(); x += 2) if (image.getPixelAt (x, y).getBrightness() < 0.4f) ++dark;
                check (image.isValid() && image.getWidth() == 900 && dark > 500, "a tab's page is painted for the chart window (" + String (dark) + " dark points)");
                if (const auto keep = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_PAGES", {}); keep.isNotEmpty())
                {
                    FileOutputStream out (File (keep).getChildFile ("tab.png")); PNGImageFormat().writeImageToStream (image, out);
                    asWritten[0].copyFileTo (File (keep).getChildFile ("tab.svg"));
                }
            }

            // The same for a score of one's own: STAGERIG_KEEP_SCORE=<file> STAGERIG_KEEP_PAGES=<folder> [STAGERIG_KEEP_KEY=Bb]; each part's first page.
            if (const auto mine = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_SCORE", {}), keep = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_PAGES", {}); mine.isNotEmpty() && keep.isNotEmpty())
            {
                const auto own = tmp.getChildFile (File (mine).getFileName());
                File (mine).copyFileTo (own);
                const auto inKey = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_KEY", {});
                const auto names = perf::notationParts (own);
                for (int p = -1; p < names.size(); ++p)
                {
                    const auto t1 = Time::getMillisecondCounter();
                    const bool ok = perf::makeNotationPages (own, inKey, why, p);
                    const auto pages = perf::notationPages (own, inKey, p);
                    std::cout << "     " << (p < 0 ? String ("Score") : names[p]) << (ok ? ": " : " failed: ") << pages.size() << " pages, " << (Time::getMillisecondCounter() - t1) << " ms " << why << "\n";
                    if (pages.isEmpty()) continue;
                    FileOutputStream out (File (keep).getChildFile ("score-p" + String (p + 1) + ".png")); PNGImageFormat().writeImageToStream (perf::notationPageImage (pages[0], 1200), out);
                }
            }
            // For looking at a tab of one's own while working on this: STAGERIG_KEEP_TAB=<file> STAGERIG_KEEP_PAGES=<folder>.
            if (const auto mine = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_TAB", {}), keep = SystemStats::getEnvironmentVariable ("STAGERIG_KEEP_PAGES", {}); mine.isNotEmpty() && keep.isNotEmpty())
            {
                const auto own = tmp.getChildFile (File (mine).getFileName());
                File (mine).copyFileTo (own);
                const auto t1 = Time::getMillisecondCounter();
                const bool ok = perf::makeTabPages (own, {}, -1, why);
                std::cout << "     " << own.getFileName() << (ok ? " drawn in " : " failed in ") << (Time::getMillisecondCounter() - t1) << " ms " << why << "\n";
                for (int p = 0; p < perf::tabParts (own, {}, -1).size(); ++p)
                {
                    const auto pages = perf::tabPages (own, {}, -1, p);
                    std::cout << "       " << perf::tabParts (own, {}, -1)[p] << ": " << pages.size() << " pages\n";
                    for (int n = 0; n < jmin (2, pages.size()); ++n)
                    {
                        const auto t2 = Time::getMillisecondCounter();
                        const auto image = perf::notationPageImage (pages[n], 1200);
                        if (p == 0 && n == 0) std::cout << "       painted in " << (Time::getMillisecondCounter() - t2) << " ms, " << pages[n].getSize() / 1024 << " KB\n";
                        FileOutputStream out (File (keep).getChildFile ("own-p" + String (p + 1) + "-" + String (n + 1) + ".png")); PNGImageFormat().writeImageToStream (image, out);
                        pages[n].copyFileTo (File (keep).getChildFile ("own-p" + String (p + 1) + "-" + String (n + 1) + ".svg"));
                    }
                }
            }

            // Not a tab: refused with a reason, remembered, and not tried again every second.
            const auto notTab = tmp.getChildFile ("bad.gp5");
            notTab.replaceWithText ("not really a tab, but bytes all the same");
            check (! perf::makeTabPages (notTab, {}, -1, why) && why.isNotEmpty(), "a file that is not Guitar Pro is refused, with a reason: " + why);
            check (perf::tabParts (notTab, {}, -1).isEmpty() && perf::tabError (notTab, {}, -1).isNotEmpty(), "...which is remembered");
        }
        tmp.deleteRecursively();
    }

    // The editing lock's one list: building the show is locked, playing it never is.
    {
        using perf::RemoteServer;
        for (const char* e : { "/api/setedit?do=new&name=x&t=c", "/api/scene?do=add&t=c", "/api/scene?do=capture", "/api/setedit?do=move&index=0&pos=2&delta=-1&t=c",
                               "/api/setup?do=open&name=Friday&t=c", "/api/bookmarks?do=add&name=Mix&url=http%3A%2F%2F10.10.1.1&t=c",
                               "/api/bookmarks?do=remove&index=0" })
            check (RemoteServer::isEditingRoute (e), String ("editing: ") + e);
        for (const char* p : { "/api/select?input=0&program=3", "/api/transport?do=section&index=2", "/api/knob?input=0&slot=0&id=level&value=0.5",
                               "/api/songkey?song=1&root=2&mode=0", "/api/songshift?song=1&st=3&chart=1", "/api/chartkey?song=1&c=0&from=9", "/api/chartfrets?song=1&c=0&on=1", "/api/song?index=1", "/api/panic", "/api/state", "/api/panel?input=0", "/api/setlist?index=1",
                               "/api/setup?t=c", "/api/setup?do=save&t=c", "/api/sounds?input=0&slot=0&t=c", "/api/setup?do=save&name=Friday&over=1&t=c" })
            check (! RemoteServer::isEditingRoute (p), String ("playing, never locked: ") + p);
    }

    std::cout << (failures == 0 ? "\nall remote tests passed\n" : "\nremote tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
