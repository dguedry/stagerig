#include "OscControl.h"
#include "I18n.h"
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace juce;

namespace perf
{

namespace
{
    /** Whether a UDP port is free. JUCE's receiver shares its port with anyone
        else who asks (SO_REUSEADDR), so a second listener -- another program, a
        second StageRig -- would "start" fine and one of them would hear nothing.
        A plain bind without sharing finds out first. */
    bool udpPortFree (int port)
    {
        const int fd = ::socket (AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) return true;
        sockaddr_in a {};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl (INADDR_ANY);
        a.sin_port = htons ((uint16_t) port);
        const bool ok = ::bind (fd, reinterpret_cast<sockaddr*> (&a), sizeof (a)) == 0;
        ::close (fd);
        return ok;
    }

    /** Not handed on to the programs StageRig starts (plugin hosts). */
    void keepToOurselves (DatagramSocket& s)
    {
        const int fd = s.getRawSocketHandle();
        if (fd >= 0) ::fcntl (fd, F_SETFD, ::fcntl (fd, F_GETFD) | FD_CLOEXEC);
    }

    bool isNumber (const OSCArgument& a)  { return a.isInt32() || a.isFloat32(); }
    double numberOf (const OSCArgument& a) { return a.isInt32() ? (double) a.getInt32() : a.isFloat32() ? (double) a.getFloat32() : 0.0; }
    String textOf (const OSCArgument& a)   { return a.isString() ? a.getString() : isNumber (a) ? String (numberOf (a)) : String(); }

