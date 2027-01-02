// Round-trip test for the StageRig setup file format.
#include "Model.h"
#include "Tuner.h"
#include "ProgramMap.h"
#include "MappingSuggestions.h"
#include <juce_events/juce_events.h>
#include <cstdio>
#include "ClockFollower.h"
#include "SendWet.h"
#include "ClapPluginFormat.h"
#include <clap/clap.h>
#include "ControlMaps.h"
#include "Takeover.h"
#include "I18n.h"
#include "Charts.h"
#include "Ipc/ProcWork.h"
#include <pthread.h>
#include <thread>
#include <atomic>

using namespace perf;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    /* STAGERIG_TEST_SETUP_TIMING=<a setup file>: how long the autosave's own
       work takes on it -- the model as JSON, and the file written -- since it
       runs on the message thread, where it holds the window still. */
    if (const auto path = juce::SystemStats::getEnvironmentVariable ("STAGERIG_TEST_SETUP_TIMING", {}); path.isNotEmpty())
    {
        auto ms = [] (double from) { return juce::Time::getMillisecondCounterHiRes() - from; };
        Setup big;
        auto t = juce::Time::getMillisecondCounterHiRes();
        const auto r = Setup::loadFromFile (juce::File (path), big);
        std::printf ("load: %.0f ms (%s)\n", ms (t), r.wasOk() ? "ok" : r.getErrorMessage().toRawUTF8());
        t = juce::Time::getMillisecondCounterHiRes();
        const auto v = big.toVar();
        std::printf ("toVar: %.0f ms\n", ms (t));
        t = juce::Time::getMillisecondCounterHiRes();
        const auto text = juce::JSON::toString (v);
        std::printf ("JSON text: %.0f ms, %d MB\n", ms (t), (int) (text.getNumBytesAsUTF8() >> 20));
        juce::TemporaryFile out (".json");
        t = juce::Time::getMillisecondCounterHiRes();
        const auto w = big.saveToFile (out.getFile());
        std::printf ("saveToFile (what an autosave does, twice): %.0f ms (%s)\n", ms (t), w.wasOk() ? "ok" : w.getErrorMessage().toRawUTF8());
        return 0;
    }

    Setup s = Setup::makeDefault();
    // References into s.inputs are held while a third input is added below: room for it first.
    s.inputs.reserve (4);
    s.preloadAllPrograms = false;      // Free up memory: not the default, so it must round-trip
    s.releaseTailSeconds = 2.5;
    s.holdAcrossChange = false;
    s.programChangesPick = Setup::PcPicks::song;

    auto& upper = s.inputs[0];
    upper.midiDeviceIdentifier = "alsa:24:0";
    upper.midiDeviceName = "Nord Stage";
    upper.channel = 1;
    upper.currentProgram = 5;

    upper.programChangeChannel = 16;          // a workstation's global channel
    upper.midi1Only = true;                    // a MIDI 2.0 keyboard heard as MIDI 1.0
    {
        SlotDef ext; ext.kind = SlotDef::Kind::external;
        ext.midiOutIdentifier = "20-0"; ext.midiOutName = "Montage"; ext.outChannel = 3; ext.listensTo = 1 << 1;
        ext.bankMsb = 63; ext.bankLsb = 1; ext.patch = 9; ext.returnLeft = 2; ext.returnRight = 3;
        EffectDef arp; arp.plugin.name = "Arp"; arp.plugin.pluginFormatName = "CLAP"; arp.plugin.fileOrIdentifier = "/x/arp.clap|a";
        EffectDef send; send.kind = EffectDef::Kind::midiSend; send.portIdentifier = "24-0"; send.portName = "MicroFreak";
        send.channel = 4; send.patch = 12; send.bypassed = true;
        ext.midiEffects = { arp, send };
        upper.programs[7].slots.push_back (ext);

        // The sound's own MIDI messages: one to its own device, one to a pedal board as it is left.
        SoundMessage vol; vol.slot = 0; vol.data1 = 7; vol.data2 = 100;
        SoundMessage off; off.whenLeft = true; off.portIdentifier = "28-0"; off.portName = "Pedal board"; off.channel = 5; off.data1 = 80; off.data2 = 0;
        SoundMessage pc; pc.portIdentifier = "28-0"; pc.portName = "Pedal board"; pc.type = SoundMessage::Type::patch; pc.bankMsb = 2; pc.data1 = -1;
        SoundMessage tap; tap.slot = 0; tap.effect = 1; tap.type = SoundMessage::Type::note; tap.data1 = 36; tap.data2 = 90;
        upper.programs[7].messages = { vol, off, pc, tap };
        // A sound with messages alone is something: it is saved, and stepped to.
        SoundMessage only; only.portIdentifier = "28-0"; only.portName = "Pedal board"; only.data1 = 81;
        upper.programs[11].messages = { only };

        // The built-in MIDI effects, with their settings, on a GM instrument in program 9.
        SlotDef gm; gm.kind = SlotDef::Kind::gm;
        EffectDef arpB; arpB.kind = EffectDef::Kind::arpeggio; arpB.arpRate = 3; arpB.arpMode = 2; arpB.arpOctaves = 2; arpB.arpGate = 50; arpB.arpLatch = true;
        EffectDef ch; ch.kind = EffectDef::Kind::chord; ch.chordType = 4; ch.bypassed = true;
        EffectDef sc; sc.kind = EffectDef::Kind::scale; sc.scaleRoot = 9; sc.scaleMode = 1; sc.followSongKey = false;
        EffectDef run; run.kind = EffectDef::Kind::run; run.scaleRoot = 2; run.scaleMode = 3; run.runNotes = 7; run.runBeats = 2.0f; run.runDegree = 2; run.runDown = 1; run.runToKey = 1; run.runHoldLast = false;
        EffectDef band; band.kind = EffectDef::Kind::bigBand; band.scaleRoot = 5; band.bandChords[1].clear(); band.bandChords[7] = { -12, 0, 4, 10, 14 };
        EffectDef hum; hum.kind = EffectDef::Kind::humanize; hum.humanTimingMs = 25; hum.humanVelocity = 0;
        EffectDef phr; phr.kind = EffectDef::Kind::phrase; phr.phraseName = "lick"; phr.phraseBeats = 2.0f; phr.phraseRoot = 60; phr.phraseStop = true; phr.phraseLoop = true;
        phr.phraseNotes = { { 0.0f, 0.5f, 60, 100 }, { 0.5f, 0.25f, 62, 90 }, { 1.0f, 1.0f, 64, 110 } };
        EffectDef vo; vo.kind = EffectDef::Kind::voice; vo.voicePick = 3; vo.voiceShort = 1; vo.voiceGatherMs = 25; vo.voiceLow = 52; vo.voiceHigh = 84; vo.voiceTrill = 2; vo.voiceTrillRate = 7.0f;
        EffectDef ct; ct.kind = EffectDef::Kind::controller; ct.ctrlFrom = 1; ct.ctrlTo = 70; ct.ctrlLow = 1; ct.ctrlHigh = 100;
        EffectDef fa; fa.kind = EffectDef::Kind::falls; fa.fallSteps = 12; fa.shakeSemitones = 2; fa.voiceLow = 40; fa.voiceHigh = 70;
        gm.midiEffects = { arpB, ch, sc, run, band, hum, phr, vo, ct, fa };
        gm.panelParams = { "cutoff", "7" };
        upper.programs[9].slots.push_back (gm);
    }

    OutputDef mon; mon.name = "Monitors"; mon.left = 2; mon.right = 3; mon.gainDb = -3.0f; mon.volumeCC = 7;
    s.outputs.push_back (mon);
    upper.output = 1;

    {
        SongDef sg; sg.name = "With a track"; sg.transpose = -2;
        sg.stems.push_back ({ "mix.wav", "Mix", 0, -3.0f });
        sg.stems.push_back ({ "click.wav", {}, 1, 0.0f });
        StemDef midiStem; midiStem.file = "bass.mid"; midiStem.followsKey = false;     // stays in key when the files shift
        sg.stems.push_back (midiStem);
        sg.programs = { 5, -1, -1, 0 };
        sg.countInBeats = 4; sg.countInOutput = 1;
        sg.click = true; sg.beatsPerBar = 3; sg.firstBeat = 0.25; sg.startSeconds = 1.79; sg.trackBpm = 117.4; sg.transposeTrack = true; sg.jumpAt = SongDef::JumpAt::nextBar;
        sg.keyRoot = 2; sg.keyMode = 1;                                           // D natural minor
        sg.transposeMovesChart = true;                                         // played in C minor (-2), the chart moved
        sg.markers = { { "Intro", 0.0, true }, { "Verse", 8.5, false } };
        sg.markers[1].fadeSeconds = 4.0;
        {
            ActionDef prog; prog.kind = ActionDef::Kind::program; prog.input = 1; prog.program = 7;
            ActionDef part; part.kind = ActionDef::Kind::part; part.channel = 10; part.on = false;
            ActionDef fx; fx.kind = ActionDef::Kind::effect; fx.input = 0; fx.chain = ProgramDef::midiChainOf (2); fx.effect = 1; fx.on = false;
            ActionDef cue; cue.kind = ActionDef::Kind::midi; cue.portIdentifier = "id:lights"; cue.portName = "Lights"; cue.midiType = ActionDef::MidiType::controller; cue.channel = 16; cue.data1 = 20; cue.data2 = 64;
            ActionDef inst; inst.kind = ActionDef::Kind::instrument; inst.input = 1; inst.program = 7; inst.slot = 2; inst.on = false; inst.gainDb = -4.5f;
            sg.markers[1].actions = { prog, part, fx, cue, inst };
        }
        s.songs.push_back (sg);
        s.transportCC = 85;
        s.clockOut = { { "alsa:20:0", "TR-8S" }, { "alsa:24:0", "Minilogue" } };
    }

    InputDef guitar; guitar.name = "Guitar"; guitar.kind = InputDef::Kind::audio;
    guitar.audioLeft = 2; guitar.audioRight = -1;          // mono on the third open channel
    guitar.programs[3].inputGainDb = -6.0f;
    guitar.programs[4].sends.resize (1);          // a sound that is only a send level: no effects, no name
    guitar.programs[4].sends[0].gainDb = -3.0f;
    s.inputs.push_back (guitar);
    // Where the songs' MIDI files play: the backing-track input's program for this song.
    InputDef track; track.name = InputDef::trackName; track.kind = InputDef::Kind::track; track.channel = 0; track.respondToProgramChange = false;
    SlotDef gm; gm.kind = SlotDef::Kind::gm; gm.listensTo = SlotDef::kAllChannels & ~(1 << 1);
    gm.gmChannels[9].program = 8; gm.gmChannels[9].volume = 90; gm.gmChannels[0].muted = true;
    gm.gmSoundfont = "/usr/share/sounds/sf2/Black_Pearl_4_LV2.sf2";
    SlotDef keys; keys.kind = SlotDef::Kind::input; keys.targetInput = 1; keys.targetInputName = "Lower"; keys.listensTo = 1 << 1;
    SlotDef pad; pad.kind = SlotDef::Kind::input; pad.targetInput = 0; pad.targetInputName = "Upper"; pad.targetProgram = 4; pad.targetProgramName = "Big pad"; pad.listensTo = 1 << 4;
    track.programs[0].name = "With a track";
    track.programs[0].slots = { gm, keys, pad };
    s.inputs.push_back (track);

    auto& prog = upper.programs[5];
    prog.name = "Rhodes + Pad";

    SlotDef slot;
    slot.plugin.name = "Test Synth";
    slot.plugin.pluginFormatName = "VST3";
    slot.plugin.fileOrIdentifier = "/usr/lib/vst3/Test.vst3";
    slot.plugin.uniqueId = 0x1234;
    slot.state.append ("\x00\x01\x02\xff state", 9);
    slot.gainDb = -6.5f;
    slot.transpose = -12;
    slot.lowKey = 36; slot.highKey = 72;
    slot.outChannel = 3;
    slot.enabled = false;
    slot.lowVelocity = 40; slot.highVelocity = 100;
    slot.velocityCurve = 0.5f;
    slot.pan = -0.3f;
    prog.slots.push_back (slot);

    MappingDef m;
    m.source = MappingDef::Source::CC; m.number = 74;
    m.slot = 0; m.paramId = "cutoff"; m.paramName = "Cutoff";
    m.minValue = 0.2f; m.maxValue = 0.9f; m.passThrough = true;
    prog.mappings.push_back (m);
    MappingDef pb; pb.source = MappingDef::Source::PitchBend; pb.paramId = "7";
    prog.mappings.push_back (pb);

    EffectDef fx;
    fx.plugin.name = "Test Reverb"; fx.plugin.pluginFormatName = "LV2"; fx.plugin.fileOrIdentifier = "urn:test:reverb";
    fx.bypassed = true;
    fx.state.append ("fx", 2);
    prog.slots[0].effects.push_back (fx);
    EffectDef progFx = fx; progFx.plugin.name = "Test Limiter"; progFx.bypassed = false;
    prog.effects.push_back (progFx);
    MappingDef fxMap; fxMap.number = 11; fxMap.slot = -1; fxMap.effect = 0; fxMap.paramId = "threshold";
    prog.mappings.push_back (fxMap);

    // Name-only program (no slots) must survive too.
    upper.programs[9].name = "Empty but named";

    juce::TemporaryFile tmp (".stagerig.json");
    CHECK (s.saveToFile (tmp.getFile()).wasOk());

    Setup loaded;
    auto r = Setup::loadFromFile (tmp.getFile(), loaded);
    CHECK (r.wasOk());
    if (r.failed()) std::printf ("  %s\n", r.getErrorMessage().toRawUTF8());

    CHECK (loaded.preloadAllPrograms == false);
    {
        // Preloading is the default, for a new setup and for one saved before
        // "unloadAfterChange", whose "preloadAllPrograms": false was only the old default.
        CHECK (Setup::makeDefault().preloadAllPrograms);
        auto* old = new juce::DynamicObject();
        old->setProperty ("format", "stagerig-setup");
        old->setProperty ("preloadAllPrograms", false);
        CHECK (Setup::fromVar (juce::var (old)).preloadAllPrograms);
        auto again = Setup::fromVar (Setup::makeDefault().toVar());
        CHECK (again.preloadAllPrograms);
    }
    CHECK (std::abs (loaded.releaseTailSeconds - 2.5) < 1e-9);
    CHECK (loaded.holdAcrossChange == false);
    {
        /* The tablets' bookmarks: saved with the setup, and only ever a web page,
           since a tablet opens them (a hand-edited file included). */
        CHECK (Setup::cleanBookmarkUrl ("http://10.10.1.1") == "http://10.10.1.1");
        CHECK (Setup::cleanBookmarkUrl ("  https://mixer.local/mix?aux=3 ") == "https://mixer.local/mix?aux=3");
        CHECK (Setup::cleanBookmarkUrl ("10.10.1.1") == "http://10.10.1.1");
        CHECK (Setup::cleanBookmarkUrl ("10.10.1.1:8080/mixer.html") == "http://10.10.1.1:8080/mixer.html");
        CHECK (Setup::cleanBookmarkUrl ("HTTP://Mixer.local") == "HTTP://Mixer.local");
        for (const char* bad : { "", "   ", "javascript:alert(1)", "JavaScript:alert(1)", "javascript://%0aalert(1)", "data:text/html,hi",
                                 "file:///etc/passwd", "ftp://x", "mailto:a@b", "http://", "http:///x", "http://a b", "http://x\"onload=1",
                                 "http://x'y", "http://<x>", "vbscript:x", "about:blank" })
            if (Setup::cleanBookmarkUrl (bad).isNotEmpty()) { std::printf ("FAIL bookmark address let through: %s\n", bad); ++failures; }

        Setup b;
        b.bookmarks.push_back ({ "My in-ears", "http://10.10.1.1", false });
        b.bookmarks.push_back ({ "Lights", "https://lights.local/", true });
        auto back = Setup::fromVar (b.toVar());
        CHECK (back.bookmarks.size() == 2 && back.bookmarks[0].name == "My in-ears" && back.bookmarks[0].url == "http://10.10.1.1"
               && ! back.bookmarks[0].ownTab && back.bookmarks[1].ownTab && back.bookmarks[1].url == "https://lights.local/");
        // None: nothing written, so a setup without them saves as it always did.
        CHECK (! Setup().toVar().getDynamicObject()->hasProperty ("bookmarks"));
        // A hand-edited file: a page that is not a web page is dropped, a bare address given http://, a nameless one its address.
        auto edited = b.toVar();
        juce::Array<juce::var> arr;
        for (const char* u : { "javascript:alert(1)", "10.0.0.5" })
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("url", u); arr.add (juce::var (o));
        }
        edited.getDynamicObject()->setProperty ("bookmarks", arr);
        auto cleaned = Setup::fromVar (edited);
        CHECK (cleaned.bookmarks.size() == 1 && cleaned.bookmarks[0].url == "http://10.0.0.5" && cleaned.bookmarks[0].name == "http://10.0.0.5");
    }
    CHECK (loaded.programChangesPick == Setup::PcPicks::song && Setup::fromVar (Setup().toVar()).programChangesPick == Setup::PcPicks::sound);
    {
        // A setup from 0.1.126 or older has only the tick: on is the part.
        auto old = Setup().toVar();
        old.getDynamicObject()->removeProperty ("programChangesPick");
        old.getDynamicObject()->setProperty ("programChangesPickScenes", true);
        CHECK (Setup::fromVar (old).programChangesPick == Setup::PcPicks::part);
    }
    CHECK (loaded.outputs.size() == 2 && loaded.outputs[1].name == "Monitors" && loaded.outputs[1].left == 2 && loaded.outputs[1].right == 3);
    CHECK (std::abs (loaded.outputs[1].gainDb + 3.0f) < 1e-6f && loaded.outputs[1].volumeCC == 7);
    CHECK (loaded.inputs[0].output == 1 && loaded.inputs[1].output == 0);
    CHECK (Setup::makeDefault().outputs.size() == 1 && Setup::makeDefault().outputs[0].isDefault());
    {
        const auto& ext = loaded.inputs[0].programs[7].slots[0];
        CHECK (ext.isExternal() && ext.midiOutIdentifier == "20-0" && ext.midiOutName == "Montage" && ext.outChannel == 3
               && ext.hears (2) && ! ext.hears (1) && ext.listensToText() == "Channel 2" && ext.bankMsb == 63 && ext.bankLsb == 1 && ext.patch == 9
               && ext.returnLeft == 2 && ext.returnRight == 3 && ext.displayName() == "Montage (MIDI)");
        CHECK (! loaded.inputs[0].programs[5].slots[0].isExternal() && loaded.inputs[0].programs[5].slots[0].hearsAll());
        CHECK (ext.midiEffects.size() == 2 && ! ext.midiEffects[0].isSend() && ext.midiEffects[0].plugin.name == "Arp"
               && ext.midiEffects[1].isSend() && ext.midiEffects[1].portIdentifier == "24-0" && ext.midiEffects[1].portName == "MicroFreak"
               && ext.midiEffects[1].channel == 4 && ext.midiEffects[1].patch == 12 && ext.midiEffects[1].bankMsb == -1 && ext.midiEffects[1].bypassed);
        CHECK (loaded.inputs[0].programs[5].slots[0].midiEffects.empty());
        const auto& ms = loaded.inputs[0].programs[7].messages;
        CHECK (ms.size() == 4);
        if (ms.size() == 4)
        {
            CHECK (ms[0].ownDevice() && ms[0].slot == 0 && ms[0].effect == -1 && ! ms[0].whenLeft && ms[0].type == SoundMessage::Type::controller && ms[0].data1 == 7 && ms[0].data2 == 100);
            CHECK (! ms[1].ownDevice() && ms[1].whenLeft && ms[1].portIdentifier == "28-0" && ms[1].portName == "Pedal board" && ms[1].channel == 5 && ms[1].data1 == 80 && ms[1].data2 == 0);
            CHECK (ms[2].type == SoundMessage::Type::patch && ms[2].bankMsb == 2 && ms[2].bankLsb == -1 && ms[2].data1 == -1);
            CHECK (ms[3].slot == 0 && ms[3].effect == 1 && ms[3].type == SoundMessage::Type::note && ms[3].data1 == 36 && ms[3].data2 == 90);
        }
        CHECK (! loaded.inputs[0].programs[11].isEmpty() && loaded.inputs[0].programs[11].messages.size() == 1 && loaded.inputs[0].programs[11].messages[0].data1 == 81);
        // A sound taken out of the setup keeps the messages to its own devices, not those to this computer's ports.
        const auto alone = loaded.standalone (loaded.inputs[0].programs[7]);
        CHECK (alone.messages.size() == 2 && alone.messages[0].ownDevice() && alone.messages[1].ownDevice()
               && alone.slots[0].bankMsb == 63 && alone.slots[0].patch == 9);
        // The MIDI chain is addressed through the slot number.
        CHECK (loaded.inputs[0].programs[7].chainFor (ProgramDef::midiChainOf (0)) == &ext.midiEffects);
        CHECK (ProgramDef::slotOfChain (ProgramDef::midiChainOf (3)) == 3 && ! ProgramDef::isMidiChain (3));
    }
    CHECK (loaded.songs.size() == 1 && loaded.songs[0].stems.size() == 3);
    CHECK (loaded.songs[0].transpose == -2);
    {
        CHECK (loaded.songs[0].stems[2].isMidi() && ! loaded.songs[0].stems[2].hasLegacyRoutes);
        CHECK (loaded.trackInput() == 3 && loaded.inputs[3].isTrack() && loaded.inputs[3].channel == 0 && ! loaded.inputs[3].respondToProgramChange);
        CHECK (loaded.songs[0].programFor (3) == 0 && loaded.songs[0].programFor (1) == -1);
        const auto& tp = loaded.inputs[3].programs[0];
        CHECK (tp.name == "With a track" && tp.slots.size() == 3);
        CHECK (tp.slots[2].isInput() && tp.slots[2].targetInput == 0 && tp.slots[2].targetProgram == 4 && tp.slots[2].targetProgramName == "Big pad"
               && tp.slots[2].displayName() == "Upper: Big pad" && tp.slots[2].listensToText() == "Channel 5" && tp.slots[1].targetProgram == -1);
        CHECK (tp.slots[0].isGm() && ! tp.slots[0].hears (2) && tp.slots[0].hears (1) && tp.slots[0].hears (16)
               && tp.slots[0].gmChannels[9].program == 8 && tp.slots[0].gmChannels[9].volume == 90 && tp.slots[0].gmChannels[9].pan == -1
               && tp.slots[0].gmChannels[0].muted && tp.slots[0].gmChannels[1].isDefault() && tp.slots[0].displayName() == "General MIDI player"
               && tp.slots[0].gmSoundfont == "/usr/share/sounds/sf2/Black_Pearl_4_LV2.sf2");
        CHECK (tp.slots[1].isInput() && tp.slots[1].targetInput == 1 && tp.slots[1].targetInputName == "Lower" && tp.slots[1].hears (2)
               && ! tp.slots[1].hears (1) && tp.slots[1].displayName() == "Lower's sounds" && tp.slots[1].listensToText() == "Channel 2");

        /* Setups from before the backing track was an input: a MIDI file
           routed through a keyboard (all of it, or one channel), or by the
           short-lived per-channel table. They come back as a track program. */
        const auto oldOne = Setup::fromVar (juce::JSON::parse (R"({"format":"stagerig-setup",
            "inputs":[{"name":"Upper","channel":1},{"name":"Lower","channel":2}],
            "songs":[{"name":"Old","programs":[3,-1],"stems":[{"file":"a.mid","output":0,"input":1,"midiChannel":3}]}]})"));
        CHECK (oldOne.trackInput() == 2 && oldOne.songs[0].programFor (2) == 0);
        {
            const auto& p = oldOne.inputs[2].programs[0];
            CHECK (p.name == "Old" && p.slots.size() == 1 && p.slots[0].isInput() && p.slots[0].targetInput == 1
                   && p.slots[0].targetInputName == "Lower" && p.slots[0].listensToText() == "Channel 3");
            CHECK (! oldOne.songs[0].stems[0].hasLegacyRoutes);
        }
        const auto oldTable = Setup::fromVar (juce::JSON::parse (R"({"format":"stagerig-setup",
            "inputs":[{"name":"Upper","channel":1},{"name":"Lower","channel":2}],
            "songs":[{"name":"Table","programs":[],"stems":[{"file":"b.mid","output":0,"channels":[
               {"ch":2,"kind":"keys","input":0},{"ch":5,"kind":"slot","input":0,"slot":2,"program":7},{"ch":9,"kind":"mute"}]}]}]})"));
        {
            const auto& p = oldTable.inputs[2].programs[0];
            CHECK (p.slots.size() == 2 && p.slots[0].isGm() && p.slots[0].hears (1) && ! p.slots[0].hears (2) && ! p.slots[0].hears (5) && ! p.slots[0].hears (9)
                   && p.slots[1].isInput() && p.slots[1].targetInput == 0 && p.slots[1].hears (2) && p.slots[1].hears (5) && ! p.slots[1].hears (9));
            CHECK (oldTable.songs[0].programFor (2) == 0);
        }
        // A file with no routing at all plays on the GM player, and a slot's old single channel is a set of one.
        // The format version: 2 unless the setup has shared instruments, which older StageRigs cannot play, then
        // this StageRig's; read back as the file says; old files are 1.
        CHECK ((int) Setup().toVar().getProperty ("version", 0) == 2 && Setup::formatVersion >= 3);
        {
            Setup withShared;
            withShared.shared.resize (1);
            CHECK ((int) withShared.toVar().getProperty ("version", 0) == 3);
        }
        {
            // Input effects: version 4, and they come back.
            Setup withRack;
            withRack.inputs.resize (1);
            withRack.inputs[0].rack.effects.resize (1);
            withRack.inputs[0].rack.effects[0].bypassed = true;
            withRack.inputs[0].rack.mappings.resize (1);
            CHECK ((int) withRack.toVar().getProperty ("version", 0) == 4 && Setup::formatVersion >= 4);
            const auto back = Setup::fromVar (withRack.toVar());
            CHECK (back.inputs.size() == 1 && back.inputs[0].rack.effects.size() == 1 && back.inputs[0].rack.effects[0].bypassed
                   && back.inputs[0].rack.mappings.size() == 1);
        }
        {
            // Send effects: the buses, and each sound's levels, come back.
            Setup withSends;
            withSends.outputs.resize (2);
            withSends.sends.resize (2);
            withSends.sends[1].name = "Delay";
            withSends.sends[1].output = 1;
            withSends.sends[1].returnDb = -3.0f;
            withSends.sends[1].chain.effects.resize (1);
            withSends.inputs.resize (1);
            auto& pd = withSends.inputs[0].programs[5];
            pd.slots.resize (1);
            pd.sends.resize (2);
            pd.sends[1].gainDb = -12.0f;
            pd.sends[1].on = false;
            CHECK ((int) withSends.toVar().getProperty ("version", 0) == 4);
            const auto back = Setup::fromVar (withSends.toVar());
            CHECK (back.sends.size() == 2 && back.sends[1].name == "Delay" && back.sends[1].output == 1
                   && back.sends[1].returnDb == -3.0f && back.sends[1].chain.effects.size() == 1);
            /* A monitor mix's level for each send effect. One from before they were apart starts at what was
               heard: the return and the mix's one level for them all, and off if either was off. */
            {
                Setup mix = withSends;
                mix.outputs.resize (3);
                mix.outputs[2].monitor = true;
                mix.sends[0].returnDb = 12.0f;
                auto old = mix.toVar();
                CHECK (! old["outputs"][2].hasProperty ("monitorSendsDb"));
                const auto plain = Setup::fromVar (old);
                CHECK (plain.monitorSendDb (2, 0) == 12.0f && plain.monitorSendDb (2, 1) == -3.0f);
                old["outputs"][2].getDynamicObject()->setProperty ("monitorEffectsDb", -10.0);
                const auto lower = Setup::fromVar (old);
                CHECK (lower.monitorSendDb (2, 0) == 2.0f && lower.monitorSendDb (2, 1) == -13.0f);
                CHECK (lower.outputs[0].monitorSendsDb.empty() && lower.monitorSendDb (9, 0) == 0.0f && lower.monitorSendDb (2, 9) == 0.0f);
                old["outputs"][2].getDynamicObject()->setProperty ("monitorEffectsDb", -60.0);
                const auto off = Setup::fromVar (old);
                CHECK (off.monitorSendDb (2, 0) == -60.0f && off.monitorSendDb (2, 1) == -60.0f);
                // Saved again they are its own, whatever the returns do
                auto kept = lower;
                kept.sends[0].returnDb = -20.0f;
                kept = Setup::fromVar (kept.toVar());
                CHECK (kept.monitorSendDb (2, 0) == 2.0f && kept.monitorSendDb (2, 1) == -13.0f);
                // One that comes back on the mix's own output is at its return's level there
                kept.sends[0].output = 2;
                CHECK (kept.monitorSendDb (2, 0) == -20.0f);
            }
            // Who feeds a send effect: a channel's own send, its sound's while that is on, or a shared instrument it plays
            {
                Setup fed;
                fed.sends.resize (2);
                fed.inputs.resize (3);
                fed.inputs[0].name = "Upper"; fed.inputs[1].name = "Voice"; fed.inputs[2].name = "Lower";
                CHECK (fed.feeding (0).isEmpty() && fed.feeding (7).isEmpty() && fed.feeding (-1).isEmpty());
                fed.inputs[1].channelSends.resize (1);
                fed.inputs[1].channelSends[0].db = -10.0f;
                auto& now = fed.inputs[0].programs[(size_t) fed.inputs[0].currentProgram];
                now.sends.resize (1);
                now.sends[0].gainDb = -12.0f;
                CHECK (fed.feeding (0) == (juce::StringArray { "Upper", "Voice" }) && fed.feeding (1).isEmpty());
                now.sends[0].on = false;
                CHECK (fed.feeding (0) == juce::StringArray { "Voice" });
                fed.shared.resize (1);
                fed.shared[0].sends.resize (2);
                fed.shared[0].sends[1].gainDb = -6.0f;
                auto& low = fed.inputs[2].programs[(size_t) fed.inputs[2].currentProgram];
                low.slots.resize (1);
                low.slots[0].kind = SlotDef::Kind::shared;
                low.slots[0].sharedIndex = 0;
                CHECK (fed.feeding (1) == juce::StringArray { "Lower" });
            }
            // Two outputs on the same interface channels are told of; ones apart are not
            {
                Setup outs;
                outs.outputs.resize (4);
                outs.outputs[1].left = 2; outs.outputs[1].right = 3;
                outs.outputs[2].left = 1; outs.outputs[2].right = -1;       // one channel, inside the first's pair
                outs.outputs[3].left = 4; outs.outputs[3].right = -1;
                CHECK (outs.outputsSharing (0) == std::vector<int> { 2 } && outs.outputsSharing (2) == std::vector<int> { 0 });
                CHECK (outs.outputsSharing (1).empty() && outs.outputsSharing (3).empty() && outs.outputsSharing (9).empty() && outs.outputsSharing (-1).empty());
            }
            // The first has no effect, so it is not called a reverb; a name the player chose stays.
            CHECK (back.sends[0].name == "Shared effect 1");
            {
                Setup named = withSends;
                named.sends[0].name = "Big hall";
                CHECK (Setup::fromVar (named.toVar()).sends[0].name == "Big hall");
                named.sends[0].dropEffectName (0, "Big hall");
                CHECK (named.sends[0].name == "Shared effect 1");
                named.sends[0].name = "Send 3";             // what older versions called an empty one
                CHECK (Setup::fromVar (named.toVar()).sends[0].name == "Shared effect 1");
                named.sends[0].name = "Send it";
                CHECK (Setup::fromVar (named.toVar()).sends[0].name == "Send it");
                named.sends[1].dropEffectName (1);
                CHECK (named.sends[1].name == "Delay");
                named.sends[1].chain.effects[0].plugin.name = "Calf Vintage Delay";     // which delay it is
                CHECK (Setup::fromVar (named.toVar()).sends[1].name == "Calf Vintage Delay");
                CHECK (SendDef::isNamedAfter ("Calf Reverb", "Calf Reverb") && SendDef::isNamedAfter ("Calf Reverb 2", "Calf Reverb"));
                CHECK (! SendDef::isNamedAfter ("Calf Reverb big", "Calf Reverb") && ! SendDef::isNamedAfter ("Calf Reverb ", "Calf Reverb") && ! SendDef::isNamedAfter ("Hall", ""));
            }
            const auto& bp = back.inputs[0].programs[5];
            CHECK (bp.sendLevel (1).gainDb == -12.0f && ! bp.sendLevel (1).on && ! bp.sendLevel (0).isUsed() && ! bp.sendLevel (7).isUsed());
            CHECK (MappingDef::sendOf (MappingDef::sendTarget (3)) == 3 && MappingDef::sendOf (-1) == -1 && MappingDef::sendOf (2) == -1);
            // A sound kept outside the setup leaves its sends behind.
            pd.mappings.resize (2);
            pd.mappings[1].slot = MappingDef::sendTarget (1);
            const auto alone = withSends.standalone (pd);
            CHECK (alone.sends.empty() && alone.mappings.size() == 1 && alone.slots.size() == 1);
        }
        CHECK (Setup::fromVar (juce::JSON::parse (R"({"format":"stagerig-setup"})")).loadedFormatVersion == 1);
        CHECK (Setup::fromVar (juce::JSON::parse (R"({"format":"stagerig-setup","version":9})")).loadedFormatVersion == 9);
        const auto plain = Setup::fromVar (juce::JSON::parse (R"({"format":"stagerig-setup","inputs":[{"name":"Upper","channel":1,
            "programs":[{"index":0,"slots":[{"receiveChannel":4}]}]}],"songs":[{"name":"Plain","programs":[],"stems":[{"file":"c.mid","output":0}]}]})"));
        CHECK (plain.trackInput() == 1 && plain.inputs[1].programs[0].slots.size() == 1 && plain.inputs[1].programs[0].slots[0].isGm()
               && plain.inputs[1].programs[0].slots[0].hearsAll());
        CHECK (plain.inputs[0].programs[0].slots.size() == 1 && plain.inputs[0].programs[0].slots[0].listensToText() == "Channel 4");
    }
    CHECK (! loaded.songs[0].stems[0].isMidi());
    CHECK (loaded.songs[0].stems[0].file == "mix.wav" && loaded.songs[0].stems[0].name == "Mix"
           && std::abs (loaded.songs[0].stems[0].gainDb + 3.0f) < 1e-6f && loaded.songs[0].stems[1].output == 1);
    CHECK (loaded.songs[0].stems[1].displayName() == "click");
    CHECK (loaded.songs[0].markers.size() == 2 && loaded.songs[0].markers[0].vamp && loaded.songs[0].markers[1].name == "Verse"
           && std::abs (loaded.songs[0].markers[1].seconds - 8.5) < 1e-9);
    CHECK (loaded.songs[0].markers[0].fadeSeconds == 0.0 && std::abs (loaded.songs[0].markers[1].fadeSeconds - 4.0) < 1e-9);
    CHECK (loaded.songs[0].countInBeats == 4 && loaded.songs[0].countInOutput == 1 && loaded.transportCC == 85);
    CHECK (loaded.clockOut.size() == 2 && loaded.clockOut[0].identifier == "alsa:20:0" && loaded.clockOut[1].name == "Minilogue");
    {
        const auto& fx = loaded.inputs[0].programs[9].slots[0].midiEffects;
        CHECK (fx.size() == 10 && fx[0].kind == EffectDef::Kind::arpeggio && fx[0].arpRate == 3 && fx[0].arpMode == 2 && fx[0].arpOctaves == 2 && fx[0].arpGate == 50 && fx[0].arpLatch);
        CHECK (fx[1].kind == EffectDef::Kind::chord && fx[1].chordType == 4 && fx[1].bypassed && fx[1].displayName() == "Chord");
        CHECK (fx[2].kind == EffectDef::Kind::scale && fx[2].scaleRoot == 9 && fx[2].scaleMode == 1 && fx[2].isBuiltIn() && ! fx[2].isSend());
        CHECK (! fx[2].followSongKey && fx[3].followSongKey && fx[0].followSongKey);
        CHECK (fx.size() == 10 && fx[7].voiceLow == 52 && fx[7].voiceHigh == 84 && fx[7].voiceTrill == 2 && fx[7].voiceTrillRate > 6.9f && fx[7].kind == EffectDef::Kind::voice && fx[7].voicePick == 3 && fx[7].voiceShort == 1 && fx[7].voiceGatherMs == 25 && fx[7].isBuiltIn());
        CHECK (fx.size() == 10 && fx[3].kind == EffectDef::Kind::run && fx[3].scaleRoot == 2 && fx[3].scaleMode == 3 && fx[3].runNotes == 7
               && std::abs (fx[3].runBeats - 2.0f) < 1e-6f && fx[3].runDegree == 2 && fx[3].runDown == 1 && fx[3].runToKey == 1 && ! fx[3].runHoldLast && fx[3].displayName() == "Run");
        CHECK (fx[4].kind == EffectDef::Kind::bigBand && fx[4].scaleRoot == 5 && fx[4].followSongKey && fx[4].displayName() == "Big band" && fx[4].bandChords.size() == 12
               && fx[4].bandChords[1].empty() && fx[4].bandChords[7] == (std::vector<int> { -12, 0, 4, 10, 14 }) && fx[4].bandChords[0] == (std::vector<int> { 0, 4, 7, 9 }));
        CHECK (loaded.inputs[0].programs[9].slots[0].panelParams == (std::vector<juce::String> { "cutoff", "7" }));
        CHECK (fx[8].kind == EffectDef::Kind::controller && fx[8].ctrlFrom == 1 && fx[8].ctrlTo == 70 && fx[8].ctrlLow == 1 && fx[8].ctrlHigh == 100 && fx[8].isBuiltIn() && fx[8].displayName() == "Controller");
        CHECK (fx[9].kind == EffectDef::Kind::falls && fx[9].fallSteps == 12 && fx[9].shakeSemitones == 2 && fx[9].voiceLow == 40 && fx[9].voiceHigh == 70 && fx[9].isBuiltIn() && fx[9].displayName() == "Falls and shakes");
        CHECK (loaded.neededFormatVersion() == 7);
        CHECK (fx[5].kind == EffectDef::Kind::humanize && fx[5].humanTimingMs == 25 && fx[5].humanVelocity == 0 && fx[5].displayName() == "Humanize");
        CHECK (fx[6].kind == EffectDef::Kind::phrase && fx[6].phraseName == "lick" && std::abs (fx[6].phraseBeats - 2.0f) < 1e-6f && fx[6].phraseRoot == 60 && fx[6].phraseStop && fx[6].phraseLoop
               && fx[6].phraseNotes.size() == 3 && std::abs (fx[6].phraseNotes[1].beat - 0.5f) < 1e-6f && std::abs (fx[6].phraseNotes[1].length - 0.25f) < 1e-6f
               && fx[6].phraseNotes[2].note == 64 && fx[6].phraseNotes[2].velocity == 110 && fx[6].displayName() == "Phrase");
    }
    CHECK (loaded.songs[0].click && loaded.songs[0].beatsPerBar == 3 && std::abs (loaded.songs[0].firstBeat - 0.25) < 1e-9);
    CHECK (std::abs (loaded.songs[0].startSeconds - 1.79) < 1e-9);
    CHECK (std::abs (loaded.songs[0].trackBpm - 117.4) < 1e-9 && loaded.songs[0].transposeTrack);
    CHECK (loaded.songs[0].stems.size() == 3 && loaded.songs[0].stems[0].followsKey && ! loaded.songs[0].stems[2].followsKey);
    CHECK (loaded.songs[0].jumpAt == SongDef::JumpAt::nextBar);
    CHECK (loaded.songs[0].hasKey() && loaded.songs[0].keyRoot == 2 && loaded.songs[0].keyMode == 1);
    {
        // Velocity points: Laurent's text, a spreadsheet's two columns, and what is refused.
        std::vector<SlotDef::VelocityPoint> pts;
        juce::String why;
        CHECK (SlotDef::parseVelocityPoints ("0,0;10,10;60,60;80,75;100,85;127,100", pts) && pts.size() == 6 && pts[3].in == 80 && pts[3].out == 75);
        CHECK (SlotDef::velocityThrough (pts, 90) == 80 && SlotDef::velocityThrough (pts, 127) == 100 && SlotDef::velocityThrough (pts, 5) == 5);
        CHECK (SlotDef::parseVelocityPoints ("Played\tSent\r\n127\t100\r\n0\t0\r\n", pts) && pts.size() == 2 && pts[0].in == 0 && pts[1].out == 100);
        CHECK (SlotDef::velocityThrough ({ { 20, 0 }, { 127, 127 } }, 10) == 1);           // never a note-on of 0
        CHECK (! SlotDef::parseVelocityPoints ("0,0;130,100", pts, &why) && why.contains ("127"));
        CHECK (! SlotDef::parseVelocityPoints ("0,0;0,10", pts, &why) && ! SlotDef::parseVelocityPoints ("64,64", pts));
        CHECK (SlotDef::parseVelocityPoints ("", pts) && pts.empty());
        SlotDef sd; sd.velocityPoints = { { 0, 0 }, { 60, 60 }, { 127, 100 } };
        const auto back = SlotDef::fromVar (sd.toVar());
        CHECK (back.velocityPoints.size() == 3 && back.velocityPoints[2].out == 100 && SlotDef::fromVar (SlotDef().toVar()).velocityPoints.empty());
    }
    CHECK (loaded.songs[0].transpose == -2 && loaded.songs[0].movesChart() && loaded.songs[0].playRoot() == 0
           && loaded.songs[0].chartRoot() == 0 && loaded.songs[0].keyboardShift() == 0);
    {
        SongDef plain; plain.transpose = 5; plain.transposeMovesChart = true;  // no key: the keyboards move, whatever it says
        CHECK (! plain.movesChart() && plain.keyboardShift() == 5 && plain.chartRoot() == -1 && plain.playRoot() == -1);
        CHECK (! SongDef::fromVar (SongDef().toVar()).transposeMovesChart);
    }
    CHECK (! SongDef::fromVar (SongDef().toVar()).hasKey() && SongDef::fromVar (SongDef().toVar()).keyRoot == -1);
    {
        const auto& acts = loaded.songs[0].markers[1].actions;
        CHECK (loaded.songs[0].markers[0].actions.empty() && acts.size() == 5);
        CHECK (acts[4].kind == ActionDef::Kind::instrument && acts[4].input == 1 && acts[4].program == 7 && acts[4].slot == 2 && ! acts[4].on
               && std::abs (acts[4].gainDb + 4.5f) < 1e-4f);
        CHECK (acts[0].kind == ActionDef::Kind::program && acts[0].input == 1 && acts[0].program == 7);
        CHECK (acts[1].kind == ActionDef::Kind::part && acts[1].channel == 10 && ! acts[1].on);
        CHECK (acts[2].kind == ActionDef::Kind::effect && acts[2].chain == ProgramDef::midiChainOf (2) && acts[2].effect == 1 && ! acts[2].on);
        CHECK (acts[3].kind == ActionDef::Kind::midi && acts[3].portName == "Lights" && acts[3].midiType == ActionDef::MidiType::controller
               && acts[3].channel == 16 && acts[3].data1 == 20 && acts[3].data2 == 64);
    }
    CHECK (loaded.inputs.size() == 4 && loaded.inputs[2].isAudio());
    CHECK (loaded.inputs[2].audioLeft == 2 && loaded.inputs[2].audioRight == -1);
    CHECK (std::abs (loaded.inputs[2].programs[3].inputGainDb + 6.0f) < 1e-6f);
    CHECK (! loaded.inputs[2].programs[4].sends.empty() && std::abs (loaded.inputs[2].programs[4].sends[0].gainDb + 3.0f) < 1e-6f);
    CHECK (! loaded.inputs[0].isAudio() && loaded.inputs[0].programs[5].inputGainDb == 0.0f);
    CHECK (loaded.inputs.size() == 4);
    CHECK (loaded.inputs[1].name == "Lower");
    CHECK (loaded.inputs[1].channel == 2);
    CHECK (loaded.inputs[0].programChangeChannel == 16);                       // a workstation's global channel
    CHECK (loaded.inputs[1].programChangeChannel == InputDef::pcChannelSameAsNotes);   // the default
    CHECK (loaded.inputs[0].midi1Only && ! loaded.inputs[1].midi1Only);

    auto& u = loaded.inputs[0];
    CHECK (u.name == "Upper");
    CHECK (u.midiDeviceIdentifier == "alsa:24:0");
    CHECK (u.midiDeviceName == "Nord Stage");
    CHECK (u.currentProgram == 5);
    CHECK (u.programs.size() == 128);
    CHECK (u.programs[9].name == "Empty but named");
    CHECK (u.programs[4].isEmpty() && u.programs[4].name.isEmpty());

    auto& p = u.programs[5];
    CHECK (p.name == "Rhodes + Pad");
    CHECK (p.slots.size() == 1);
    if (p.slots.size() == 1)
    {
        auto& ls = p.slots[0];
        CHECK (ls.plugin.name == "Test Synth");
        CHECK (ls.plugin.pluginFormatName == "VST3");
        CHECK (ls.plugin.fileOrIdentifier == "/usr/lib/vst3/Test.vst3");
        CHECK (ls.plugin.uniqueId == 0x1234);
        CHECK (ls.state == slot.state);
        CHECK (std::abs (ls.gainDb - (-6.5f)) < 1e-6f);
        CHECK (ls.transpose == -12);
        CHECK (ls.lowKey == 36 && ls.highKey == 72);
        CHECK (ls.outChannel == 3);
        CHECK (ls.enabled == false);
        CHECK (ls.lowVelocity == 40 && ls.highVelocity == 100);
        CHECK (std::abs (ls.velocityCurve - 0.5f) < 1e-6f);
        CHECK (std::abs (ls.pan - (-0.3f)) < 1e-6f);
    }
    CHECK (p.slots.size() == 1 && p.slots[0].effects.size() == 1);
    if (p.slots.size() == 1 && p.slots[0].effects.size() == 1)
    {
        auto& e = p.slots[0].effects[0];
        CHECK (e.plugin.name == "Test Reverb" && e.plugin.pluginFormatName == "LV2");
        CHECK (e.bypassed == true);
        CHECK (e.state == fx.state);
    }
    CHECK (p.effects.size() == 1);
    if (p.effects.size() == 1)
    {
        CHECK (p.effects[0].plugin.name == "Test Limiter");
        CHECK (p.effects[0].bypassed == false);
    }
    CHECK (p.mappings.size() == 3);
    if (p.mappings.size() == 3)
    {
        CHECK (p.mappings[0].effect == -1);          // default target: the instrument
        CHECK (p.mappings[2].slot == -1 && p.mappings[2].effect == 0 && p.mappings[2].paramId == "threshold");
        auto& lm = p.mappings[0];
        CHECK (lm.source == MappingDef::Source::CC && lm.number == 74);
        CHECK (lm.slot == 0 && lm.paramId == "cutoff" && lm.paramName == "Cutoff");
        CHECK (std::abs (lm.minValue - 0.2f) < 1e-6f && std::abs (lm.maxValue - 0.9f) < 1e-6f);
        CHECK (lm.passThrough == true);
        CHECK (p.mappings[1].source == MappingDef::Source::PitchBend);
        CHECK (p.mappings[1].sourceDescription() == "Pitch Bend");
    }

    // Garbage file is rejected cleanly.
    juce::TemporaryFile bad (".json");
    bad.getFile().replaceWithText ("{ \"format\": \"something-else\" }");
    Setup ignored;
    CHECK (Setup::loadFromFile (bad.getFile(), ignored).failed());
    CHECK (Setup::loadFromFile (juce::File ("/nonexistent/x.json"), ignored).failed());

    // A maker's sound and the file it came from (its knob pages are that sound's) are kept with the instrument.
    {
        Setup st = Setup::makeDefault();
        SlotDef sd;
        sd.plugin.name = "Kontakt 8";
        sd.soundName = "Alicia's Keys";
        sd.soundFile = "/sounds/Alicias Keys.nksf";
        st.inputs[0].programs[0].slots.push_back (sd);
        juce::TemporaryFile t (".json");
        CHECK (st.saveToFile (t.getFile()).wasOk());
        Setup back;
        CHECK (Setup::loadFromFile (t.getFile(), back).wasOk());
        CHECK (! back.inputs[0].programs[0].slots.empty() && back.inputs[0].programs[0].slots.back().soundFile == "/sounds/Alicias Keys.nksf");
        CHECK (! back.inputs[0].programs[0].slots.empty() && back.inputs[0].programs[0].slots.back().soundName == "Alicia's Keys");
    }

    // The save before stays as <name>.bak: a damaged file has a readable one beside it.
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("stagerig-modeltest-bak");
        dir.deleteRecursively();
        const auto f = dir.getChildFile ("rig.stagerig.json");
        Setup first = Setup::makeDefault();
        first.tempoBpm = 97.0;
        CHECK (first.saveToFile (f).wasOk());
        CHECK (! Setup::backupOf (f).existsAsFile());          // nothing before the first save
        Setup second = first;
        second.tempoBpm = 133.0;
        CHECK (second.saveToFile (f).wasOk());
        Setup back;
        CHECK (Setup::loadFromFile (f, back).wasOk() && back.tempoBpm == 133.0);
        CHECK (Setup::loadFromFile (Setup::backupOf (f), back).wasOk() && back.tempoBpm == 97.0);
        CHECK (f.replaceWithText ("{ \"format\": \"stagerig"));       // cut short, as by a full disk
        CHECK (Setup::loadFromFile (f, back).failed());
        CHECK (Setup::loadFromFile (Setup::backupOf (f), back).wasOk());
        // A damaged file is not moved over the good save before it.
        CHECK (f.replaceWithText ("{"));
        CHECK (second.saveToFile (f).wasOk());
        CHECK (Setup::loadFromFile (Setup::backupOf (f), back).wasOk());

        /* Earlier versions: a dated copy of the file as it was, not more
           often than asked, the oldest dropped, and never a damaged one. */
        const auto history = Setup::historyFolderOf (f);
        auto count = [&history] { return history.findChildFiles (juce::File::findFiles, false, "*.stagerig.json").size(); };
        CHECK (count() == 0);
        CHECK (Setup::keepHistory (f, 3, 30) && count() == 1);
        CHECK (! Setup::keepHistory (f, 3, 30) && count() == 1);          // too soon
        const auto theirs = history.getChildFile ("before the tour.stagerig.json");
        CHECK (theirs.replaceWithText ("{}"));                              // someone's own file in there is left alone
        auto firstKept = history.findChildFiles (juce::File::findFiles, false, "2*.stagerig.json")[0];
        for (int i = 0; i < 4; ++i)
        {
            juce::Thread::sleep (1100);                                    // the names are to the second
            CHECK (Setup::keepHistory (f, 3, 0));
        }
        CHECK (count() == 3 + 1 && theirs.existsAsFile() && ! firstKept.existsAsFile());
        auto kept = history.findChildFiles (juce::File::findFiles, false, "2*.stagerig.json");
        kept.sort();
        CHECK (Setup::loadFromFile (kept[0], back).wasOk() && back.tempoBpm == 133.0);
        // No more of them than there is room for, whatever their number: the new one always stays.
        juce::Thread::sleep (1100);
        CHECK (Setup::keepHistory (f, 30, 0, f.getSize() * 2 + 10) && count() == 2 + 1);
        juce::Thread::sleep (1100);
        CHECK (Setup::keepHistory (f, 30, 0, 1) && count() == 1 + 1);
        // A last copy dated ahead (a clock put right) does not hold the next one up.
        kept = history.findChildFiles (juce::File::findFiles, false, "2*.stagerig.json");
        CHECK (kept[0].setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::hours (5)));
        juce::Thread::sleep (1100);
        CHECK (Setup::keepHistory (f, 30, 30) && count() == 2 + 1);
        CHECK (f.replaceWithText ("{ \"format\": \"stagerig"));
        juce::Thread::sleep (1100);
        CHECK (! Setup::keepHistory (f, 3, 0) && count() == 2 + 1);
        CHECK (! Setup::keepHistory (dir.getChildFile ("not-there.json"), 3, 0));
        dir.deleteRecursively();
    }

    // Mapping templates: store, reload, remove.
    {
        juce::TemporaryFile tf (".json");
        MappingTemplates t (tf.getFile());
        CHECK (t.size() == 0);
        juce::PluginDescription d; d.name = "Synth"; d.pluginFormatName = "VST3"; d.fileOrIdentifier = "/x/Synth.vst3"; d.uniqueId = 42;
        MappingDef m1; m1.number = 74; m1.paramId = "cut"; m1.slot = 3; m1.effect = 2; m1.minValue = 0.2f;
        MappingDef m2; m2.source = MappingDef::Source::PitchBend; m2.paramId = "bend";
        t.set (d, { m1, m2 });
        CHECK (t.has (d) && t.size() == 1);
        MappingTemplates t2 (tf.getFile());
        CHECK (t2.has (d));
        auto got = t2.get (d);
        CHECK (got.size() == 2);
        if (got.size() == 2)
        {
            CHECK (got[0].number == 74 && got[0].paramId == "cut" && std::abs (got[0].minValue - 0.2f) < 1e-6f);
            CHECK (got[0].slot == 0 && got[0].effect == -1);      // targets are stripped
            CHECK (got[1].source == MappingDef::Source::PitchBend && got[1].paramId == "bend");
        }
        juce::PluginDescription other = d; other.uniqueId = 43;
        CHECK (! t2.has (other));
        t2.remove (d);
        CHECK (! t2.has (d));
        MappingTemplates t3 (tf.getFile());
        CHECK (! t3.has (d) && t3.size() == 0);
    }

    // --- printable program map -------------------------------------------------------
    {
        Setup pm = Setup::makeDefault();
        pm.inputs[0].name = "Upper"; pm.inputs[0].midiDeviceName = "Keystation"; pm.inputs[0].channel = 1;
        auto& p7 = pm.inputs[0].programs[7];
        p7.name = "Rhodes & Strings";
        SlotDef a; a.plugin.name = "Kontakt 8"; p7.slots.push_back (a);
        SlotDef b; b.plugin.name = "Calf Monosynth"; p7.slots.push_back (b);
        auto& p9 = pm.inputs[0].programs[9];
        p9.name = "Organ <loud & proud>";                       // must be HTML-escaped
        SlotDef c; c.plugin.name = "Hammond B-3X"; p9.slots.push_back (c);

        const auto html = ProgramMap::toHtml (pm, "My Rig");
        CHECK (html.startsWith ("<!DOCTYPE html>"));
        CHECK (html.contains ("007") && html.contains ("Rhodes &amp; Strings"));
        CHECK (html.contains ("Kontakt 8 + Calf Monosynth"));
        CHECK (html.contains ("Organ &lt;loud &amp; proud&gt;"));      // escaped, not raw
        CHECK (! html.contains ("Organ <loud"));
        CHECK (html.contains ("Keystation") && html.contains ("channel 1"));
        CHECK (html.contains ("009"));
        CHECK (! html.contains ("<td class=\"n\">001</td>"));        // empty programs are omitted
        CHECK (html.contains ("No sounds yet."));                    // the second, empty input
        std::printf ("     program map: %d bytes\n", html.length());

        // STAGERIG_MAP_FROM=setup.json STAGERIG_MAP_TO=out.html renders a real setup,
        // for eyeballing the printed sheet.
        const auto from = juce::SystemStats::getEnvironmentVariable ("STAGERIG_MAP_FROM", {});
        const auto to   = juce::SystemStats::getEnvironmentVariable ("STAGERIG_MAP_TO", {});
        if (from.isNotEmpty() && to.isNotEmpty())
        {
            Setup real;
            if (Setup::loadFromFile (juce::File (from), real).wasOk())
            {
                juce::File (to).replaceWithText (ProgramMap::toHtml (real, juce::File (from).getFileNameWithoutExtension()));
                std::printf ("     rendered %s -> %s\n", from.toRawUTF8(), to.toRawUTF8());
            }
            else std::printf ("     could not load %s\n", from.toRawUTF8());
        }
    }

    // ---- program groups --------------------------------------------------------
    /* A group is a label, never a container: a program's number is fixed by MIDI
       Program Change, so grouping must not move or renumber anything. */
    {
        Setup g;
        g.inputs.resize (2);
        g.inputs[0].programs[3].name  = "Jimmy";
        g.inputs[0].programs[3].group = "Organs";
        g.inputs[0].programs[7].name  = "Strings 1";
        g.inputs[0].programs[7].group = "Strings";
        g.inputs[0].programs[9].name  = "Ungrouped";
        g.inputs[1].programs[3].name  = "Bass";
        g.inputs[1].programs[3].group = "Basses";

        const auto back = Setup::fromVar (g.toVar());
        CHECK (back.inputs[0].programs[3].group == "Organs");
        CHECK (back.inputs[0].programs[7].group == "Strings");
        CHECK (back.inputs[0].programs[9].group.isEmpty());
        CHECK (back.inputs[1].programs[3].group == "Basses");   // per input, not shared

        // The number is the identity: a group must never shift it.
        CHECK (back.inputs[0].programs[3].name == "Jimmy");
        CHECK (back.inputs[0].programs[7].name == "Strings 1");

        /* A setup saved before groups existed simply has no group key. Programs
           are stored sparsely with an explicit "index", so find the entry by
           that rather than by its position in the array. */
        auto older = g.toVar();
        if (auto* root = older.getDynamicObject())
            if (auto* ins = root->getProperty ("inputs").getArray())
                if (auto* in0 = (*ins)[0].getDynamicObject())
                    if (auto* progs = in0->getProperty ("programs").getArray())
                        for (auto& entry : *progs)
                            if (auto* po = entry.getDynamicObject())
                                if ((int) po->getProperty ("index") == 3)
                                    po->removeProperty ("group");
        CHECK (Setup::fromVar (older).inputs[0].programs[3].group.isEmpty());
        CHECK (Setup::fromVar (older).inputs[0].programs[3].name == "Jimmy");

        // The printed map groups without losing anything.
        const auto html = ProgramMap::toHtml (g, "Grouped");
        CHECK (html.contains ("Organs") && html.contains ("Strings"));
        CHECK (html.contains ("Jimmy") && html.contains ("Ungrouped"));
        CHECK (html.contains ("Other"));            // the ungrouped run is labelled
    }

    // ---- songs and sets -------------------------------------------------
    /* A song names one program per input plus a tempo; a set orders songs.
       What matters on disk is that a setup made before any of this existed
       still loads, and that deleting a song cannot leave a set pointing at
       the wrong one. */
    {
        Setup s;
        s.inputs.resize (2);
        s.inputs[0].name = "Upper";
        s.inputs[1].name = "Lower";

        SongDef a; a.name = "Oye Como Va"; a.programs = { 4, 1 }; a.tempoBpm = 116.0; a.notes = "Am";
        SongDef b; b.name = "Green Onions"; b.programs = { 2, -1 };       // Lower left alone
        SongDef c; c.name = "Encore";       c.programs = { 0, 0 };
        s.songs = { a, b, c };

        SetDef first; first.name = "First set"; first.songs = { 0, 1, 2 };
        SetDef enc;   enc.name   = "Encores";   enc.songs = { 2, 0 };      // a song may repeat
        s.sets = { first, enc };
        s.currentSet = 0; s.currentSongInSet = 1;
        s.nextSongCC = 80; s.prevSongCC = 81;

        const auto back = Setup::fromVar (s.toVar());
        CHECK (back.songs.size() == 3 && back.sets.size() == 2);
        CHECK (back.songs[0].name == "Oye Como Va");
        CHECK (back.songs[0].programFor (0) == 4 && back.songs[0].programFor (1) == 1);
        CHECK (std::abs (back.songs[0].tempoBpm - 116.0) < 0.001);
        CHECK (back.songs[0].notes == "Am");
        CHECK (back.songs[1].programFor (1) == -1);          // "leave that keyboard alone"
        CHECK (std::abs (back.songs[1].tempoBpm) < 0.001);   // no tempo of its own
        CHECK (back.sets[0].songs.size() == 3 && back.sets[1].songs == std::vector<int> ({ 2, 0 }));
        CHECK (back.currentSet == 0 && back.currentSongInSet == 1);
        CHECK (back.nextSongCC == 80 && back.prevSongCC == 81);

        // An input the song never knew about reads as "leave it alone".
        CHECK (back.songs[0].programFor (5) == -1);
        CHECK (back.songs[0].programFor (-1) == -1);

        /* A setup from before songs existed has no songs/sets keys at all, and
           must load as an ordinary setup rather than anything surprising. */
        Setup plain;
        plain.inputs.resize (1);
        auto older = plain.toVar();
        CHECK (older.getDynamicObject()->getProperty ("songs").isVoid());
        CHECK (older.getDynamicObject()->getProperty ("sets").isVoid());
        const auto loadedPlain = Setup::fromVar (older);
        CHECK (loadedPlain.songs.empty() && loadedPlain.sets.empty());
        CHECK (loadedPlain.currentSet == -1 && loadedPlain.currentSongInSet == -1);

        /* A hand-edited file pointing a set at a song that is not there must
           not survive into a gig. */
        auto broken = s.toVar();
        if (auto* root = broken.getDynamicObject())
        {
            if (auto* setsArr = root->getProperty ("sets").getArray())
                if (auto* s0 = (*setsArr)[0].getDynamicObject())
                    s0->setProperty ("songs", juce::Array<juce::var> { juce::var (0), juce::var (99), juce::var (-3) });
            root->setProperty ("currentSet", 7);
        }
        const auto fixed = Setup::fromVar (broken);
        CHECK (fixed.sets[0].songs == std::vector<int> ({ 0 }));   // 99 and -3 dropped
        CHECK (fixed.currentSet == -1 && fixed.currentSongInSet == -1);
    }

    // ---- CLAP identifiers ------------------------------------------------
    /* A CLAP bundle can hold several plugins, so a description has to name the
       plugin as well as the file. Get this wrong and a saved setup reopens the
       wrong plugin out of the bundle, or none. */
    {
        const auto id = perf::ClapPluginFormat::makeIdentifier ("/usr/lib/clap/Surge XT.clap",
                                                                "org.surge-synth-team.surge-xt");
        CHECK (perf::ClapPluginFormat::pathFromIdentifier (id) == "/usr/lib/clap/Surge XT.clap");
        CHECK (perf::ClapPluginFormat::pluginIdFromIdentifier (id) == "org.surge-synth-team.surge-xt");

        // A path with no id is still a usable path, for a bundle holding one plugin.
        const auto bare = perf::ClapPluginFormat::makeIdentifier ("/usr/lib/clap/Thing.clap", {});
        CHECK (bare == "/usr/lib/clap/Thing.clap");
        CHECK (perf::ClapPluginFormat::pathFromIdentifier (bare) == "/usr/lib/clap/Thing.clap");
        CHECK (perf::ClapPluginFormat::pluginIdFromIdentifier (bare).isEmpty());

        // Spaces in a path are ordinary: every FabFilter bundle has one.
        const auto spaced = perf::ClapPluginFormat::makeIdentifier ("/home/x/.clap/FabFilter Pro-Q 4.clap",
                                                                    "com.fabfilter.proq.4");
        CHECK (perf::ClapPluginFormat::pathFromIdentifier (spaced) == "/home/x/.clap/FabFilter Pro-Q 4.clap");
        CHECK (perf::ClapPluginFormat::pluginIdFromIdentifier (spaced) == "com.fabfilter.proq.4");
    }

    // ---- charts on a song -----------------------------------------------
    {
        SongDef a; a.name = "With charts";
        a.charts.push_back ({ "sheet.pdf", "Lead sheet" });
        a.charts.push_back ({ "words.cho", "" });
        a.charts.push_back ({ "riff.gp3", "", 9 });       // a tab the player has said is written in A
        const auto back = SongDef::fromVar (a.toVar());
        CHECK (back.charts.size() == 3);
        CHECK (back.charts[2].writtenIn == 9 && back.charts[0].writtenIn == -1);
        { ChartRef whose { "cello.pdf", "", -1 }; whose.stand = "Cello"; whose.partStands = { "", "Violin 1", "" };       // whose chart it is
          const auto again = ChartRef::fromVar (whose.toVar());
          CHECK (again.stand == "Cello" && again.partStands == juce::StringArray ({ "", "Violin 1" }) && ! a.charts[2].toVar().getDynamicObject()->hasProperty ("stand")
                 && ! a.charts[2].toVar().getDynamicObject()->hasProperty ("partStands")); }
        { ChartRef up { "riff.gp3", "", -1 }; up.moveFrets = true;       // going up, its fret numbers move
          CHECK (ChartRef::fromVar (up.toVar()).moveFrets && ! back.charts[2].moveFrets && ! a.charts[2].toVar().getDynamicObject()->hasProperty ("moveFrets")); }
        CHECK (! a.charts[0].toVar().getDynamicObject()->hasProperty ("writtenIn"));
        CHECK (back.charts[0].file == "sheet.pdf" && back.charts[0].title == "Lead sheet");
        CHECK (back.charts[1].file == "words.cho" && back.charts[1].displayName() == "words.cho");

        // A song without charts writes no key, so older setups stay byte-identical.
        SongDef plain; plain.name = "Plain";
        CHECK (! plain.toVar().getDynamicObject()->hasProperty ("charts"));

        // The folder sits beside the setup, named after it.
        CHECK (chartsFolderFor (juce::File ("/x/MySetup.stagerig.json")).getFullPathName() == "/x/MySetup.stagerig.charts");
        CHECK (chartsFolderFor (juce::File()) == juce::File());
    }

    // ---- controller setups ------------------------------------------------
    {
        ControlMap m;
        m.name = "Alicia's Keys"; m.pluginName = "Kontakt 8"; m.pluginManufacturer = "Native Instruments"; m.author = "Someone";
        ControlPage sound; sound.name = "Sound";
        sound.knobs.push_back ({ "1001", "Reverb", "Room" });
        sound.knobs.push_back ({ {}, "Tone", {} });
        sound.knobs.push_back ({ "1002", "Sustain", "Pedal", true });      // on or off, though the plugin gives a range
        m.pages.push_back (sound);
        m.pages.push_back ({ "Empty", {} });
        m.buttons.push_back ({ "2001", "Sustain Pedal", "Sustain" });     // the instrument's buttons, in their order
        m.buttons.push_back ({ {}, "Lid", {} });
        m.keys.push_back ({ 24, 35, 0xff8a00, "Articulations" });
        m.keys.push_back ({ 108, 100, 0x00b4ff, {} });      // backwards: put right on load

        ControlMap back; juce::String error;
        CHECK (ControlMap::fromVar (juce::JSON::parse (juce::JSON::toString (m.toVar())), back, error));
        CHECK (back.name == m.name && back.pluginName == "Kontakt 8" && back.pluginManufacturer == "Native Instruments" && back.author == "Someone");
        CHECK (back.pages.size() == 2 && back.pages[0].name == "Sound" && back.pages[0].knobs.size() == 3);
        CHECK (back.pages[0].knobs[2].isSwitch && ! back.pages[0].knobs[0].isSwitch && ! back.pages[0].knobs[1].isSwitch);
        CHECK (back.pages[0].knobs[0].paramId == "1001" && back.pages[0].knobs[0].paramName == "Reverb" && back.pages[0].knobs[0].label == "Room");
        CHECK (back.pages[0].knobs[1].paramId.isEmpty() && back.pages[0].knobs[1].paramName == "Tone");
        CHECK (back.buttons.size() == 2 && back.buttons[0].paramId == "2001" && back.buttons[0].label == "Sustain" && back.buttons[1].paramName == "Lid");
        CHECK (back.keys.size() == 2 && back.keys[0].low == 24 && back.keys[0].high == 35 && back.keys[0].colour == 0xff8a00 && back.keys[0].label == "Articulations");
        CHECK (back.keys[1].low == 100 && back.keys[1].high == 108);
        CHECK (ControlMap::colourToText (0x00b4ff) == "#00b4ff" && ControlMap::colourFromText ("#FF8A00", 0) == 0xff8a00 && ControlMap::colourFromText ("red", 7) == 7);

        // Not a setup, a newer one, one without a plugin: refused, with a reason.
        CHECK (! ControlMap::fromVar (juce::JSON::parse ("{\"name\":\"x\"}"), back, error) && error.isNotEmpty());
        CHECK (! ControlMap::fromVar (juce::JSON::parse ("{\"format\":\"stagerig-controller-setup\",\"version\":99,\"plugin\":\"A\"}"), back, error) && error.containsIgnoreCase ("newer"));
        CHECK (! ControlMap::fromVar (juce::JSON::parse ("{\"format\":\"stagerig-controller-setup\",\"version\":1}"), back, error));
        // Nine knobs on a page: the ninth is dropped. No name: the plugin's.
        {
            juce::String nine = "{\"format\":\"stagerig-controller-setup\",\"version\":1,\"plugin\":\"Synth\",\"pages\":[{\"name\":\"P\",\"knobs\":[";
            for (int k = 0; k < 9; ++k) nine << (k ? "," : "") << "{\"param\":\"p" << k << "\"}";
            nine << "]}]}";
            CHECK (ControlMap::fromVar (juce::JSON::parse (nine), back, error) && back.pages[0].knobs.size() == 8 && back.name == "Synth");
        }

        // Which plugin it is for: the name, and the maker when both say.
        juce::PluginDescription k8; k8.name = "Kontakt 8"; k8.manufacturerName = "Native Instruments";
        juce::PluginDescription k8bare; k8bare.name = "kontakt 8";
        juce::PluginDescription other; other.name = "Kontakt 8"; other.manufacturerName = "Someone Else";
        CHECK (m.appliesTo (k8) && m.appliesTo (k8bare) && ! m.appliesTo (other));

        // A chart typed with its chords above the words becomes ChordPro, so it can follow the song's key.
        {
            const juce::String web = "C                C     D\n"
                               "    Let me rock you, rock you\n"
                               " \n"
                               "Dmaj7   E\n"
                               "Dmaj7   E       D  D\n"
                               " \n"
                               "[Verse]\n"
                               "E                     Amaj7\n"
                               "  Baby, baby, when I look at you\n"
                               "           Dmaj7          E    C C\n"
                               "  I get a warm feeling inside\n"
                               "E                     Amaj7\n"
                               "  There's something about the things you do\n"
                               "           Dmaj7          E    C C\n"
                               "  That keeps me satisfied\n"
                               " \n"
                               "[Pre-Chorus]\n"
                               "D                         E\n"
                               "  I wouldn't lie to you, baby\n"
                               "        F#m       G#m      A\n"
                               "  It's mainly a physical thing\n"
                               "        Dmaj7                       E\n"
                               "  This feeling that i got for you, baby\n"
                               "   A        G#m   F#m\n"
                               "  Makes me wanna sing\n"
                               " \n"
                               "[Chorus]\n"
                               "     E Eadd9    E\n"
                               "  I feel for you\n"
                               "             D       Dsus4 D Dsus4 D\n"
                               "  I think I love you\n";
            CHECK (hasChordsOverWords (web) && ! hasChordsOverWords ("A line of words\nAnd another one\n") && ! hasChordsOverWords (""));
            CHECK (guessKeyOfChordsOverWords (web) == "E" && guessKeyOfChordsOverWords ("no chords here") == "");
            CHECK (guessKeyOfChordsOverWords ("Am  F  C  G\nAm  Dm  E\nAm\n") == "Am" && guessKeyOfChordsOverWords ("Bb Eb F\nBb Gm\n") == "Bb");
            const juce::String cho = chordProFromChordsOverWords (web, "I Feel for You", "E");
            CHECK (cho.startsWith ("{title: I Feel for You}\n{key: E}\n\n[C]    Let me rock [C]you, [D]rock you\n\n[Dmaj7]   [E]\n[Dmaj7]   [E]       [D]  [D]\n\n{comment: Verse}\n"));
            CHECK (cho.contains ("[E]  Baby, baby, when I [Amaj7]look at you\n"));
            CHECK (cho.contains ("  I get a [Dmaj7]warm feeling ins[E]ide [C] [C]\n"));
            CHECK (cho.contains ("{comment: Pre-Chorus}\n[D]  I wouldn't lie to you, [E]baby\n"));
            CHECK (cho.contains ("  I [E]fee[Eadd9]l for you [E]\n") && cho.endsWith ("love you [Dsus4] [D] [Dsus4] [D]\n"));
            // A chart in a minor key and a song in its relative major are in the same place: nothing moves
            { const juce::String sept ("{key: F#m}\n[Dmaj7]Do you re[C#m7]mem[Bm7]ber");
              CHECK (chordProKeyRootAs (sept, 0) == 9 && chordProKeyRootAs (sept, 1) == 6 && chordProKeyRootAs (sept, -1) == 6 && chordProKeyRootAs ("{key: C}", 1) == 9);
              CHECK (transposeChordPro (sept, 9, false, 0) == sept);                                                              // the song is in A
              CHECK (transposeChordPro (sept, 0, false, 0) == "{key: Am}\n[Fmaj7]Do you re[Em7]mem[Dm7]ber");                    // tonight in C: up a minor third
              // A chord outside the scale takes the key's usual spelling: G in A is Bb in C, not A#; in D it is C; the raised fourth stays sharp.
              CHECK (transposeChordPro ("{key: A}\n[Gmaj7/A]x [D#dim]y [F]z", 0, false, 0) == "{key: C}\n[Bbmaj7/C]x [F#dim]y [Ab]z");
              CHECK (transposeChordPro ("{key: A}\n[G]x [C]y", 7, false, 0) == "{key: G}\n[F]x [Bb]y");
              CHECK (transposeChordPro ("{key: Cm}\n[Bdim]x [G7]y [Db]z", 9, false) == "{key: Am}\n[G#dim]x [E7]y [Bb]z");     // a minor key's leading tone stays sharp
              CHECK (transposeChordName ("G", 3, false) == "A#" && transposeChordName ("G", 3, false, 0) == "Bb");
              CHECK (transposeChordPro (sept, 6, false, 1) == sept && transposeChordPro ("{key: A}\n[D]x", 6, false, 1) == "{key: A}\n[D]x"); }
            // ...as with a chart made from copied text, whose key is a guess: a verse that never lands on A is taken for F sharp minor
            { const juce::String copied ("[Verse 1]\n         Dmaj7  C#m7  Bm7\nDo you remember\n    C#m7 F#m7             Dmaj7  C#m7  Bm7\nthe 21st night of September?\n"
                                         "C#m7                               F#m7      Dmaj7  C#m7  Bm7\nLove was changing the minds of pretenders\n"
                                         "C#m7       C#7/E#  F#m7   Gmaj7/A\nWhile chasing the clouds away\n");
              const auto made = chordProFromChordsOverWords (copied, "September", guessKeyOfChordsOverWords (copied));
              std::printf ("     the copied verse is guessed to be in %s\n", guessKeyOfChordsOverWords (copied).toRawUTF8());
              CHECK (made.contains ("Dmaj7]") && transposeChordPro (made, 9, false, 0) == made); }
            CHECK (chordProKeyRoot (cho) == 4 && transposeChordPro (cho, 7, false).contains ("[G]  Baby, baby, when I [Cmaj7]look at you\n"));
            // Words that begin like chords are still words; a chord already in brackets is not a heading; tabs are eight columns.
            CHECK (! hasChordsOverWords ("A Day in the Life\nAm I the only one\n") && chordProFromChordsOverWords ("[Am]\nG  N.C.  | x2\n", {}, {}) == "[Am]\n[G]  N.C.  | x2\n");
            CHECK (chordProFromChordsOverWords ("\tG\nOne two three\n", {}, {}) == "One two [G]three\n");
        }

        // Note names, as StageRig writes them: middle C is C4.
        CHECK (parseNoteName ("C4") == 60 && parseNoteName ("A0") == 21 && parseNoteName ("A-1") == 9 && parseNoteName ("F#3") == 54 && parseNoteName ("Bb2") == 46);
        CHECK (parseNoteName ("c-1") == 0 && parseNoteName ("G9") == 127 && parseNoteName ("61") == 61);
        CHECK (parseNoteName ("") == -1 && parseNoteName ("H2") == -1 && parseNoteName ("C") == -1 && parseNoteName ("200") == -1 && parseNoteName ("G#9") == -1 && parseNoteName ("C-2") == -1);

        // The library: a folder of files.
        juce::TemporaryFile tmpDir;
        const auto dir = tmpDir.getFile();
        dir.createDirectory();
        {
            ControlMapLibrary lib (dir);
            CHECK (lib.size() == 0 && lib.find (k8, {}) == nullptr);
            CHECK (lib.save (m).wasOk() && lib.size() == 1);
            CHECK (lib.fileFor (m).getFileName() == juce::File::createLegalFileName ("Kontakt 8 - Alicia's Keys") + ".stagerig-controls");
            ControlMap whole = m; whole.name = "Kontakt 8"; whole.keys.clear();
            CHECK (lib.save (whole).wasOk() && lib.size() == 2);
            CHECK (lib.fileFor (whole).getFileName() == "Kontakt 8.stagerig-controls");
            CHECK (lib.forPlugin (k8).size() == 2 && lib.forPlugin (other).empty());
            CHECK (lib.find (k8, "alicia's keys") != nullptr && lib.find (k8, "alicia's keys")->keys.size() == 2);
            CHECK (lib.find (k8, "Nothing like it") == nullptr && lib.find (k8, "-") == nullptr);
            CHECK (lib.find (k8, {}) != nullptr);          // no name: the first there is

            // Saved again: replaced, not doubled.
            ControlMap changed = m; changed.author = "Me";
            CHECK (lib.save (changed).wasOk() && lib.size() == 2 && lib.find (k8, "Alicia's Keys")->author == "Me");

            // A file that is not a setup sits in the folder unread.
            dir.getChildFile ("junk.stagerig-controls").replaceWithText ("not json");
            lib.reload();
            CHECK (lib.size() == 2);

            // Import: a copy into the folder; the same setup imported again replaces it.
            ControlMap shared; shared.name = "Lead"; shared.pluginName = "Vital";
            const auto sharedFile = dir.getSiblingFile ("from-a-friend.stagerig-controls");
            CHECK (shared.saveToFile (sharedFile).wasOk());
            ControlMap got;
            CHECK (lib.importFile (sharedFile, &got).wasOk() && got.name == "Lead" && lib.size() == 3);
            CHECK (lib.importFile (sharedFile).wasOk() && lib.size() == 3);
            CHECK (lib.importFile (dir.getChildFile ("junk.stagerig-controls")).failed());
            CHECK (lib.importFile (dir.getChildFile ("missing.stagerig-controls")).failed());
            sharedFile.deleteFile();

            CHECK (lib.remove (changed).wasOk() && lib.size() == 2 && lib.find (k8, "Alicia's Keys") == nullptr);
            CHECK (lib.remove (changed).failed());

            // Another library on the same folder sees what this one saved.
            ControlMapLibrary again (dir);
            CHECK (again.size() == 2);
        }
        dir.deleteRecursively();
    }

    // ---- A maker's sounds, in the groups Sounds... shows ----------------------
    {
        auto sound = [] (const juce::String& name, const juce::String& product, juce::StringArray banks, const juce::String& kind)
        {
            NksSound n; n.name = name; n.product = product; n.banks = banks; n.kind = kind; return n;
        };
        // One library, no banks, few sounds: no groups at all.
        std::vector<NksSound> few { sound ("B", "Synth", {}, "Bass"), sound ("A", "Synth", {}, "Pad") };
        auto g = nksGroupsFor (few);
        CHECK (g.size() == 2 && g[0].isEmpty() && g[1].isEmpty() && few[0].name == "A");
        // Too many to read through: by kind, the kinds in order.
        std::vector<NksSound> many;
        for (int i = 0; i < 90; ++i) many.push_back (sound ("S" + juce::String (i), "Synth", {}, i % 2 == 0 ? "Pad" : "Bass"));
        g = nksGroupsFor (many);
        CHECK (g.size() == 90 && g.front() == juce::StringArray { "Bass" } && g.back() == juce::StringArray { "Pad" } && many.front().name == "S1");
        // Several libraries on one plugin: the library first, then its banks.
        std::vector<NksSound> libs { sound ("Tine", "Mark I", { "Factory", "Clean" }, "Piano / Keys"), sound ("Grand", "Grandeur", {}, "Piano / Keys") };
        g = nksGroupsFor (libs);
        CHECK (g.size() == 2 && g[0] == juce::StringArray { "Grandeur" } && g[1] == juce::StringArray ({ "Mark I", "Factory", "Clean" }) && libs[0].name == "Grand");
    }

    // ---- NKS presets: a maker's knob pages -----------------------------------
    {
        // A little MessagePack, enough to write what an .nksf holds.
        using Bytes = std::vector<juce::uint8>;
        auto str = [] (const juce::String& t) { Bytes b; const auto u = t.toStdString(); b.push_back ((juce::uint8) (0xa0 | u.size())); b.insert (b.end(), u.begin(), u.end()); return b; };
        auto num = [] (juce::int64 v) { Bytes b; if (v >= 0 && v < 128) b.push_back ((juce::uint8) v); else { b.push_back (0xce); for (int i = 3; i >= 0; --i) b.push_back ((juce::uint8) (v >> (8 * i))); } return b; };
        auto map = [] (std::vector<std::pair<juce::String, Bytes>> kv)
        {
            Bytes b { (juce::uint8) (0x80 | kv.size()) };
            for (auto& [k, v] : kv) { const auto u = k.toStdString(); b.push_back ((juce::uint8) (0xa0 | u.size())); b.insert (b.end(), u.begin(), u.end()); b.insert (b.end(), v.begin(), v.end()); }
            return b;
        };
        auto arr = [] (std::vector<Bytes> items) { Bytes b { (juce::uint8) (0x90 | items.size()) }; for (auto& i : items) b.insert (b.end(), i.begin(), i.end()); return b; };
        auto knob = [&] (const juce::String& section, juce::int64 id, const juce::String& name)
        {
            std::vector<std::pair<juce::String, Bytes>> kv { { "id", num (id) }, { "name", str (name) } };
            if (section.isNotEmpty()) kv.push_back ({ "section", str (section) });
            return map (kv);
        };
        auto riff = [] (std::vector<std::pair<const char*, Bytes>> chunks)
        {
            Bytes body { 'N', 'I', 'K', 'S' };
            for (auto& [id, data] : chunks)
            {
                Bytes c { 1, 0, 0, 0 };
                c.insert (c.end(), data.begin(), data.end());
                body.insert (body.end(), id, id + 4);
                for (int i = 0; i < 4; ++i) body.push_back ((juce::uint8) (c.size() >> (8 * i)));
                body.insert (body.end(), c.begin(), c.end());
                if (c.size() & 1) body.push_back (0);
            }
            Bytes f { 'R', 'I', 'F', 'F' };
            for (int i = 0; i < 4; ++i) f.push_back ((juce::uint8) (body.size() >> (8 * i)));
            f.insert (f.end(), body.begin(), body.end());
            return f;
        };

        // Super 8's kind: VST2 numbers, short names, the section on the first knob of a run.
        const auto synthFile = riff ({
            { "NISI", map ({ { "name", str ("Sling Cave") }, { "vendor", str ("Native Instruments") }, { "bankchain", arr ({ str ("Super 8 R2") }) } }) },
            { "NICA", map ({ { "ni8", arr ({ arr ({ knob ("Filter", 2, "Cutoff"), knob ({}, 3, "Reso"), knob ("Filter Env", 4, "Attack"), knob ("Amp Env", 5, "Attack"),
                                                    map ({ { "name", str ("Unassigned") } }) }) }) } }) },
            { "PLID", map ({ { "VST.magic", num (1313428280) } }) } });
        NksPreset synth;
        CHECK (NksPreset::parse (synthFile.data(), synthFile.size(), synth).wasOk());
        CHECK (synth.name == "Sling Cave" && synth.vendor == "Native Instruments" && synth.product == "Super 8 R2" && ! synth.vst3Ids);
        CHECK (synth.pages.size() == 1 && synth.pages[0].name == "Filter, Filter Env, Amp Env" && synth.pages[0].knobs.size() == 5);
        CHECK (synth.pages[0].knobs[1].paramId == "3" && synth.pages[0].knobs[1].label == "Reso" && synth.pages[0].knobs[1].paramName == "Filter");   // the section goes on
        CHECK (synth.pages[0].knobs[4].isEmpty());                                                                                                   // unassigned
        CHECK (NksPreset::parse ("RIFF\0\0\0\0WAVE", 12, synth).failed());

        juce::PluginDescription super8; super8.name = "Super 8"; super8.manufacturerName = "Native Instruments GmbH"; super8.pluginFormatName = "VST3";
        juce::PluginDescription other8 = super8; other8.manufacturerName = "Someone Else";
        CHECK (synth.matches (super8) == 1 && synth.matches (other8) == 0);

        auto param = [] (int index, juce::String id, juce::String name) { ParamInfo p; p.index = index; p.id = id; p.name = name; return p; };
        // The VST3 version kept the numbers: the parameter at each is the one meant, whatever its name now.
        const ParamInfoList kept { param (0, "100", "Global: Volume"), param (1, "101", "PMod: Env Attack"), param (2, "102", "Filter: Cutoff Frequency"),
                                   param (3, "103", "Filter: Resonance"), param (4, "104", "Filter Env: Attack"), param (5, "105", "Amp Env: Attack") };
        {
            const auto m = controlMapFromNks (synth, super8, kept);
            CHECK (m.pages.size() == 1 && m.pages[0].knobs.size() == 4 && m.pluginName == "Super 8" && m.author == "Native Instruments");
            CHECK (m.pages[0].knobs[0].paramId == "102" && m.pages[0].knobs[0].label == "Cutoff");
            CHECK (m.pages[0].knobs[2].paramId == "104" && m.pages[0].knobs[3].paramId == "105");   // each Attack its own
        }
        // Renumbered: found by section and name instead, and a bare "Attack" never guessed among several.
        const ParamInfoList moved { param (0, "7", "Filter Env: Attack"), param (1, "8", "Cutoff"), param (2, "9", "Resonance"),
                                    param (3, "10", "Amp Env Attack"), param (4, "11", "PMod: Env Attack"), param (5, "12", "Something") };
        {
            const auto m = controlMapFromNks (synth, super8, moved);
            CHECK (m.pages.size() == 1 && m.pages[0].knobs.size() == 4);
            CHECK (m.pages[0].knobs[0].paramId == "8" && m.pages[0].knobs[1].paramId == "9");         // "Reso" is short for Resonance
            CHECK (m.pages[0].knobs[2].paramId == "7" && m.pages[0].knobs[3].paramId == "10");
            NksPreset bare = synth;
            for (auto& k : bare.pages[0].knobs) k.paramName = {};
            const auto b = controlMapFromNks (bare, super8, moved);
            CHECK (b.pages[0].knobs.size() == 2);      // which Attack? neither, rather than a wrong one
        }

        // SWAM's kind: VST3 ids, and the plugin's own name in the file.
        const auto vst3File = riff ({
            { "NISI", map ({ { "name", str ("Jazz") }, { "vendor", str ("Audio Modeling") }, { "bankchain", arr ({ str ("SWAM Violin 3") }) } }) },
            { "NICA", map ({ { "ni8", arr ({ arr ({ knob ("Expressivity", 352031384, "Expression"), knob ({}, 1044572362, "Vibrato") }) }) } }) },
            { "PLID", map ({ { "VST3.uid", arr ({ num (1448301651), num (1986802547) }) }, { "pluginName", str ("SWAM Violin 3") }, { "pluginVendor", str ("Audio Modeling") } }) } });
        NksPreset violin;
        CHECK (NksPreset::parse (vst3File.data(), vst3File.size(), violin).wasOk() && violin.vst3Ids && violin.pluginName == "SWAM Violin 3");
        juce::PluginDescription swam; swam.name = "SWAM Violin 3"; swam.manufacturerName = "Audio Modeling"; swam.pluginFormatName = "VST3";
        juce::PluginDescription viola = swam; viola.name = "SWAM Viola 3";
        CHECK (violin.matches (swam) == 3 && violin.matches (viola) == 0);
        {
            const ParamInfoList ps { param (0, "1044572362", "Vibrato Depth"), param (1, "352031384", "Expression"), param (2, "5", "Vibrato") };
            const auto m = controlMapFromNks (violin, swam, ps);
            CHECK (m.pages.size() == 1 && m.pages[0].knobs[0].paramId == "352031384" && m.pages[0].knobs[0].label.isEmpty());   // same name: no label
            CHECK (m.pages[0].knobs[1].paramId == "1044572362" && m.pages[0].knobs[1].label == "Vibrato");                       // by id, not the name
        }

        // The search: the presets of each folder, the pages most of them share, found by plugin.
        juce::TemporaryFile tmpNks;
        const auto root = tmpNks.getFile();
        CHECK (root.getChildFile ("Super 8 R2/Presets").createDirectory() && root.getChildFile ("SWAM Violin 3").createDirectory());
        auto write = [] (const juce::File& f, const Bytes& b) { return f.replaceWithData (b.data(), b.size()); };
        CHECK (write (root.getChildFile ("Super 8 R2/Presets/A.nksf"), synthFile) && write (root.getChildFile ("Super 8 R2/Presets/B.nksf"), synthFile));
        const auto odd = riff ({ { "NISI", map ({ { "name", str ("Odd") }, { "vendor", str ("Native Instruments") }, { "bankchain", arr ({ str ("Super 8 R2") }) } }) },
                                 { "NICA", map ({ { "ni8", arr ({ arr ({ knob ("Other", 9, "Thing") }) }) } }) } });
        CHECK (write (root.getChildFile ("Super 8 R2/Presets/C.nksf"), odd));
        CHECK (write (root.getChildFile ("SWAM Violin 3/Jazz.nksf"), vst3File) && write (root.getChildFile ("SWAM Violin 3/notes.txt"), str ("x")));
        {
            ControlMapLibrary lib (root.getChildFile ("setups"));
            CHECK (lib.findNks (super8) == nullptr && lib.getNksGeneration() == 0);
            lib.startNksSearch ({ root });
            CHECK (lib.waitForNks (10000) && lib.getNksGeneration() == 1);
            const auto* s8 = lib.findNks (super8);
            CHECK (s8 != nullptr && s8->name == "Sling Cave" && s8->pages[0].knobs.size() == 5);      // two of three agree
            CHECK (lib.findNks (swam) != nullptr && lib.findNks (swam)->vst3Ids && lib.findNks (viola) == nullptr);
        }
        root.deleteRecursively();
    }

    // ---- other languages ------------------------------------------------------
    {
        // English: as written, places filled, one or many.
        perf::i18n::use ("en", {});
        CHECK (tr ("Sound {from} is now {to}", { { "from", "005" }, { "to", "030" } }) == "Sound 005 is now 030");
        CHECK (trn (1, "{n} instrument", "{n} instruments") == "1 instrument" && trn (3, "{n} instrument", "{n} instruments") == "3 instruments");
        // A language from its file; a line it lacks stays English; its own word order.
        perf::i18n::use ("fr", "language: French\n\"Save\" = \"Enregistrer\"\n\"Sound {from} is now {to}\" = \"Le son {from} devient le {to}\"\n");
        CHECK (perf::i18n::current() == "fr" && tr ("Save") == "Enregistrer" && tr ("Open...") == "Open...");
        CHECK (tr ("Sound {from} is now {to}", { { "from", "005" }, { "to", "030" } }) == "Le son 005 devient le 030");
        CHECK (perf::i18n::forTablet()["strings"]["Save"].toString() == "Enregistrer");
        // The test language: longer, accented, its places still filled in.
        perf::i18n::use (perf::i18n::testLanguage, {});
        const auto t = tr ("Sound {from} is now {to}", { { "from", "005" }, { "to", "030" } });
        CHECK (t.startsWith ("[") && t.contains ("005") && t.contains ("030") && t.length() > 24 && ! t.contains ("Sound"));
        CHECK ((bool) perf::i18n::forTablet()["pseudo"]);
        // An unknown setting is English or the computer's own language; a known one is itself.
        CHECK (perf::i18n::resolve ("de") == "de" && perf::i18n::resolve (perf::i18n::testLanguage) == perf::i18n::testLanguage);
        CHECK (perf::i18n::resolve ("tlh") == "en" || perf::i18n::resolve ("tlh") == "fr" || perf::i18n::resolve ("tlh") == "de");
        perf::i18n::use ("en", {});
    }

    // ---- a knob taking over a value that is somewhere else -----------------
    {
        using perf::Takeover; using perf::TakeoverMode;
        const float tol = perf::takeoverTolerance (0);
        // Pickup: the value at 0.5, the knob coming up from below. Nothing until it gets there.
        Takeover t;
        CHECK (t.move (0.1f, 0.5f, tol, TakeoverMode::pickup, 0) < 0.0f && t.waiting());
        CHECK (t.move (0.3f, 0.5f, tol, TakeoverMode::pickup, 10) < 0.0f);
        CHECK (std::abs (t.move (0.6f, 0.5f, tol, TakeoverMode::pickup, 20) - 0.6f) < 1e-6f && ! t.waiting());     // passed it: has it
        CHECK (std::abs (t.move (0.2f, 0.6f, tol, TakeoverMode::pickup, 30) - 0.2f) < 1e-6f);                    // the value lags its own move: still has it
        // The value moved by something else, a moment after the knob's last move: the knob waits again.
        CHECK (t.move (0.25f, 0.9f, tol, TakeoverMode::pickup, 2000) < 0.0f && t.waiting());
        // Right on it counts, from the first move.
        Takeover on;
        CHECK (std::abs (on.move (0.505f, 0.5f, tol, TakeoverMode::pickup, 0) - 0.505f) < 1e-6f);
        // Scale: the knob at 0.5, the value at 1; turned down to 0.25, the value comes half the way to 0.
        Takeover s;
        CHECK (s.move (0.5f, 1.0f, tol, TakeoverMode::scale, 0) < 0.0f);           // where the knob is, first
        CHECK (std::abs (s.move (0.25f, 1.0f, tol, TakeoverMode::scale, 10) - 0.5f) < 1e-5f);
        CHECK (std::abs (s.move (0.0f, 0.5f, tol, TakeoverMode::scale, 20) - 0.0f) < 1e-5f && ! s.waiting());   // they meet at the end
        // Jump: always where the knob is.
        Takeover j;
        CHECK (std::abs (j.move (0.1f, 0.9f, tol, TakeoverMode::jump, 0) - 0.1f) < 1e-6f);
        // A stepped value (5 steps) is taken within half a step.
        CHECK (std::abs (perf::takeoverTolerance (5) - 0.125f) < 1e-6f && std::abs (perf::takeoverTolerance (0) - 1.5f / 127.0f) < 1e-6f);
        CHECK (perf::takeoverModeOf (7) == TakeoverMode::pickup && perf::takeoverModeOf (1) == TakeoverMode::scale);
    }

    // ---- an instrument's setup, an input's knobs and buttons --------------
    {
        SlotDef sd; sd.plugin.name = "Kontakt 8"; sd.controlMap = "Alicia's Keys";
        CHECK (SlotDef::fromVar (sd.toVar()).controlMap == "Alicia's Keys");
        SlotDef plain; plain.plugin.name = "x";
        CHECK (! plain.toVar().getDynamicObject()->hasProperty ("controlMap"));

        InputDef in; in.name = "Upper";
        CHECK (in.controls.isEmpty() && ! in.toVar().getDynamicObject()->hasProperty ("controls"));
        in.controls.knobCC = { 21, 22, 23, 24, 0, 0, 0, 28 };
        in.controls.knobsRelative = true;
        in.controls.buttons[SurfaceControls::programUp] = "cc:104";
        in.controls.buttons[SurfaceControls::pageDown] = "kk:b12";
        const auto back = InputDef::fromVar (juce::JSON::parse (juce::JSON::toString (in.toVar())));
        CHECK (back.controls.knobCC == in.controls.knobCC && back.controls.knobsRelative);
        CHECK (back.controls.buttons[SurfaceControls::programUp] == "cc:104" && back.controls.buttons[SurfaceControls::pageDown] == "kk:b12");
        CHECK (back.controls.buttons[SurfaceControls::programDown].isEmpty() && ! back.controls.isEmpty());
        CHECK (SurfaceControls::ccOf ("cc:104") == 104 && SurfaceControls::ccOf ("kk:b12") == 0 && SurfaceControls::ccOf ({}) == 0);

        // Hidden on stage: saved only when hidden.
        CHECK (! back.hiddenOnStage && ! in.toVar().getDynamicObject()->hasProperty ("hiddenOnStage"));
        {
            InputDef h; h.name = "Lehle"; h.hiddenOnStage = true;
            CHECK (InputDef::fromVar (juce::JSON::parse (juce::JSON::toString (h.toVar()))).hiddenOnStage);
        }

        // How its knobs take a value over: the rig's unless it says; saved only when it says.
        CHECK (back.controls.takeover == -1);
        {
            InputDef t; t.name = "T"; t.controls.takeover = 1;
            CHECK (! t.controls.isEmpty());
            CHECK (InputDef::fromVar (juce::JSON::parse (juce::JSON::toString (t.toVar()))).controls.takeover == 1);
            Setup s;
            CHECK (s.knobTakeover == 0 && ! s.toVar().getDynamicObject()->hasProperty ("knobTakeover"));
            s.knobTakeover = 2;
            CHECK (Setup::fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar()))).knobTakeover == 2);
        }

        // What each knob is heard on: taught ones as taught; untaught ones nothing, or on a keyboard told
        // what to send, the first spare from 102 + k that no knob already has -- one answer for everyone.
        SurfaceControls sc;
        CHECK (sc.heardCC (false) == (std::array<int, 8> { 0, 0, 0, 0, 0, 0, 0, 0 }));
        CHECK (sc.heardCC (true)  == (std::array<int, 8> { 102, 103, 104, 105, 106, 107, 108, 109 }));
        sc.knobCC = { 21, 104, 0, 0, 0, 0, 0, 0 };
        CHECK (sc.heardCC (false) == (std::array<int, 8> { 21, 104, 0, 0, 0, 0, 0, 0 }));
        CHECK (sc.heardCC (true)  == (std::array<int, 8> { 21, 104, 105, 106, 107, 108, 109, 110 }));   // knob 3's spare was taken
    }

    // The tuner: low strings to high notes, the cents right, a chord or silence no answer.
    {
        auto tone = [] (double hz, double sr, int n, float amp = 0.3f)
        {
            std::vector<float> v ((size_t) n);
            for (int i = 0; i < n; ++i)   // a plucked string's overtones, not a bare sine
                v[(size_t) i] = amp * (float) (std::sin (juce::MathConstants<double>::twoPi * hz * i / sr)
                                               + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 2 * hz * i / sr)
                                               + 0.25 * std::sin (juce::MathConstants<double>::twoPi * 3 * hz * i / sr));
            return v;
        };
        struct Case { double hz; const char* name; float cents; };
        for (auto c : { Case { 30.87, "B0", 0.0f }, Case { 41.20, "E1", 0.0f }, Case { 82.41, "E2", 0.0f },
                        Case { 110.0 * std::pow (2.0, 10.0 / 1200.0), "A2", 10.0f }, Case { 329.63, "E4", 0.0f },
                        Case { 440.0 * std::pow (2.0, -20.0 / 1200.0), "A4", -20.0f }, Case { 1046.5, "C6", 0.0f } })
            for (double sr : { 44100.0, 48000.0, 96000.0 })
            {
                const int n = sr > 50000.0 ? 8192 : 4096;
                const auto v = tone (c.hz, sr, n);
                const auto r = perf::Tuner::detect (v.data(), n, sr);
                const bool ok = r.name() == c.name && std::abs (r.cents - c.cents) < 1.5f;
                if (! ok) std::printf ("     tuner: %.2f Hz at %.0f: got %s %+.1f (%.2f Hz), want %s %+.1f\n", c.hz, sr, r.name().toRawUTF8(), r.cents, r.hz, c.name, c.cents);
                CHECK (ok);
            }
        std::vector<float> quiet (4096, 0.0f);
        CHECK (perf::Tuner::detect (quiet.data(), 4096, 48000.0).midiNote < 0);
        juce::Random rnd (7);
        std::vector<float> noise (4096);
        for (auto& x : noise) x = rnd.nextFloat() * 0.6f - 0.3f;
        CHECK (perf::Tuner::detect (noise.data(), 4096, 48000.0).midiNote < 0);
    }

    // --- a CLAP plugin's transport: the tempo, the beat, the bar, in CLAP's fixed point ---
    {
        juce::AudioPlayHead::PositionInfo pos;
        pos.setBpm (90.0); pos.setPpqPosition (7.5); pos.setTimeInSeconds (5.0);
        pos.setTimeSignature (juce::AudioPlayHead::TimeSignature { 3, 4 });
        pos.setIsPlaying (true);
        clap_event_transport_t t {};
        perf::fillClapTransport (pos, t);
        CHECK (t.header.type == CLAP_EVENT_TRANSPORT && t.header.size == sizeof (t) && t.header.space_id == CLAP_CORE_EVENT_SPACE_ID);
        CHECK (t.flags == (CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE
                           | CLAP_TRANSPORT_HAS_TIME_SIGNATURE | CLAP_TRANSPORT_IS_PLAYING));
        CHECK (t.tempo == 90.0 && t.tsig_num == 3 && t.tsig_denom == 4);
        CHECK (t.song_pos_beats == (clap_beattime) (7.5 * CLAP_BEATTIME_FACTOR));
        CHECK (t.song_pos_seconds == (clap_sectime) (5.0 * CLAP_SECTIME_FACTOR));
        CHECK (t.bar_number == 2 && t.bar_start == (clap_beattime) (6.0 * CLAP_BEATTIME_FACTOR));      // 3/4: bars start at 0, 3, 6
        // Nothing known: nothing claimed.
        perf::fillClapTransport (juce::AudioPlayHead::PositionInfo(), t);
        CHECK (t.flags == 0);

        // A real CLAP plugin, when one is installed: each block asks the play head, and the plugin takes what it is given.
        struct Head : juce::AudioPlayHead
        {
            juce::Optional<PositionInfo> getPosition() const override { ++asked; PositionInfo p; p.setBpm (90.0); p.setPpqPosition (1.0); p.setIsPlaying (true); return p; }
            mutable int asked = 0;
        } head;
        const juce::File plate ("/usr/lib/clap/DragonflyPlateReverb.clap");
        if (plate.exists())
        {
            juce::ScopedJuceInitialiser_GUI gui;
            perf::ClapPluginFormat clapFmt;
            juce::OwnedArray<juce::PluginDescription> found;
            clapFmt.findAllTypesForFile (found, plate.getFullPathName());
            CHECK (found.size() > 0);
            juce::String err;
            auto inst = found.size() > 0 ? clapFmt.createInstanceFromDescription (*found[0], 48000.0, 256, err) : nullptr;
            CHECK (inst != nullptr);
            if (inst != nullptr)
            {
                inst->setPlayHead (&head);
                inst->prepareToPlay (48000.0, 256);
                juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi;
                for (int k = 0; k < 8; ++k) { buf.clear(); inst->processBlock (buf, midi); }
                CHECK (head.asked == 8);
                std::printf ("     a CLAP plugin (%s): asked the play head %d times in 8 blocks\n", found[0]->name.toRawUTF8(), head.asked);
                inst->releaseResources();
            }
        }
        else std::printf ("     no Dragonfly Plate CLAP here; the live transport check skipped\n");
    }

    // --- a plugin put on a send is set all wet: which parameters, by their names ---
    {
        using perf::WetMove; using perf::wetMoveFor;
        CHECK (wetMoveFor ("Dry Level") == WetMove::toZero && wetMoveFor ("Dry") == WetMove::toZero && wetMoveFor ("dry_amount") == WetMove::toZero);
        { using perf::isWetLevel; CHECK (isWetLevel ("Wet Level") && isWetLevel ("Wet") && isWetLevel ("Wet gain") && ! isWetLevel ("Dry/Wet") && ! isWetLevel ("Wet Low Cut") && ! isWetLevel ("Late Level")); }
        CHECK (wetMoveFor ("Dry gain") == WetMove::toZero && wetMoveFor ("Dry Signal Level") == WetMove::toZero && wetMoveFor ("Dry Amount") == WetMove::toZero);   // LSP, Calf
        CHECK (wetMoveFor ("WET_DRY") == WetMove::toFull && wetMoveFor ("Dry gain Left") == WetMove::leave && wetMoveFor ("Mixer input 4") == WetMove::leave);   // Guitarix; a mixer's own
        CHECK (wetMoveFor ("Dry/Wet") == WetMove::toFull && wetMoveFor ("Mix") == WetMove::toFull && wetMoveFor ("Dry Wet Mix") == WetMove::toFull);
        CHECK (wetMoveFor ("Wet Level") == WetMove::leave && wetMoveFor ("Dry Low Cut") == WetMove::leave && wetMoveFor ("Decay") == WetMove::leave
                 && wetMoveFor ("Mix Mode") == WetMove::leave && wetMoveFor ("Hydrate") == WetMove::leave && wetMoveFor ("Early Level") == WetMove::leave);
    }

    // --- following a MIDI clock: the tempo off the ticks, steady though each tick is rough ---
    {
        perf::ClockFollower f;
        juce::Random jitter (3);
        double t = 10.0, bpm = 0.0;
        auto run = [&] (double tempo, int ticks, double roughMs)
        {
            for (int i = 0; i < ticks; ++i)
            {
                t += 60.0 / (24.0 * tempo);
                bpm = f.tick (t + (jitter.nextDouble() * 2.0 - 1.0) * roughMs * 0.001);
            }
        };
        run (120.0, 12, 0.0);
        CHECK (bpm == 0.0);                                   // under half a beat: too soon to say
        run (120.0, 1, 0.0);
        CHECK (std::abs (bpm - 120.0) < 0.01);                // half a beat of an exact clock
        run (120.0, 200, 1.0);
        CHECK (std::abs (bpm - 120.0) < 0.15);                // a millisecond out each way: still 120 to the tenth
        double worst = 0.0;
        for (int i = 0; i < 400; ++i) { run (120.0, 1, 1.0); worst = juce::jmax (worst, std::abs (bpm - 120.0)); }
        std::printf ("     a 120 bpm clock, each tick up to 1 ms out: never read more than %.3f bpm off\n", worst);
        CHECK (worst < 0.15);
        run (90.0, 14, 0.0);                                  // the drummer's box turned down to 90
        CHECK (std::abs (bpm - 90.0) < 0.5);                  // followed inside a beat, not four
        run (90.0, 100, 0.0);
        CHECK (std::abs (bpm - 90.0) < 0.01);
        t += 3.0;                                             // stopped, and started again at 140
        run (140.0, 12, 0.0);
        CHECK (bpm == 0.0);
        run (140.0, 1, 0.0);
        CHECK (std::abs (bpm - 140.0) < 0.01);

        // Saved with the setup.
        Setup s2 = Setup::makeDefault();
        s2.clockIn = { "20-0", "Drum Machine" }; s2.clockInStartStop = true;
        const auto back = Setup::fromVar (s2.toVar());
        CHECK (back.clockIn.identifier == "20-0" && back.clockIn.name == "Drum Machine" && back.clockInStartStop);
        CHECK (Setup::fromVar (Setup::makeDefault().toVar()).clockIn.name.isEmpty());
    }

    /* Whether a plugin's helper is still working on what it was asked: the
       thread that plays is not counted, or a helper whose window had hung
       while its sound went on was waited for three minutes. */
    {
        auto spin = [] (const char* name)
        {
            const auto before = procwork::measure (::getpid());
            std::atomic<bool> stop { false };
            std::thread t ([&] { if (name != nullptr) ::pthread_setname_np (::pthread_self(), name); volatile unsigned long long n = 0; while (! stop.load()) n = n + 1; });
            std::this_thread::sleep_for (std::chrono::milliseconds (1000));
            const auto after = procwork::measure (::getpid());      // measured while it still runs: an ended thread's time is the process's
            stop.store (true);
            t.join();
            // The processor time alone: measuring this very process reads /proc, which counts as its own reading.
            procwork::Work b = before, a = after;
            b.bytesRead = a.bytesRead = 0;
            return procwork::busyBetween (b, a, 1.0);
        };
        CHECK (spin (nullptr));                 // an ordinary thread flat out: working
        CHECK (! spin ("plugin-rt"));           // the playing thread flat out: not a sign of work
    }

    std::printf (failures == 0 ? "ModelTest: all checks passed\n" : "ModelTest: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