    /** 0..127 from either a controller's own number or a fader's 0..1: a float
        no higher than 1 is a fraction (TouchOSC's faders), anything else is MIDI. */
    int midiValueOf (const OSCArgument& a)
    {
        const double v = numberOf (a);
        if (a.isFloat32() && v <= 1.0) return jlimit (0, 127, roundToInt (v * 127.0));
        return jlimit (0, 127, roundToInt (v));
    }
    /** 0..1 from either, the other way round: a value above 1 is taken as MIDI's 0..127. */
    float fractionOf (const OSCArgument& a)
    {
        const double v = numberOf (a);
        return (float) jlimit (0.0, 1.0, v > 1.0 ? v / 127.0 : v);
    }
}

OscControl::OscControl (Engine& e) : engine (e) {}

OscControl::~OscControl() { stop(); }

String OscControl::start (int listenPort, int answerPort, const String& answerHost)
{
    stop();
    if (listenPort < 1 || listenPort > 65535) return tr ("Choose a port from 1 to 65535.");
    const String taken = tr ("Port {port} is taken by another program. Choose another one, and the same in the controller.", { { "port", String (listenPort) } });
    /* A program StageRig is starting at this moment (a plugin's host) has a copy of the port just let go
       until it is under way, some thousandths of a second: worth waiting for before calling it taken. */
    for (int tries = 0; ! udpPortFree (listenPort); ++tries)
    {
        if (tries == 10) return taken;
        Thread::sleep (10);
    }
    listenSocket = std::make_unique<DatagramSocket> (false);
    keepToOurselves (*listenSocket);
    if (! listenSocket->bindToPort (listenPort) || ! receiver.connectToSocket (*listenSocket)) { listenSocket.reset(); return taken; }
    receiver.addListener (this);
    port = listenPort;
    replyPort = jlimit (1, 65535, answerPort);
    replyHost = answerHost.trim();
    running = true;
    last.clear();
    startTimerHz (5);
    return {};
}

void OscControl::stop()
{
    stopTimer();
    if (! running) return;
    receiver.removeListener (this);
    receiver.disconnect();
    sender.disconnect();
    listenSocket.reset();
    sendSocket.reset();
    senderReady = false;
    running = false;
}

int OscControl::inputFrom (const OSCArgument& a) const
{
    const auto& inputs = engine.getSetup().inputs;
    if (a.isString())
    {
        for (int i = 0; i < (int) inputs.size(); ++i)
            if (inputs[(size_t) i].name.equalsIgnoreCase (a.getString().trim())) return i;
        return -1;
    }
    const int n = roundToInt (numberOf (a)) - 1;
    return n >= 0 && n < (int) inputs.size() ? n : -1;
}

void OscControl::oscMessageReceived (const OSCMessage& m)
{
    handle (m);
}

void OscControl::oscBundleReceived (const OSCBundle& b)
{
    bundle (b);
}

void OscControl::bundle (const OSCBundle& b)
{
    for (const auto& e : b)
    {
        if (e.isMessage())     handle (e.getMessage());
        else if (e.isBundle()) bundle (e.getBundle());
    }
}

bool OscControl::handle (const OSCMessage& m)
{
    String address = m.getAddressPattern().toString().toLowerCase();
    while (address.endsWithChar ('/') && address.length() > 1) address = address.dropLastCharacters (1);
    if (! address.startsWith ("/stagerig/")) return false;
    const String what = address.substring (10);

    const int argc = m.size();
    auto arg = [&] (int i) -> const OSCArgument* { return i < argc ? &m[i] : nullptr; };
    /* A button sends 1 when pressed and 0 when let go: an order with no value
       of its own acts on the press only, and on a message that has no value at all. */
    const bool pressed = argc == 0 || ! isNumber (m[0]) || numberOf (m[0]) >= 0.5;

    const auto& setup = engine.getSetup();
    const int song = engine.currentSongIndex();
    const bool byHand = song >= 0 && engine.songHasScenes (song);

    if (what == "refresh") { if (pressed) sendAll(); return true; }
    if (what == "panic")   { if (pressed) { engine.panic(); engine.stopTrack(); } return true; }
    if (what == "play")    { if (pressed) engine.startTrack(); return true; }
    if (what == "stop")    { if (pressed) engine.stopTrack(); return true; }
    if (what == "playstop"){ if (pressed) engine.toggleTrack(); return true; }
    if (what == "tap")     { if (pressed) engine.tapTempo(); return true; }
    if (what == "song/next")     { if (pressed) engine.nextSong(); return true; }
    if (what == "song/previous") { if (pressed) engine.previousSong(); return true; }

    if (what == "tempo")
    {
        if (auto* a = arg (0); a != nullptr && isNumber (*a)) engine.setTempoBpm (jlimit (20.0, 400.0, numberOf (*a)));
        return true;
    }
    if (what == "transpose")
    {
        if (auto* a = arg (0); a != nullptr && isNumber (*a)) engine.setTranspose (jlimit (-24, 24, roundToInt (numberOf (*a))));
        return true;
    }

    if (what == "song")
    {
        const auto* a = arg (0);
        if (a == nullptr) return true;
        if (a->isString())
        {
            for (int i = 0; i < (int) setup.songs.size(); ++i)
                if (setup.songs[(size_t) i].name.equalsIgnoreCase (a->getString().trim())) { engine.selectSong (i); break; }
        }
        else if (const int n = roundToInt (numberOf (*a)) - 1; n >= 0 && n < (int) setup.songs.size())
            engine.selectSong (n);
        return true;
    }
    if (what == "set")
    {
        const auto* a = arg (0);
        if (a == nullptr) return true;
        if (a->isString())
        {
            for (int i = 0; i < (int) setup.sets.size(); ++i)
                if (setup.sets[(size_t) i].name.equalsIgnoreCase (a->getString().trim())) { engine.selectSet (i); break; }
        }
        else if (const int n = roundToInt (numberOf (*a)) - 1; n >= 0 && n < (int) setup.sets.size())
            engine.selectSet (n);
        return true;
    }
    if (what == "set/song")
    {
        if (const auto* a = arg (0); a != nullptr && isNumber (*a))
            if (const int n = roundToInt (numberOf (*a)) - 1; n >= 0)
                engine.selectSongInSet (n);
        return true;
    }

    if (what == "part" || what == "part/next" || what == "part/previous")
    {
        if (song < 0) return true;
        const int count = byHand ? engine.getSceneCount() : engine.getTrackSectionCount();
        int target = -1;
        if (what == "part")
        {
            const auto* a = arg (0);
            if (a == nullptr) return true;
            if (a->isString())
            {
                const auto name = a->getString().trim();
                for (int i = 0; i < count && target < 0; ++i)
                {
                    const auto here = byHand ? (i < (int) setup.songs[(size_t) song].markers.size() ? setup.songs[(size_t) song].markers[(size_t) i].name : String())
                                             : engine.getTrackSectionName (i);
                    if (here.equalsIgnoreCase (name)) target = i;
                }
            }
            else target = roundToInt (numberOf (*a)) - 1;
        }
        else
        {
            if (! pressed) return true;
            if (! byHand && what == "part/next") { engine.advanceTrack(); return true; }   // lets a vamp through, as the Next button does
            const int now = byHand ? engine.getScene() : engine.getTrackSection();
            target = now + (what == "part/next" ? 1 : -1);
        }
        if (target < 0 || target >= count) return true;
        if (byHand) engine.selectScene (target);
        else        engine.queueTrackSection (target);
        return true;
    }

    if (what == "sound")
    {
        const auto* a = arg (0);
        const auto* b = arg (1);
        if (a == nullptr || b == nullptr) return true;
        const int input = inputFrom (*a);
        if (input < 0) return true;
        const auto& programs = setup.inputs[(size_t) input].programs;
        if (b->isString())
        {
            for (int p = 0; p < (int) programs.size(); ++p)
                if (! programs[(size_t) p].isEmpty() && programs[(size_t) p].name.equalsIgnoreCase (b->getString().trim()))
                    { engine.selectProgram (input, p); break; }
        }
        else if (const int p = roundToInt (numberOf (*b)); p >= 0 && p < (int) programs.size())
            engine.selectProgram (input, p);
        return true;
    }

    if (what == "cc" || what == "note")
    {
        const auto* a = arg (0);
        const auto* n = arg (1);
        const auto* v = arg (2);
        if (a == nullptr || n == nullptr || v == nullptr || ! isNumber (*n) || ! isNumber (*v)) return true;
        const int input = inputFrom (*a);
        if (input < 0) return true;
        const int ch = jlimit (1, 16, setup.inputs[(size_t) input].channel > 0 ? setup.inputs[(size_t) input].channel : 1);
        const int number = jlimit (0, 127, roundToInt (numberOf (*n)));
        const int value = midiValueOf (*v);
        if (what == "cc") engine.injectMidi (input, MidiMessage::controllerEvent (ch, number, value));
        else if (value > 0) engine.injectMidi (input, MidiMessage::noteOn (ch, number, (uint8) value));
        else engine.injectMidi (input, MidiMessage::noteOff (ch, number));
        return true;
    }

    if (what == "knob")
    {
        /* A knob or switch of the sound's own panel (Knobs of your own), by its
           name or its place among them from 1: /stagerig/knob Upper Drive 0.7 */
        const auto* a = arg (0);
        const auto* k = arg (1);
        const auto* v = arg (2);
        if (a == nullptr || k == nullptr || v == nullptr || ! isNumber (*v)) return true;
        const int input = inputFrom (*a);
        if (input < 0) return true;
        const int prog = setup.inputs[(size_t) input].currentProgram;
        const auto& panel = setup.inputs[(size_t) input].programs[(size_t) prog].panel;
        int which = -1;
        if (k->isString())
        {
            for (int i = 0; i < (int) panel.size() && which < 0; ++i)
                if (panel[(size_t) i].name.equalsIgnoreCase (k->getString().trim())) which = i;
        }
        else which = roundToInt (numberOf (*k)) - 1;
        if (which < 0 || which >= (int) panel.size()) return true;
        // setPanelKnob counts a knob among those of its own chain.
        const int chain = panel[(size_t) which].slot;
        int within = 0;
        for (int i = 0; i < which; ++i) if (panel[(size_t) i].slot == chain) ++within;
        engine.setPanelKnob (input, prog, chain, within, fractionOf (*v));
        if (onEdited) onEdited();
        return true;
    }

    return false;
}

std::vector<OSCMessage> OscControl::takeChanges()
{
    std::vector<OSCMessage> out;
    auto put = [&] (const String& address, const OSCArgument& value, const String& asText)
    {
        if (const auto it = last.find (address); it != last.end() && it->second == asText) return;
        last[address] = asText;
        out.emplace_back (OSCAddressPattern (address), value);
    };
    auto putText = [&] (const String& address, const String& s) { put (address, OSCArgument (s), s); };
    auto putInt  = [&] (const String& address, int v)           { put (address, OSCArgument ((int32) v), String (v)); };

    const auto& setup = engine.getSetup();
    const int song = engine.currentSongIndex();
    putInt  ("/stagerig/song/number", song + 1);
    putText ("/stagerig/song/name", song >= 0 && song < (int) setup.songs.size() ? setup.songs[(size_t) song].name : String());

    int part = -1;
    String partName;
    if (song >= 0 && song < (int) setup.songs.size())
    {
        if (engine.songHasScenes (song))
        {
            part = engine.getScene();
            const auto& markers = setup.songs[(size_t) song].markers;
            if (part >= 0 && part < (int) markers.size()) partName = markers[(size_t) part].name;
        }
        else
        {
            part = engine.getTrackSection();
            if (part >= 0) partName = engine.getTrackSectionName (part);
        }
    }
    putInt  ("/stagerig/part/number", part + 1);
    putText ("/stagerig/part/name", partName);

    const double bpm = std::round (engine.getTempoBpm() * 10.0) / 10.0;
    put ("/stagerig/tempo", OSCArgument ((float) bpm), String (bpm, 1));
    putInt ("/stagerig/playing", engine.isTrackRunning() ? 1 : 0);
    putInt ("/stagerig/transpose", engine.getTranspose());

    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        const auto& in = setup.inputs[(size_t) i];
        const String base = "/stagerig/input/" + String (i + 1);
        putText (base + "/name", in.name);
        putInt  (base + "/sound", in.currentProgram);
        putText (base + "/sound/name", in.currentProgram >= 0 && in.currentProgram < (int) in.programs.size() ? in.programs[(size_t) in.currentProgram].name : String());
    }
    return out;
}

void OscControl::sendChanges()
{
    if (! running || replyHost.isEmpty()) return;
    if (! senderReady)
    {
        sendSocket = std::make_unique<DatagramSocket> (false);
        keepToOurselves (*sendSocket);
        senderReady = sendSocket->bindToPort (0) && sender.connectToSocket (*sendSocket, replyHost, replyPort);
        if (! senderReady) return;
        last.clear();
    }
    for (const auto& m : takeChanges())
        sender.send (m);
}

String OscControl::addressList()
{
    const std::pair<const char*, String> rows[] = {
        { "/stagerig/song <number or name>",            tr ("a song, from 1 as in the songs list") },
        { "/stagerig/song/next, /song/previous",        tr ("the next or previous song of the set list") },
        { "/stagerig/set <number or name>",             tr ("a set list") },
        { "/stagerig/set/song <number>",                tr ("a song by its place in the set list, from 1") },
        { "/stagerig/part <number or name>",            tr ("a part of the song in play, from 1") },
        { "/stagerig/part/next, /part/previous",        tr ("the next or previous part") },
        { "/stagerig/sound <input> <number or name>",   tr ("a sound on an input (input from 1 or by name, sound from 000)") },
        { "/stagerig/knob <input> <knob> <0..1>",       tr ("a knob of the sound's own panel, by name or place from 1") },
        { "/stagerig/cc <input> <controller> <value>",  tr ("a controller into an input, as its keyboard would send it") },
        { "/stagerig/note <input> <note> <velocity>",   tr ("a note into an input; velocity 0 lets it go") },
        { "/stagerig/play, /stop, /playstop",           tr ("the backing track") },
        { "/stagerig/tempo <bpm>, /tap",                tr ("the tempo, or one tap of it") },
        { "/stagerig/transpose <semitones>",            tr ("the night's transpose") },
        { "/stagerig/panic",                            tr ("every note stopped, and the backing track") },
        { "/stagerig/refresh",                          tr ("everything below sent again") },
    };
    String out;
    for (const auto& r : rows) out << String (r.first).paddedRight (' ', 44) << r.second << "\n";
    out << "\n" << tr ("Values: 0..127 or 0..1 both work. Sent back as it changes:") << "\n"
           "/stagerig/song/number, /song/name, /part/number, /part/name, /tempo, /playing, /transpose,\n"
           "/stagerig/input/<n>/name, /input/<n>/sound, /input/<n>/sound/name\n";
    return out;
}

} // namespace perf
