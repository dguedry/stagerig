#include "Loudness.h"
#include "Engine.h"
#include "I18n.h"
#include "ChordFollow.h"
#if JUCE_LINUX
 #include <alsa/asoundlib.h>
#endif
#include "LowLatency.h"
#include "Liveness.h"
#include "DeviceReservation.h"
#include "ControlMaps.h"
#include "Takeover.h"
#include "Charts.h"
#include "ClapPluginFormat.h"
#include <juce_dsp/juce_dsp.h>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif
#include <thread>

#include <pthread.h>
#include <cstring>
#include <climits>
#include <limits>
#include <cmath>
#include <algorithm>

using namespace juce;

namespace perf
{
#if JUCE_LINUX
namespace { juce::String alsaNameNow (juce::AudioIODeviceType*, const juce::String& saved, bool input);
            bool alsaCardsChanged (juce::AudioIODeviceType*, const juce::String& openOutput); }
#endif

//==============================================================================
// Runtime structures
//==============================================================================

/** A hosted plugin: an instrument or an effect, living in its own process. */
struct Engine::PluginNode : public RemotePlugin::Listener
{
    PluginNode (Engine& e, int in, int prog, int slot, int effect)
        : engine (e), inputIndex (in), program (prog), slotIndex (slot), effectIndex (effect), id (nextId++) {}

    ~PluginNode() override { if (plugin != nullptr) plugin->setListener (nullptr); }

    bool alive() const { return plugin != nullptr && plugin->isAlive(); }

    static inline std::atomic<uint64_t> nextId { 1 };

    // RemotePlugin::Listener (reader thread)
    void remoteParameterTouched (RemotePlugin&, int index, float) override
    {
        engine.noteParameterTouched (inputIndex.load(), program, slotIndex.load(), effectIndex.load(), index);
    }
    void remoteParameterChanged (RemotePlugin&, int index, float) override
    {
        engine.noteParameterTouched (inputIndex.load(), program, slotIndex.load(), effectIndex.load(), index);
    }
    void remoteDied (RemotePlugin&) override
    {
        engine.notePluginDied (inputIndex.load(), program, slotIndex.load(), effectIndex.load());
    }
    void remoteEditorClosed (RemotePlugin&) override
    {
        engine.noteEditorClosed (inputIndex.load(), program);
    }

    Engine& engine;
    std::atomic<int> inputIndex;
    std::atomic<int> program;          // a shared instrument's index moves when one before it is removed
    std::atomic<int> slotIndex, effectIndex;
    const uint64_t id;
    std::atomic<bool> loading { false };
    std::unique_ptr<RemotePlugin> plugin;
    String loadError;
    MidiBuffer midi;
    int lateSaid = 0;                  // message thread: its late blocks already in the log
};

struct Engine::EffectRuntime : public PluginNode
{
    using PluginNode::PluginNode;
    std::atomic<bool> bypassed { false };
    std::atomic<int> sidechain { EffectDef::sidechainNone };   // EffectDef::sidechain

    /** A MIDI send in a slot's MIDI chain: no plugin, a port. Fixed when built. */
    bool send = false;
    std::atomic<int> outPort { -1 }, sendChannel { 0 };
    /** A built-in MIDI effect: no plugin, a little code. Fixed when built; configured live. */
    std::unique_ptr<MidiFx> builtIn;
    MidiBuffer produced;           // a MIDI processor's output, swapped into the slot's MIDI

    /** Audio thread, a slot's MIDI chain: the notes and pedals on in what
        last left this effect (or went out of a send's port), so they can be
        let go when it is switched. */
    struct Sounding
    {
        uint64_t keys[16][2] = {};
        uint16_t pedals = 0;
        void clear() { std::memset (keys, 0, sizeof (keys)); pedals = 0; }
        void note (const MidiMessage& m)
        {
            const int c = m.getChannel() - 1;
            if (c < 0 || c > 15) return;
            if (m.isNoteOn())        keys[c][m.getNoteNumber() >> 6] |= (uint64_t) 1 << (m.getNoteNumber() & 63);
            else if (m.isNoteOff())  keys[c][m.getNoteNumber() >> 6] &= ~((uint64_t) 1 << (m.getNoteNumber() & 63));
            else if (m.isController())
            {
                const int cc = m.getControllerNumber();
                if (cc == 64) { if (m.getControllerValue() >= 64) pedals |= (uint16_t) (1 << c); else pedals &= (uint16_t) ~(1 << c); }
                else if (cc == 123 || cc == 120) keys[c][0] = keys[c][1] = 0;
            }
        }
        template <typename Fn> void letGo (Fn&& send)
        {
            for (int c = 0; c < 16; ++c)
            {
                for (int k = 0; k < 128; ++k)
                    if ((keys[c][k >> 6] >> (k & 63)) & 1) send (MidiMessage::noteOff (c + 1, k));
                if ((pedals >> c) & 1) send (MidiMessage::controllerEvent (c + 1, 64, 0));
            }
            clear();
        }
    } out;
    bool bypassedNow = false, wasBypassed = false;
};

/* The song parts that switch this sound's effects name them by chain and
   place: `fix` is given each such action to renumber, and returns false for
   one whose effect has gone. Without this a part would go on to switch
   whatever effect took the number -- the reverb off where it meant the
   chorus. */
template <typename Fix>
static void fixEffectActions (Setup& setup, int inputIndex, int program, Fix&& fix)
{
    if (inputIndex < 0 || inputIndex >= (int) setup.inputs.size()) return;
    const int current = setup.inputs[(size_t) inputIndex].currentProgram;
    for (auto& song : setup.songs)
        for (auto& m : song.markers)
        {
            auto& acts = m.actions;
            std::vector<ActionDef> kept;
            kept.reserve (acts.size());
            for (auto& a : acts)
            {
                const bool here = a.kind == ActionDef::Kind::effect && a.input == inputIndex
                               && (a.program == program || (a.program < 0 && current == program));
                if (! here || fix (a)) kept.push_back (std::move (a));
            }
            acts = std::move (kept);
        }
}

/* Audio thread: one chain of effects on its way through a block. Every effect is a
   process of its own, so chains that do not feed each other are taken through side
   by side (runWave): each waits only for its own effect, never for another chain's. */
struct Engine::ChainRun
{
    std::vector<std::unique_ptr<EffectRuntime>>* effects = nullptr;
    const MidiBuffer* midi = nullptr;
    AudioBuffer<float>* sound = nullptr;
    size_t at = 0;
    EffectRuntime* waiting = nullptr;            // handed the block, not back yet

    void start (std::vector<std::unique_ptr<EffectRuntime>>& fx, const MidiBuffer& m, AudioBuffer<float>& buffer)
    {
        effects = &fx; midi = &m; sound = &buffer; at = 0; waiting = nullptr;
    }
};

/** Audio thread: one turn round everything that is being taken through a block together. */
struct Engine::Wave
{
    int numSamples = 0;
    timespec deadline {};                        // the effects'
    bool first = true;                           // the first turn: what the plugins can start on goes out before anything is worked out here
    bool moved = false;                          // something got further this turn
    bool instrumentsLate = false, effectsLate = false;      // their deadlines have passed
    static constexpr int room = 64;
    RemotePlugin* pending[room] = {};            // who is being waited for
    int numPending = 0;
    void waitFor (RemotePlugin& p) { if (numPending < room) pending[numPending++] = &p; }
};

/** Audio thread: keeps the loudest level seen until the mixer takes it. */
static inline void notePeak (std::atomic<float>& peak, float level)
{
    if (level > peak.load (std::memory_order_relaxed)) peak.store (level, std::memory_order_relaxed);
}

/** How much playing a level is matched from: five seconds with sound in them. */
static constexpr int matchTenths = 50;

struct Engine::SlotRuntime : public PluginNode
{
    SlotRuntime (Engine& e, int in, int prog, int slot) : PluginNode (e, in, prog, slot, -1) {}

    /** An external instrument: played through a MIDI port, heard (if at all)
        through interface inputs. Fixed when the slot is built. */
    bool external = false;
    std::atomic<int> outPort { -1 }, returnLeft { -1 }, returnRight { -1 };
    /** The General MIDI player: the synth lives here instead of in a process. */
    bool isGm = false;
    std::unique_ptr<GmSynth> gm;                 // set by the loader, swapped under the lock
    juce::File gmSoundfont;                      // its own soundfont; File() for the rig's (message thread)
    std::atomic<int> gmProgram[16], gmVolume[16], gmPan[16];
    std::atomic<bool> gmMuted[16];
    std::atomic<bool> gmDirty { true };          // its mixer changed: tell the synth
    MidiBuffer gmMidi;                           // the slot's MIDI as the player should see it
    /** Another input's sounds: the notes go there. */
    bool isInputSlot = false;
    std::atomic<int> targetInput { -1 }, targetProgram { -1 };
    /** A shared instrument: the notes go to it, on this row's channel. */
    bool isSharedSlot = false;
    std::atomic<int> sharedIndex { -1 };
    bool sharedWasOn = true;       // audio thread: to let go of its notes when the row is switched off
    bool wasOn = true;             // audio thread: the same for a MIDI device's row and another keyboard's
    uint16_t sustainSent = 0;      // audio thread: the channels it was last sent the sustain pedal down on
    /** How long the next change of level (or on and off) takes to be heard:
        a part that fades its instruments. Never less than a click-free moment. */
    std::atomic<float> glideSeconds { 0.0f };
    // Audio thread: the level heard now, where it is heading, and how fast.
    std::atomic<float> match { 1.0f };          // SlotDef::matchDb, under the gain
    /* Listening to it as it is played, to match its level: asked for and read
       on the message thread, worked by the audio thread while it is `on`. */
    enum Listening { off, asked, on, finished };
    std::atomic<int> listening { off }, listenedTenths { 0 };
    Loudness heard;
    float shownGain = -1.0f, glideTarget = -1.0f, glideStep = 0.0f;
    std::atomic<float> peak { 0.0f };            // the loudest it has been in the mix since the mixer last looked
    uint32 mixedAtMs = 0;
    /** Whether it takes notes: a running plugin, a running GM player, an
        external instrument, another input, or anything with a MIDI chain
        (whose sends and processors want them). */
    bool playable() const { return external || isInputSlot || isSharedSlot || alive() || (isGm && gm != nullptr) || ! midiEffects.empty(); }

    void applyDef (const SlotDef& d)
    {
        enabled.store (d.enabled);
        gain.store (Decibels::decibelsToGain (d.gainDb, -60.0f));
        match.store (Decibels::decibelsToGain (d.matchDb));
        glideSeconds.store (0.0f);
        transpose.store (d.transpose);
        lowKey.store (d.lowKey);
        highKey.store (d.highKey);
        lowVelocity.store (d.lowVelocity);
        highVelocity.store (d.highVelocity);
        velocityCurve.store (d.velocityCurve);
        setVelocityPoints (d.velocityPoints);
        pan.store (d.pan);
        outChannel.store (d.outChannel);
        output.store (d.output);
        listensTo.store (d.listensTo);
        hearsPedal.store (d.hearsPedal);
        returnLeft.store (d.returnLeft);
        returnRight.store (d.returnRight);
        targetInput.store (d.targetInput);
        targetProgram.store (d.targetProgram);
        sharedIndex.store (d.isShared() ? d.sharedIndex : -1);
        for (int c = 0; c < 16; ++c)
        {
            gmProgram[c].store (d.gmChannels[(size_t) c].program);
            gmVolume[c].store (d.gmChannels[(size_t) c].volume);
            gmPan[c].store (d.gmChannels[(size_t) c].pan);
            gmMuted[c].store (d.gmChannels[(size_t) c].muted);
        }
        gmDirty.store (true);
    }
    /** The drawn curve as a table the audio thread reads, one entry per velocity; off: the curve bar. */
    void setVelocityPoints (const std::vector<SlotDef::VelocityPoint>& pts)
    {
        if (pts.empty()) { velocityMapOn.store (false); return; }
        for (int v = 0; v < 128; ++v) velocityMap[(size_t) v].store ((uint8) SlotDef::velocityThrough (pts, jmax (1, v)));
        velocityMapOn.store (true);
    }
    bool hears (int channel) const
    {
        return channel < 1 || channel > 16 || (listensTo.load (std::memory_order_relaxed) & (1 << (channel - 1))) != 0;
    }

    std::atomic<bool> enabled { true }, hearsPedal { true };
    std::atomic<float> gain { 1.0f }, velocityCurve { 0.0f }, pan { 0.0f };
    std::atomic<bool> velocityMapOn { false };
    std::array<std::atomic<uint8>, 128> velocityMap {};
    std::atomic<int> transpose { 0 }, lowKey { 0 }, highKey { 127 }, lowVelocity { 1 }, highVelocity { 127 }, outChannel { 0 }, listensTo { SlotDef::kAllChannels };
    float panLWas = -1.0f, panRWas = -1.0f;      // audio thread: where the pan was last block
    std::atomic<int> output { -1 };              // an output of its own, straight; -1: the keyboard's, through the sound's effects
    /* What each key held down was sent on as (channel and note, plus one;
       0 = not held), so its release lets go of that very note: a transpose,
       key range or channel moved while a key is down must not strand it.
       Audio thread only. */
    uint16_t sentAs[16][128] = {};
    std::vector<std::unique_ptr<EffectRuntime>> midiEffects;   // before the sound: processors and sends
    std::vector<std::unique_ptr<EffectRuntime>> effects;
    AudioBuffer<float> stereo;     // the slot's signal as it travels down the chain
    /* Audio thread, within one block: how far it has got, and what mixProgram worked out
       for finishProgram -- its level and pan at the block's start and end, and the output
       of its own it goes to (-1: it is in its sound's mix). */
    enum class Stage { instrument, render, chain, done };
    Stage stage = Stage::done;
    bool sounds = false;
    ChainRun run;
    float levelFrom = 0.0f, levelTo = 0.0f, panFrom[2] = { 1.0f, 1.0f }, panTo[2] = { 1.0f, 1.0f };
    int goesTo = -1;

    /** Its sound into `dest`, at its level and pan; `scale` at the block's start, `scaleTo` at its end, and a channel's pan over both. */
    void addInto (AudioBuffer<float>& dest, int numSamples, float scale, float scaleTo, const float* alsoPanFrom = nullptr, const float* alsoPanTo = nullptr) const
    {
        for (int c = 0; c < 2; ++c)
        {
            const float a = levelFrom * panFrom[c] * scale   * (alsoPanFrom != nullptr ? alsoPanFrom[c] : 1.0f),
                        b = levelTo   * panTo[c]   * scaleTo * (alsoPanTo != nullptr ? alsoPanTo[c] : 1.0f);
            if (a == b) dest.addFrom (c, 0, stereo, c, 0, numSamples, b);
            else        dest.addFromWithRamp (c, 0, stereo.getReadPointer (c), numSamples, a, b);
        }
    }
};

/* A panel knob's setting in its plugin: by its id, and by its name when the
   id is not there -- a panel written by hand, or kept from another version
   of the plugin, names it as the plugin's window does. */
static int panelParamIndex (RemotePlugin& plugin, const PanelKnob::Target& t)
{
    if (t.paramId.isNotEmpty())
        if (const int i = plugin.findParameterIndex (t.paramId); i >= 0) return i;
    for (const auto& p : plugin.getParameters())
        if (p.name.trim().equalsIgnoreCase (t.paramName.trim())) return p.index;
    return -1;
}

struct Engine::MappingRuntime
{
    MappingDef def;
    RemotePlugin* plugin = nullptr;
    int paramIndex = -1;
    int paramSteps = 0;            // the parameter's steps (2 = a switch, which never waits for the knob)

    void resolveSteps()
    {
        if (plugin == nullptr || paramIndex < 0) return;
        for (const auto& p : plugin->getParameters())
            if (p.index == paramIndex) { paramSteps = p.boolean ? 2 : p.numSteps; return; }
    }

    /* A built-in target instead of a plugin parameter: the instrument or
       effect itself -- on or off from a pedal, a level from a knob -- so a
       layer or an effect can be worked without a plugin in the loop. */
    enum BuiltIn { none, onOff, toggle, level, panelPress };      // panelPress: a panel switch that each press switches
    BuiltIn builtIn = none;
    SlotRuntime* slotNode = nullptr;
    EffectRuntime* effectNode = nullptr;
    int sendIndex = -1;            // the sound's send to Setup::sends[sendIndex] instead
    bool wasHigh = false;          // audio thread: for the toggle's edge
    int panelKnob = -1;            // a panel knob's controller: which of its chain's knobs, on the first thing it turns
    perf::Takeover takeover;       // audio thread: a knob's hold on the value, when it is not where the value is
};

/* A keyboard speaking MIDI 2.0 sends each controller, channel pressure and
   pitch bend at full resolution, which MIDI 1.0 rounds. The last full value
   of each, per channel, written on the MIDI thread before the message is
   queued and read with it on the audio thread. Bit 32 marks one as there. */
struct ExactValues
{
    std::array<std::atomic<uint64_t>, 16 * 128> cc {};
    std::array<std::atomic<uint64_t>, 16> pressure {}, bend {};

    std::atomic<uint64_t>* slotFor (const MidiMessage& m)
    {
        const int ch = m.getChannel() - 1;
        if (ch < 0 || ch > 15) return nullptr;
        if (m.isController())
        {
            // A controller number is 7 bits; a malformed packet's is not a slot.
            const int n = m.getControllerNumber();
            return n >= 0 && n < 128 ? &cc[(size_t) (ch * 128 + n)] : nullptr;
        }
        if (m.isChannelPressure())  return &pressure[(size_t) ch];
        if (m.isPitchWheel())       return &bend[(size_t) ch];
        return nullptr;
    }
    void store (const MidiMessage& m, uint32_t value)
    {
        if (auto* a = slotFor (m)) a->store ((uint64_t) 1 << 32 | value, std::memory_order_relaxed);
    }
    /** This message's value, 0..1, at full resolution when the last one stored
        is the value it was made from; otherwise -1. Several on one controller
        in one block each check against the newest, so all but the last fall
        back to their own 7 bits, and the last -- the one that stays -- is exact. */
    float read (const MidiMessage& m) const
    {
        auto* a = const_cast<ExactValues*> (this)->slotFor (m);
        if (a == nullptr) return -1.0f;
        const auto e = a->load (std::memory_order_relaxed);
        if ((e >> 32) == 0) return -1.0f;
        const auto v = (uint32_t) e;
        const bool same = m.isController()      ? (int) (v >> 25) == m.getControllerValue()
                        : m.isChannelPressure() ? (int) (v >> 25) == m.getChannelPressureValue()
                                                : (int) (v >> 18) == m.getPitchWheelValue();
        return same ? (float) ((double) v / 4294967295.0) : -1.0f;
    }
    void clear()
    {
        for (auto& a : cc) a.store (0);
        for (auto& a : pressure) a.store (0);
        for (auto& a : bend) a.store (0);
    }
};

/* Audio thread: a gain that moves over the block it is changed in, from where the
   last one left it, so a fader, a pedal or a switch never steps. */
struct Glide
{
    float was = -1.0f;                     // -1: not played yet
    struct Step { float from, to; };
    Step to (float target) { const Step s { was < 0.0f ? target : was, target }; was = target; return s; }
};

struct Engine::ProgramRuntime
{
    int program = 0;
    bool begun = false;                    // audio thread: beginProgram has run this block, startProgram has not yet
    /* Audio thread, within one block: how far it has got (startProgram, stepProgram), and
       the signal an audio input gives it -- which may still be in the input's own effects. */
    enum class Stage { slots, chain, done };
    Stage stage = Stage::done;
    bool signalReady = true;
    const float* signalL = nullptr;
    const float* signalR = nullptr;
    ChainRun run;
    AudioBuffer<float> view;               // `mix`, as long as this block
    Glide::Step sendStep[Setup::maxSends] = {};
    std::atomic<int> address { 0 };        // the input it belongs to (or its address): kept up as inputs are removed
    const ExactValues* exact = nullptr;    // its input's, for its mappings; none for an output's chain
    std::vector<std::unique_ptr<SlotRuntime>> slots;
    std::vector<std::unique_ptr<EffectRuntime>> effects;   // program-level chain
    std::vector<MappingRuntime> mappings;
    AudioBuffer<float> mix;        // summed slots, before the program chain
    MidiBuffer programMidi;        // MIDI seen by the program chain
    int releaseSamplesLeft = 0;
    bool needsNotesOff = false;
    std::atomic<float> inputGain { 1.0f };    // audio inputs: the trim before the chain
    /* How much goes to each send effect: the level, and whether it is on
       (a pedal switches it and keeps the level). */
    std::array<std::atomic<float>, Setup::maxSends> sendGain {};
    std::array<std::atomic<bool>, Setup::maxSends> sendOn {};
    std::array<Glide, Setup::maxSends> sendGlide;
    Glide trimGlide;
    /* A shared instrument's level on the desk: the loudest of the channels playing it, worked
       out each block (-1: none is), and whether one of them is soloed. */
    float feedGain = -1.0f;
    bool feedSolo = false;
    Glide deskGlide;

    /* Lent to another input: a slot there names this program, so it plays
       beside the input's current one. `lent` is marked each block from the
       programs that are current; the notes arrive in `sentMidi` and are
       played from `received` -- never passed on again. */
    bool lent = false;
    MidiBuffer sentMidi, received;

    /* What the player is holding on this program, kept on the audio thread
       as the notes go through: one bit per key per channel, and the sustain
       pedal per channel. A program change reads it to decide whether the
       outgoing program can be left to finish on its own. */
    uint64_t heldKeys[16][2] = {};
    bool sustainDown[16] = {};
    /* Left behind by a change with something held: it still gets note-offs,
       pedals and wheels -- never a new note -- and its tail waits until the
       last of them is let go. */
    bool holding = false;

    bool anythingHeld() const
    {
        for (int c = 0; c < 16; ++c)
            if (heldKeys[c][0] != 0 || heldKeys[c][1] != 0 || sustainDown[c]) return true;
        return false;
    }
    void clearHeld()
    {
        std::memset (heldKeys, 0, sizeof (heldKeys));
        std::memset (sustainDown, 0, sizeof (sustainDown));
    }
    void track (const MidiMessage& m)
    {
        const int ch = m.getChannel() - 1;
        if (ch < 0 || ch > 15) return;
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            heldKeys[ch][n >> 6] |= (uint64_t) 1 << (n & 63);
        }
        else if (m.isNoteOff())
        {
            const int n = m.getNoteNumber();
            heldKeys[ch][n >> 6] &= ~((uint64_t) 1 << (n & 63));
        }
        else if (m.isController())
        {
            const int cc = m.getControllerNumber();
            if (cc == 64)                      sustainDown[ch] = m.getControllerValue() >= 64;
            else if (cc == 123 || cc == 120)   heldKeys[ch][0] = heldKeys[ch][1] = 0;
        }
    }
};

struct Engine::InputRuntime
{
    /* Audio thread, between beginInput and startInput in one block: that it
       was begun, and an audio input's signal as its sound will get it. */
    bool begun = false;
    /* ...and from there to processInput: the sounds playing, and where its own effects
       are -- ahead of them on an audio input, after them on a keyboard. */
    std::vector<ProgramRuntime*> playing;
    enum class Rack { none, first, last };
    Rack rackPlace = Rack::none;
    bool rackStarted = false;
    const float* sigL = nullptr;
    const float* sigR = nullptr;
    String deviceIdentifier;                  // guarded by Engine::lock
    StringArray extraIdentifiers;             // its extra controllers' ports (InputDef::extraDeviceNames), guarded by Engine::lock
    /* Its device went away or was reconnected: whatever it was holding will
       never be let go by it, so the audio thread lets go of it all. */
    std::atomic<bool> deviceLost { false };
    std::atomic<bool> notesMuted { false };      // a keyboard's notes are dropped on the way in (InputDef::notesMuted)
    std::atomic<float> monGain[Engine::maxMonitorOutputs];   // its level in each monitor mix, by output (syncMonitorMix)
    /** InputDef::controlSwaps, by the number that arrives: what it is heard as, or -1 for itself. */
    std::array<std::atomic<int>, 128> ccSwap;
    InputRuntime() { for (auto& g : monGain) g.store (1.0f); for (auto& c : ccSwap) c.store (-1); }
    /* The desk's channel (syncDesk): its level in the house with its groups' and its
       mute, the mute alone, and its pan; what the audio thread last played them at. */
    std::atomic<float> chanGain { 1.0f }, chanPre { 1.0f }, chanPan { 0.0f }, chanPeak { 0.0f }, prePeak { 0.0f };
    float chanGainWas = -1.0f, chanPreWas = -1.0f;
    /* The channel's own sends: each one's level, whether it is ahead of the fader, the gate a
       mute or another's solo closes, and what the audio thread last sent at (-1: not yet). */
    std::atomic<float> chanSend[Setup::maxSends] = {};
    std::atomic<bool> chanSendPre[Setup::maxSends] = {};
    std::atomic<float> chanGate { 1.0f };
    Glide panLeft, panRight, monGlide[Engine::maxMonitorOutputs];
    float chanSendWas[Setup::maxSends] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
    std::atomic<bool> solo { false };            // soloed on the desk: for now, never saved
    /* An audio input's notches (InputDef::notches): the filters, a pair each for the two
       sides, and the buffer the signal is cut in. numNotches: how many are in use. */
    IIRFilter notch[InputDef::maxNotches][2];
    std::atomic<int> numNotches { 0 };
    AudioBuffer<float> notchBuf;
    /* What arrives (after the notches), kept for the feedback finder while it listens. */
    static constexpr int ringSize = 8192;
    std::vector<float> ring = std::vector<float> ((size_t) ringSize, 0.0f);
    std::atomic<uint32_t> ringWritten { 0 };
    /** Audio thread: its whole sound this block, as it leaves for its output -- what a
        sidechain hears from it (EffectDef::sidechain). sideSamples: how much of it is this block's. */
    AudioBuffer<float> sideBuf;
    int sideSamples = 0;
    bool wasMuted = false;                       // audio thread: to let go of what was held as the mute comes on
    std::atomic<int> channel { 0 };
    std::atomic<bool> respondToProgramChange { true };
    std::atomic<int> programChangeChannel { InputDef::pcChannelSameAsNotes };
    std::atomic<uint32_t> midiSeen { 0 };                    // messages taken in: the list's light watches it change
    std::atomic<bool> audio { false };                       // an audio input: the signal is the instrument
    std::atomic<bool> track { false };                       // the backing track: its MIDI files play here
    std::atomic<int> audioLeft { 0 }, audioRight { 1 };      // device input channels; right -1 = mono
    std::atomic<bool> tuning { false }, tuneMuted { false };  // the tuner listens here (and the sound is silent)
    std::atomic<float> levelL { 0.0f }, levelR { 0.0f };     // the meter: pre-trim peaks, falling 20 dB/s
    std::atomic<uint32_t> clipMs { 0 };                      // when the input last touched full scale
    std::atomic<int> output { 0 };                           // which output it lands on
    // The keyboard's taught knobs and buttons (SurfaceControls), read on the MIDI thread.
    std::array<std::atomic<int>, SurfaceControls::numKnobs> knobCC {};    // taught
    std::array<std::atomic<int>, SurfaceControls::numKnobs> heardCC {};   // taught, or the spare the keyboard was told: SurfaceControls::heardCC()
    std::atomic<bool> knobsRelative { false };
    std::atomic<int> takeover { -1 };           // its own TakeoverMode, or -1 for the rig's
    std::atomic<bool> autoKnobs { false };      // untaught knobs answer to the spares, on a keyboard told what to send
    std::array<std::atomic<int>, SurfaceControls::numActions> buttonCC {};
    ExactValues exact;             // a MIDI 2.0 keyboard's full values
    /* What the parts of the song in play have of this keyboard's (MarkerDef::Trigger), by kind less one and number:
       written by the message thread, read on the MIDI thread. Then the MIDI thread's own, under the lock: the
       controllers that are down, and the keys whose press was taken, so their release is too. */
    std::array<std::array<std::atomic<bool>, 128>, 3> partTaken {};
    std::array<bool, 128> partDown {}, partKeyHeld {};
    int lastCaught = -1;                                         // catchControl: the control told last, under the lock
    MidiMessageCollector collector;
    MidiBuffer block;
    MidiBuffer trackMidi;          // the backing track's MIDI for this block, merged into `block`
    MidiBuffer sentMidi;           // what other inputs' "its sounds" slots sent here, for the next block
    MidiBuffer received;           // the same, as this block plays it (never forwarded again)
    MidiBuffer holdBlock;          // this block's MIDI less the note-ons, for programs left sounding
    MidiBuffer shifted;            // this block's MIDI with the transpose applied
    /* The keys as they reach the sound -- transposed, a loop playing -- kept
       for an audio input that hears them (InputDef::notesFrom): its Harmony or
       Vocoder plays from these. Notes and the sustain pedal only. */
    MidiBuffer notesOut;
    MidiBuffer heardNotes;         // an audio input's: the notes it heard this block, for its own effects
    std::atomic<int> notesFrom { -1 };   // an audio input's: the input whose keys it hears, or -1
    /* An audio input's: the chords it plays, heard (ChordFollow), as its
       notesOut -- only while another input hears them. */
    std::unique_ptr<ChordFollow> chords;
    std::atomic<bool> chordsWanted { false };
    double chordsRate = 0.0;
    int8_t noteShift[16][128] = {};   // what each sounding key was shifted by at its note-on
    int shiftedHeld = 0;              // how many of those are shifted at all

    /* The looper: what was played, in samples from the loop's start, going
       round in whole bars. Commands come from the pedal or the panel as an
       atomic and are acted on at the top of a block, so a change is clean. */
    struct Looper
    {
        struct Ev { int64 at; uint8 data[3]; uint8 size; };
        std::vector<Ev> events;
        std::atomic<int> state { 0 };     // Engine::LoopState
        std::atomic<int> command { 0 };   // 1 = the pedal, 2 = clear, 3 = stop
        std::atomic<int> bars { 0 };
        int64 length = 0, pos = 0, recorded = 0;
        uint8 held[16][128] = {};         // notes the loop is sounding, to let go on a stop
        uint16 pedalDown[2] = {};         // and its pedals, a bit per channel: sustain (64), sostenuto (66)
        static constexpr size_t closingRoom = 512;   // kept free while recording, for the releases added when the loop is closed
    } loop;
    std::map<int, std::unique_ptr<ProgramRuntime>> loaded;
    ProgramRuntime* active = nullptr;
    /* The input's own effects (InputDef::rack), built once and kept whatever
       the sound. An audio input's signal goes through them before its sound;
       a keyboard's sounds are gathered in rackSound and go through them after. */
    std::unique_ptr<ProgramRuntime> rack;
    AudioBuffer<float> rackSound;
    MidiBuffer rackPassed;         // this block's MIDI less what the rack's mappings took
    std::vector<ProgramRuntime*> releasing;
    bool isReleasing (const ProgramRuntime* p) const
    {
        return std::find (releasing.begin(), releasing.end(), p) != releasing.end();
    }
    void stopReleasing (const ProgramRuntime* p)
    {
        releasing.erase (std::remove (releasing.begin(), releasing.end(), p), releasing.end());
    }
};

/** An output: what its inputs add up to, through the master chain, at the
    master volume, onto two device channels. */
struct Engine::OutputRuntime
{
    ProgramRuntime chain;                        // only its effects are used
    ChainRun run;                                // audio thread
    AudioBuffer<float> view;                     // `mix`, as long as this block
    std::atomic<float> gain { 1.0f };
    std::atomic<float> peak { 0.0f };            // for the mixer's meter
    std::atomic<float> levelL { 0.0f }, levelR { 0.0f };     // the main window's meter (getOutputLevel)
    std::atomic<uint32> clipMs { 0 };
    std::atomic<int> left { 0 }, right { 1 }, volumeCC { 0 };
    std::atomic<float> pedalTop { 1.0f };        // the gain with the volume pedal all the way up
    std::atomic<bool> monitor { false };         // a monitor mix: it also hears every input, the track and the sends
    std::atomic<bool> hearsHouse { false };      // ...playing the house instead, for now (setOutputHearsHouse)
    std::atomic<float> monTrack { 1.0f };
    std::array<std::atomic<float>, Setup::maxSends> monSend {};      // each send effect in this mix
    std::array<Glide, Setup::maxSends> monSendGlide;
    Glide gainGlide, trackGlide, clickGlide, houseGlide, soloGlide;
    Glide::Step trackStep {};                    // this block's
    AudioBuffer<float> mix;
    perf::Takeover volumeTakeover;               // the MIDI thread's: a fader's hold on the volume
};

/** A send effect: what the sounds send it, through its chain, onto an output. */
struct Engine::SendRuntime
{
    ProgramRuntime chain;                        // only its effects are used
    ChainRun run;                                // audio thread
    AudioBuffer<float> view;                     // `mix`, as long as this block
    std::atomic<float> gain { 1.0f };            // the return level
    std::atomic<float> peak { 0.0f };            // for the mixer's meter
    std::atomic<int> output { 0 };
    Glide gainGlide, onGlide;
    AudioBuffer<float> mix;
};

//==============================================================================
Engine::Engine (PluginHost& h, PropertiesFile& s, bool startAudioDevice) : host (h), settings (s)
{
    std::fill (std::begin (guardGain), std::end (guardGain), 1.0f);
    GmSynth::setNamingSoundfont (getGmSoundfont());      // the General MIDI player's sounds are named from it
    tapMix.setSize (2, blockSize);
    soloMix.setSize (2, blockSize);
    houseMix.setSize (2, blockSize);
    directMix.setSize (2, blockSize);
    clickMix.setSize (2, blockSize);
    trackSide.setSize (2, blockSize);

    /* Link is made now and switched on only if it was on last time. Its
       callbacks arrive on its own thread, so they only post events. */
    link = std::make_unique<ableton::Link> (setup.tempoBpm);
    link->setNumPeersCallback ([this] (std::size_t n) { linkPeers.store ((int) n); });
    link->setTempoCallback ([this] (double bpm) { linkTempoFromPeer.store (bpm); postEvent ({ Event::linkTempo, 0, 0, 0, 0, 0 }); });
    link->setStartStopCallback ([this] (bool playing) { linkPlayingFromPeer.store (playing); postEvent ({ Event::linkStartStop, 0, playing ? 1 : 0, 0, 0, 0 }); });
    link->enableStartStopSync (settings.getBoolValue ("linkStartStop", false));
    link->enable (settings.getBoolValue ("linkEnabled", false));

    // Before the sound card and the plugins: a keyboard is read from the first moment.
    keepsMidiPortsRead = startAudioDevice;
    if (keepsMidiPortsRead) keepMidiPortsRead();

    if (startAudioDevice)
    {
        std::unique_ptr<XmlElement> savedAudio (settings.getXmlValue ("audioDeviceState"));
        if (savedAudio != nullptr) savedAudio->deleteAllChildElementsWithTagName ("MIDIINPUT");
        if (const char* st = std::getenv ("STAGERIG_TEST_STALL"); st != nullptr && std::atoi (st) > 0)
            stallTestFrom = Time::getMillisecondCounter() + (uint32) std::atoi (st) * 1000;
        pendingEvents.reserve (1024);
        handlingEvents.reserve (1024);
        /* A sound card chosen on ALSA is opened or nothing is: falling back to
           "the default" there leads into PipeWire's emulation (see
           CardInputsAlsa). If the card will not open at the saved rate (the
           SL73 plays only at 48 kHz), at the rate it offers; failing that, the
           audio watch tries the chosen card again. */
        const bool savedAlsa = savedAudio != nullptr && savedAudio->getStringAttribute ("deviceType") == "ALSA";
       #if JUCE_LINUX
        /* Chosen before ALSA's list was each card once by a plain name: the old
           name ("SL; USB Stream Output", a card's front or surround device...)
           becomes the card's direct device, and is saved so. */
        if (savedAlsa)
            for (auto* t : deviceManager.getAvailableDeviceTypes())
                if (t->getTypeName() == "ALSA")
                {
                    t->scanForDevices();
                    bool changed = false;
                    for (auto [attr, input] : { std::pair { "audioOutputDeviceName", false }, std::pair { "audioInputDeviceName", true } })
                    {
                        const auto old = savedAudio->getStringAttribute (attr);
                        if (old.isEmpty()) continue;
                        if (const auto now = alsaNameNow (t, old, input); now.isNotEmpty() && now != old)
                        {
                            std::fprintf (stderr, "[audio] '%s' is now '%s'\n", old.toRawUTF8(), now.toRawUTF8());
                            savedAudio->setAttribute (attr, now);
                            changed = true;
                        }
                    }
                    if (changed) settings.setValue ("audioDeviceState", savedAudio.get());
                }
       #endif
        auto err = deviceManager.initialise (0, 2, savedAudio.get(), ! savedAlsa);
        if (savedAlsa && err.isNotEmpty())
        {
            std::fprintf (stderr, "[audio] the chosen sound card did not open (%s); trying it at its own rate\n", err.toRawUTF8());
            XmlElement anyRate (*savedAudio);
            anyRate.removeAttribute ("audioDeviceRate");
            err = deviceManager.initialise (0, 2, &anyRate, false);
            if (err.isNotEmpty())
                std::fprintf (stderr, "[audio] still not open (%s); the audio watch will try again\n", err.toRawUTF8());
        }

        /* First run, or a saved state on PipeWire's ALSA emulation ("Default
           ALSA Output (currently PipeWire Media Server)"): prefer the JACK type
           (PipeWire's graph, no resampling, small quantum) at 48 kHz. The
           emulation is never kept while JACK has devices: its input has been
           seen to crash inside libasound on the first read (snd_pcm_mmap_readi),
           and a rig that crashed into it would crash on every start after. A
           real ALSA device chosen by hand (a card by name) is left alone. */
        const bool pipewireAlsa = savedAudio != nullptr
                                  && savedAudio->getStringAttribute ("deviceType") == "ALSA"
                                  && (savedAudio->getStringAttribute ("audioOutputDeviceName").contains ("PipeWire")
                                      || savedAudio->getStringAttribute ("audioInputDeviceName").contains ("PipeWire"));
        if (savedAudio == nullptr || pipewireAlsa)
            for (auto* type : deviceManager.getAvailableDeviceTypes())
                if (type->getTypeName() == "JACK")
                {
                    type->scanForDevices();
                    if (type->getDeviceNames (false).isEmpty()) break;
                    deviceManager.setCurrentAudioDeviceType ("JACK", true);
                    auto setup = deviceManager.getAudioDeviceSetup();
                    setup.sampleRate = 48000.0;
                    deviceManager.setAudioDeviceSetup (setup, true);
                    settings.setValue ("jackMigrated", true);
                    break;
                }

        deviceManager.addChangeListener (this);
        deviceManager.addAudioCallback (this);
    }
    deviceManager.addMidiInputDeviceCallback ({}, this);
    midi2 = std::make_unique<Midi2Inputs> ([this] (const String& id, const MidiMessage& m, int64 exact) { receiveMidi (id, m, exact); });
    midiDeviceList = MidiDeviceListConnection::make ([this] { midiDevicesChanged(); });
    /* What is there at the start is known from the start: the first change
       heard of would otherwise take every port for a new arrival, and close
       and open them all under whoever was playing. */
    for (const auto& d : MidiInput::getAvailableDevices())  knownMidiDevices.add ("i " + d.name + "|" + d.identifier);
    for (const auto& d : MidiOutput::getAvailableDevices()) knownMidiDevices.add ("o " + d.name + "|" + d.identifier);

    // Backing tracks: WAV, AIFF, FLAC, Ogg and MP3, read ahead on their own thread.
    trackFormats.registerBasicFormats();

    /* Default from the machine rather than a fixed 4. Loading is mostly waiting
       -- Wine starting, a plugin reading its own files -- so the useful number
       is "how many can be in flight", not "how many cores are free". Measured
       on a 16-core/32-thread machine with 7 bridged plugins: at 4, the fifth
       waited 11 s for a slot; at 8 and at 12 they all started at once and the
       last was ready in the time the slowest single plugin took. Half the
       hardware threads, so a 4-core laptop still gets 4 and does not thrash. */
    const int defaultLoads = jlimit (4, 12, SystemStats::getNumCpus() / 2);
    loaderThreadCount = jlimit (1, 16, settings.getIntValue ("parallelLoads", defaultLoads));
    bridgedParallel   = jlimit (1, 16, settings.getIntValue ("parallelBridgedLoads", loaderThreadCount));
    // Measured: two Kontakts starting together on a cold prefix both come up in the time
    // one takes (11 s for the pair instead of 19 s), so bridged loads run in parallel by
    // default; "bridgedColdStartSolo" starts the first one alone if a machine needs that.
    bridgedWarm = wineserverRunning() || ! settings.getBoolValue ("bridgedColdStartSolo", false);
    for (int i = 0; i < loaderThreadCount; ++i)
        loaderThreads.emplace_back ([this] { loaderThreadFunc(); });

    loadSetup (Setup::makeDefault());
    startTimer (750);
}

Engine::~Engine()
{
    *stillHere = false;
    if (matchPool != nullptr) matchPool->removeAllJobs (true, -1);      // an instrument being measured is waited for, never killed: a second or two
    matchPool.reset();
    stopTimer();
    cancelPendingUpdate();
    midiDeviceList.reset();
    midi2.reset();
    clockInPort.reset();       // no more ticks into an engine on its way out
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (this);
    deviceManager.removeChangeListener (this);
    /* No capture: whatever was worth saving was saved by the window on its
       way out, and the model dies with this object. Bounded, because a quit
       that waits on every host that has stopped answering is a quit that
       takes minutes. */
    teardownRuntimes (false, 6000);

    {
        std::unique_ptr<SongPlayer> gone;
        { const ScopedLock sl (lock); gone = std::move (player); }
    }

    // Stop the loader: drop queued jobs, cut short a load in progress, join.
    {
        std::lock_guard<std::mutex> l (loaderMutex);
        loaderQuit.store (true);
        loadQueue.clear();
        for (auto* p : loadsInProgress) p->shutdown();
    }
    loaderCv.notify_all();
    for (auto& t : loaderThreads) if (t.joinable()) t.join();
    for (auto& r : loadResults)
        if (r.plugin != nullptr) r.plugin->shutdown();
}

void Engine::restartAudioDevice()
{
    auto setup = deviceManager.getAudioDeviceSetup();
    deviceManager.closeAudioDevice();
    deviceManager.setAudioDeviceSetup (setup, true);
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        deviceManager.restartLastAudioDevice();
}

/* Reopen audio, pressed in Audio...: the devices as they were chosen, not as
   they happen to be open. An input left out because it kept stopping the
   sound, or because it was unplugged, is not in the open setup any more;
   reopening that setup would never try it again, and saving the result (a
   click in the window is someone choosing) would forget it was ever chosen. */
void Engine::reopenAudioAsChosen()
{
    auto setup = deviceManager.getAudioDeviceSetup();
    std::unique_ptr<XmlElement> saved (settings.getXmlValue ("audioDeviceState"));
    const auto chosenIn = saved != nullptr ? saved->getStringAttribute ("audioInputDeviceName") : String();
    const bool chosen = chosenIn.isNotEmpty() && saved->getStringAttribute ("audioDeviceInChans", "11").containsChar ('1')
                        && saved->getStringAttribute ("deviceType") == deviceManager.getCurrentAudioDeviceType();
    if (chosen && setup.inputDeviceName.isEmpty())
    {
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == deviceManager.getCurrentAudioDeviceType())
            {
                t->scanForDevices();
                if (t->getDeviceNames (true).contains (chosenIn))
                {
                    setup.inputDeviceName = chosenIn;
                    if (saved->hasAttribute ("audioDeviceInChans"))
                    {
                        setup.inputChannels.parseString (saved->getStringAttribute ("audioDeviceInChans"), 2);
                        setup.useDefaultInputChannels = false;
                    }
                }
            }
    }
    benchedInput = {};
    awayInput = {};
    // Whatever opens now, a missing input is not a choice of no input: not saved as one.
    if (chosen) keepChosenInputUntil = Time::getMillisecondCounter() + 5000;
    deviceManager.closeAudioDevice();
    deviceManager.setAudioDeviceSetup (setup, true);
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        deviceManager.restartLastAudioDevice();
}

#if JUCE_LINUX
namespace
{
    /** A JACK device that never says its buffer is zero samples.

        PipeWire's JACK reports a buffer of 0 for a moment while StageRig's ports
        are linked again (an input switched off, a buffer size changed). JUCE
        splits every block into pieces of the size read at start, and pieces of
        none never finish a block: the audio thread spun for ever, holding the
        lock the screen then waited on, and the rig froze with the sound gone.
        The last real size stands in, or the size asked for. */
    class SteadyBufferDevice final : public AudioIODevice, private AudioIODeviceCallback
    {
    public:
        /** `plain`, when given, turns the device's own error on opening into words for a player. */
        explicit SteadyBufferDevice (std::unique_ptr<AudioIODevice> realDevice, std::function<String (const String&)> plain = {})
            : AudioIODevice (realDevice->getName(), realDevice->getTypeName()), real (std::move (realDevice)), plainError (std::move (plain)) {}

        ~SteadyBufferDevice() override { real->close(); }

        AudioIODevice& inner() noexcept { return *real; }

        StringArray getOutputChannelNames() override                 { return real->getOutputChannelNames(); }
        StringArray getInputChannelNames() override                  { return real->getInputChannelNames(); }
        std::optional<BigInteger> getDefaultOutputChannels() const override { return real->getDefaultOutputChannels(); }
        std::optional<BigInteger> getDefaultInputChannels() const override  { return real->getDefaultInputChannels(); }
        Array<double> getAvailableSampleRates() override             { return real->getAvailableSampleRates(); }
        Array<int> getAvailableBufferSizes() override
        {
            auto sizes = real->getAvailableBufferSizes();
            sizes.removeAllInstancesOf (0);
            if (sizes.isEmpty()) sizes.add (getCurrentBufferSizeSamples());
            return sizes;
        }
        int getDefaultBufferSize() override                          { return steady (real->getDefaultBufferSize()); }

        String open (const BigInteger& ins, const BigInteger& outs, double rate, int bufferSize) override
        {
            if (bufferSize > 0) requested = bufferSize;
            const auto error = real->open (ins, outs, rate, bufferSize);
            if (error.isEmpty() || ! plainError) return error;
            std::fprintf (stderr, "[audio] %s: %s\n", getName().toRawUTF8(), error.toRawUTF8());
            return plainError (error);
        }
        void close() override                                        { real->close(); }
        bool isOpen() override                                       { return real->isOpen(); }

        void start (AudioIODeviceCallback* cb) override
        {
            if (cb == nullptr) { stop(); return; }
            if (client.load() != nullptr && client.load() != cb) real->stop();   // so the new one hears it start
            client.store (cb);
            real->start (this);
        }
        void stop() override
        {
            real->stop();     // returns once no block is running
            client.store (nullptr);
        }
        /* JUCE's ALSA device says it is not playing for good once any call in
           its loop has failed -- an underrun among them, which the next line
           there recovers from, the sound carrying on. Taken at its word, one
           underrun had the audio watch close and open the interface: a
           dropout for nothing, and the opening over and over that locks up a
           USB keyboard's audio. For ALSA (the device given `plain`), started
           and open is playing; a loop that has really ended stops calling,
           which the watch sees for itself. */
        bool isPlaying() override
        {
            if (client.load() == nullptr) return false;
            return plainError ? real->isOpen() : real->isPlaying();
        }
        String getLastError() override                               { return real->getLastError(); }

        int getCurrentBufferSizeSamples() override                   { return steady (real->getCurrentBufferSizeSamples()); }
        double getCurrentSampleRate() override                       { return real->getCurrentSampleRate(); }
        int getCurrentBitDepth() override                            { return real->getCurrentBitDepth(); }
        BigInteger getActiveOutputChannels() const override          { return real->getActiveOutputChannels(); }
        BigInteger getActiveInputChannels() const override           { return real->getActiveInputChannels(); }
        int getOutputLatencyInSamples() override                     { return real->getOutputLatencyInSamples(); }
        int getInputLatencyInSamples() override                      { return real->getInputLatencyInSamples(); }
        AudioWorkgroup getWorkgroup() const override                 { return real->getWorkgroup(); }
        bool hasControlPanel() const override                        { return real->hasControlPanel(); }
        bool showControlPanel() override                             { return real->showControlPanel(); }
        bool setAudioPreprocessingEnabled (bool b) override          { return real->setAudioPreprocessingEnabled (b); }
        int getXRunCount() const noexcept override                   { return real->getXRunCount(); }

    private:
        int steady (int reported)
        {
            if (reported > 0) { lastGood = reported; return reported; }
            if (lastGood > 0) return lastGood;
            return requested > 0 ? requested : 1024;
        }

        // The real device calls these; they go on to the manager, naming this device.
        void audioDeviceAboutToStart (AudioIODevice*) override
        {
            if (auto* cb = client.load()) cb->audioDeviceAboutToStart (this);
        }
        void audioDeviceStopped() override
        {
            if (auto* cb = client.load()) cb->audioDeviceStopped();
        }
        void audioDeviceError (const String& message) override
        {
            if (auto* cb = client.load()) cb->audioDeviceError (message);
        }
        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                               int numSamples, const AudioIODeviceCallbackContext& context) override
        {
            if (auto* cb = client.load(); cb != nullptr && numSamples > 0)
                cb->audioDeviceIOCallbackWithContext (in, numIn, out, numOut, numSamples, context);
            else
                for (int c = 0; c < numOut; ++c)
                    if (out[c] != nullptr) FloatVectorOperations::clear (out[c], jmax (0, numSamples));
        }

        std::unique_ptr<AudioIODevice> real;
        std::function<String (const String&)> plainError;
        std::atomic<AudioIODeviceCallback*> client { nullptr };
        std::atomic<int> lastGood { 0 };
        int requested = 0;
    };

    /** ALSA as StageRig offers it: each sound card's own devices, once each,
        by a plain name ("SL — USB Audio"), and always the direct one behind it
        (hw:CARD=...,DEV=...).

        ALSA itself lists a card a dozen ways -- front, surround 2.1 to 7.1,
        S/PDIF, dmix, dsnoop, "plug" conversions, the USB stream, and its
        default -- and, besides, "default", "pipewire" and "pulse", which lead
        back into PipeWire: its input has crashed StageRig in libasound, and
        opening it with PipeWire stuck hung StageRig at start. Nobody can be
        expected to pick the right one; on a stage the right one is the card
        itself, with nothing in between, so that is the only one shown. */
    class CardInputsAlsa : public AudioIODeviceType
    {
    public:
        explicit CardInputsAlsa (std::unique_ptr<AudioIODeviceType> real)
            : AudioIODeviceType (real->getTypeName()), alsa (std::move (real)) {}

        void scanForDevices() override
        {
            cardsSeen = cardList();
            alsa->scanForDevices();
            inputs.clear();
            outputs.clear();
            const auto direct = directDevices();
            for (bool input : { false, true })
            {
                auto& list = input ? inputs : outputs;
                const auto juceNames = alsa->getDeviceNames (input);
                for (const auto& d : direct)
                    if (juceNames.contains (d.juceName) && suitable (d, input))
                        list.push_back (d);
                // A USB interface first: what ALSA opens when nothing is chosen yet.
                std::stable_sort (list.begin(), list.end(), [] (const Direct& x, const Direct& y) { return isUsb (x.card) && ! isUsb (y.card); });
            }
        }

        StringArray getDeviceNames (bool wantInputNames) const override
        {
            StringArray names;
            for (const auto& d : wantInputNames ? inputs : outputs) names.add (d.name);
            return names;
        }

        int getDefaultDeviceIndex (bool) const override { return 0; }

        int getIndexOfDevice (AudioIODevice* device, bool asInput) const override
        {
            if (auto* wrapped = dynamic_cast<SteadyBufferDevice*> (device)) device = &wrapped->inner();
            const int i = alsa->getIndexOfDevice (device, asInput);
            if (i < 0) return i;
            const auto juceName = alsa->getDeviceNames (asInput)[i];
            const auto& list = asInput ? inputs : outputs;
            for (size_t k = 0; k < list.size(); ++k)
                if (list[k].juceName == juceName) return (int) k;
            return -1;
        }

        bool hasSeparateInputsAndOutputs() const override { return true; }

        AudioIODevice* createDevice (const String& outputName, const String& inputName) override
        {
            const auto* out = find (outputs, outputName);
            const auto* in  = find (inputs, inputName);
            if ((outputName.isNotEmpty() && out == nullptr) || (inputName.isNotEmpty() && in == nullptr))
                return nullptr;

            /* The cards are asked for from PipeWire first, which closes them. JUCE
               opens an ALSA device waiting until it is free, on the message
               thread: a card PipeWire still had open froze the Audio window (and
               the rig) for good. One still busy after that is not opened at all;
               the audio watch tries again. */
            Array<int> cards;
            if (out != nullptr) cards.addIfNotAlreadyThere (out->card);
            if (in != nullptr)  cards.addIfNotAlreadyThere (in->card);
            if (const auto busy = DeviceReservation::holdOnly (cards); ! busy.isEmpty())
            {
                StringArray which;
                for (int card : busy) which.add (String (card));
                std::fprintf (stderr, "[audio] sound card %s still in use by another application; not opened\n", which.joinIntoString (", ").toRawUTF8());
                return nullptr;
            }
            std::unique_ptr<AudioIODevice> d (alsa->createDevice (out != nullptr ? out->juceName : String(), in != nullptr ? in->juceName : String()));
            if (d == nullptr) return nullptr;
            const int card = out != nullptr ? out->card : in->card;
            const String name = out != nullptr ? out->name : in->name;
            return new SteadyBufferDevice (std::move (d), [card, name] (const String& e) { return plainError (e, card, name); });
        }

        /** A card plugged in or taken out since the last look: the list is made
            again (ALSA tells nobody), so the Audio window shows what is there and
            the audio watch finds an interface switched back on. Only a card
            coming is announced: JUCE, told its open device has gone, would open
            another interface in its place. Cheap enough for every watch tick
            (one small file); the full scan, which asks every card, only then. */
        bool cardsChanged (const String& openOutput)
        {
            if (cardList() == cardsSeen) return false;
            const auto before = outputs.size() + inputs.size();
            StringArray had;
            for (const auto& d : outputs) had.add (d.name);
            for (const auto& d : inputs)  had.add (d.name);
            scanForDevices();
            bool added = outputs.size() + inputs.size() > before;
            for (const auto& d : outputs) added = added || ! had.contains (d.name);
            for (const auto& d : inputs)  added = added || ! had.contains (d.name);
            /* Told while its open device is not in the list (gone), JUCE would open
               another interface in its place: then only the audio watch acts. */
            if (added && (openOutput.isEmpty() || find (outputs, openOutput) != nullptr)) callDeviceChangeListeners();
            return true;
        }

        /** The name shown now for a device saved under any older name: one of
            ALSA's other names for the same card ("SL; USB Stream Output", the
            card's front or surround device...) becomes that card's direct
            device. Empty when the card is not there. */
        String currentNameFor (const String& saved, bool input) const
        {
            const auto& list = input ? inputs : outputs;
            if (find (list, saved) != nullptr) return saved;
            const int card = cardOf (saved);
            for (const auto& d : list)
                if (d.juceName == saved || (card >= 0 && d.card == card)) return d.name;
            return {};
        }

    private:
        struct Direct { String name, juceName; int card = -1, device = -1; };

        /** A device fit for a rig: not a monitor's HDMI sound, nor a digital
            S/PDIF socket, which a keyboard player never plugs into and which
            ALSA lists beside the analog outputs under the same card name. */
        static bool isUsb (int card) { return File ("/proc/asound/card" + String (card) + "/usbid").existsAsFile(); }

        static bool suitable (const Direct& d, bool input)
        {
            const File info ("/proc/asound/card" + String (d.card) + "/pcm" + String (d.device) + (input ? "c" : "p") + "/info");
            if (! info.existsAsFile()) return false;      // the card has no such direction
            const auto id = info.loadFileAsString().fromFirstOccurrenceOf ("id:", false, false)
                                .upToFirstOccurrenceOf ("\n", false, false).trim().toLowerCase();
            // STAGERIG_TEST_ALSA_ALL: for trying the ALSA paths on a monitor's sound, away from the rig's interface.
            if (std::getenv ("STAGERIG_TEST_ALSA_ALL") == nullptr)
                for (auto* digital : { "hdmi", "digital", "iec958", "spdif", "s/pdif", "displayport" })
                    if (id.contains (digital)) return false;
            return true;
        }

        static const Direct* find (const std::vector<Direct>& list, const String& name)
        {
            if (name.isEmpty()) return nullptr;
            for (const auto& d : list) if (d.name == name) return &d;
            return nullptr;
        }

        template <typename Fn>
        static void forEachHint (Fn&& fn)
        {
            void** hints = nullptr;
            if (snd_device_name_hint (-1, "pcm", &hints) != 0) return;
            for (auto** h = hints; *h != nullptr; ++h)
            {
                auto text = [h] (const char* key)
                {
                    char* v = snd_device_name_get_hint (*h, key);
                    const String r (CharPointer_UTF8 (v != nullptr ? v : ""));
                    ::free (v);
                    return r;
                };
                fn (text ("NAME"), text ("DESC"));
            }
            snd_device_name_free_hint (hints);
        }

        static int cardIndex (const String& alsaId)
        {
            const auto cardId = alsaId.fromFirstOccurrenceOf ("CARD=", false, false).upToFirstOccurrenceOf (",", false, false);
            return cardId.isEmpty() ? -1 : snd_card_get_index (cardId.toRawUTF8());
        }

        /** Every card's direct devices: "SL — USB Audio" for hw:CARD=SL,DEV=0,
            from the first line of ALSA's description ("SL, USB Audio"). */
        static std::vector<Direct> directDevices()
        {
            std::vector<Direct> out;
            forEachHint ([&out] (const String& id, const String& desc)
            {
                if (! id.startsWith ("hw:CARD=")) return;
                Direct d;
                d.juceName = desc.replace ("\n", "; ");
                const auto first = desc.upToFirstOccurrenceOf ("\n", false, false);
                d.name = first.replaceFirstOccurrenceOf (", ", String (CharPointer_UTF8 (" \xe2\x80\x94 ")));
                d.card = cardIndex (id);
                d.device = id.fromLastOccurrenceOf ("DEV=", false, false).getIntValue();
                for (const auto& o : out) if (o.name == d.name) d.name << " (" << id.fromLastOccurrenceOf ("DEV=", false, false) << ")";
                out.push_back (d);
            });
            return out;
        }

        /** The card behind any name ALSA (as JUCE shows it) gives one of its devices. */
        static int cardOf (const String& juceName)
        {
            String bare = juceName;
            if (bare.endsWithChar (')'))
                if (const int open = bare.lastIndexOf (" ("); open > 0
                    && bare.substring (open + 2, bare.length() - 1).containsOnly ("0123456789"))
                    bare = bare.substring (0, open);
            int card = -1;
            forEachHint ([&] (const String& id, const String& desc)
            {
                if (card < 0 && id.contains ("CARD=") && desc.replace ("\n", "; ") == bare) card = cardIndex (id);
            });
            return card;
        }

        static String cardList() { return File ("/proc/asound/cards").loadFileAsString(); }

        /** A card's name as its maker gives it ("Saffire 6 USB"), from the kernel's list. */
        static String cardName (int card)
        {
            for (const auto& line : StringArray::fromLines (cardList()))
                if (line.trim().startsWith (String (card) + " [") && line.contains (" - "))
                    return line.fromFirstOccurrenceOf (" - ", false, false).trim();
            return tr ("card {n}", { { "n", String (card) } });
        }

        /** ALSA's words for why a card did not open, in a player's. */
        static String plainError (const String& error, int card, const String& name)
        {
            const auto e = error.toLowerCase();
            if (e.contains ("no space left on device"))
            {
                /* The kernel's "not enough bandwidth": a USB socket group has room
                   for so much audio at once, and another USB audio device on the
                   same group is using it. Which one, by its bus. */
                const auto bus = File ("/proc/asound/card" + String (card) + "/usbbus").loadFileAsString().upToFirstOccurrenceOf ("/", false, false).trim();
                StringArray others;
                if (bus.isNotEmpty())
                    for (const auto& dir : File ("/proc/asound").findChildFiles (File::findDirectories, false, "card*"))
                        if (dir.getFileName() != "card" + String (card)
                            && dir.getChildFile ("usbbus").loadFileAsString().upToFirstOccurrenceOf ("/", false, false).trim() == bus)
                            others.add (cardName (dir.getFileName().substring (4).getIntValue()));
                const auto who = others.isEmpty() ? tr ("another USB device") : others.joinIntoString (" " + tr ("and") + " ");
                return tr ("{name} has no room on its USB connection for its sound: {other} shares the same group of USB "
                           "sockets and is using it. Plug {name} into a socket of another group (on many computers, the "
                           "front sockets, or another row at the back), or switch {other} off. Then choose Reopen audio.", { { "name", name }, { "other", who } });
            }
            if (e.contains ("busy"))
                return tr ("{name} is in use by another application. Close it, or choose Reopen audio.", { { "name", name } });
            if (e.contains ("no such device") || e.contains ("no such file"))
                return tr ("{name} is not there: switched off or unplugged. Switch it on: StageRig reconnects by itself.", { { "name", name } });
            return tr ("{name} did not open ({why}).", { { "name", name }, { "why", error } });
        }

        std::unique_ptr<AudioIODeviceType> alsa;
        std::vector<Direct> inputs, outputs;
        String cardsSeen;
    };

    bool alsaCardsChanged (AudioIODeviceType* t, const String& openOutput)
    {
        if (auto* cards = dynamic_cast<CardInputsAlsa*> (t)) return cards->cardsChanged (openOutput);
        return false;
    }

    String alsaNameNow (AudioIODeviceType* t, const String& saved, bool input)
    {
        if (auto* cards = dynamic_cast<CardInputsAlsa*> (t)) return cards->currentNameFor (saved, input);
        return {};
    }


    /* Set when the sound system has stopped answering (see soundSystemAnswers). */
    std::atomic<bool> soundSystemStuck { false };

    /** Whether PipeWire's JACK (or a JACK server) answers within timeoutMs.

        A USB audio device that locks up (the SL73 has: "usb_set_interface
        failed (-110)") can leave PipeWire's session manager stuck in the kernel,
        and from then on every program asking PipeWire anything waits for good.
        StageRig asked on its message thread -- to start, and every few seconds
        to look for devices -- and never opened, or froze. It asks on a thread of
        its own now and stops waiting; one question left unanswered is not
        asked again until it is answered. */
    bool soundSystemAnswers (int timeoutMs)
    {
        static std::atomic<bool> asking { false };
        if (asking.load()) { soundSystemStuck = true; return false; }

        using OpenFn = void* (*) (const char*, int, int*, ...);
        using CloseFn = int (*) (void*);
        static OpenFn openClient = nullptr;
        static CloseFn closeClient = nullptr;
        if (openClient == nullptr)
        {
            void* lib = ::dlopen ("libjack.so.0", RTLD_NOW | RTLD_NOLOAD);
            if (lib == nullptr) lib = ::dlopen ("libjack.so.0", RTLD_NOW);
            if (lib == nullptr) return true;     // no JACK at all: nothing to wait on
            openClient = reinterpret_cast<OpenFn> (::dlsym (lib, "jack_client_open"));
            closeClient = reinterpret_cast<CloseFn> (::dlsym (lib, "jack_client_close"));
            if (openClient == nullptr || closeClient == nullptr) { openClient = nullptr; return true; }
        }

        auto answer = std::make_shared<std::atomic<int>> (0);     // 0 waiting, 1 answered
        asking = true;
        std::thread ([answer]
        {
            int status = 0;
            if (void* c = openClient ("StageRigProbe", 0x01 /* JackNoStartServer */, &status)) closeClient (c);
            answer->store (1);
            asking = false;
        }).detach();

        const auto until = Time::getMillisecondCounter() + (uint32) timeoutMs;
        while (answer->load() == 0 && Time::getMillisecondCounter() < until) Thread::sleep (10);
        const bool answered = answer->load() != 0;
        soundSystemStuck = ! answered;
        if (! answered) std::fprintf (stderr, "[audio] the sound system (PipeWire) is not answering\n");
        return answered;
    }

    /** JACK, with each device it makes wrapped in SteadyBufferDevice. */
    class SteadyBufferJack final : public AudioIODeviceType, private AudioIODeviceType::Listener
    {
    public:
        explicit SteadyBufferJack (std::unique_ptr<AudioIODeviceType> realType)
            : AudioIODeviceType (realType->getTypeName()), jack (std::move (realType))
        {
            jack->addListener (this);
        }
        ~SteadyBufferJack() override { jack->removeListener (this); }

        void scanForDevices() override
        {
            if (soundSystemAnswers (2000)) jack->scanForDevices();     // else the last lists stand
        }
        StringArray getDeviceNames (bool wantInputNames) const override { return jack->getDeviceNames (wantInputNames); }
        int getDefaultDeviceIndex (bool forInput) const override        { return jack->getDefaultDeviceIndex (forInput); }
        bool hasSeparateInputsAndOutputs() const override               { return jack->hasSeparateInputsAndOutputs(); }

        int getIndexOfDevice (AudioIODevice* device, bool asInput) const override
        {
            if (auto* d = dynamic_cast<SteadyBufferDevice*> (device)) device = &d->inner();
            return jack->getIndexOfDevice (device, asInput);
        }

        AudioIODevice* createDevice (const String& outputName, const String& inputName) override
        {
            if (! soundSystemAnswers (2000)) return nullptr;
            std::unique_ptr<AudioIODevice> d (jack->createDevice (outputName, inputName));
            return d != nullptr ? new SteadyBufferDevice (std::move (d)) : nullptr;
        }

    private:
        // JACK tells its listeners when ports are linked or unlinked; the manager listens here.
        void audioDeviceListChanged() override { callDeviceChangeListeners(); }

        std::unique_ptr<AudioIODeviceType> jack;
    };
}
#endif

void Engine::DeviceManager::createAudioDeviceTypes (OwnedArray<AudioIODeviceType>& types)
{
    AudioDeviceManager::createAudioDeviceTypes (types);
   #if JUCE_LINUX
    for (int i = 0; i < types.size(); ++i)
    {
        if (types[i]->getTypeName() == "ALSA")
        {
            std::unique_ptr<AudioIODeviceType> real (types.removeAndReturn (i));
            types.insert (i, new CardInputsAlsa (std::move (real)));
        }
        else if (types[i]->getTypeName() == "JACK")
        {
            std::unique_ptr<AudioIODeviceType> real (types.removeAndReturn (i));
            types.insert (i, new SteadyBufferJack (std::move (real)));
        }
    }
   #endif
}

/* The audio, watched so that it plays whatever happens to its devices.

   - A device switched off and on, or the sound system restarted: through
     PipeWire (JACK) a device that goes away takes StageRig's connections with it
     and nothing makes them again when it returns. StageRig keeps its choice and
     reopens the audio once the chosen devices have been back for a moment (all
     their ports there), within about three seconds of their return.
   - Audio that stops with the device still looking open (a stuck capture
     device holding up PipeWire's graph, an ALSA device whose thread gave up):
     the callbacks are counted, and three seconds without one is a stall.
   - A device back with fewer channels than chosen is not taken as back.
   - Reopening is tried again after 3, 6, 12 and then every 30 seconds while it
     fails, so a device that cannot open does not cut the sound every tick.
   - An input on another device than the output that keeps stalling the audio is
     left out, so the output plays on; Audio... or Reopen audio tries it again.
   Nothing is done while Audio... is open: the choice is being made there. */
/** Said in the status bar, and in the log with the time, for after the show. */
void Engine::sayAudio (const String& english, std::initializer_list<std::pair<const char*, String>> places)
{
    auto logged = english;
    for (const auto& [name, value] : places) logged = logged.replace ("{" + String (name) + "}", value);
    std::fprintf (stderr, "[audio-watch %s] %s\n", Time::getCurrentTime().toString (false, true, true, true).toRawUTF8(), logged.toRawUTF8());
    const auto text = tr (english, places);
    listeners.call ([text] (Listener& l) { l.statusMessage (text); });
}

void Engine::watchAudioDevice()
{
    const auto now = Time::getMillisecondCounter();
    if (now - lastAudioWatch < 1500) return;
    lastAudioWatch = now;
   #if JUCE_LINUX
    /* An interface plugged in or out: ALSA's list made again, the Audio window's
       with it -- whichever type is in use, so switching to ALSA finds the
       interfaces there now, not those there when StageRig started. */
    for (auto* t : deviceManager.getAvailableDeviceTypes())
        if (t->getTypeName() == "ALSA")
            alsaCardsChanged (t, deviceManager.getCurrentAudioDeviceType() == "ALSA" ? deviceManager.getAudioDeviceSetup().outputDeviceName : String());
   #endif
    noteDeviceXruns();
    // Someone is choosing in Audio...: the choice is theirs to make.
    if (audioWindowBusy()) { audioRetries = 0; audioRetryAt = 0; return; }

    /* The sound server changed its rate under the open device: PipeWire moves
       its graph to 44.1 kHz when nothing pins it (StageRig's takeover off) and
       something asks for that. The device keeps running, but the plugins were
       made ready for the old rate, so everything played out of tune and the
       MIDI clock ran slow. */
    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        const double running = d->getCurrentSampleRate(), prepared = sampleRate;
        rateMismatchLooks = running > 0.0 && prepared > 0.0 && std::abs (running - prepared) > 1.0 ? rateMismatchLooks + 1 : 0;
        if (rateMismatchLooks >= 2)          // twice, three seconds apart: not a device still starting
        {
            rateMismatchLooks = 0;
            /* Not opened again: a JACK device reports the rate it asked for while
               it starts, and the one it runs at only once running. The plugins
               are made ready again at the running rate, as the device stands. */
            deviceManager.removeAudioCallback (this);
            deviceManager.addAudioCallback (this);
            sayAudio ("Audio: the sound system changed to {rate} kHz, so StageRig made its plugins ready for that rate.", { { "rate", String (running / 1000.0, 1) } });
            return;
        }
    }

    std::unique_ptr<XmlElement> saved (settings.getXmlValue ("audioDeviceState"));
    if (saved == nullptr) return;
    const auto type    = saved->getStringAttribute ("deviceType");
    const auto outName = saved->getStringAttribute ("audioOutputDeviceName");
    const auto inName  = saved->getStringAttribute ("audioInputDeviceName");
    const bool hasInput = inName.isNotEmpty() && saved->getStringAttribute ("audioDeviceInChans", "11").containsChar ('1');
    auto bitsIn = [&saved] (const char* attr, int otherwise)
    {
        if (! saved->hasAttribute (attr)) return otherwise;
        BigInteger b; b.parseString (saved->getStringAttribute (attr), 2);
        return b.countNumberOfSetBits();
    };
    // In the chosen type's list, as last looked at.
    auto listed = [this, &type] (const String& name, bool input)
    {
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == type) return t->getDeviceNames (input).contains (name);
        return true;
    };
    // Looked at again. ALSA's is kept current above; JACK's can be asked without disturbing the open device.
    auto lookAgain = [this, &type]
    {
        if (type == "JACK")
            for (auto* t : deviceManager.getAvailableDeviceTypes())
                if (t->getTypeName() == "JACK") t->scanForDevices();
    };

    /* An input left out because it had gone (below): seen again for two looks,
       it is wanted again, and the device is opened with it. */
    if (awayInput.isNotEmpty())
    {
        if (awayInput != inName || ! hasInput) awayInput = {};          // another choice since
        else
        {
            if (++awayLooks % 4 == 0) lookAgain();
            awayBackTicks = listed (awayInput, true) ? awayBackTicks + 1 : 0;
            if (awayBackTicks >= 2)
            {
                sayAudio ("Audio: the input {input} is back. StageRig is opening it again.", { { "input", awayInput } });
                awayInput = {};
                awayBackTicks = 0;
            }
        }
    }
    bool wantsInput = hasInput && inName != benchedInput && inName != awayInput;

    auto* d = deviceManager.getCurrentAudioDevice();
    const auto open = deviceManager.getAudioDeviceSetup();
    const auto calls = audioCallbacks.load (std::memory_order_relaxed);
    const bool moving = calls != lastAudioCallbacks;
    lastAudioCallbacks = calls;

    String missing;
    bool stalled = false;
    if (d == nullptr || ! d->isOpen() || ! d->isPlaying())
        missing = outName.isNotEmpty() ? outName : tr ("the sound system");
    else if (type == "JACK" || type == "ALSA")
    {
        const int wantOut = jmin (bitsIn ("audioDeviceOutChans", 2), d->getOutputChannelNames().size());
        const int wantIn  = jmin (bitsIn ("audioDeviceInChans", 2), d->getInputChannelNames().size());
        if (d->getTypeName() != type)
            missing = outName;
        else if (outName.isNotEmpty() && (open.outputDeviceName != outName || d->getActiveOutputChannels().countNumberOfSetBits() < jmax (1, wantOut)))
            missing = outName;
        else if (wantsInput && (open.inputDeviceName != inName || d->getActiveInputChannels().countNumberOfSetBits() < jmax (1, wantIn)))
            missing = inName;
    }
    if (missing.isEmpty() && d != nullptr && ! moving && now - audioStartedAt.load() > 3000)
    {
        missing = open.outputDeviceName.isNotEmpty() ? open.outputDeviceName : d->getName();
        stalled = true;
    }

    // Just reopened and not yet heard from: neither back nor gone yet.
    if (missing.isEmpty() && audioGone.isNotEmpty() && ! moving) return;

    if (missing.isEmpty())
    {
        if (audioGone.isNotEmpty())
        {
            sayAudio ("{device} is back: sound restored.", { { "device", audioGone } });
            // A restarted sound system has forgotten the buffer it was held at.
            if (type == "JACK" && settings.getBoolValue ("pipewireTakeover", true))
                LowLatency::forceClock (settings.getIntValue ("pipewireQuantum", 128), 48000);
        }
        audioGone = {};
        audioWhyNot = {};
        audioRetries = 0;
        audioRetryAt = 0;
        audioPresentTicks = 0;
        inputGoneTicks = 0;
        return;
    }

    // What is there now.
    lookAgain();
    const bool outPresent = outName.isEmpty() || listed (outName, false);

    /* The output is there and the input is not: the sound must not wait for a
       microphone's interface. Left out after two looks, said, and opened
       again when it is back (above). */
    bool inputJustLeft = false;
    if (outPresent && wantsInput && inName != outName && ! listed (inName, true))
    {
        if (++inputGoneTicks < 2) return;
        inputGoneTicks = 0;
        awayInput = inName;
        awayBackTicks = awayLooks = 0;
        wantsInput = false;
        inputJustLeft = true;
        audioGone = missing;
        sayAudio ("Audio: the input {input} has gone, so StageRig plays on without it, and opens it again when it is back.", { { "input", inName } });
    }
    else inputGoneTicks = 0;
    const bool present = outPresent && (! wantsInput || listed (inName, true));

    if (audioGone != missing)
    {
        audioGone = missing;
        // Still there and silent is stopped; not there is gone, whichever way it was noticed.
        sayAudio (stalled && present ? "Audio: {device} stopped playing. StageRig is reopening it."
                                     : "Audio: {device} has gone. Switch it back on: StageRig reconnects by itself.", { { "device", missing } });
    }
   #if JUCE_LINUX
    if (soundSystemStuck.load())
    {
        if (! audioSaidStuck)
            sayAudio ("Audio: the computer's sound system has stopped answering. This happens when a USB audio "
                      "device locks up: switch {device} off and on, or unplug it for a few seconds. StageRig carries on by itself.",
                      { { "device", outName.isNotEmpty() ? outName : tr ("your audio interface") } });
        audioSaidStuck = true;
        return;
    }
    audioSaidStuck = false;
   #endif
    audioPresentTicks = present ? audioPresentTicks + 1 : 0;
    if (! present || (! stalled && ! inputJustLeft && audioPresentTicks < 2)) return;      // back a moment, with all its ports
    if (now < audioRetryAt) return;
    // Twice at each wait, then longer: 3, 3, 6, 6, 12, 12... to thirty seconds.
    audioRetryAt = now + (uint32) jmin (30000, 3000 << jmin (audioRetries / 2, 4));
    ++audioRetries;

    // An input on another device that keeps stalling the audio is left out, so the output plays on.
    String leaveOut;
    if (stalled && audioRetries >= 3 && wantsInput && inName != outName)
    {
        benchedInput = leaveOut = inName;
        sayAudio ("Audio: the input {input} keeps stopping the sound, so StageRig plays on without it. "
                  "Reopen audio in Audio... tries it again.", { { "input", inName } });
    }

   #if JUCE_LINUX
    /* Open, answering, and no sound asked for after three reopenings: the
       computer's sound system has stopped running its audio (PipeWire's clock
       wedged, as after a USB device's lock-up). Opening it again does
       nothing; starting it again does, and takes a few seconds -- the JACK
       device drops out and is gone back to as for any restart. Once in ten
       minutes at most, and not when it is the output's own input holding
       things up (left out just above). */
    if (type == "JACK" && stalled && audioRetries == 4 && settings.getBoolValue ("restartSoundSystem", true)
        && (soundSystemRestartedAt == 0 || now - soundSystemRestartedAt > 600000))
    {
        soundSystemRestartedAt = now;
        ChildProcess restart;
        if (restart.start (StringArray { "systemctl", "--user", "restart", "pipewire.service", "pipewire-pulse.service", "wireplumber.service" }, 0))
        {
            sayAudio ("Audio: the computer's sound system has stopped running. StageRig is starting it again: "
                      "the sound is back in a few seconds.");
            audioRetryAt = now + 4000;
            return;
        }
        sayAudio ("Audio: the computer's sound system has stopped running, and StageRig could not start it again. "
                  "Log out and in again, or restart the computer.");
    }
    /* An interface that is there and will not play, three times running:
       asking a USB keyboard's audio over and over is what locks it up, and
       switching it off and on is what clears it. */
    if (type == "ALSA" && audioRetries == 3 && audioWhyNot.isEmpty())
        sayAudio ("Audio: {device} is connected but will not play. Switch it off and on, or unplug it for a few seconds: "
                  "StageRig keeps trying.", { { "device", missing } });
   #endif

    if (type != "JACK" && type != "ALSA")
    {
        restartAudioDevice();
        return;
    }
    // As chosen, channels included: the open device's own have gone with the ports.
    auto setup = open;
    setup.outputDeviceName = outName;
    setup.inputDeviceName = (wantsInput && leaveOut.isEmpty()) ? inName : String();
    if (saved->hasAttribute ("audioDeviceInChans") && setup.inputDeviceName.isNotEmpty())
    {
        setup.inputChannels.parseString (saved->getStringAttribute ("audioDeviceInChans"), 2);
        setup.useDefaultInputChannels = false;
    }
    else if (setup.inputDeviceName.isEmpty())
    {
        setup.inputChannels.clear();
        setup.useDefaultInputChannels = false;
    }
    if (saved->hasAttribute ("audioDeviceOutChans"))
    {
        setup.outputChannels.parseString (saved->getStringAttribute ("audioDeviceOutChans"), 2);
        setup.useDefaultOutputChannels = false;
    }
    else
        setup.useDefaultOutputChannels = true;
    if (saved->hasAttribute ("audioDeviceRate")) setup.sampleRate = saved->getDoubleAttribute ("audioDeviceRate");
    if (saved->hasAttribute ("audioDeviceBufferSize")) setup.bufferSize = saved->getIntAttribute ("audioDeviceBufferSize");
    if (deviceManager.getCurrentAudioDeviceType() != type)
        deviceManager.setCurrentAudioDeviceType (type, true);
    std::fprintf (stderr, "[audio-watch] reopening: out '%s', in '%s' (attempt %d)\n",
                  setup.outputDeviceName.toRawUTF8(), setup.inputDeviceName.toRawUTF8(), audioRetries);
    deviceManager.closeAudioDevice();
    // Why it did not open, said once in a player's words (the ALSA type gives them).
    if (const auto why = deviceManager.setAudioDeviceSetup (setup, true); why.isNotEmpty() && why != audioWhyNot)
    {
        audioWhyNot = why;
        if (type == "ALSA") sayAudio ("Audio: {why}", { { "why", why } });
    }
    lastAudioWatch = Time::getMillisecondCounter();
}

/** The device's underruns since the last look (the buffer ran dry: too small
    for a busy moment), counted for the status bar and written in the log, at
    most a line every ten seconds, for after the show. */
void Engine::noteDeviceXruns()
{
    auto* d = deviceManager.getCurrentAudioDevice();
    if (d == nullptr) { lastXruns = deviceXruns.load(); lastDeviceError = {}; return; }
    /* An error the device met and played on from (JUCE's ALSA keeps the last
       one for good; an underrun's is "Broken pipe"): written down once. */
    if (const auto err = d->getLastError(); err != lastDeviceError)
    {
        lastDeviceError = err;
        if (err.isNotEmpty() && d->isPlaying())
            std::fprintf (stderr, "[audio-watch %s] %s reported \"%s\" and plays on\n",
                          Time::getCurrentTime().toString (false, true, true, true).toRawUTF8(), d->getName().toRawUTF8(), err.toRawUTF8());
    }
    const int n = deviceXruns.load();
    const auto now = Time::getMillisecondCounter();
    if (n > lastXruns && now - xrunsSaidAt > 10000)
    {
        std::fprintf (stderr, "[audio-watch %s] %d underrun%s on %s (%d samples at %.0f Hz; the device's own count %d): %d since the start\n",
                      Time::getCurrentTime().toString (false, true, true, true).toRawUTF8(), n - lastXruns, n - lastXruns == 1 ? "" : "s",
                      d->getName().toRawUTF8(), d->getCurrentBufferSizeSamples(), d->getCurrentSampleRate(), d->getXRunCount(), n);
        lastXruns = n;
        xrunsSaidAt = now;
    }
}

void Engine::changeListenerCallback (ChangeBroadcaster*)
{
    // Off ALSA: the sound cards StageRig asked PipeWire for are its again.
    if (deviceManager.getCurrentAudioDeviceType() != "ALSA") DeviceReservation::releaseAll();

    /* The choice is kept as made. Saved while someone is choosing in Audio...
       (a click there within the minute), or when StageRig opens channels for an input or output itself with
       the chosen devices all there. Never while one has gone: the open device
       has lost those channels, or JUCE has fallen back to other devices, and
       saving either would forget the choice the watchdog goes back to. */
    bool complete = deviceManager.getCurrentAudioDevice() != nullptr;
    if (complete && ! audioWindowBusy())
    {
        std::unique_ptr<XmlElement> saved (settings.getXmlValue ("audioDeviceState"));
        const auto s = deviceManager.getAudioDeviceSetup();
        if (saved != nullptr)
        {
            const auto type = saved->getStringAttribute ("deviceType");
            if (type != deviceManager.getCurrentAudioDeviceType()
                || saved->getStringAttribute ("audioOutputDeviceName") != s.outputDeviceName
                || (saved->getStringAttribute ("audioInputDeviceName").isNotEmpty()
                    && saved->getStringAttribute ("audioInputDeviceName") != s.inputDeviceName))
                complete = false;       // other devices than the chosen ones: a fallback
            // Fewer channels open than chosen: a device back only in part.
            if (auto* d = deviceManager.getCurrentAudioDevice(); complete && d != nullptr)
            {
                auto chosenBits = [&saved] (const char* attr, int otherwise)
                {
                    if (! saved->hasAttribute (attr)) return otherwise;
                    BigInteger b; b.parseString (saved->getStringAttribute (attr), 2);
                    return b.countNumberOfSetBits();
                };
                if (d->getActiveOutputChannels().countNumberOfSetBits() < jmin (chosenBits ("audioDeviceOutChans", 1), d->getOutputChannelNames().size())
                    || (s.inputDeviceName.isNotEmpty()
                        && d->getActiveInputChannels().countNumberOfSetBits() < jmin (chosenBits ("audioDeviceInChans", 0), d->getInputChannelNames().size())))
                    complete = false;
            }
        }
        if (complete && deviceManager.getCurrentAudioDeviceType() == "JACK")
            for (auto* t : deviceManager.getAvailableDeviceTypes())
                if (t->getTypeName() == "JACK")
                {
                    t->scanForDevices();
                    if ((s.outputDeviceName.isNotEmpty() && ! t->getDeviceNames (false).contains (s.outputDeviceName))
                        || (s.inputDeviceName.isNotEmpty() && ! t->getDeviceNames (true).contains (s.inputDeviceName)))
                        complete = false;
                }
    }
    // Just after Reopen audio: the chosen input not having opened is not a choice of none.
    if (complete && keepChosenInputUntil != 0 && Time::getMillisecondCounter() < keepChosenInputUntil
        && deviceManager.getAudioDeviceSetup().inputDeviceName.isEmpty())
        complete = false;
    if (complete)
        if (auto xml = deviceManager.createStateXml())
        {
            // Which MIDI inputs are open is the engine's to say (openMidiDevices), never JUCE's from here.
            xml->deleteAllChildElementsWithTagName ("MIDIINPUT");
            settings.setValue ("audioDeviceState", xml.get());
        }
    settings.saveIfNeeded();

    // Said once, where it will be seen: the Audio window repeats it for as long as it is true.
    const auto warnings = deviceWarnings();
    if (warnings != lastDeviceWarnings)
    {
        lastDeviceWarnings = warnings;
        if (! warnings.isEmpty())
            listeners.call ([w = warnings.joinIntoString ("  ")] (Listener& l) { l.statusMessage (tr ("Audio: {warnings}", { { "warnings", w } })); });
    }
}

/** Whether two of PipeWire's device names are the same card: "Saffire 6 Analog
    Stereo" and "Saffire 6 Analog Surround 4.0" are, the name less its last
    "Analog ..." or "Digital ..." part being the card. */
static bool sameCard (const String& a, const String& b)
{
    auto card = [] (const String& n)
    {
        for (auto* kind : { " Analog ", " Digital ", " Pro " })
            if (const int i = n.lastIndexOf (kind); i > 0) return n.substring (0, i);
        return n;
    };
    return card (a) == card (b);
}

StringArray Engine::deviceWarnings (bool withRealtime) const
{
    StringArray out;
    auto* d = deviceManager.getCurrentAudioDevice();
    if (d == nullptr) return out;
    const auto s = deviceManager.getAudioDeviceSetup();

    /* A hardware interface driven directly, with nothing between it and this
       process: the two settings that are easy to pick and sound like a broken
       cable. 48 samples is one USB packet -- a full-speed interface cannot
       keep that up -- and an input on another device is a second clock, so
       the two drift and the stream resyncs with a crackle. */
    if (withRealtime && ! audioThreadRealtime.load())
        out.add (tr ("the audio thread could not be made realtime: {hint}", { { "hint", LowLatency::realtimeSchedulingHint() } }));
    if (d->getTypeName() == "ALSA" && d->getCurrentBufferSizeSamples() < 128)
        out.add (tr ("{n}-sample buffer on a direct ALSA device: expect dropouts and crackle. 256 is safe on a USB interface, 128 on a good PCI one.", { { "n", String (d->getCurrentBufferSizeSamples()) } }));

    /* Two devices are two clocks. Directly on ALSA they drift apart; through
       PipeWire (JACK) one drives and the other is resampled to follow it, which a
       USB device, a keyboard's audio above all, does with crackles at small
       buffers. Both names are a whole device ("Saffire 6 Analog Stereo" and
       "... Analog Surround 4.0" are the same card's two sides, so compare the
       card part too). */
    if (s.inputDeviceName.isNotEmpty() && s.inputChannels.countNumberOfSetBits() > 0
        && s.inputDeviceName != s.outputDeviceName
        && ! (d->getTypeName() == "JACK" && sameCard (s.inputDeviceName, s.outputDeviceName)))
        out.add (tr ("input ({input}) and output ({output}) are different devices, so two clocks "
                     "have to be kept together and the audio can crackle. Use one interface for both, or choose no input "
                     "if no audio input is used.", { { "input", s.inputDeviceName }, { "output", s.outputDeviceName } }));
    return out;
}

void Engine::notifyContent (int inputIndex, int program)
{
    if (isOutputAddress (inputIndex) || isSendAddress (inputIndex)) refreshRigPanelCCs();      // their knobs' controllers, as they now are

    if (isOutputAddress (inputIndex))
        listeners.call ([] (Listener& l) { l.outputsChanged(); });
    else if (isInputRackAddress (inputIndex))
        listeners.call ([=] (Listener& l) { l.inputEffectsChanged (inputFromRackAddress (inputIndex)); });
    else if (isSendAddress (inputIndex))
        listeners.call ([] (Listener& l) { l.sendsChanged(); });
    else
        listeners.call ([=] (Listener& l) { l.programContentChanged (inputIndex, program); });
}

//==============================================================================
// Setup
//==============================================================================
void Engine::loadSetup (Setup newSetup)
{
    partMutesForSong.clear();          // they name the old setup's parts
    ++songNumbering;
    {
        std::unique_ptr<SongPlayer> gone;
        { const ScopedLock sl (lock); gone = std::move (player); }
        trackSong = -1;
    }
    teardownRuntimes (false);     // their state would be thrown away with the setup on the next line
    setup = std::move (newSetup);
    setGap = -1;
    songInPlay = -1;                        // the set's position says which song, until one is selected
    currentScene = -1;
    // A setup with an audio input needs the device's inputs; a keyboard rig does not pay for them.
    for (auto& in : setup.inputs)
        if (in.isAudio()) { ensureAudioInputsOpen(); break; }
    int outChannels = 0;
    for (auto& o : setup.outputs) outChannels = jmax (outChannels, o.left + 1, o.right + 1);
    if (outChannels > 2) ensureAudioOutputsOpen (outChannels);
    // The MIDI and audio threads read the pedals' controllers from their own copies.
    for (int p = 0; p < numPedals; ++p)
    {
        pedalField ((Pedal) p) = jlimit (0, 127, pedalField ((Pedal) p));
        pedalCC[(size_t) p].store (pedalField ((Pedal) p), std::memory_order_relaxed);
    }
    setup.knobTakeover = jlimit (0, 2, setup.knobTakeover);
    rigTakeover.store (setup.knobTakeover, std::memory_order_relaxed);
    pedalLearning.store (-1);
    tapTimes.clear();
    rebuildRuntimes();
    fillMixes();                            // a file from before a song's mix had every channel
    /* Saved with a song's own mix on the faders, and that song is not the one now up: the setup's
       own goes back, or every move would be kept in a song nobody is playing. */
    if (setup.mixSong >= 0 && setup.mixSong != currentSongIndex())
    {
        const bool own = songHasOwnMix (setup.mixSong);
        setup.mixSong = -1;
        if (own) { const auto base = setup.baseMix; putDesk (base); }
    }
    /* The song the set was on gets its track back once setSetupFile() says
       where the files are -- the caller sets that right after this. */
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSetupFile (const File& f)
{
    const bool moved = f != setupFile;
    setupFile = f;
    if (moved || (trackSong < 0 && player == nullptr)) armCurrentSong();
}

void Engine::armCurrentSong()
{
    /* Ready to play, as it was when the setup was saved: the track armed,
       not started. The programs are already where the file left them. */
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return;
    const auto& st = setup.sets[(size_t) setup.currentSet];
    if (setup.currentSongInSet < 0 || setup.currentSongInSet >= (int) st.songs.size()) return;
    const int song = st.songs[(size_t) setup.currentSongInSet];
    if (song >= 0 && song < (int) setup.songs.size() && ! setup.songs[(size_t) song].stems.empty())
        armTrack (song);
}

/* Reading every plugin's state one after another is what made a save, and so a
   quit, take seconds on a big rig: each plugin is its own process and answers in
   its own time. captureSetup asks them all at once instead. The first pass over
   the setup only notes which plugins would be asked (captureGather), their
   answers are fetched side by side, and the second pass files them
   (captureFetched) exactly as if each had been asked in turn. Per thread: an
   autosave's capture on its own thread must not catch a sound change's. */
thread_local std::vector<Engine::PluginNode*>* Engine::captureGather = nullptr;
thread_local std::unordered_map<Engine::PluginNode*, MemoryBlock>* Engine::captureFetched = nullptr;

int Engine::getQuietMs() const
{
    const auto last = lastSoundMs.load (std::memory_order_relaxed);
    if (last == 0) return std::numeric_limits<int>::max();
    return (int) jmin ((uint32) std::numeric_limits<int>::max(), Time::getMillisecondCounter() - last);
}

Setup Engine::captureSetup (int budgetMs, bool onlyChanged, int quietMs, bool* waiting)
{
    if (waiting != nullptr) *waiting = false;
    auto everything = [&]
    {
        for (int i = 0; i < (int) runtimes.size(); ++i)
            for (auto& [prog, rt] : runtimes[(size_t) i]->loaded)
                captureProgramState (i, *rt, -1, onlyChanged);
        for (int o = 0; o < (int) outputs.size(); ++o)
            captureProgramState (outputAddress (o), outputs[(size_t) o]->chain, -1, onlyChanged);
        for (int i = 0; i < (int) runtimes.size(); ++i)
            if (runtimes[(size_t) i]->rack != nullptr)
                captureProgramState (inputRackAddress (i), *runtimes[(size_t) i]->rack, -1, onlyChanged);
        for (int k = 0; k < (int) sends.size(); ++k)
            captureProgramState (sendAddress (k), sends[(size_t) k]->chain, -1, onlyChanged);
        for (auto& sh : sharedRuntimes)
            captureProgramState (sharedAddress, *sh, -1, onlyChanged);
    };

    std::vector<PluginNode*> asked;
    captureGather = &asked;
    everything();
    captureGather = nullptr;
    std::sort (asked.begin(), asked.end());
    asked.erase (std::unique (asked.begin(), asked.end()), asked.end());

    /* Someone is playing: the setup as it stands is still worth writing (what
       was chosen here, the songs), and the plugins' own states wait. */
    if (quietMs > 0 && ! asked.empty() && getQuietMs() < quietMs)
    {
        if (waiting != nullptr) *waiting = true;
        return setup;
    }

    /* Within the budget (a quit's: a host that has stopped answering must not hold
       the exit), all of them together; one that has not answered by then keeps the
       state the setup last had for it. */
    std::unordered_map<PluginNode*, MemoryBlock> fetched;
    if (! asked.empty())
    {
        const int timeout = budgetMs < 0 ? -1 : jmin (30000, jmax (1, budgetMs));
        std::vector<MemoryBlock> states (asked.size());
        std::vector<char> ok (asked.size(), 0);
        std::atomic<size_t> next { 0 };
        auto work = [&]
        {
            for (size_t k; (k = next.fetch_add (1)) < asked.size();)
                ok[k] = asked[k]->plugin->getState (states[k], timeout) ? 1 : 0;
        };
        std::vector<std::thread> helpers;
        for (size_t t = 1; t < jmin ((size_t) 16, asked.size()); ++t) helpers.emplace_back (work);
        work();
        for (auto& h : helpers) h.join();
        for (size_t k = 0; k < asked.size(); ++k)
            if (ok[k]) fetched[asked[k]] = std::move (states[k]);
    }

    captureFetched = &fetched;
    everything();
    captureFetched = nullptr;
    return setup;
}

void Engine::setPreloadAllPrograms (bool b)  { setup.preloadAllPrograms = b; }
void Engine::setReleaseTailSeconds (double s) { setup.releaseTailSeconds = jlimit (0.0, 30.0, s); }
void Engine::setHoldAcrossChange (bool b)     { setup.holdAcrossChange = b; }
void Engine::setProgramChangesPick (Setup::PcPicks p) { setup.programChangesPick = p; }

//==============================================================================
void Engine::setTempoBpm (double bpm)
{
    const auto clamped = jlimit (20.0, 300.0, bpm);
    if (std::abs (clamped - setup.tempoBpm) < 0.001) return;
    setup.tempoBpm = clamped;
    tempoAtomic.store (clamped);
    if (link != nullptr && link->isEnabled())
    {
        // Told to the others, unless it came from them (then Link has it already).
        auto st = link->captureAppSessionState();
        if (std::abs (st.tempo() - clamped) > 0.01)
        {
            st.setTempo (clamped, link->clock().micros());
            link->commitAppSessionState (st);
        }
    }

    // Every plugin, not just the ones sounding: a preloaded program should not
    // come in at the old tempo when it is selected.
    for (auto& in : runtimes)
    {
        if (in == nullptr) continue;
        for (auto& [prog, rt] : in->loaded)
        {
            for (auto& s : rt->slots)
            {
                if (s->plugin != nullptr) s->plugin->setTempo (clamped, 4, 4);
                for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch)
                    if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);
            }
            for (auto& e : rt->effects)
                if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);
        }
    }
    for (auto& o : outputs)
        for (auto& e : o->chain.effects)
            if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);
    for (auto& in : runtimes)
        if (in->rack != nullptr)
            for (auto& e : in->rack->effects)
                if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);
    for (auto& sd : sends)
        for (auto& e : sd->chain.effects)
            if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);      // a delay in time with the song
    for (auto& sh : sharedRuntimes)
        for (auto& sl : sh->slots)
        {
            if (sl->plugin != nullptr) sl->plugin->setTempo (clamped, 4, 4);
            for (auto& e : sl->effects) if (e->plugin != nullptr) e->plugin->setTempo (clamped, 4, 4);
        }

    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

double Engine::tapTempo()
{
    const auto now = Time::getMillisecondCounterHiRes();

    /* A gap this long means the last tap was part of a different attempt, not
       this one. 2 seconds is 30 bpm: slower than anything anyone taps, so no
       real tempo is lost by starting over. */
    constexpr double kGapMs = 2000.0;
    if (! tapTimes.empty() && now - tapTimes.back() > kGapMs)
        tapTimes.clear();

    tapTimes.push_back (now);

    // Keep a short window: the player speeding up should be followed, not
    // averaged away against taps from ten seconds ago.
    constexpr size_t kMaxTaps = 8;
    if (tapTimes.size() > kMaxTaps)
        tapTimes.erase (tapTimes.begin(), tapTimes.begin() + (int) (tapTimes.size() - kMaxTaps));

    // One tap sets nothing: two is the first interval worth believing.
    if (tapTimes.size() < 2) return 0.0;

    const double span = tapTimes.back() - tapTimes.front();
    const double perBeat = span / (double) (tapTimes.size() - 1);
    if (perBeat <= 0.0) return 0.0;

    const double bpm = 60000.0 / perBeat;
    if (bpm < 20.0 || bpm > 300.0) return 0.0;      // a slip, not a tempo

    setTempoBpm (bpm);
    return setup.tempoBpm;
}

void Engine::resetTapTempo() { tapTimes.clear(); }

String Engine::openPluginWindow (int inputIndex, int program, int slot, int effect, String* titleOut)
{
    followShared (inputIndex, program, slot, effect);
    auto* plugin = getPlugin (inputIndex, program, slot, effect);
    if (plugin == nullptr || ! plugin->isAlive()) return tr ("That plugin is not running. Use Reload to restart it.");

    String title = plugin->getName();
    if (isSharedAddress (inputIndex))
    {
        if (program >= 0 && program < (int) setup.shared.size())
            title = tr ("Shared: {name}", { { "name", setup.shared[(size_t) program].name } })
                  + (effect >= 0 ? " / " + tr ("effect {n}", { { "n", String (effect + 1) } }) + " / " + plugin->getName() : String());
    }
    else if (isOutputAddress (inputIndex))
    {
        const int o = outputFromAddress (inputIndex);
        if (o >= 0 && o < (int) setup.outputs.size())
            title = tr ("Output {name}", { { "name", setup.outputs[(size_t) o].name } }) + " / " + tr ("effect {n}", { { "n", String (effect + 1) } }) + " / " + plugin->getName();
    }
    else if (isInputRackAddress (inputIndex))
    {
        const int i = inputFromRackAddress (inputIndex);
        if (validInput (i))
            title = setup.inputs[(size_t) i].name + " / " + tr ("input effect {n}", { { "n", String (effect + 1) } }) + " / " + plugin->getName();
    }
    else if (isSendAddress (inputIndex))
    {
        const int k = sendFromAddress (inputIndex);
        if (k >= 0 && k < (int) setup.sends.size())
            title = tr ("Shared effect {name}", { { "name", setup.sends[(size_t) k].name } }) + " / " + tr ("effect {n}", { { "n", String (effect + 1) } }) + " / " + plugin->getName();
    }
    else if (validInput (inputIndex) && program >= 0 && program < InputDef::numPrograms)
    {
        const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
        title = setup.inputs[(size_t) inputIndex].name + " / " + String (program).paddedLeft ('0', 3)
              + (def.name.isNotEmpty() ? "  " + def.name : String()) + " / " + plugin->getName();
    }
    if (titleOut != nullptr) *titleOut = title;
    // Already open: asked again all the same, so a window lost behind the main one comes to the front.
    return plugin->showEditor (title) ? String() : tr ("{name}: could not open its window ({why})", { { "name", plugin->getName() }, { "why", plugin->getLastError() } });
}

//==============================================================================
// The rig's pedals: one table, one learn, one press.
//==============================================================================
String Engine::pedalName (Pedal p)
{
    switch (p)
    {
        case Pedal::tapTempo:    return tr ("Tap tempo");
        case Pedal::nextSong:    return tr ("Next song");
        case Pedal::prevSong:    return tr ("Previous song");
        case Pedal::transport:   return tr ("Start / stop the backing track");
        case Pedal::section:     return tr ("Next part, or end a vamp");
        case Pedal::looper:      return tr ("Record, play, stop");
        case Pedal::looperClear: return tr ("Clear the loop");
        case Pedal::tuner:       return tr ("Tuner on / off");
        case Pedal::count:       break;
    }
    return {};
}

int& Engine::pedalField (Pedal p)
{
    switch (p)
    {
        case Pedal::tapTempo:    return setup.tapTempoCC;
        case Pedal::nextSong:    return setup.nextSongCC;
        case Pedal::prevSong:    return setup.prevSongCC;
        case Pedal::transport:   return setup.transportCC;
        case Pedal::section:     return setup.sectionCC;
        case Pedal::looper:      return setup.looperCC;
        case Pedal::looperClear: return setup.looperClearCC;
        case Pedal::tuner:       return setup.tunerCC;
        case Pedal::count:       break;
    }
    return setup.tapTempoCC;
}

int Engine::getPedalCC (Pedal p) const
{
    return p < Pedal::count ? pedalCC[(size_t) p].load (std::memory_order_relaxed) : 0;
}

void Engine::setPedalCC (Pedal p, int cc)
{
    if (p >= Pedal::count) return;
    cc = jlimit (0, 127, cc);
    // One controller, one job: the pedal or output volume that had it lets go.
    if (cc > 0)
    {
        for (int o = 0; o < numPedals; ++o)
            if (o != (int) p && pedalCC[(size_t) o].load() == cc) { pedalField ((Pedal) o) = 0; pedalCC[(size_t) o].store (0); }
        for (int o = 0; o < (int) setup.outputs.size(); ++o)
            if (setup.outputs[(size_t) o].volumeCC == cc) { setup.outputs[(size_t) o].volumeCC = 0; outputs[(size_t) o]->volumeCC.store (0); }
    }
    pedalField (p) = cc;
    pedalCC[(size_t) p].store (cc, std::memory_order_relaxed);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setBookmarks (std::vector<Setup::Bookmark> list)
{
    std::vector<Setup::Bookmark> kept;
    for (auto& b : list)
    {
        const auto url = Setup::cleanBookmarkUrl (b.url);
        if (url.isEmpty() || (int) kept.size() >= Setup::maxBookmarks) continue;
        const auto name = b.name.trim();
        kept.push_back ({ name.isNotEmpty() ? name : url, url, b.ownTab });
    }
    setup.bookmarks = std::move (kept);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::armPedalLearn (Pedal p)
{
    if (p >= Pedal::count) return;
    partLearning.store (false);
    outputLearn.store (-1);
    pedalLearning.store ((int) p);
}

void Engine::cancelPedalLearns()
{
    partLearning.store (false);
    pedalLearning.store (-1);
    outputLearn.store (-1);
    surfaceLearnInput.store (-1);
}

void Engine::pedalPressed (int i, InputRuntime& in, Pedal p)
{
    switch (p)
    {
        case Pedal::tapTempo:    postEvent ({ Event::tapTempo, i, 0, 0, 0, 0 }); break;
        case Pedal::nextSong:    postEvent ({ Event::songStep, i, +1, 0, 0, 0 }); break;
        case Pedal::prevSong:    postEvent ({ Event::songStep, i, -1, 0, 0, 0 }); break;
        case Pedal::transport:   postEvent ({ Event::transport, i, 0, 0, 0, 0 }); break;
        case Pedal::section:     postEvent ({ Event::sectionPedal, i, 0, 0, 0, 0 }); break;
        // The looper's pedals act on the keyboard they are pressed on, straight away.
        case Pedal::looper:      in.loop.command.store (1); break;
        case Pedal::looperClear: in.loop.command.store (2); break;
        case Pedal::tuner:       postEvent ({ Event::tunerPedal, i, 0, 0, 0, 0 }); break;
        case Pedal::count:       break;
    }
}

void Engine::buildShared()
{
    std::vector<std::unique_ptr<ProgramRuntime>> built;
    for (int k = 0; k < (int) setup.shared.size(); ++k)
        built.push_back (buildProgram (sharedAddress, k));
    const ScopedLock sl (lock);
    sharedRuntimes = std::move (built);
}

void Engine::buildRack (int i)
{
    if (! validInput (i) || i >= (int) runtimes.size()) return;
    auto rack = buildProgram (inputRackAddress (i), 0);
    rack->exact = &runtimes[(size_t) i]->exact;      // its mappings hear this input's keyboard at full resolution
    auto& in = *runtimes[(size_t) i];
    in.rackSound.setSize (2, blockSize);
    in.rackPassed.ensureSize (8192);
    const ScopedLock sl (lock);
    in.rack = std::move (rack);
}

void Engine::rebuildRuntimes()
{
    tunerInput = -1;          // a new setup's inputs are not the old ones
    buildOutputs();
    buildSends();
    buildShared();
    tempoAtomic.store (setup.tempoBpm);
    resolveClockPorts();
    resolveClockIn();
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        runtimes.push_back (makeInputRuntime (setup.inputs[(size_t) i]));
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        buildRack (i);

    openMidiDevices();

    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        auto* prog = ensureProgramLoaded (i, setup.inputs[(size_t) i].currentProgram);
        const ScopedLock sl (lock);
        runtimes[(size_t) i]->active = prog;
    }
    ensureLentLoaded();
    refreshNotesFrom();
    syncMonitorMix();
}

void Engine::refreshNotesFrom()
{
    const ScopedLock sl (lock);
    for (int i = 0; i < (int) setup.inputs.size() && i < (int) runtimes.size(); ++i)
    {
        const auto& def = setup.inputs[(size_t) i];
        int from = -1;
        if (def.isAudio() && def.notesFromName.isNotEmpty())
            for (int k = 0; k < (int) setup.inputs.size(); ++k)
                if (k != i && setup.inputs[(size_t) k].name == def.notesFromName && ! setup.inputs[(size_t) k].isTrack()) { from = k; break; }
        runtimes[(size_t) i]->notesFrom.store (from);
    }
    // An audio input listened to plays its chords as notes: a guitar's, for a singer's harmony
    for (int k = 0; k < (int) runtimes.size(); ++k)
    {
        bool wanted = false;
        for (int i = 0; i < (int) runtimes.size(); ++i)
            wanted = wanted || (i != k && runtimes[(size_t) i]->notesFrom.load() == k);
        runtimes[(size_t) k]->chordsWanted.store (wanted && runtimes[(size_t) k]->chords != nullptr);
    }
}

String Engine::chordHeard (int inputIndex) const
{
    if (inputIndex < 0 || inputIndex >= (int) runtimes.size()) return {};
    const auto& rt = runtimes[(size_t) inputIndex];
    // Read across threads: the two ints are each whole, a name made of a stale pair is at worst a block old
    return rt->chords != nullptr && rt->chordsWanted.load() ? rt->chords->chordName() : String();
}

void Engine::setInputNotesFrom (int inputIndex, const String& inputName)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].notesFromName = inputName;
    refreshNotesFrom();
}

void Engine::teardownRuntimes (bool captureFirst, int budgetMs)
{
    // Take everything away from the audio thread first.
    std::vector<std::unique_ptr<InputRuntime>> old;
    std::vector<std::unique_ptr<OutputRuntime>> oldOutputs;
    std::vector<std::unique_ptr<ProgramRuntime>> oldShared;
    std::vector<std::unique_ptr<SendRuntime>> oldSends;
    {
        const ScopedLock sl (lock);
        old = std::move (runtimes);
        runtimes.clear();
        oldOutputs = std::move (outputs);
        outputs.clear();
        oldShared = std::move (sharedRuntimes);
        sharedRuntimes.clear();
        oldSends = std::move (sends);
        sends.clear();
    }

    const auto deadline = Time::getMillisecondCounter() + (uint32) jmax (0, budgetMs);
    auto remaining = [&] { return budgetMs < 0 ? -1 : (int) jmax (0, (int) (deadline - Time::getMillisecondCounter())); };

    for (int i = 0; i < (int) old.size(); ++i)
    {
        auto& in = *old[(size_t) i];
        in.active = nullptr;
        in.releasing.clear();
        if (captureFirst)
            for (auto& [prog, rt] : in.loaded)
                if (i < (int) setup.inputs.size())
                    captureProgramState (i, *rt, remaining());
        if (captureFirst && in.rack != nullptr && i < (int) setup.inputs.size())
            captureProgramState (inputRackAddress (i), *in.rack, remaining());
    }
    if (captureFirst)
        for (int k = 0; k < (int) oldSends.size() && k < (int) setup.sends.size(); ++k)
            captureProgramState (sendAddress (k), oldSends[(size_t) k]->chain, remaining());
    if (captureFirst)
        for (int o = 0; o < (int) oldOutputs.size() && o < (int) setup.outputs.size(); ++o)
            captureProgramState (outputAddress (o), oldOutputs[(size_t) o]->chain, remaining());
    if (captureFirst)
        for (auto& sh : oldShared)
            captureProgramState (sharedAddress, *sh, remaining());

    /* Two phases. Every host is told to quit first, so they all wind down at
       the same time; then each is reaped with what patience is left. One
       after another, each with its own full wait, seventeen hosts of which
       three had stopped answering took minutes to leave. */
    for (auto& in : old)
        for (auto& [prog, rt] : in->loaded)
        {
            for (auto& s : rt->slots)
            {
                for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) if (e->plugin != nullptr) e->plugin->requestQuit();
                if (s->plugin != nullptr) s->plugin->requestQuit();
            }
            for (auto& e : rt->effects) if (e->plugin != nullptr) e->plugin->requestQuit();
        }
    for (auto& o : oldOutputs)
        for (auto& e : o->chain.effects) if (e->plugin != nullptr) e->plugin->requestQuit();
    for (auto& in : old)
        if (in->rack != nullptr)
            for (auto& e : in->rack->effects) if (e->plugin != nullptr) e->plugin->requestQuit();
    for (auto& sd : oldSends)
        for (auto& e : sd->chain.effects) if (e->plugin != nullptr) e->plugin->requestQuit();
    for (auto& sh : oldShared)
        for (auto& s : sh->slots)
        {
            for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) if (e->plugin != nullptr) e->plugin->requestQuit();
            if (s->plugin != nullptr) s->plugin->requestQuit();
        }
    const int patience = budgetMs < 0 ? 3000 : jmin (3000, remaining());
    for (auto& in : old)
        for (auto& [prog, rt] : in->loaded)
            destroyProgramPlugins (*rt, patience);
    for (auto& o : oldOutputs)
        destroyProgramPlugins (o->chain, patience);
    for (auto& in : old)
        if (in->rack != nullptr)
            destroyProgramPlugins (*in->rack, patience);
    for (auto& sd : oldSends)
        destroyProgramPlugins (sd->chain, patience);
    for (auto& sh : oldShared)
        destroyProgramPlugins (*sh, patience);
    // Every reaper gets its patience and then a SIGKILL; a little more covers the kill itself.
    RemotePlugin::waitForReapers (patience + 2000);
}

//==============================================================================
// Inputs
//==============================================================================
std::unique_ptr<Engine::InputRuntime> Engine::makeInputRuntime (const InputDef& def)
{
    // The one way an input's runtime is made, at load and when one is added
    // while running: everything the audio thread needs is sized here, never there.
    auto rt = std::make_unique<InputRuntime>();
    rt->playing.reserve ((size_t) InputDef::numPrograms + 8);
    rt->loop.events.reserve (16384);          // a few minutes of playing
    rt->collector.reset (sampleRate);
    // Room enough that the audio thread never has to ask for more: a backing track's
    // parts all starting at a seam, with their notes-off, come to well over a thousand bytes each.
    rt->trackMidi.ensureSize (32768);
    rt->holdBlock.ensureSize (8192);
    rt->shifted.ensureSize (4096);
    rt->notesOut.ensureSize (4096);
    if (def.isAudio()) rt->chords = std::make_unique<ChordFollow>();
    rt->heardNotes.ensureSize (4096);
    rt->block.ensureSize (8192);              // the keys and a loop playing round them
    rt->sentMidi.ensureSize (2048);
    rt->received.ensureSize (2048);
    rt->sideBuf.setSize (2, jmax (blockSize, 64));
    applyInputDef (*rt, def);
    return rt;
}

void Engine::applyInputDef (InputRuntime& rt, const InputDef& def)
{
    rt.channel.store (def.channel);
    for (int c = 0; c < 128; ++c)
    {
        const auto it = def.controlSwaps.find (c);
        rt.ccSwap[(size_t) c].store (it != def.controlSwaps.end() ? it->second : -1);
    }
    rt.respondToProgramChange.store (def.respondToProgramChange);
    rt.programChangeChannel.store (def.programChangeChannel);
    rt.notesMuted.store (def.notesMuted);
    rt.audio.store (def.isAudio());
    rt.track.store (def.isTrack());
    rt.audioLeft.store (def.audioLeft);
    rt.audioRight.store (def.audioRight);
    rt.output.store (def.output);
    const auto heard = def.controls.heardCC (rt.autoKnobs.load());
    for (int k = 0; k < SurfaceControls::numKnobs; ++k)
    {
        rt.knobCC[(size_t) k].store (def.controls.knobCC[(size_t) k]);
        rt.heardCC[(size_t) k].store (heard[(size_t) k]);
    }
    rt.knobsRelative.store (def.controls.knobsRelative);
    rt.takeover.store (def.controls.takeover);
    for (int a = 0; a < SurfaceControls::numActions; ++a) rt.buttonCC[(size_t) a].store (SurfaceControls::ccOf (def.controls.buttons[(size_t) a]));
}

void Engine::setInputControls (int inputIndex, const SurfaceControls& c)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].controls = c;
    applyInputDef (*runtimes[(size_t) inputIndex], setup.inputs[(size_t) inputIndex]);
}

ProgramDef* Engine::defFor (int inputIndex, int program)
{
    if (isSharedAddress (inputIndex))
        return program >= 0 && program < (int) setup.shared.size() ? &setup.shared[(size_t) program] : nullptr;
    if (isOutputAddress (inputIndex))
    {
        const int o = outputFromAddress (inputIndex);
        return o >= 0 && o < (int) setup.outputs.size() ? &setup.outputs[(size_t) o].chain : nullptr;
    }
    if (isInputRackAddress (inputIndex))
    {
        const int i = inputFromRackAddress (inputIndex);
        return validInput (i) && program == 0 ? &setup.inputs[(size_t) i].rack : nullptr;
    }
    if (isSendAddress (inputIndex))
    {
        const int k = sendFromAddress (inputIndex);
        return k >= 0 && k < (int) setup.sends.size() && program == 0 ? &setup.sends[(size_t) k].chain : nullptr;
    }
    return validInput (inputIndex) && validProgram (program) ? &setup.inputs[(size_t) inputIndex].programs[(size_t) program] : nullptr;
}

//==============================================================================
// Outputs
//==============================================================================
void Engine::buildOutputs()
{
    refreshRigPanelCCs();

    std::vector<std::unique_ptr<OutputRuntime>> built;
    for (int o = 0; o < (int) setup.outputs.size(); ++o)
    {
        const auto& def = setup.outputs[(size_t) o];
        auto rt = std::make_unique<OutputRuntime>();
        rt->chain.program = 0;
        rt->chain.mix.setSize (2, blockSize);
        rt->chain.programMidi.ensureSize (64);
        rt->mix.setSize (2, blockSize);
        rt->gain.store (Decibels::decibelsToGain (def.gainDb, -60.0f));
        rt->left.store (def.left);
        rt->right.store (def.right);
        rt->volumeCC.store (def.volumeCC);
        rt->pedalTop.store (Decibels::decibelsToGain (def.pedalTopDb));
        for (int e = 0; e < (int) def.chain.effects.size(); ++e)
            rt->chain.effects.push_back (buildEffect (outputAddress (o), 0, -1, e, def.chain.effects[(size_t) e]));
        built.push_back (std::move (rt));
    }
    const ScopedLock sl (lock);
    outputs = std::move (built);
}

//==============================================================================
// Send effects
//==============================================================================
void Engine::buildSends()
{
    refreshRigPanelCCs();

    std::vector<std::unique_ptr<SendRuntime>> built;
    for (int k = 0; k < (int) setup.sends.size() && k < Setup::maxSends; ++k)
    {
        const auto& def = setup.sends[(size_t) k];
        auto rt = std::make_unique<SendRuntime>();
        rt->chain.program = 0;
        rt->chain.address.store (sendAddress (k));
        rt->chain.mix.setSize (2, blockSize);
        rt->chain.programMidi.ensureSize (64);
        rt->mix.setSize (2, blockSize);
        rt->gain.store (Decibels::decibelsToGain (def.returnDb, -60.0f));
        rt->output.store (def.output);
        for (int e = 0; e < (int) def.chain.effects.size(); ++e)
            rt->chain.effects.push_back (buildEffect (sendAddress (k), 0, -1, e, def.chain.effects[(size_t) e]));
        built.push_back (std::move (rt));
    }
    const ScopedLock sl (lock);
    sends = std::move (built);
}

int Engine::addSend (const String& name)
{
    if ((int) setup.sends.size() >= Setup::maxSends) return -1;
    SendDef def;
    def.name = name;
    const int k = (int) setup.sends.size();
    for (int o = 0; o < (int) setup.outputs.size(); ++o)        // in every monitor mix from the start, at 0 dB
    {
        auto& out = setup.outputs[(size_t) o];
        if (! out.monitor) { out.monitorSendsDb.clear(); continue; }
        while ((int) out.monitorSendsDb.size() < k) out.monitorSendsDb.push_back (setup.monitorSendDb (o, (int) out.monitorSendsDb.size()));
        out.monitorSendsDb.resize ((size_t) k);
        out.monitorSendsDb.push_back (0.0f);
    }
    setup.sends.push_back (def);

    auto rt = std::make_unique<SendRuntime>();
    rt->chain.program = 0;
    rt->chain.address.store (sendAddress (k));
    rt->chain.mix.setSize (2, blockSize);
    rt->chain.programMidi.ensureSize (64);
    rt->mix.setSize (2, blockSize);
    {
        const ScopedLock sl (lock);
        sends.push_back (std::move (rt));
    }
    syncMonitorMix();
    listeners.call ([] (Listener& l) { l.sendsChanged(); });
    return k;
}

void Engine::removeSend (int send)
{
    if (send < 0 || send >= (int) setup.sends.size()) return;

    // Every sound forgets its level for it, and the pedals that worked it; later ones move down.
    auto forget = [send] (ProgramDef& pd)
    {
        if (send < (int) pd.sends.size()) pd.sends.erase (pd.sends.begin() + send);
        for (auto it = pd.mappings.begin(); it != pd.mappings.end();)
        {
            const int k = MappingDef::sendOf (it->slot);
            if (k == send) { it = pd.mappings.erase (it); continue; }
            if (k > send) it->slot = MappingDef::sendTarget (k - 1);
            ++it;
        }
    };
    for (auto& in : setup.inputs)
        for (auto& pd : in.programs) forget (pd);
    for (auto& pd : setup.shared) forget (pd);
    for (auto& in : setup.inputs)           // ...and every channel
        if (send < (int) in.channelSends.size()) in.channelSends.erase (in.channelSends.begin() + send);
    for (auto& out : setup.outputs)         // ...and every monitor mix
        if (send < (int) out.monitorSendsDb.size()) out.monitorSendsDb.erase (out.monitorSendsDb.begin() + send);

    std::unique_ptr<SendRuntime> gone;
    {
        const ScopedLock sl (lock);
        for (auto& rt : runtimes)
            for (int k = send; k < Setup::maxSends; ++k)
            {
                const bool last = k + 1 >= Setup::maxSends;
                rt->chanSend[k].store (last ? 0.0f : rt->chanSend[k + 1].load());
                rt->chanSendPre[k].store (! last && rt->chanSendPre[k + 1].load());
                rt->chanSendWas[k] = last ? 0.0f : rt->chanSendWas[k + 1];
            }
        for (auto& o : outputs)
            for (size_t k = (size_t) send; k < (size_t) Setup::maxSends; ++k)
            {
                const bool last = k + 1 >= (size_t) Setup::maxSends;
                o->monSend[k].store (last ? 0.0f : o->monSend[k + 1].load());
                o->monSendGlide[k] = last ? Glide {} : o->monSendGlide[k + 1];
            }
        if (send < (int) sends.size())
        {
            gone = std::move (sends[(size_t) send]);
            sends.erase (sends.begin() + send);
        }
        for (int k = send; k < (int) sends.size(); ++k)
        {
            sends[(size_t) k]->chain.address.store (sendAddress (k));
            for (auto& e : sends[(size_t) k]->chain.effects) e->inputIndex.store (sendAddress (k));
        }
        for (int i = 0; i < (int) runtimes.size() && i < (int) setup.inputs.size(); ++i)
            for (auto& [p, rt] : runtimes[(size_t) i]->loaded)
            {
                applySendLevels (*rt, setup.inputs[(size_t) i].programs[(size_t) p]);
                resolveMappings (*rt, setup.inputs[(size_t) i].programs[(size_t) p]);
            }
        for (int k = 0; k < (int) sharedRuntimes.size() && k < (int) setup.shared.size(); ++k)
        {
            applySendLevels (*sharedRuntimes[(size_t) k], setup.shared[(size_t) k]);
            resolveMappings (*sharedRuntimes[(size_t) k], setup.shared[(size_t) k]);
        }
    }
    if (gone != nullptr) destroyProgramPlugins (gone->chain);
    setup.sends.erase (setup.sends.begin() + send);
    listeners.call ([] (Listener& l) { l.sendsChanged(); l.setupChanged(); });
}

void Engine::setSendName (int send, const String& name)
{
    if (send < 0 || send >= (int) setup.sends.size()) return;
    setup.sends[(size_t) send].name = name;
}

void Engine::setSendOutput (int send, int output)
{
    if (send < 0 || send >= (int) setup.sends.size() || output < 0 || output >= (int) setup.outputs.size()) return;
    setup.sends[(size_t) send].output = output;
    if (send < (int) sends.size()) sends[(size_t) send]->output.store (output);
    syncMonitorMix();       // a mix it came back on hears it at a level of its own again
    listeners.call ([] (Listener& l) { l.sendsChanged(); });       // the mixer names the output on its strip
}

void Engine::setSendReturnDb (int send, float dB)
{
    if (send < 0 || send >= (int) setup.sends.size()) return;
    setup.sends[(size_t) send].returnDb = jlimit (-60.0f, 12.0f, dB);
    if (send < (int) sends.size()) sends[(size_t) send]->gain.store (Decibels::decibelsToGain (setup.sends[(size_t) send].returnDb, -60.0f));
}

void Engine::setProgramSend (int inputIndex, int program, int send, SendLevel level)
{
    auto* def = defFor (inputIndex, program);
    if (def == nullptr || send < 0 || send >= Setup::maxSends) return;
    level.gainDb = jlimit (SendLevel::offDb, 12.0f, level.gainDb);
    if ((int) def->sends.size() <= send) def->sends.resize ((size_t) send + 1);
    def->sends[(size_t) send] = level;
    if (auto* rt = getLoaded (inputIndex, program)) applySendLevels (*rt, *def);
}

//==============================================================================
// The tuner
//==============================================================================
void Engine::setTuner (int inputIndex, bool muteWhileTuning)
{
    tunerInput = validInput (inputIndex) && setup.inputs[(size_t) inputIndex].isAudio() ? inputIndex : -1;
    tunerMute = muteWhileTuning;
    for (int i = 0; i < (int) runtimes.size(); ++i)
    {
        runtimes[(size_t) i]->tuneMuted.store (i == tunerInput && muteWhileTuning);
        runtimes[(size_t) i]->tuning.store (i == tunerInput);
    }
}

Tuner::Reading Engine::readTuner()
{
    if (tunerInput < 0) return {};
    const int n = sampleRate > 50000.0 ? 8192 : 4096;      // long enough for a bass's low B at any rate
    std::vector<float> latest ((size_t) n);
    const auto w = tunerWritten.load (std::memory_order_acquire);
    if (w < (uint32_t) n) return {};
    for (int i = 0; i < n; ++i)
        latest[(size_t) i] = tunerRing[(size_t) ((w - (uint32_t) n + (uint32_t) i) % (uint32_t) tunerRingSize)];
    return Tuner::detect (latest.data(), n, sampleRate);
}

int Engine::addOutput (const String& name, int left, int right)
{
    const NewTake take (*this);
    OutputDef def;
    def.name = name;
    def.left = jlimit (0, 63, left);
    def.right = jlimit (-1, 63, right);
    setup.outputs.push_back (def);
    const int idx = (int) setup.outputs.size() - 1;

    auto rt = std::make_unique<OutputRuntime>();
    rt->chain.program = 0;
    rt->chain.mix.setSize (2, blockSize);
    rt->chain.programMidi.ensureSize (64);
    rt->mix.setSize (2, blockSize);
    rt->left.store (def.left);
    rt->right.store (def.right);
    {
        const ScopedLock sl (lock);
        outputs.push_back (std::move (rt));
    }
    ensureAudioOutputsOpen (jmax (def.left, def.right) + 1);
    listeners.call ([] (Listener& l) { l.outputsChanged(); });
    return idx;
}

void Engine::removeOutput (int output)
{
    if (output < 0 || output >= (int) setup.outputs.size() || setup.outputs.size() <= 1) return;

    const NewTake take (*this);
    std::unique_ptr<OutputRuntime> gone;
    {
        const ScopedLock sl (lock);
        gone = std::move (outputs[(size_t) output]);
        outputs.erase (outputs.begin() + output);
        if (setup.soloOutput == output)                                 // solos go with it: in place, they would silence the others in the house
        {
            setup.soloOutput = -1;
            for (auto& rt : runtimes) rt->solo.store (false);
        }
        else if (setup.soloOutput > output) --setup.soloOutput;
        soloOut.store (-1);                                             // until the desk is in step again (syncMonitorMix, below)
        // Inputs on it land on the first output; those on later outputs follow their output's new index.
        for (int i = 0; i < (int) runtimes.size(); ++i)
        {
            auto& def = setup.inputs[(size_t) i];
            if (def.output == output) def.output = 0;
            else if (def.output > output) --def.output;
            runtimes[(size_t) i]->output.store (def.output);
            if (output < (int) def.monitorDb.size()) def.monitorDb.erase (def.monitorDb.begin() + output);     // its levels in the monitor mixes follow their outputs
            // An instrument on it plays on its keyboard's output again; those on later ones follow.
            for (int p = 0; p < (int) def.programs.size(); ++p)
            {
                auto& slots = def.programs[(size_t) p].slots;
                auto* rt = runtimes[(size_t) i]->loaded.count (p) > 0 ? runtimes[(size_t) i]->loaded[p].get() : nullptr;
                for (int s = 0; s < (int) slots.size(); ++s)
                {
                    auto& o = slots[(size_t) s].output;
                    if (o == output) o = -1;
                    else if (o > output) --o;
                    if (rt != nullptr && s < (int) rt->slots.size()) rt->slots[(size_t) s]->output.store (o);
                }
            }
        }
        for (int o = output; o < (int) outputs.size(); ++o)
            for (auto& e : outputs[(size_t) o]->chain.effects)
                e->inputIndex.store (outputAddress (o));
        // So do the send effects.
        for (int k = 0; k < (int) sends.size() && k < (int) setup.sends.size(); ++k)
        {
            auto& def = setup.sends[(size_t) k];
            if (def.output == output) def.output = 0;
            else if (def.output > output) --def.output;
            sends[(size_t) k]->output.store (def.output);
        }
        // And the shared instruments' rows, which keep an output of their own like any other.
        for (int k = 0; k < (int) setup.shared.size(); ++k)
        {
            auto& slots = setup.shared[(size_t) k].slots;
            auto* rt = k < (int) sharedRuntimes.size() ? sharedRuntimes[(size_t) k].get() : nullptr;
            for (int sIdx = 0; sIdx < (int) slots.size(); ++sIdx)
            {
                auto& o = slots[(size_t) sIdx].output;
                if (o == output) o = -1;
                else if (o > output) --o;
                if (rt != nullptr && sIdx < (int) rt->slots.size()) rt->slots[(size_t) sIdx]->output.store (o);
            }
        }
        // The monitor mixes after it move down with their own levels, in this same moment: no player hears a neighbour's.
        setup.outputs.erase (setup.outputs.begin() + output);
        syncMonitorMix();
    }
    /* The songs' backing-track files, count-ins and clicks name outputs by
       number too: on the one that went, they move to the first; on later
       ones, they follow theirs down -- a click must not land on whatever
       output took its number. */
    for (int si = 0; si < (int) setup.songs.size(); ++si)
    {
        auto& song = setup.songs[(size_t) si];
        if (song.countInOutput == output) song.countInOutput = 0;
        else if (song.countInOutput > output) --song.countInOutput;
        for (int t = 0; t < (int) song.stems.size(); ++t)
        {
            auto& st = song.stems[(size_t) t];
            if (st.output != output && st.output < output) continue;
            st.output = st.output == output ? 0 : st.output - 1;
            if (si == trackSong && player != nullptr) player->setStemMix (t, st.output, st.gainDb);
        }
    }
    destroyProgramPlugins (gone->chain);        // last: a plugin may take its time to quit
    listeners.call ([] (Listener& l) { l.outputsChanged(); l.setupChanged(); });
}

void Engine::setOutputName (int output, const String& name)
{
    if (output < 0 || output >= (int) setup.outputs.size()) return;
    setup.outputs[(size_t) output].name = name;
}

void Engine::setOutputChannels (int output, int left, int right)
{
    if (output < 0 || output >= (int) setup.outputs.size()) return;
    auto& def = setup.outputs[(size_t) output];
    def.left = jlimit (0, 63, left);
    def.right = jlimit (-1, 63, right);
    outputs[(size_t) output]->left.store (def.left);
    outputs[(size_t) output]->right.store (def.right);
    ensureAudioOutputsOpen (jmax (def.left, def.right) + 1);
    listeners.call ([] (Listener& l) { l.outputsChanged(); });
}

float Engine::takeSlotPeak (int inputIndex, int program, int slot)
{
    auto* rt = getLoaded (inputIndex, program);
    return rt != nullptr && slot >= 0 && slot < (int) rt->slots.size() ? rt->slots[(size_t) slot]->peak.exchange (0.0f) : 0.0f;
}

float Engine::takeSendPeak (int send)
{
    return send >= 0 && send < (int) sends.size() ? sends[(size_t) send]->peak.exchange (0.0f) : 0.0f;
}

float Engine::takeOutputPeak (int output)
{
    return output >= 0 && output < (int) outputs.size() ? outputs[(size_t) output]->peak.exchange (0.0f) : 0.0f;
}

void Engine::syncMonitorMix()
{
    bool any = false;
    const ScopedLock sl (lock);
    for (int o = 0; o < (int) outputs.size() && o < (int) setup.outputs.size(); ++o)
    {
        const auto& def = setup.outputs[(size_t) o];
        const bool mon = def.monitor && o > 0 && o < maxMonitorOutputs;
        outputs[(size_t) o]->monitor.store (mon);
        outputs[(size_t) o]->monTrack.store (Decibels::decibelsToGain (def.monitorTrackDb, -59.9f));
        for (int k = 0; k < Setup::maxSends; ++k)
            outputs[(size_t) o]->monSend[(size_t) k].store (Decibels::decibelsToGain (setup.monitorSendDb (o, k), -59.9f));
        any = any || mon;
    }
    for (int i = 0; i < (int) runtimes.size() && i < (int) setup.inputs.size(); ++i)
    {
        const auto& levels = setup.inputs[(size_t) i].monitorDb;
        if (setup.inputs[(size_t) i].isTrack())        // a song's MIDI parts are its backing track, under the same fader
        {
            for (int o = 0; o < maxMonitorOutputs; ++o)
                runtimes[(size_t) i]->monGain[o].store (o < (int) setup.outputs.size() ? Decibels::decibelsToGain (setup.outputs[(size_t) o].monitorTrackDb, -59.9f) : 1.0f);
            continue;
        }
        for (int o = 0; o < maxMonitorOutputs; ++o)
            runtimes[(size_t) i]->monGain[o].store (o < (int) levels.size() ? Decibels::decibelsToGain (levels[(size_t) o], -59.9f) : 1.0f);
    }
    anyMonitor.store (any);
    syncDesk();
}

void Engine::syncDesk()
{
    int solos = 0;
    if (setup.soloOutput >= (int) setup.outputs.size())
    {
        // Listened to on an output that is gone: let go, or they would silence the others in the house
        setup.soloOutput = -1;
        for (auto& rt : runtimes) rt->solo.store (false);
    }
    for (auto& rt : runtimes) if (rt->solo.load()) ++solos;
    const bool soloInPlace = solos > 0 && setup.soloOutput < 0;
    soloCount.store (solos);
    soloOut.store (setup.soloOutput);
    for (int i = 0; i < (int) runtimes.size() && i < (int) setup.inputs.size(); ++i)
    {
        const auto& d = setup.inputs[(size_t) i];
        float g = Decibels::decibelsToGain (d.levelDb, -59.9f);
        bool mute = d.muted;
        for (int k = 0; k < (int) setup.mixGroups.size(); ++k)
            if ((d.groups >> k) & 1)
            {
                g *= Decibels::decibelsToGain (setup.mixGroups[(size_t) k].levelDb, -59.9f);
                mute = mute || setup.mixGroups[(size_t) k].muted;
            }
        auto& rt = *runtimes[(size_t) i];
        if (soloInPlace && ! rt.solo.load()) g = 0.0f;      // soloed in place: the others go quiet in the house (the monitor mixes keep them)
        rt.chanGain.store (mute ? 0.0f : g);
        rt.chanPre.store (1.0f);          // a mute is the house's: the monitor mixes keep the input, as their sends on a desk do
        rt.chanPan.store (d.pan);
        rt.chanGate.store (mute || (soloInPlace && ! rt.solo.load()) ? 0.0f : 1.0f);
        for (int k = 0; k < Setup::maxSends; ++k)
        {
            const auto cs = k < (int) setup.sends.size() ? d.channelSend (k) : InputDef::ChannelSend();
            rt.chanSend[k].store (cs.isUsed() ? Decibels::decibelsToGain (cs.db, -59.9f) : 0.0f);
            rt.chanSendPre[k].store (cs.pre);
        }
    }
    clickGainNow.store (Decibels::decibelsToGain (setup.clickDb, -59.9f));
    const ScopedLock sl (lock);
    if (player != nullptr)
    {
        player->clickGain.store (clickGainNow.load());
        // The click in each monitor mix, at that mix's own level
        for (int o = 0; o < SongPlayer::maxClickOutputs; ++o)
        {
            const bool mix = o > 0 && o < (int) setup.outputs.size() && setup.outputs[(size_t) o].monitor;
            player->clickTo[o].store (mix ? Decibels::decibelsToGain (setup.outputs[(size_t) o].monitorClickDb, -59.9f) : 0.0f);
        }
    }
    for (int i = 0; i < (int) runtimes.size(); ++i)
        if (i < (int) setup.inputs.size() && runtimes[(size_t) i]->numNotches.load() != (int) setup.inputs[(size_t) i].notches.size())
            syncNotches (i);        // a setup just loaded
}

void Engine::setInputLevelDb (int i, float dB)
{
    if (! validInput (i)) return;
    setup.inputs[(size_t) i].levelDb = jlimit (-60.0f, 12.0f, dB);
    keepDesk();
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setInputMuted (int i, bool muted)
{
    if (! validInput (i)) return;
    setup.inputs[(size_t) i].muted = muted;
    keepDesk();
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setInputPan (int i, float pan)
{
    if (! validInput (i)) return;
    setup.inputs[(size_t) i].pan = jlimit (-1.0f, 1.0f, pan);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

static InputDef::ChannelSend& channelSendOf (InputDef& in, int send)
{
    if ((int) in.channelSends.size() <= send) in.channelSends.resize ((size_t) send + 1);
    return in.channelSends[(size_t) send];
}

void Engine::setInputSendDb (int i, int send, float dB)
{
    if (! validInput (i) || send < 0 || send >= (int) setup.sends.size()) return;
    channelSendOf (setup.inputs[(size_t) i], send).db = jlimit (-60.0f, 12.0f, dB);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setInputSendPre (int i, int send, bool pre)
{
    if (! validInput (i) || send < 0 || send >= (int) setup.sends.size()) return;
    channelSendOf (setup.inputs[(size_t) i], send).pre = pre;
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setInputGroups (int i, int mask)
{
    if (! validInput (i)) return;
    setup.inputs[(size_t) i].groups = mask & ((1 << jmin (Setup::maxMixGroups, (int) setup.mixGroups.size())) - 1);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setInputSolo (int i, bool solo)
{
    if (i < 0 || i >= (int) runtimes.size()) return;
    runtimes[(size_t) i]->solo.store (solo);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

bool Engine::isInputSolo (int i) const
{
    return i >= 0 && i < (int) runtimes.size() && runtimes[(size_t) i]->solo.load();
}

void Engine::clearSolos()
{
    for (auto& rt : runtimes) rt->solo.store (false);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setSoloOutput (int output)
{
    setup.soloOutput = output >= 0 && output < (int) setup.outputs.size() ? output : -1;
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

float Engine::takeInputPrePeak (int i)
{
    return i >= 0 && i < (int) runtimes.size() ? runtimes[(size_t) i]->prePeak.exchange (0.0f) : 0.0f;
}

void Engine::setOutputHearsHouse (int output, bool on)
{
    if (output <= 0 || output >= (int) outputs.size()) return;
    outputs[(size_t) output]->hearsHouse.store (on && setup.outputs[(size_t) output].monitor);
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

bool Engine::outputHearsHouse (int output) const
{
    return output > 0 && output < (int) outputs.size() && outputs[(size_t) output]->hearsHouse.load();
}

float Engine::takeInputPeak (int i)
{
    return i >= 0 && i < (int) runtimes.size() ? runtimes[(size_t) i]->chanPeak.exchange (0.0f) : 0.0f;
}

int Engine::addMixGroup (const String& name)
{
    if ((int) setup.mixGroups.size() >= Setup::maxMixGroups) return -1;
    Setup::MixGroup g;
    g.name = name.trim().isNotEmpty() ? name.trim() : "Group " + String (setup.mixGroups.size() + 1);
    setup.mixGroups.push_back (g);
    fillMixes();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
    return (int) setup.mixGroups.size() - 1;
}

void Engine::removeMixGroup (int k)
{
    if (k < 0 || k >= (int) setup.mixGroups.size()) return;
    setup.mixGroups.erase (setup.mixGroups.begin() + k);
    // The inputs' memberships follow the groups after it down a place.
    for (auto& in : setup.inputs)
    {
        const int low = in.groups & ((1 << k) - 1), high = (in.groups >> (k + 1)) << k;
        in.groups = low | high;
    }
    auto drop = [k] (DeskMix& m) { if ((size_t) k < m.groups.size()) m.groups.erase (m.groups.begin() + k); };
    drop (setup.baseMix);
    for (auto& song : setup.songs) drop (song.mix);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setMixGroupName (int k, const String& name)
{
    if (k < 0 || k >= (int) setup.mixGroups.size() || name.trim().isEmpty()) return;
    setup.mixGroups[(size_t) k].name = name.trim();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setMixGroupLevelDb (int k, float dB)
{
    if (k < 0 || k >= (int) setup.mixGroups.size()) return;
    setup.mixGroups[(size_t) k].levelDb = jlimit (-60.0f, 12.0f, dB);
    keepDesk();
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setMixGroupMuted (int k, bool muted)
{
    if (k < 0 || k >= (int) setup.mixGroups.size()) return;
    setup.mixGroups[(size_t) k].muted = muted;
    keepDesk();
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

//==============================================================================
// A song's own mix
//==============================================================================
DeskMix Engine::deskNow() const
{
    DeskMix m;
    for (const auto& in : setup.inputs)   m.inputs.push_back ({ in.levelDb, in.muted });
    for (const auto& g : setup.mixGroups) m.groups.push_back ({ g.levelDb, g.muted });
    return m;
}

void Engine::putDesk (const DeskMix& m)
{
    for (size_t i = 0; i < m.inputs.size() && i < setup.inputs.size(); ++i)
    {
        setup.inputs[i].levelDb = m.inputs[i].levelDb;
        setup.inputs[i].muted = m.inputs[i].muted;
    }
    for (size_t k = 0; k < m.groups.size() && k < setup.mixGroups.size(); ++k)
    {
        setup.mixGroups[k].levelDb = m.groups[k].levelDb;
        setup.mixGroups[k].muted = m.groups[k].muted;
    }
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::fillMixes()
{
    const auto now = deskNow();
    auto fill = [&now] (DeskMix& m)
    {
        for (size_t i = m.inputs.size(); i < now.inputs.size(); ++i) m.inputs.push_back (now.inputs[i]);
        for (size_t k = m.groups.size(); k < now.groups.size(); ++k) m.groups.push_back (now.groups[k]);
    };
    if (songHasOwnMix (setup.mixSong)) fill (setup.baseMix);
    for (auto& song : setup.songs) if (song.ownMix) fill (song.mix);
}

void Engine::keepDesk()
{
    if (songHasOwnMix (setup.mixSong)) setup.songs[(size_t) setup.mixSong].mix = deskNow();
}

bool Engine::songHasOwnMix (int songIndex) const
{
    return songIndex >= 0 && songIndex < (int) setup.songs.size() && setup.songs[(size_t) songIndex].ownMix;
}

void Engine::recallSongMix (int songIndex)
{
    const bool was = songHasOwnMix (setup.mixSong), now = songHasOwnMix (songIndex);
    if (! was) setup.mixSong = -1;
    if (now && songIndex == setup.mixSong) return;          // already on the faders
    if (now)
    {
        if (! was) setup.baseMix = deskNow();               // the setup's own, to come back to
        setup.mixSong = songIndex;
        putDesk (setup.songs[(size_t) songIndex].mix);
    }
    else if (was)
    {
        setup.mixSong = -1;
        putDesk (setup.baseMix);
    }
}

void Engine::setSongOwnMix (int songIndex, bool on)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& song = setup.songs[(size_t) songIndex];
    if (song.ownMix == on) return;
    const bool up = songIndex == currentSongIndex();
    if (on)
    {
        // It starts as the desk is now. For the song that is up, the setup's mix is what the faders were on.
        if (up && ! songHasOwnMix (setup.mixSong)) setup.baseMix = deskNow();
        song.ownMix = true;
        song.mix = deskNow();
        if (up) setup.mixSong = songIndex;
    }
    else
    {
        song.ownMix = false;
        song.mix = {};
        if (setup.mixSong == songIndex)
        {
            setup.mixSong = -1;
            putDesk (setup.baseMix);
        }
    }
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::syncNotches (int i)
{
    if (i < 0 || i >= (int) runtimes.size() || i >= (int) setup.inputs.size()) return;
    auto& rt = *runtimes[(size_t) i];
    const auto& notches = setup.inputs[(size_t) i].notches;
    const int n = jmin ((int) notches.size(), (int) InputDef::maxNotches);
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int k = 0; k < n; ++k)
    {
        // Narrow: a twelfth of an octave or so either side, so the voice around it is left alone
        const auto c = IIRCoefficients::makePeakFilter (rate, jlimit (40.0, rate * 0.45, (double) notches[(size_t) k].hz), 12.0,
                                                        Decibels::decibelsToGain (notches[(size_t) k].db));
        for (auto& f : rt.notch[k]) f.setCoefficients (c);
    }
    if (rt.notchBuf.getNumSamples() < jmax (blockSize, 64)) rt.notchBuf.setSize (2, jmax (blockSize, 64), false, false, true);
    rt.numNotches.store (n);
}

void Engine::addInputNotch (int i, float hz)
{
    if (! validInput (i) || ! setup.inputs[(size_t) i].isAudio() || hz < 40.0f) return;
    auto& notches = setup.inputs[(size_t) i].notches;
    bool deeper = false;
    for (auto& n : notches)
        if (std::abs (n.hz - hz) < n.hz * 0.03f) { n.db = jmax (-36.0f, n.db - 6.0f); deeper = true; break; }     // still ringing there: more of the same
    if (! deeper)
    {
        if ((int) notches.size() >= InputDef::maxNotches) return;
        notches.push_back ({ hz, -12.0f });
    }
    { const ScopedLock sl (lock); syncNotches (i); }
    heardRinging = {}; ringCandidate = {}; ringSeen = 0;
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::removeInputNotch (int i, int k)
{
    if (! validInput (i)) return;
    auto& notches = setup.inputs[(size_t) i].notches;
    if (k < 0 || k >= (int) notches.size()) return;
    notches.erase (notches.begin() + k);
    { const ScopedLock sl (lock); syncNotches (i); }
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setFindFeedback (bool on)
{
    findFeedback.store (on);
    if (on) feedbackTimer.startTimer (100); else feedbackTimer.stopTimer();
    heardRinging = {}; ringCandidate = {}; ringSeen = ringGone = 0;
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

Engine::Ringing Engine::listenForRinging()
{
    Ringing best;
    float bestClear = 0.0f;
    static constexpr int order = 12, n = 1 << order;
    static dsp::FFT fft (order);
    static dsp::WindowingFunction<float> window ((size_t) n, dsp::WindowingFunction<float>::hann);
    std::vector<float> data ((size_t) n * 2);
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int i = 0; i < (int) runtimes.size() && i < (int) setup.inputs.size(); ++i)
    {
        if (! setup.inputs[(size_t) i].isAudio()) continue;
        auto& rt = *runtimes[(size_t) i];
        const auto w = rt.ringWritten.load (std::memory_order_acquire);
        if (w < (uint32_t) n) continue;
        for (int k = 0; k < n; ++k)
            data[(size_t) k] = rt.ring[(size_t) ((w - (uint32_t) n + (uint32_t) k) % (uint32_t) InputRuntime::ringSize)];
        std::fill (data.begin() + n, data.end(), 0.0f);
        window.multiplyWithWindowingTable (data.data(), (size_t) n);
        fft.performFrequencyOnlyForwardTransform (data.data());
        const int lo = jmax (4, (int) (100.0 * n / rate)), hi = jmin (n / 2 - 2, (int) (12000.0 * n / rate));
        int p = lo;
        for (int b = lo; b <= hi; ++b) if (data[(size_t) b] > data[(size_t) p]) p = b;
        const float peak = data[(size_t) p] / (float) (n / 4);          // about the tone's own level (a Hann window halves it)
        if (peak < 0.003f) continue;                                    // under -50 dB: nothing to worry about
        // Around it, a third of an octave each way but for the peak's own skirt: a ring stands 25 dB clear
        double around = 0.0; int count = 0;
        for (int b = jmax (lo, (int) (p / 1.26)); b <= jmin (hi, (int) (p * 1.26) + 1); ++b)
            if (std::abs (b - p) > 4) { around += (double) data[(size_t) b] * data[(size_t) b]; ++count; }
        const float floorLevel = count > 0 ? (float) std::sqrt (around / count) : 0.0f;
        const float clear = Decibels::gainToDecibels (data[(size_t) p] / jmax (1.0e-9f, floorLevel));
        if (clear < 25.0f) continue;
        // ...and is one tone, not a note: a played or sung note has overtones, a ring next to none
        auto at = [&] (int b) { float m = 0.0f; for (int d = -2; d <= 2; ++d) if (b + d > 0 && b + d < n / 2) m = jmax (m, data[(size_t) (b + d)]); return m; };
        if (jmax (at (2 * p), at (3 * p)) > data[(size_t) p] * 0.1f) continue;
        if (clear > bestClear)
        {
            // Between the bins, by the parabola through the peak and its neighbours
            const float a = std::log (jmax (1.0e-9f, data[(size_t) (p - 1)])), b0 = std::log (jmax (1.0e-9f, data[(size_t) p])), c = std::log (jmax (1.0e-9f, data[(size_t) (p + 1)]));
            const float shift = std::abs (a - 2.0f * b0 + c) > 1.0e-6f ? 0.5f * (a - c) / (a - 2.0f * b0 + c) : 0.0f;
            bestClear = clear;
            best = { i, (float) (((double) p + jlimit (-0.5f, 0.5f, shift)) * rate / n) };
        }
    }
    return best;
}

/* Ten times a second while finding feedback: a ring is believed once it has been
   there, in one place, for most of a second, and shown until it has been gone for three. */
void Engine::feedbackTick()
{
    const auto now = listenForRinging();
    if (now.input >= 0 && now.input == ringCandidate.input && std::abs (now.hz - ringCandidate.hz) < ringCandidate.hz * 0.02f) ++ringSeen;
    else { ringCandidate = now; ringSeen = now.input >= 0 ? 1 : 0; }
    const auto was = heardRinging;
    if (ringSeen >= 7) { heardRinging = ringCandidate; ringGone = 0; }
    else if (heardRinging.input >= 0 && ++ringGone > 30) heardRinging = {};
    if (was.input != heardRinging.input || std::abs (was.hz - heardRinging.hz) > 1.0f)
        listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setClickDb (float dB)
{
    setup.clickDb = jlimit (-60.0f, 12.0f, dB);
    syncDesk();
    listeners.call ([] (Listener& l) { l.deskChanged(); });
}

void Engine::setOutputMonitor (int output, bool monitor)
{
    if (output <= 0 || output >= (int) setup.outputs.size() || output >= maxMonitorOutputs) return;
    auto& def = setup.outputs[(size_t) output];
    if (monitor && ! def.monitor)           // it starts as a copy of the house, its send effects too
    {
        def.monitorSendsDb.clear();
        for (const auto& sd : setup.sends) def.monitorSendsDb.push_back (sd.returnDb);
    }
    def.monitor = monitor;
    if (! monitor) outputs[(size_t) output]->hearsHouse.store (false);
    syncMonitorMix();
    listeners.call ([] (Listener& l) { l.outputsChanged(); });
}

void Engine::setMonitorLevel (int output, int source, float dB)
{
    if (output <= 0 || output >= (int) setup.outputs.size() || output >= maxMonitorOutputs) return;
    dB = jlimit (-60.0f, 12.0f, dB);
    if (source == monitorTrack)        setup.outputs[(size_t) output].monitorTrackDb = dB;
    else if (const int send = sendOfMonitor (source); send >= 0)
    {
        if (send >= (int) setup.sends.size()) return;
        if (setup.sends[(size_t) send].output == output) { setSendReturnDb (send, dB); return; }      // it comes back here: this is its return
        auto& levels = setup.outputs[(size_t) output].monitorSendsDb;
        while ((int) levels.size() <= send) levels.push_back (setup.monitorSendDb (output, (int) levels.size()));
        levels[(size_t) send] = dB;
    }
    else if (source == monitorClick)   setup.outputs[(size_t) output].monitorClickDb = dB;
    else if (source >= 0 && source < (int) setup.inputs.size())
    {
        auto& levels = setup.inputs[(size_t) source].monitorDb;
        if ((int) levels.size() <= output) levels.resize ((size_t) output + 1, 0.0f);
        levels[(size_t) output] = dB;
    }
    else return;
    syncMonitorMix();
}

float Engine::getMonitorLevel (int output, int source) const
{
    if (output < 0 || output >= (int) setup.outputs.size()) return 0.0f;
    if (source == monitorTrack)   return setup.outputs[(size_t) output].monitorTrackDb;
    if (const int send = sendOfMonitor (source); send >= 0) return setup.monitorSendDb (output, send);
    if (source == monitorClick)   return setup.outputs[(size_t) output].monitorClickDb;
    if (source < 0 || source >= (int) setup.inputs.size()) return 0.0f;
    const auto& levels = setup.inputs[(size_t) source].monitorDb;
    return output < (int) levels.size() ? levels[(size_t) output] : 0.0f;
}

void Engine::setOutputGainDb (int output, float dB)
{
    if (output < 0 || output >= (int) setup.outputs.size()) return;
    dB = jlimit (-60.0f, 12.0f, dB);
    setup.outputs[(size_t) output].gainDb = dB;
    outputs[(size_t) output]->gain.store (Decibels::decibelsToGain (dB, -60.0f));
}

void Engine::setOutputVolumeCC (int output, int cc)
{
    if (output < 0 || output >= (int) setup.outputs.size()) return;
    cc = jlimit (0, 127, cc);
    // One controller, one job: a pedal or another output that had it lets go.
    if (cc > 0)
    {
        for (int p = 0; p < numPedals; ++p)
            if (pedalCC[(size_t) p].load() == cc) { pedalField ((Pedal) p) = 0; pedalCC[(size_t) p].store (0); }
        for (int o = 0; o < (int) setup.outputs.size(); ++o)
            if (o != output && setup.outputs[(size_t) o].volumeCC == cc) { setup.outputs[(size_t) o].volumeCC = 0; outputs[(size_t) o]->volumeCC.store (0); }
    }
    setup.outputs[(size_t) output].volumeCC = cc;
    outputs[(size_t) output]->volumeCC.store (cc);
    listeners.call ([] (Listener& l) { l.outputsChanged(); l.setupChanged(); });
}

void Engine::setOutputPedalTopDb (int output, float dB)
{
    if (output < 0 || output >= (int) setup.outputs.size()) return;
    dB = jlimit (0.0f, 12.0f, dB);
    setup.outputs[(size_t) output].pedalTopDb = dB;
    outputs[(size_t) output]->pedalTop.store (Decibels::decibelsToGain (dB));
    listeners.call ([] (Listener& l) { l.outputsChanged(); l.setupChanged(); });
}

void Engine::armOutputVolumeLearn (int output)
{
    pedalLearning.store (-1);                                   // one learn at a time
    outputLearn.store (output >= 0 && output < (int) setup.outputs.size() ? output : -1);
}

void Engine::setInputOutput (int inputIndex, int output)
{
    if (! validInput (inputIndex) || output < 0 || output >= (int) setup.outputs.size()) return;
    setup.inputs[(size_t) inputIndex].output = output;
    runtimes[(size_t) inputIndex]->output.store (output);
    listeners.call ([] (Listener& l) { l.outputsChanged(); });
}

StringArray Engine::getAudioOutputChannelNames() const
{
    StringArray out;
    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        const auto names = d->getOutputChannelNames();
        const auto active = d->getActiveOutputChannels();
        for (int i = 0; i < names.size(); ++i)
            if (active[i]) out.add (names[i]);
    }
    return out;
}

bool Engine::ensureAudioOutputsOpen (int channelsNeeded)
{
    auto* d = deviceManager.getCurrentAudioDevice();
    if (d == nullptr) return false;
    if (d->getActiveOutputChannels().countNumberOfSetBits() >= channelsNeeded) return true;
    if (channelsNeeded > d->getOutputChannelNames().size()) return false;     // the device has no such channel

    auto s = deviceManager.getAudioDeviceSetup();
    s.useDefaultOutputChannels = false;
    s.outputChannels.clear();
    s.outputChannels.setRange (0, channelsNeeded, true);
    const auto err = deviceManager.setAudioDeviceSetup (s, true);
    const auto open = getAudioOutputChannelNames();
    std::fprintf (stderr, "[audio] opening %d output channels on '%s': %s, %d open\n", channelsNeeded,
                  s.outputDeviceName.toRawUTF8(), err.isEmpty() ? "ok" : err.toRawUTF8(), open.size());
    return err.isEmpty() && open.size() >= channelsNeeded;
}

int Engine::addInput (const String& name, InputDef::Kind kind)
{
    const NewTake take (*this);
    InputDef def;
    def.name = name;
    def.kind = kind;
    if (kind == InputDef::Kind::audio)
    {
        /* Whatever the device has open. Stereo when it has two, mono when
           one; the inputs panel is where to pick otherwise. */
        const int open = getAudioInputChannelNames().size();
        def.audioLeft = 0;
        def.audioRight = open >= 2 ? 1 : -1;
        ensureAudioInputsOpen();
    }
    setup.inputs.push_back (def);

    auto rt = makeInputRuntime (def);
    {
        const ScopedLock sl (lock);
        runtimes.push_back (std::move (rt));
    }
    const int idx = (int) setup.inputs.size() - 1;
    buildRack (idx);
    auto* prog = ensureProgramLoaded (idx, 0);
    {
        const ScopedLock sl (lock);
        runtimes[(size_t) idx]->active = prog;
    }
    fillMixes();
    syncMonitorMix();                       // with something soloed, it is quiet like the others
    refreshNotesFrom();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return idx;
}

/* An input removed: sidechains that listened to it hear nothing, and those
   listening to a later one follow it down -- in the setup and in what is loaded.
   Under the lock. */
void Engine::renumberSidechains (int removed)
{
    auto moved = [removed] (int v) { return v == removed ? (int) EffectDef::sidechainNone : v > removed ? v - 1 : v; };
    auto defs = [&] (std::vector<EffectDef>& chain) { for (auto& e : chain) e.sidechain = moved (e.sidechain); };
    auto program = [&] (ProgramDef& p) { defs (p.effects); for (auto& sd : p.slots) { defs (sd.effects); defs (sd.midiEffects); } };
    for (auto& in : setup.inputs) { for (auto& p : in.programs) program (p); program (in.rack); }
    for (auto& o : setup.outputs) program (o.chain);
    for (auto& k : setup.sends) program (k.chain);
    for (auto& p : setup.shared) program (p);

    auto live = [&] (std::vector<std::unique_ptr<EffectRuntime>>& chain) { for (auto& e : chain) e->sidechain.store (moved (e->sidechain.load())); };
    auto loaded = [&] (ProgramRuntime& p) { live (p.effects); for (auto& sl : p.slots) { live (sl->effects); live (sl->midiEffects); } };
    for (auto& in : runtimes)
    {
        for (auto& [n, p] : in->loaded) loaded (*p);
        if (in->rack != nullptr) loaded (*in->rack);
    }
    for (auto& o : outputs) loaded (o->chain);
    for (auto& k : sends) loaded (k->chain);
    for (auto& p : sharedRuntimes) loaded (*p);
}

void Engine::removeInput (int inputIndex)
{
    if (! validInput (inputIndex)) return;

    const NewTake take (*this);
    std::unique_ptr<InputRuntime> in;
    {
        const ScopedLock sl (lock);
        in = std::move (runtimes[(size_t) inputIndex]);
        runtimes.erase (runtimes.begin() + inputIndex);
        renumberSidechains (inputIndex);
        // Nodes report their input index for "touched" events; fix the survivors.
        for (int i = inputIndex; i < (int) runtimes.size(); ++i)
            for (auto& [p, rt] : runtimes[(size_t) i]->loaded)
            {
                rt->address.store (i);
                for (auto& s : rt->slots)
                {
                    s->inputIndex.store (i);
                    for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) e->inputIndex.store (i);
                }
                for (auto& e : rt->effects) e->inputIndex.store (i);
            }
        for (int i = inputIndex; i < (int) runtimes.size(); ++i)
            if (auto& rack = runtimes[(size_t) i]->rack)
            {
                rack->address.store (inputRackAddress (i));
                for (auto& e : rack->effects) e->inputIndex.store (inputRackAddress (i));
            }
        // Rows that play another input's sounds follow it down in the same moment.
        for (auto& r : runtimes)
            for (auto& [p, rt] : r->loaded)
                for (auto& sd : rt->slots)
                    if (sd->isInputSlot)
                    {
                        const int t = sd->targetInput.load();
                        if (t == inputIndex) sd->targetInput.store (-1);
                        else if (t > inputIndex) sd->targetInput.store (t - 1);
                    }
    }

    if (tunerInput == inputIndex) tunerInput = -1;
    else if (tunerInput > inputIndex) --tunerInput;
    setup.inputs.erase (setup.inputs.begin() + inputIndex);
    if ((size_t) inputIndex < setup.baseMix.inputs.size())
        setup.baseMix.inputs.erase (setup.baseMix.inputs.begin() + inputIndex);
    syncDesk();                 // it may have been the one soloed
    // Songs hold one program per input, by index: the entry for this input goes, the rest shift.
    for (auto& song : setup.songs)
    {
        if ((size_t) inputIndex < song.programs.size())
            song.programs.erase (song.programs.begin() + inputIndex);
        if ((size_t) inputIndex < song.mix.inputs.size())
            song.mix.inputs.erase (song.mix.inputs.begin() + inputIndex);
        /* Section and scene actions name inputs by index too: those for this
           input go, and those for later inputs follow it down -- else a scene
           would put the wrong keyboard on a program. */
        for (auto& m : song.markers)
        {
            if (m.trigger.input == inputIndex) m.trigger = {};
            else if (m.trigger.input > inputIndex) --m.trigger.input;
            auto& acts = m.actions;
            acts.erase (std::remove_if (acts.begin(), acts.end(), [inputIndex] (const ActionDef& a)
                { return (a.kind == ActionDef::Kind::program || a.kind == ActionDef::Kind::effect || a.kind == ActionDef::Kind::instrument || a.kind == ActionDef::Kind::preset) && a.input == inputIndex; }), acts.end());
            for (auto& a : acts)
                if ((a.kind == ActionDef::Kind::program || a.kind == ActionDef::Kind::effect || a.kind == ActionDef::Kind::instrument || a.kind == ActionDef::Kind::preset) && a.input > inputIndex) --a.input;
        }
    }
    // Slots that played this input's sounds, or a later input's, follow the renumbering.
    for (auto& other : setup.inputs)
        for (auto& prog : other.programs)
            for (auto& sd : prog.slots)
                if (sd.isInput())
                {
                    if (sd.targetInput == inputIndex)     { sd.targetInput = -1; sd.targetInputName = tr ("(removed input)"); }
                    else if (sd.targetInput > inputIndex) --sd.targetInput;
                }
    refreshNotesFrom();
    // Last: plugins may take their time to quit, and everything above must not wait for them.
    for (auto& [p, rt] : in->loaded)
        destroyProgramPlugins (*rt);
    if (in->rack != nullptr)
        destroyProgramPlugins (*in->rack);
    openMidiDevices();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setInputName (int inputIndex, const String& name)
{
    if (! validInput (inputIndex)) return;
    const auto was = setup.inputs[(size_t) inputIndex].name;
    setup.inputs[(size_t) inputIndex].name = name;
    for (auto& in : setup.inputs)
    {
        for (auto& prog : in.programs)
            for (auto& sd : prog.slots)
                if (sd.isInput() && sd.targetInput == inputIndex) sd.targetInputName = name;
        if (in.notesFromName.isNotEmpty() && in.notesFromName == was) in.notesFromName = name;   // a microphone keeps hearing it
    }
    refreshNotesFrom();
}

void Engine::setInputMidiDevice (int inputIndex, const MidiDeviceInfo& info)
{
    if (! validInput (inputIndex)) return;
    auto& def = setup.inputs[(size_t) inputIndex];
    def.midiDeviceIdentifier = info.identifier;
    def.midiDeviceName = info.name;
    openMidiDevices();
}

void Engine::setInputExtraDevices (int inputIndex, const StringArray& names)
{
    if (! validInput (inputIndex)) return;
    auto& def = setup.inputs[(size_t) inputIndex];
    def.extraDeviceNames.clear();
    for (const auto& n : names)
        if (n.isNotEmpty() && n != def.midiDeviceName) def.extraDeviceNames.addIfNotAlreadyThere (n);
    openMidiDevices();
}

void Engine::setInputControlSwaps (int inputIndex, const std::map<int, int>& swaps)
{
    if (! validInput (inputIndex)) return;
    auto& def = setup.inputs[(size_t) inputIndex];
    def.controlSwaps.clear();
    for (const auto& [from, to] : swaps)
        if (from >= 0 && from < 128 && to >= 0 && to < 128 && from != to) def.controlSwaps[from] = to;
    applyInputDef (*runtimes[(size_t) inputIndex], def);
}

void Engine::setInputControlNames (int inputIndex, const std::map<int, String>& names)
{
    if (! validInput (inputIndex)) return;
    auto& def = setup.inputs[(size_t) inputIndex];
    def.controlNames.clear();
    for (const auto& [cc, name] : names)
        if (cc >= 0 && cc < 128 && name.trim().isNotEmpty()) def.controlNames[cc] = name.trim();
}

void Engine::armControlTeach (int inputIndex)
{
    controlTeachInput.store (validInput (inputIndex) ? inputIndex : -1);
}

std::vector<Engine::ControlUse> Engine::controlUses (int inputIndex) const
{
    std::map<int, StringArray> jobs;
    if (! validInput (inputIndex)) return {};
    const auto& def = setup.inputs[(size_t) inputIndex];
    auto soundName = [] (int p, const ProgramDef& pd) { return tr ("sound {number}", { { "number", String (p).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " " + pd.name : String()) } }); };

    // The sounds' mappings: one line per controller and target name, counting the sounds.
    std::map<int, std::map<String, StringArray>> mapped;
    for (int p = 0; p < (int) def.programs.size(); ++p)
    {
        const auto& pd = def.programs[(size_t) p];
        for (const auto& m : pd.mappings)
            if (m.source == MappingDef::Source::CC && m.number > 0)
                mapped[m.number][m.paramName.isNotEmpty() ? m.paramName : tr ("a setting")].addIfNotAlreadyThere (soundName (p, pd));
        for (const auto& k : pd.panel)
            if (k.cc > 0) jobs[k.cc].add (tr ("the {name} knob of {sound}", { { "name", k.name }, { "sound", soundName (p, pd) } }));
    }
    for (const auto& [cc, targets] : mapped)
        for (const auto& [target, sounds] : targets)
            jobs[cc].add (sounds.size() == 1 ? tr ("{setting} in {sound}", { { "setting", target }, { "sound", sounds[0] } })
                                              : tr ("{setting} in {n} sounds", { { "setting", target }, { "n", String (sounds.size()) } }));

    for (int k = 0; k < SurfaceControls::numKnobs; ++k)
        if (const int cc = def.controls.knobCC[(size_t) k]; cc > 0) jobs[cc].add (tr ("physical knob {knob}", { { "knob", String (k + 1) } }));
    for (int a = 0; a < SurfaceControls::numActions; ++a)
        if (const int cc = SurfaceControls::ccOf (def.controls.buttons[(size_t) a]); cc > 0)
            jobs[cc].add (tr ("the {job} button", { { "job", SurfaceControls::actionName (a) } }));
    for (int p = 0; p < numPedals; ++p)
        if (const int cc = pedalCC[(size_t) p].load(); cc > 0) jobs[cc].add (tr ("the {job} pedal", { { "job", pedalName ((Pedal) p) } }));
    for (const auto& song : setup.songs)
        for (const auto& mk : song.markers)
            if (mk.trigger.kind == MarkerDef::Trigger::Kind::controller && mk.trigger.input == inputIndex && mk.trigger.number > 0)
                jobs[mk.trigger.number].add (tr ("part {part} of {song}", { { "part", mk.name }, { "song", song.name } }));
    // A controller only named, or only swapped, is listed too: the player asked for it.
    for (const auto& [cc, name] : def.controlNames) jobs[cc];
    for (const auto& [from, to] : def.controlSwaps) jobs[to];

    std::vector<ControlUse> out;
    for (auto& [cc, list] : jobs) out.push_back ({ cc, list });
    return out;
}

std::vector<Engine::ControlJob> Engine::controlJobs() const
{
    using Kind = ControlJob::Kind;
    using By = ControlJob::By;
    std::vector<ControlJob> out;
    auto shortName = [] (const String& s) { return s.upToFirstOccurrenceOf ("  (", false, false).trim(); };
    auto chain = [&] (int address, int program, int input, const ProgramDef& def, const String& where)
    {
        for (int i = 0; i < (int) def.mappings.size(); ++i)
        {
            const auto& m = def.mappings[(size_t) i];
            if (m.source != MappingDef::Source::CC || m.number <= 0) continue;       // the pitch wheel and pressure: no control the window teaches
            String of;
            if (const int send = MappingDef::sendOf (m.slot); send >= 0) of = isPositiveAndBelow (send, (int) setup.sends.size()) ? setup.sends[(size_t) send].name : String();
            else if (m.effect < 0) of = isPositiveAndBelow (m.slot, (int) def.slots.size()) ? def.slots[(size_t) m.slot].displayName() : String();
            else if (const auto* fx = def.chainFor (m.slot); fx != nullptr && m.effect < (int) fx->size()) of = (*fx)[(size_t) m.effect].displayName();
            ControlJob j { Kind::mapping, input, By::controller, m.number, {}, address, program, i, 0, {}, where };
            const auto setting = m.paramName.isNotEmpty() ? shortName (m.paramName) : tr ("a setting");
            j.what = of.isNotEmpty() ? of + ": " + setting : setting;
            out.push_back (j);
        }
        std::map<int, int> places;
        for (const auto& k : def.panel)
        {
            const int place = places[k.slot]++;
            if (k.cc > 0) out.push_back ({ Kind::panelKnob, input, By::controller, k.cc, {}, address, program, k.slot, place, k.name, where });
        }
    };
    const auto& inputs = setup.inputs;
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        const auto& in = inputs[(size_t) i];
        for (int p = 0; p < (int) in.programs.size(); ++p)
        {
            const auto& pd = in.programs[(size_t) p];
            if (! pd.mappings.empty() || ! pd.panel.empty())
                chain (i, p, i, pd, tr ("{sound} on {input}", { { "sound", String (p).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " " + pd.name : String()) }, { "input", in.name } }));
        }
        chain (inputRackAddress (i), 0, i, in.rack, tr ("every sound on {input}", { { "input", in.name } }));
        for (int k = 0; k < SurfaceControls::numKnobs; ++k)
            if (const int cc = in.controls.knobCC[(size_t) k]; cc > 0)
                out.push_back ({ Kind::physicalKnob, i, By::controller, cc, {}, k, 0, 0, 0, tr ("Physical knob {n}", { { "n", String (k + 1) } }), tr ("every sound on {input}", { { "input", in.name } }) });
        for (int a = 0; a < SurfaceControls::numActions; ++a)
        {
            const auto& id = in.controls.buttons[(size_t) a];
            if (id.isEmpty()) continue;
            const int cc = SurfaceControls::ccOf (id);
            out.push_back ({ Kind::button, i, cc > 0 ? By::controller : By::none, cc, cc > 0 ? String() : id, a, 0, 0, 0,
                             SurfaceControls::actionName (a), tr ("every sound on {input}", { { "input", in.name } }) });
        }
    }
    for (int k = 0; k < (int) setup.shared.size(); ++k)
        chain (sharedAddress, k, -1, setup.shared[(size_t) k], tr ("every sound with {name}", { { "name", setup.shared[(size_t) k].name } }));
    for (int o = 0; o < (int) setup.outputs.size(); ++o)
    {
        const auto& def = setup.outputs[(size_t) o];
        if (def.volumeCC > 0) out.push_back ({ Kind::outputVolume, -1, By::controller, def.volumeCC, {}, o, 0, 0, 0, tr ("{name} volume", { { "name", def.name } }), tr ("everywhere") });
        if (const auto* d = programAt (outputAddress (o), 0)) chain (outputAddress (o), 0, -1, *d, tr ("everywhere, on {name}", { { "name", def.name } }));
    }
    for (int s = 0; s < (int) setup.sends.size(); ++s)
        if (const auto* d = programAt (sendAddress (s), 0)) chain (sendAddress (s), 0, -1, *d, tr ("everywhere, on {name}", { { "name", setup.sends[(size_t) s].name } }));
    for (int p = 0; p < numPedals; ++p)
        if (const int cc = pedalCC[(size_t) p].load(); cc > 0)
            out.push_back ({ Kind::pedal, -1, By::controller, cc, {}, p, 0, 0, 0, pedalName ((Pedal) p), tr ("everywhere") });
    for (int s = 0; s < (int) setup.songs.size(); ++s)
        for (int p = 0; p < (int) setup.songs[(size_t) s].markers.size(); ++p)
        {
            const auto& mk = setup.songs[(size_t) s].markers[(size_t) p];
            if (mk.trigger.kind != By::none)
                out.push_back ({ Kind::songPart, mk.trigger.input, mk.trigger.kind, mk.trigger.number, {}, s, p, 0, 0,
                                 tr ("Go to {part}", { { "part", mk.name } }), tr ("the song {song}", { { "song", setup.songs[(size_t) s].name } }) });
        }
    return out;
}

void Engine::forgetControlJob (const ControlJob& j)
{
    switch (j.kind)
    {
        case ControlJob::Kind::mapping:
            // The one it was: the list may have moved since
            if (const auto* def = programAt (j.a, j.b); def != nullptr && isPositiveAndBelow (j.c, (int) def->mappings.size()) && def->mappings[(size_t) j.c].number == j.number)
                removeMapping (j.a, j.b, j.c);
            break;
        case ControlJob::Kind::panelKnob:    givePanelController (j.a, j.b, j.c, j.d, 0); break;
        case ControlJob::Kind::pedal:        setPedalCC ((Pedal) j.a, 0); break;
        case ControlJob::Kind::outputVolume: setOutputVolumeCC (j.a, 0); break;
        case ControlJob::Kind::songPart:     setPartTrigger (j.a, j.b, {}); break;
        case ControlJob::Kind::physicalKnob:
        case ControlJob::Kind::button:
        {
            if (! validInput (j.input)) break;
            auto c = setup.inputs[(size_t) j.input].controls;
            if (j.kind == ControlJob::Kind::button) c.buttons[(size_t) j.a].clear(); else c.knobCC[(size_t) j.a] = 0;
            setInputControls (j.input, c);
            break;
        }
    }
}

Engine::Meets Engine::howTheyMeet (const ControlJob& job, int input, ControlJob::By by, int number, const ControlJob& other) const
{
    using Kind = ControlJob::Kind;
    if (job.isSame (other) || other.by != by || other.number != number || by == ControlJob::By::none) return Meets::no;
    auto isSetting = [] (const ControlJob& j) { return j.kind == Kind::mapping || j.kind == Kind::panelKnob; };
    auto isRig     = [] (const ControlJob& j) { return isOutputAddress (j.a) || isSendAddress (j.a); };        // of a setting: heard from any keyboard
    auto isAnyInputs = [&] (const ControlJob& j) { return j.kind == Kind::pedal || j.kind == Kind::outputVolume || (isSetting (j) && isRig (j)); };
    // Both on one input's controls, or one of them on everybody's
    if (! isAnyInputs (job) && ! isAnyInputs (other) && other.input >= 0 && input >= 0 && other.input != input) return Meets::no;

    /* In the order a controller is heard (routeMidi): a song's part, the pedals, the outputs' and sends'
       knobs (which pass it on), an output's volume, the keyboard's own knobs and buttons, the sounds. */
    if (job.kind == Kind::songPart)   return other.kind == Kind::songPart ? (job.a == other.a ? Meets::takes : Meets::no) : Meets::otherWaits;
    if (other.kind == Kind::songPart) return Meets::thisWaits;
    if (job.kind == Kind::pedal)      return other.kind == Kind::pedal || other.kind == Kind::outputVolume ? Meets::takes : Meets::otherWaits;
    if (other.kind == Kind::pedal)    return Meets::takes;
    if ((isSetting (job) && isRig (job)) || (isSetting (other) && isRig (other))) return Meets::together;
    if (job.kind == Kind::outputVolume)   return other.kind == Kind::outputVolume ? Meets::takes : Meets::otherWaits;
    if (other.kind == Kind::outputVolume) return Meets::takes;
    const bool jobOwn = ! isSetting (job), otherOwn = ! isSetting (other);
    if (jobOwn)   return otherOwn ? Meets::takes : Meets::otherWaits;
    if (otherOwn) return Meets::takes;
    // Two settings: together when a sound can have both in play at once
    const bool sameSound = job.a == other.a && job.b == other.b;
    return sameSound || isInputRackAddress (job.a) || isInputRackAddress (other.a) ? Meets::together : Meets::no;
}

StringArray Engine::getInputExtraDevicesHeard (int inputIndex) const
{
    StringArray names;
    if (! validInput (inputIndex)) return names;
    /* The ports are asked for with the audio lock free: listing them talks to
       the system's sequencer, and the audio would wait for its answer. */
    StringArray wanted;
    {
        const ScopedLock sl (lock);
        wanted = runtimes[(size_t) inputIndex]->extraIdentifiers;
    }
    for (const auto& d : MidiInput::getAvailableDevices())
        if (wanted.contains (d.identifier)) names.addIfNotAlreadyThere (d.name);
    return names;
}

void Engine::setInputChannel (int inputIndex, int channel)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].channel = jlimit (0, 16, channel);
    runtimes[(size_t) inputIndex]->channel.store (channel);
}

void Engine::setInputAudioChannels (int inputIndex, int left, int right)
{
    if (! validInput (inputIndex)) return;
    auto& def = setup.inputs[(size_t) inputIndex];
    def.audioLeft = jlimit (0, 63, left);
    def.audioRight = jlimit (-1, 63, right);
    runtimes[(size_t) inputIndex]->audioLeft.store (def.audioLeft);
    runtimes[(size_t) inputIndex]->audioRight.store (def.audioRight);
}

void Engine::setProgramInputGainDb (int inputIndex, int program, float dB)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    dB = jlimit (-60.0f, 24.0f, dB);
    setup.inputs[(size_t) inputIndex].programs[(size_t) program].inputGainDb = dB;
    if (auto* rt = getLoaded (inputIndex, program))
        rt->inputGain.store (Decibels::decibelsToGain (dB, -60.0f));
}

Engine::InputLevel Engine::getOutputLevel (int output) const
{
    InputLevel l;
    if (output < 0 || output >= (int) outputs.size()) return l;
    const auto& o = *outputs[(size_t) output];
    l.left = o.levelL.load (std::memory_order_relaxed);
    l.right = o.levelR.load (std::memory_order_relaxed);
    const auto clipAt = o.clipMs.load (std::memory_order_relaxed);
    l.clipped = clipAt != 0 && Time::getMillisecondCounter() - clipAt < 2000;
    return l;
}

Engine::InputLevel Engine::getInputLevel (int inputIndex) const
{
    InputLevel l;
    if (! validInput (inputIndex) || inputIndex >= (int) runtimes.size()) return l;
    const auto& rt = *runtimes[(size_t) inputIndex];
    if (! rt.audio.load (std::memory_order_relaxed)) return l;
    l.left = rt.levelL.load (std::memory_order_relaxed);
    l.right = rt.levelR.load (std::memory_order_relaxed);
    const auto clipAt = rt.clipMs.load (std::memory_order_relaxed);
    l.clipped = clipAt != 0 && Time::getMillisecondCounter() - clipAt < 2000;
    return l;
}

StringArray Engine::getAudioInputChannelNames() const
{
    StringArray out;
    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        // In callback order: the open channels only, as the audio thread sees them.
        const auto names = d->getInputChannelNames();
        const auto active = d->getActiveInputChannels();
        for (int i = 0; i < names.size(); ++i)
            if (active[i]) out.add (names[i]);
    }
    return out;
}

bool Engine::ensureAudioInputsOpen()
{
    auto* d = deviceManager.getCurrentAudioDevice();
    if (d == nullptr) return false;
    if (d->getActiveInputChannels().countNumberOfSetBits() > 0) return true;

    auto s = deviceManager.getAudioDeviceSetup();
    if (s.inputDeviceName.isEmpty()) s.inputDeviceName = s.outputDeviceName;
    /* Only a device that has inputs is asked for them. Asking one that has
       none (a keyboard whose USB audio only plays) fails, and JUCE answers a
       failed change by closing the device altogether: the sound went, the
       watch brought it back seconds later, and the keyboard squealed at
       having its stream cut and restarted while it was starting up. */
    if (auto* type = deviceManager.getCurrentDeviceTypeObject(); type != nullptr && ! type->getDeviceNames (true).contains (s.inputDeviceName))
    {
        if (saidNoInputsOn != s.inputDeviceName)
        {
            saidNoInputsOn = s.inputDeviceName;
            std::fprintf (stderr, "[audio] '%s' has no inputs: the audio inputs stay silent until an input device is chosen in Audio...\n", s.inputDeviceName.toRawUTF8());
        }
        return false;
    }
    /* The first two channels, named: "default input channels" means as many
       as initialise() asked for, which is none -- the device opened fine
       with no inputs at all the first time round. */
    s.useDefaultInputChannels = false;
    s.inputChannels.clear();
    s.inputChannels.setRange (0, 2, true);
    const auto err = deviceManager.setAudioDeviceSetup (s, true);
    const auto open = getAudioInputChannelNames();
    std::fprintf (stderr, "[audio] opening inputs on '%s' (type %s, outputs on '%s'): %s, %d input channel(s) open%s%s\n",
                  s.inputDeviceName.toRawUTF8(), deviceManager.getCurrentAudioDeviceType().toRawUTF8(),
                  s.outputDeviceName.toRawUTF8(), err.isEmpty() ? "ok" : err.toRawUTF8(), open.size(),
                  open.isEmpty() ? "" : ": ", open.joinIntoString (", ").toRawUTF8());
    return err.isEmpty() && open.size() > 0;
}

void Engine::setInputProgramChangeChannel (int inputIndex, int channel)
{
    if (! validInput (inputIndex)) return;
    channel = jlimit (-1, 16, channel);
    setup.inputs[(size_t) inputIndex].programChangeChannel = channel;
    runtimes[(size_t) inputIndex]->programChangeChannel.store (channel);
}

void Engine::setInputNotesMuted (int inputIndex, bool muted)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].notesMuted = muted;
    if (inputIndex < (int) runtimes.size()) runtimes[(size_t) inputIndex]->notesMuted.store (muted);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setInputHiddenOnStage (int inputIndex, bool hidden)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].hiddenOnStage = hidden;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setInputRespondToProgramChange (int inputIndex, bool b)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].respondToProgramChange = b;
    runtimes[(size_t) inputIndex]->respondToProgramChange.store (b);
}

File Engine::getRecordingsFolder() const
{
    if (setupFile != File())
        return setupFile.getSiblingFile (setupFile.getFileNameWithoutExtension().upToLastOccurrenceOf (".stagerig", false, false) + ".stagerig.recordings");
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("StageRig recordings");
}

bool Engine::startRecording (String& error)
{
    if (recorder.isRecording()) return true;
    StringArray outNames, inNames;
    for (const auto& o : setup.outputs) outNames.add (o.name);
    for (const auto& in : setup.inputs) inNames.add (in.name);
    if (outNames.isEmpty()) outNames.add ("Main");
    // Each input on its own as well, after the outputs' files: the night as a multitrack.
    const int numOutFiles = outNames.size();
    if (setup.recordInputs)
        for (const auto& in : setup.inputs) outNames.add ("Input - " + in.name);
    const File take = getRecordingsFolder().getNonexistentChildFile (Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), "", false);
    const bool ok = recorder.start (take, outNames, inNames, sampleRate, jmax (blockSize, 64), error);
    recordInputsFrom.store (ok && setup.recordInputs ? numOutFiles : -1);
    listeners.call ([] (Listener& l) { l.transportChanged(); });
    return ok;
}

void Engine::stopRecording()
{
    if (! recorder.isRecording()) return;
    { const ScopedLock sl (lock); recorder.disarm(); recordInputsFrom.store (-1); }       // the audio thread stops writing before the writers go
    recorder.stop();
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

bool Engine::sendsClockTo (const String& identifier) const
{
    for (const auto& c : setup.clockOut) if (c.identifier == identifier) return true;
    return false;
}

void Engine::setClockTo (const MidiDeviceInfo& device, bool on)
{
    auto& list = setup.clockOut;
    list.erase (std::remove_if (list.begin(), list.end(), [&] (const Setup::MidiPortRef& c) { return c.identifier == device.identifier; }), list.end());
    if (on) list.push_back ({ device.identifier, device.name });
    resolveClockPorts();
    resolveClockIn();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

Array<MidiDeviceInfo> Engine::midiClockSources()
{
    Array<MidiDeviceInfo> out;
    for (const auto& d : MidiInput::getAvailableDevices())
        if (! d.name.containsIgnoreCase ("Midi Through")) out.add (d);
    return out;
}

void Engine::setClockFrom (const MidiDeviceInfo& device)
{
    setup.clockIn = { device.identifier, device.name };
    resolveClockIn();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setClockStartStop (bool on)
{
    setup.clockInStartStop = on;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

bool Engine::isClockArriving() const
{
    const double at = clockTickMs.load (std::memory_order_relaxed);
    return at > 0.0 && Time::getMillisecondCounterHiRes() - at < 1000.0;
}

/** The followed device's port, opened as it is now: by its number if that is
    still the device of that name, else by its name (replugged, it comes back
    under another number). Gone, or none chosen: no port, and no tempo from it. */
void Engine::resolveClockIn()
{
    String want;
    if (setup.clockIn.name.isNotEmpty() || setup.clockIn.identifier.isNotEmpty())
    {
        const auto available = MidiInput::getAvailableDevices();
        for (const auto& d : available) if (d.identifier == setup.clockIn.identifier && (setup.clockIn.name.isEmpty() || d.name == setup.clockIn.name)) want = d.identifier;
        if (want.isEmpty()) for (const auto& d : available) if (d.name == setup.clockIn.name) { want = d.identifier; break; }
    }
    if (clockInPort != nullptr && clockInPort->getIdentifier() == want) return;
    clockInPort.reset();
    clockTickMs.store (0.0);
    if (want.isEmpty()) return;
    clockInPort = MidiInput::openDevice (want, &clockIn);
    if (clockInPort != nullptr) clockInPort->start();
}

void Engine::clockInMessage (const MidiMessage& m, double seconds)
{
    if (m.isMidiClock())
    {
        clockTickMs.store (Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
        const double bpm = clockFollower.tick (seconds);
        if (bpm < 20.0 || bpm > 300.0) return;
        /* To a tenth, and only when the rig is not there already: a steady
           clock read a hair differently each beat is one tempo, not a stream
           of them. Handed on ten times a second at most. */
        const double rounded = std::round (bpm * 10.0) / 10.0;
        if (std::abs (rounded - tempoAtomic.load (std::memory_order_relaxed)) < 0.15 || seconds - clockPostedAt < 0.1) return;
        clockPostedAt = seconds;
        clockInTempo.store (rounded);
        postEvent ({ Event::clockTempo, 0, 0, 0, 0, 0 });
    }
    else if (m.isMidiStart() || m.isMidiContinue()) { clockFollower.reset(); postEvent ({ Event::clockStartStop, 0, 1, 0, 0, 0 }); }
    else if (m.isMidiStop())                                                  postEvent ({ Event::clockStartStop, 0, 0, 0, 0, 0 });
}

void Engine::resolveClockPorts()
{
    int n = 0;
    for (const auto& c : setup.clockOut)
    {
        if (n >= MidiOuts::kMaxPorts) break;
        if (const int port = midiOuts.portFor (c.identifier, c.name); port >= 0) clockPorts[n++].store (port);
    }
    numClockPorts.store (n);
}

void Engine::sendClock (int numSamples, double chunkStartMs, bool trackStarted, bool trackStopped)
{
    const int n = numClockPorts.load (std::memory_order_relaxed);
    if (n <= 0) { clockSamplesToNext = 0.0; return; }
    /* Twenty-four ticks a beat, free-running at the rig's tempo so a synced
       device follows a tap at once; Start when the track starts, so its bar
       one is the device's bar one, and Stop when the track stops. */
    if (trackStarted)
    {
        clockSamplesToNext = 0.0;
        for (int i = 0; i < n; ++i) midiOuts.push (clockPorts[i].load (std::memory_order_relaxed), MidiMessage::midiStart(), chunkStartMs);
    }
    const double samplesPerTick = sampleRate * 60.0 / (jmax (20.0, tempoAtomic.load (std::memory_order_relaxed)) * 24.0);
    while (clockSamplesToNext < (double) numSamples)
    {
        const double at = chunkStartMs + clockSamplesToNext * 1000.0 / sampleRate;
        for (int i = 0; i < n; ++i) midiOuts.push (clockPorts[i].load (std::memory_order_relaxed), MidiMessage::midiClock(), at);
        clockTicks.fetch_add (1, std::memory_order_relaxed);
        clockSamplesToNext += samplesPerTick;
    }
    clockSamplesToNext -= (double) numSamples;
    if (trackStopped)
        for (int i = 0; i < n; ++i) midiOuts.push (clockPorts[i].load (std::memory_order_relaxed), MidiMessage::midiStop(), chunkStartMs + numSamples * 1000.0 / sampleRate);
}

void Engine::midiDevicesChanged() { midiDevicesChanged ({}); }

/* A USB keyboard or interface that drops out and comes back quickly can come back
   under the very port numbers it had, so the device list looks unchanged and its
   old, dead connections stay open: the keys go silent with nothing said. The
   kernel numbers every arrival afresh, though, so a sound card whose USB device
   number changed has been away. Its ports are opened again, and what its inputs
   held is let go. A card's MIDI ports are ALSA client 16 + 4 x card. */
void Engine::watchUsbReconnects()
{
   #if JUCE_LINUX
    const auto now = Time::getMillisecondCounter();
    if (now - lastUsbWatch < 1000) return;
    lastUsbWatch = now;

    StringArray cards;
    for (const auto& e : RangedDirectoryIterator (File ("/sys/class/sound"), false, "card*", File::findFilesAndDirectories))
    {
        const auto name = e.getFile().getFileName();
        if (! name.substring (4).containsOnly ("0123456789") || name.length() <= 4) continue;
        char resolved[PATH_MAX];
        if (::realpath (e.getFile().getChildFile ("device").getFullPathName().toRawUTF8(), resolved) == nullptr) continue;
        const auto usb = File (String (CharPointer_UTF8 (resolved))).getParentDirectory();
        const auto devnum = usb.getChildFile ("devnum");
        if (! devnum.existsAsFile()) continue;          // not on USB
        cards.add (name.substring (4) + "|" + usb.getFullPathName() + "|" + devnum.loadFileAsString().trim());
    }
    if (usbCards.isEmpty() && ! usbCardsKnown) { usbCards = cards; usbCardsKnown = true; return; }
    if (cards == usbCards) return;

    StringArray again;     // card numbers present before and now, but a new arrival
    for (const auto& c : cards)
    {
        const auto card = c.upToFirstOccurrenceOf ("|", false, false);
        for (const auto& old : usbCards)
            if (old.upToFirstOccurrenceOf ("|", false, false) == card && old != c) again.add (card);
    }
    usbCards = cards;
    if (again.isEmpty()) return;

    StringArray reconnected, names;
    auto ports = MidiInput::getAvailableDevices();
    ports.addArray (MidiOutput::getAvailableDevices());
    for (const auto& d : ports)
    {
        const int client = d.identifier.upToFirstOccurrenceOf ("-", false, false).getIntValue();
        if (client >= 16 && client < 128 && again.contains (String ((client - 16) / 4)))
        {
            reconnected.addIfNotAlreadyThere (d.identifier);
            names.addIfNotAlreadyThere (d.name.trim());
        }
    }
    if (reconnected.isEmpty()) return;
    midiDevicesChanged (reconnected);
    listeners.call ([n = names.joinIntoString (", ")] (Listener& l) { l.statusMessage (tr ("{devices} reconnected.", { { "devices", n } })); });
   #endif
}

void Engine::midiDevicesChanged (const StringArray& reconnected)
{
    StringArray now;
    const auto ins = MidiInput::getAvailableDevices();
    for (const auto& d : ins) now.add ("i " + d.name + "|" + d.identifier);
    for (const auto& d : MidiOutput::getAvailableDevices()) now.add ("o " + d.name + "|" + d.identifier);
    if (now == knownMidiDevices && reconnected.isEmpty()) return;

    /* A port that has just appeared, or come back: everything holding the port
       of that number lets go of it BEFORE anything opens it. JUCE keeps one
       connection a port number for as long as anything holds it, dead or not,
       and hands that same one to whoever opens the number next -- so a
       keyboard back under its old number, opened while its control surface
       (or the engine's own old input) still held the dead connection, came
       back deaf: keys silent, "connected" on the status line, and nothing
       tried again. The surfaces first, then the engine's inputs; the hub
       finds its keyboards again on its next look. */
    bool appeared = ! reconnected.isEmpty();
    StringArray outsAgain;
    for (const auto& d : ins)
        if (! knownMidiDevices.contains ("i " + d.name + "|" + d.identifier)) appeared = true;
    for (const auto& d : MidiOutput::getAvailableDevices())
        if (! knownMidiDevices.contains ("o " + d.name + "|" + d.identifier))
        {
            appeared = true;
            outsAgain.addIfNotAlreadyThere (d.identifier);      // its old connection, if it had one, is dead too
        }
    if (appeared) keptPorts.clear();       // theirs too: opened again, alive, in openMidiDevices
    if (appeared)
        listeners.call ([] (Listener& l) { l.midiDevicesReconnected(); });
    for (const auto& d : ins)
        if (! knownMidiDevices.contains ("i " + d.name + "|" + d.identifier))
            deviceManager.setMidiInputDeviceEnabled (d.identifier, false);
    knownMidiDevices = now;

    std::vector<bool> had;
    for (const auto& rt : runtimes) had.push_back (rt->deviceIdentifier.isNotEmpty());
    openMidiDevices (reconnected);
    // The same cards' output ports, back under their old numbers too.
    for (const auto& d : MidiOutput::getAvailableDevices())
        for (const auto& id : reconnected)
            if (d.identifier.upToFirstOccurrenceOf ("-", false, false) == id.upToFirstOccurrenceOf ("-", false, false))
                outsAgain.addIfNotAlreadyThere (d.identifier);
    midiOuts.refresh (outsAgain);
    resolveClockPorts();
    resolveClockIn();
    listeners.call ([] (Listener& l) { l.setupChanged(); });

    // A device gives no sign of its own: say what changed, once for each.
    StringArray back, gone;
    for (int i = 0; i < (int) setup.inputs.size() && i < (int) had.size(); ++i)
    {
        const auto& def = setup.inputs[(size_t) i];
        if (def.midiDeviceName.isEmpty()) continue;
        const bool has = runtimes[(size_t) i]->deviceIdentifier.isNotEmpty();
        if (has && ! had[(size_t) i])      back.addIfNotAlreadyThere (def.midiDeviceName);
        else if (! has && had[(size_t) i]) gone.addIfNotAlreadyThere (def.midiDeviceName);
    }
    String msg;
    if (! back.isEmpty()) msg << (back.size() == 1 ? tr ("{device} is connected.", { { "device", back[0] } }) : tr ("{devices} are connected.", { { "devices", back.joinIntoString (", ") } })) << " ";
    if (! gone.isEmpty()) msg << (gone.size() == 1 ? tr ("{device} has gone: plug it back in and it is picked up.", { { "device", gone[0] } })
                                                       : tr ("{devices} have gone: plug them back in and they are picked up.", { { "devices", gone.joinIntoString (", ") } }));
    if (msg.isNotEmpty()) listeners.call ([&msg] (Listener& l) { l.statusMessage (msg.trim()); });
}

void Engine::refreshMidiDevices()
{
    openMidiDevices();
    midiOuts.refresh();
    resolveClockPorts();
    resolveClockIn();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::keepMidiPortsRead()
{
    const auto available = MidiInput::getAvailableDevices();
    // Gone ones go, new ones are opened; one that stayed is left alone.
    keptPorts.erase (std::remove_if (keptPorts.begin(), keptPorts.end(), [&] (const std::unique_ptr<MidiInput>& p)
    {
        for (const auto& d : available) if (d.identifier == p->getIdentifier()) return false;
        return true;
    }), keptPorts.end());
    for (const auto& d : available)
    {
        // Not the loopback, and not ports of our own making.
        if (d.name.containsIgnoreCase ("Midi Through") || d.name.startsWith ("StageRig")) continue;
        bool have = false;
        for (const auto& p : keptPorts) if (p->getIdentifier() == d.identifier) { have = true; break; }
        if (have) continue;
        if (auto port = MidiInput::openDevice (d.identifier, &unheardMidi))
        {
            port->start();
            keptPorts.push_back (std::move (port));
        }
    }
}

void Engine::openMidiDevices (const StringArray& reconnected)
{
    auto available = MidiInput::getAvailableDevices();
    if (keepsMidiPortsRead) keepMidiPortsRead();

    /* The name says which keyboard; the identifier only separates two of the same
       name. An identifier is a port number that changes between plug-ins and boots,
       and the old one can belong to another device by now, so alone it counts only
       for an input that has no name.

       First every input whose port is where it was, by name and number. Then the
       others, by name, each to a port of that name no other input has: two
       keyboards of one name stay two, and inputs that shared a port (a split)
       go on sharing its new one. A port is shared otherwise only when it is the
       one device of that name, which is then the same keyboard. */
    const int n = (int) setup.inputs.size();
    std::vector<String> before ((size_t) n), chosen ((size_t) n);
    {
        const ScopedLock sl (lock);
        for (int i = 0; i < n && i < (int) runtimes.size(); ++i) before[(size_t) i] = runtimes[(size_t) i]->deviceIdentifier;
    }
    std::map<String, StringArray> claims;      // port -> the saved port numbers of the inputs on it
    StringArray confirmed;                     // ports an input is on where it was
    for (int i = 0; i < n; ++i)
    {
        const auto& def = setup.inputs[(size_t) i];
        if (def.midiDeviceIdentifier.isEmpty()) continue;
        for (auto& d : available)
            if (d.identifier == def.midiDeviceIdentifier && (d.name == def.midiDeviceName || def.midiDeviceName.isEmpty()))
            {
                chosen[(size_t) i] = d.identifier;
                claims[d.identifier].addIfNotAlreadyThere (def.midiDeviceIdentifier);
                confirmed.addIfNotAlreadyThere (d.identifier);
            }
    }
    for (int i = 0; i < n; ++i)
    {
        auto& def = setup.inputs[(size_t) i];
        if (chosen[(size_t) i].isNotEmpty() || def.midiDeviceName.isEmpty()) continue;
        const String group = def.midiDeviceIdentifier.isNotEmpty() ? def.midiDeviceIdentifier : "name:" + def.midiDeviceName;
        Array<MidiDeviceInfo> same;
        for (auto& d : available) if (d.name == def.midiDeviceName) same.add (d);
        String pick;
        for (auto& d : same)
            if (claims[d.identifier].isEmpty() || claims[d.identifier].contains (group)) { pick = d.identifier; break; }
        if (pick.isNotEmpty())
        {
            claims[pick].addIfNotAlreadyThere (group);
            def.midiDeviceIdentifier = pick;
            chosen[(size_t) i] = pick;
        }
        /* The one device of that name, taken by another input that moved too: the same
           keyboard, split across inputs whose port numbers had drifted apart. Shared,
           but not written down, so the input goes to a second keyboard of that name
           when one appears. Never one an input is on where it was: that is the other
           keyboard of a pair, and its twin is just away. */
        else if (same.size() == 1 && ! confirmed.contains (same.getReference (0).identifier))
            chosen[(size_t) i] = same.getReference (0).identifier;
    }

    StringArray wanted;
    for (int i = 0; i < n; ++i)
    {
        if (chosen[(size_t) i].isNotEmpty()) wanted.addIfNotAlreadyThere (chosen[(size_t) i]);
        const ScopedLock sl (lock);
        runtimes[(size_t) i]->deviceIdentifier = chosen[(size_t) i];
        // Gone, moved, or reconnected under the same number: what it held is let go.
        if (before[(size_t) i].isNotEmpty() && (before[(size_t) i] != chosen[(size_t) i] || reconnected.contains (before[(size_t) i])))
            runtimes[(size_t) i]->deviceLost.store (true);
    }

    // A port reconnected under its old number has a dead connection on the books: closed, to open afresh.
    for (const auto& id : reconnected)
        deviceManager.setMidiInputDeviceEnabled (id, false);
    if (midi2 != nullptr && ! reconnected.isEmpty()) midi2->forget (reconnected);

    /* A keyboard speaking MIDI 2.0 is heard through Midi2Inputs, unless an
       input on it asks for MIDI 1.0; the MIDI 1.0 path leaves it alone, so
       nothing arrives twice. */
    StringArray asMidi2;
    for (const auto& id : wanted)
    {
        bool midi1 = false;
        for (const auto& def : setup.inputs)
            if (def.midiDeviceIdentifier == id && def.midi1Only) midi1 = true;
        if (! midi1) asMidi2.add (id);
    }
    /* Its MIDI 1.0 port is closed before the MIDI 2.0 connection opens, so
       nothing arrives twice in between; a keyboard the MIDI 2.0 path then
       declines gets it back below. */
    if (midi2 != nullptr)
        for (auto& d : available)
            if (asMidi2.contains (d.identifier) && Midi2Inputs::isMidi2 (d.identifier))
                deviceManager.setMidiInputDeviceEnabled (d.identifier, false);
    const auto heard = midi2 != nullptr ? midi2->open (asMidi2) : StringArray();
    if (heard != heardAsMidi2)
    {
        // A keyboard moved between the MIDI 1.0 and 2.0 paths: what was in flight on the old one is lost.
        const ScopedLock sl (lock);
        for (auto& rt : runtimes)
        {
            rt->exact.clear();
            if (rt->deviceIdentifier.isNotEmpty() && heard.contains (rt->deviceIdentifier) != heardAsMidi2.contains (rt->deviceIdentifier))
                rt->deviceLost.store (true);
        }
    }
    heardAsMidi2 = heard;

    /* Each keyboard's extra controllers (a pad box, a footswitch): every port
       of that name, heard as MIDI 1.0. Not a port an input is on as MIDI 2.0:
       that one's MIDI 1.0 side stays closed, or its notes would come twice. */
    StringArray extraWanted;
    for (int i = 0; i < n; ++i)
    {
        StringArray ids;
        for (const auto& name : setup.inputs[(size_t) i].extraDeviceNames)
            for (auto& d : available)
                if (d.name == name && d.identifier != chosen[(size_t) i] && ! heard.contains (d.identifier))
                    ids.addIfNotAlreadyThere (d.identifier);
        extraWanted.addArray (ids);
        const ScopedLock sl (lock);
        runtimes[(size_t) i]->extraIdentifiers = ids;
    }

    /* Opened as the device it is now. A port number that was open for another
       device (one gone, this one arrived under its number before the list's
       change was heard of), or for one no longer there, holds a dead
       connection that enabling would take for a live one: closed first. */
    for (auto it = midiOpenedAs.begin(); it != midiOpenedAs.end();)
    {
        bool same = false;
        for (auto& d : available) if (d.identifier == it->first && d.name == it->second) same = true;
        if (! same) { deviceManager.setMidiInputDeviceEnabled (it->first, false); it = midiOpenedAs.erase (it); }
        else ++it;
    }
    for (auto& d : available)
    {
        const bool on = (wanted.contains (d.identifier) && ! heard.contains (d.identifier)) || extraWanted.contains (d.identifier);
        deviceManager.setMidiInputDeviceEnabled (d.identifier, on);
        if (on) midiOpenedAs[d.identifier] = d.name; else midiOpenedAs.erase (d.identifier);
    }
}

bool Engine::isInputHeardAsMidi2 (int inputIndex) const
{
    return validInput (inputIndex) && heardAsMidi2.contains (setup.inputs[(size_t) inputIndex].midiDeviceIdentifier);
}

void Engine::setInputAutoKnobs (int inputIndex, bool b)
{
    if (! validInput (inputIndex)) return;
    auto& rt = *runtimes[(size_t) inputIndex];
    rt.autoKnobs.store (b);
    const auto heard = setup.inputs[(size_t) inputIndex].controls.heardCC (b);
    for (int k = 0; k < SurfaceControls::numKnobs; ++k) rt.heardCC[(size_t) k].store (heard[(size_t) k]);
}

bool Engine::isInputAutoKnobs (int inputIndex) const
{
    return validInput (inputIndex) && runtimes[(size_t) inputIndex]->autoKnobs.load();
}

int Engine::keyboardKnobFor (int inputIndex, int cc) const
{
    if (! validInput (inputIndex) || cc <= 0) return -1;
    const auto heard = setup.inputs[(size_t) inputIndex].controls.heardCC (isInputAutoKnobs (inputIndex));
    for (int k = 0; k < SurfaceControls::numKnobs; ++k)
        if (heard[(size_t) k] == cc) return k;
    return -1;
}

void Engine::setInputMidi1Only (int inputIndex, bool b)
{
    if (! validInput (inputIndex)) return;
    setup.inputs[(size_t) inputIndex].midi1Only = b;
    openMidiDevices();
}

//==============================================================================
// Programs
//==============================================================================
Engine::ProgramRuntime* Engine::getLoaded (int inputIndex, int program) const
{
    if (isSharedAddress (inputIndex))
        return program >= 0 && program < (int) sharedRuntimes.size() ? sharedRuntimes[(size_t) program].get() : nullptr;
    if (isOutputAddress (inputIndex))
    {
        const int o = outputFromAddress (inputIndex);
        return o >= 0 && o < (int) outputs.size() ? &outputs[(size_t) o]->chain : nullptr;
    }
    if (isInputRackAddress (inputIndex))
    {
        const int i = inputFromRackAddress (inputIndex);
        return i >= 0 && i < (int) runtimes.size() && program == 0 ? runtimes[(size_t) i]->rack.get() : nullptr;
    }
    if (isSendAddress (inputIndex))
    {
        const int k = sendFromAddress (inputIndex);
        return k >= 0 && k < (int) sends.size() && program == 0 ? &sends[(size_t) k]->chain : nullptr;
    }
    if (! validInput (inputIndex)) return nullptr;
    auto& m = runtimes[(size_t) inputIndex]->loaded;
    auto it = m.find (program);
    return it == m.end() ? nullptr : it->second.get();
}

bool Engine::isHoldingNotes (int inputIndex) const
{
    const ScopedLock sl (lock);
    if (inputIndex < 0 || inputIndex >= (int) runtimes.size()) return false;
    const auto* active = runtimes[(size_t) inputIndex]->active;
    return active != nullptr && active->anythingHeld();
}

bool Engine::isProgramLoaded (int inputIndex, int program) const
{
    return getLoaded (inputIndex, program) != nullptr;
}

//==============================================================================
// Songs and sets
//==============================================================================
int Engine::addSong (const String& name)
{
    SongDef s;
    s.name = name.isNotEmpty() ? name : tr ("Song {n}", { { "n", String ((int) setup.songs.size() + 1) } });
    s.programs.assign (setup.inputs.size(), -1);
    setup.songs.push_back (std::move (s));
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return (int) setup.songs.size() - 1;
}

int Engine::addSong (const SongDef& song)
{
    setup.songs.push_back (song);
    if (setup.songs.back().name.isEmpty()) setup.songs.back().name = tr ("Song {n}", { { "n", String ((int) setup.songs.size()) } });
    setup.songs.back().programs.resize (setup.inputs.size(), -1);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return (int) setup.songs.size() - 1;
}

void Engine::removeSong (int songIndex)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    // Its program on the backing track was its own: it goes too, unless another song shares it.
    if (const int track = setup.trackInput(); track >= 0)
        if (const int p = setup.songs[(size_t) songIndex].programFor (track); p >= 0)
        {
            bool shared = false;
            for (int i = 0; i < (int) setup.songs.size(); ++i)
                if (i != songIndex && setup.songs[(size_t) i].programFor (track) == p) shared = true;
            if (! shared) clearProgram (track, p);
        }
    if (setup.mixSong == songIndex)     // its mix was on the faders: back to the setup's
    {
        setup.mixSong = -1;
        putDesk (setup.baseMix);
    }
    setup.songs.erase (setup.songs.begin() + songIndex);
    ++songNumbering;

    /* Sets hold indices, so everything after the hole shifts down and any set
       that used this song drops it. Doing this here rather than leaving
       dangling indices about is the difference between a deleted song and a
       set that silently plays the wrong number. */
    /* Where the show is in its set moves up with the entries that went
       before it, so it still names the same song -- and nowhere, if it was
       on the song that went. */
    if (setup.currentSet >= 0 && setup.currentSet < (int) setup.sets.size() && setup.currentSongInSet >= 0)
    {
        const auto& v = setup.sets[(size_t) setup.currentSet].songs;
        if (setup.currentSongInSet < (int) v.size())
        {
            if (v[(size_t) setup.currentSongInSet] == songIndex)
            {
                setGap = setup.currentSongInSet - (int) std::count (v.begin(), v.begin() + setup.currentSongInSet, songIndex);
                setup.currentSongInSet = -1;
            }
            else setup.currentSongInSet -= (int) std::count (v.begin(), v.begin() + setup.currentSongInSet, songIndex);
        }
    }
    for (auto& st : setup.sets)
    {
        auto& v = st.songs;
        v.erase (std::remove (v.begin(), v.end(), songIndex), v.end());
        for (auto& i : v) if (i > songIndex) --i;
    }
    if (setup.currentSet >= 0 && setup.currentSet < (int) setup.sets.size()
        && setup.currentSongInSet >= (int) setup.sets[(size_t) setup.currentSet].songs.size())
        setup.currentSongInSet = -1;
    if (songInPlay == songIndex)     { songInPlay = -1; currentScene = -1; }
    else if (songInPlay > songIndex) --songInPlay;
    if (setup.mixSong > songIndex)   --setup.mixSong;
    // The armed track's song follows the renumbering too.
    if (trackSong == songIndex)      armTrack (-1);             // and stops: there would be nothing left to stop it with
    else if (trackSong > songIndex)  --trackSong;

    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

int Engine::moveSong (int songIndex, int delta)
{
    const int n = (int) setup.songs.size();
    const int to = songIndex + delta;
    if (songIndex < 0 || songIndex >= n || to < 0 || to >= n) return songIndex;

    std::swap (setup.songs[(size_t) songIndex], setup.songs[(size_t) to]);
    ++songNumbering;

    /* Sets point at songs by index, so swapping two songs would otherwise
       silently change what every set plays. Rewrite the references instead:
       the running order stays exactly as it was. */
    for (auto& st : setup.sets)
        for (auto& i : st.songs)
        {
            if (i == songIndex)   i = to;
            else if (i == to)     i = songIndex;
        }
    if (songInPlay == songIndex)  songInPlay = to;
    else if (songInPlay == to)    songInPlay = songIndex;
    if (setup.mixSong == songIndex)  setup.mixSong = to;
    else if (setup.mixSong == to)    setup.mixSong = songIndex;
    if (trackSong == songIndex)   trackSong = to;
    else if (trackSong == to)     trackSong = songIndex;

    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return to;
}

void Engine::setSongName (int songIndex, const String& name)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& song = setup.songs[(size_t) songIndex];
    // The song's program on the backing track was named after it: it follows.
    if (const int track = setup.trackInput(); track >= 0)
        if (const int p = song.programFor (track); p >= 0 && setup.inputs[(size_t) track].programs[(size_t) p].name == song.name)
            setProgramName (track, p, name);
    song.name = name;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::addSongChart (int songIndex, const ChartRef& chart)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size() || chart.file.isEmpty()) return;
    setup.songs[(size_t) songIndex].charts.push_back (chart);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::removeSongChart (int songIndex, int chartIndex)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& charts = setup.songs[(size_t) songIndex].charts;
    if (chartIndex < 0 || chartIndex >= (int) charts.size()) return;
    charts.erase (charts.begin() + chartIndex);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongChartWrittenIn (int songIndex, int chartIndex, int majorTonic)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& charts = setup.songs[(size_t) songIndex].charts;
    if (chartIndex < 0 || chartIndex >= (int) charts.size()) return;
    majorTonic = jlimit (-1, 11, majorTonic);
    if (charts[(size_t) chartIndex].writtenIn == majorTonic) return;
    charts[(size_t) chartIndex].writtenIn = majorTonic;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongChartMoveFrets (int songIndex, int chartIndex, bool moveFrets)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& charts = setup.songs[(size_t) songIndex].charts;
    if (chartIndex < 0 || chartIndex >= (int) charts.size() || charts[(size_t) chartIndex].moveFrets == moveFrets) return;
    charts[(size_t) chartIndex].moveFrets = moveFrets;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongChartStand (int songIndex, int chartIndex, const String& standName, int part)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& charts = setup.songs[(size_t) songIndex].charts;
    if (chartIndex < 0 || chartIndex >= (int) charts.size() || part >= 64) return;
    auto& c = charts[(size_t) chartIndex];
    const auto name = standName.trim().substring (0, 60);
    if (part < 0)
    {
        if (c.stand == name) return;
        c.stand = name;
    }
    else
    {
        if (c.partStands[part] == name) return;
        while (c.partStands.size() <= part) c.partStands.add ({});
        c.partStands.set (part, name);
    }
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongNotes (int songIndex, const String& notes)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    setup.songs[(size_t) songIndex].notes = notes;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongTempo (int songIndex, double bpm)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    // 0 means "leave the tempo alone"; anything else is clamped like the global one.
    const double before = stretchOf (setup.songs[(size_t) songIndex]);
    setup.songs[(size_t) songIndex].tempoBpm = bpm <= 0.0 ? 0.0 : jlimit (20.0, 300.0, bpm);
    // Files that know their own tempo follow the song's: re-read them when the stretch actually changes.
    if (songIndex == trackSong && std::abs (stretchOf (setup.songs[(size_t) songIndex]) - before) > 1e-9) armTrack (songIndex);
    if (songIndex == currentSongIndex() && setup.songs[(size_t) songIndex].tempoBpm > 0.0) setTempoBpm (setup.songs[(size_t) songIndex].tempoBpm);      // it is up: now, not the next time it is picked
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

double Engine::stretchOf (const SongDef& s)
{
    return s.trackBpm > 0.0 && s.tempoBpm > 0.0 && std::abs (s.trackBpm - s.tempoBpm) > 0.005 ? s.trackBpm / s.tempoBpm : 1.0;
}

void Engine::setSongTempoAndFiles (int songIndex, double tempoBpm, double trackBpm, double firstBeat)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    const double before = stretchOf (s);
    s.tempoBpm = tempoBpm <= 0.0 ? 0.0 : jlimit (20.0, 300.0, tempoBpm);
    s.trackBpm = trackBpm <= 0.0 ? 0.0 : jlimit (20.0, 300.0, trackBpm);
    s.firstBeat = jmax (0.0, firstBeat);
    if (songIndex == trackSong)
    {
        if (std::abs (stretchOf (s) - before) > 1e-9) armTrack (songIndex);      // one re-read for the whole edit
        else if (player != nullptr) player->setClick (s.click, s.beatsPerBar, s.firstBeat);
    }
    if (songIndex == currentSongIndex() && s.tempoBpm > 0.0) setTempoBpm (s.tempoBpm);
    listeners.call ([] (Listener& l) { l.setupChanged(); l.transportChanged(); });
}

void Engine::setSongProgram (int songIndex, int inputIndex, int program)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    if (! validInput (inputIndex)) return;

    auto& s = setup.songs[(size_t) songIndex];
    if (s.programs.size() < setup.inputs.size()) s.programs.resize (setup.inputs.size(), -1);
    s.programs[(size_t) inputIndex] = (program >= 0 && program < InputDef::numPrograms) ? program : -1;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::captureSong (int songIndex, bool keepLeftAlone)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;

    auto& s = setup.songs[(size_t) songIndex];
    const auto before = s.programs;
    s.programs.assign (setup.inputs.size(), -1);
    for (size_t i = 0; i < setup.inputs.size(); ++i)
        /* The backing track's is the song's own, made for its files (ensureTrackProgram): never the
           one that happens to be up, which is another song's. */
        s.programs[i] = setup.inputs[i].isTrack() ? (i < before.size() ? before[i] : -1)
                      : keepLeftAlone && i < before.size() && before[i] < 0 ? -1 : setup.inputs[i].currentProgram;
    if (! keepLeftAlone || s.tempoBpm > 0.0) s.tempoBpm = setup.tempoBpm;       // a song that leaves the tempo alone goes on doing so
    if (! s.movesChart()) s.transpose = liveTranspose.load();   // a song whose chart moves keeps its keyboards still
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setTranspose (int semitones)
{
    const int st = jlimit (-24, 24, semitones);
    if (liveTranspose.exchange (st) == st) return;
    applySongKey();                 // the notes the effects hear moved, so the key they play in moves with them
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongKey (int songIndex, int root, int mode)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    s.keyRoot = jlimit (-1, 11, root);
    s.keyMode = jlimit (0, MidiFx::numScaleModes() - 1, mode);
    if (songIndex == currentSongIndex()) applySongKey();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

bool Engine::keyInPlay (int& root, int& mode) const
{
    const int song = currentSongIndex();
    if (song < 0 || ! setup.songs[(size_t) song].hasKey()) return false;
    const auto& s = setup.songs[(size_t) song];
    /* The key that sounds: the one the player reads, moved by what the
       keyboards add. A chart that moves is read in the key played already. */
    root = ((s.chartRoot() + liveTranspose.load()) % 12 + 12) % 12;
    mode = s.keyMode;
    return true;
}

EffectDef Engine::effectiveEffectDef (const EffectDef& d) const
{
    if (! d.followSongKey || (d.kind != EffectDef::Kind::scale && d.kind != EffectDef::Kind::run && d.kind != EffectDef::Kind::bigBand)) return d;
    int root, mode;
    if (! keyInPlay (root, mode)) return d;
    EffectDef e = d;
    e.scaleRoot = root;
    e.scaleMode = mode;
    return e;
}

void Engine::applySongKey()
{
    /* Every one loaded, in every program, not just the ones in play: a
       preloaded program should not come in on the last song's key. */
    for (size_t i = 0; i < runtimes.size() && i < setup.inputs.size(); ++i)
        for (auto& [p, rt] : runtimes[i]->loaded)
        {
            if (p < 0 || p >= (int) setup.inputs[i].programs.size()) continue;
            const auto& pd = setup.inputs[i].programs[(size_t) p];
            for (size_t s = 0; s < rt->slots.size() && s < pd.slots.size(); ++s)
            {
                const auto& defs = pd.slots[s].midiEffects;
                auto& fxs = rt->slots[s]->midiEffects;
                for (size_t e = 0; e < fxs.size() && e < defs.size(); ++e)
                    if (fxs[e]->builtIn != nullptr && defs[e].isBuiltIn())
                        fxs[e]->builtIn->configure (effectiveEffectDef (defs[e]));
            }
        }
}

void Engine::setSongTranspose (int songIndex, int semitones)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    setSongShift (songIndex, semitones, setup.songs[(size_t) songIndex].transposeMovesChart);
}

void Engine::setSongShift (int songIndex, int semitones, bool movesChart)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    const int st = jlimit (-24, 24, semitones);
    const bool trackMoves = s.transposeTrack && s.transpose != st;
    s.transpose = st;
    s.transposeMovesChart = movesChart;
    if (songIndex == currentSongIndex())
    {
        setTranspose (s.keyboardShift());
        applySongKey();             // the chart may have moved with the keyboards still: the key that sounds did
    }
    if (songIndex == trackSong && trackMoves) armTrack (songIndex);   // the files move too
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

bool Engine::songChartCanMove (int songIndex) const
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return false;
    for (const auto& c : setup.songs[(size_t) songIndex].charts)
    {
        const auto kind = chartKindFor (c.file);
        if (kind != "chordpro" && kind != "musicxml" && kind != "guitarpro") continue;
        const auto f = getChartsFolder().getChildFile (c.file);
        if (! f.existsAsFile()) continue;
        if (kind == "musicxml" || kind == "guitarpro") return true;        // written music is drawn in whatever key is asked for
        const auto when = f.getLastModificationTime().toMilliseconds();
        const auto key = f.getFullPathName();
        {
            const std::lock_guard<std::mutex> lk (chartKeyCacheLock);
            if (auto it = chartKeyCache.find (key); it != chartKeyCache.end() && it->second.first == when)
            {
                if (it->second.second >= 0) return true;
                continue;
            }
        }
        const int root = chordProKeyRoot (f.loadFileAsString());
        {
            const std::lock_guard<std::mutex> lk (chartKeyCacheLock);
            chartKeyCache[key] = { when, root };
        }
        if (root >= 0) return true;
    }
    return false;
}

int Engine::currentSongIndex() const
{
    // A song tapped outside the set list is the song in play as much as one stepped to.
    if (songInPlay >= 0 && songInPlay < (int) setup.songs.size()) return songInPlay;
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return -1;
    const auto& songs = setup.sets[(size_t) setup.currentSet].songs;
    if (setup.currentSongInSet < 0 || setup.currentSongInSet >= (int) songs.size()) return -1;
    const int s = songs[(size_t) setup.currentSongInSet];
    return s >= 0 && s < (int) setup.songs.size() ? s : -1;
}

void Engine::selectSong (int songIndex, int scene)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    songInPlay = songIndex;
    currentScene = -1;
    restorePartPresets ({});
    restorePartMutes();

    recallSongMix (songIndex);
    const auto& s = setup.songs[(size_t) songIndex];
    /* A song with scenes opens on one: the inputs that scene puts on a
       program are left for it, so no keyboard loads the song's program only
       to drop it a moment later. */
    const bool scenes = songHasScenes (songIndex);
    if (scenes) scene = jlimit (0, (int) s.markers.size() - 1, scene);
    std::vector<bool> sceneSets (setup.inputs.size(), false);
    if (scenes)
        for (const auto& a : s.markers[(size_t) scene].actions)
            if (a.kind == ActionDef::Kind::program && a.input >= 0 && a.input < (int) sceneSets.size()) sceneSets[(size_t) a.input] = true;
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        if (const int p = s.programFor (i); p >= 0 && ! sceneSets[(size_t) i])
            selectProgram (i, p);

    // Tempo after the programs: a plugin that has just loaded is told the tempo
    // by setTempoBpm, so doing it in this order means no program starts at the
    // old one.
    if (s.tempoBpm > 0.0)
    {
        setTempoBpm (s.tempoBpm);
        resetTapTempo();
    }
    setTranspose (s.keyboardShift());
    applySongKey();                 // the song's key, for the effects that follow it
    beatsPerBarAtomic.store (jmax (1, s.beatsPerBar));
    // Its backing track is made ready, not started: starting is always on purpose.
    armTrack (songIndex);
    refreshPartTriggers();
    // A song played by hand opens on a scene: the first, unless asked for another.
    if (scenes) selectScene (scene);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

//==============================================================================
// Scenes
//==============================================================================
bool Engine::songHasScenes (int songIndex) const
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return false;
    const auto& s = setup.songs[(size_t) songIndex];
    return s.isPlayedByHand() && ! s.markers.empty();
}

int Engine::getSceneCount() const
{
    const int song = currentSongIndex();
    return songHasScenes (song) ? (int) setup.songs[(size_t) song].markers.size() : 0;
}

void Engine::armPartLearn (int songIndex, int part)
{
    cancelPedalLearns();
    if (songIndex < 0 || songIndex >= (int) setup.songs.size() || part < 0 || part >= (int) setup.songs[(size_t) songIndex].markers.size()) return;
    partLearnSong = songIndex;
    partLearnPart = part;
    partLearning.store (true);
}

void Engine::setPartTrigger (int songIndex, int part, MarkerDef::Trigger t)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& markers = setup.songs[(size_t) songIndex].markers;
    if (part < 0 || part >= (int) markers.size()) return;
    for (auto& m : markers) if (t.kind != MarkerDef::Trigger::Kind::none && m.trigger == t) m.trigger = {};      // one control, one part
    markers[(size_t) part].trigger = t;
    refreshPartTriggers();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

String Engine::describeTrigger (const MarkerDef::Trigger& t) const
{
    if (t.kind == MarkerDef::Trigger::Kind::none) return {};
    return t.text() + (validInput (t.input) ? " on " + setup.inputs[(size_t) t.input].name : String());
}

void Engine::refreshPartTriggers()
{
    const int song = currentSongIndex();
    for (int i = 0; i < (int) runtimes.size(); ++i)
    {
        std::array<std::array<bool, 128>, 3> now {};
        if (song >= 0)
            for (const auto& m : setup.songs[(size_t) song].markers)
                if (m.trigger.kind != MarkerDef::Trigger::Kind::none && m.trigger.input == i)
                    now[(size_t) m.trigger.kind - 1][(size_t) m.trigger.number] = true;
        for (size_t k = 0; k < 3; ++k)
            for (size_t n = 0; n < 128; ++n) runtimes[(size_t) i]->partTaken[k][n].store (now[k][n], std::memory_order_relaxed);
    }
}

bool Engine::takePartTrigger (InputRuntime& in, int i, const MidiMessage& m)
{
    using Kind = MarkerDef::Trigger::Kind;
    const bool learning = partLearning.load (std::memory_order_relaxed);
    auto taken = [&in] (Kind k, int n) { return in.partTaken[(size_t) k - 1][(size_t) n].load (std::memory_order_relaxed); };
    auto pressed = [&] (Kind k, int n) { postEvent ({ learning ? Event::partLearn : Event::partTrigger, i, (int) k, n, 0, 0 }); if (learning) partLearning.store (false); };
    if (m.isProgramChange())
    {
        const int n = m.getProgramChangeNumber();
        if (! acceptsProgramChangeOn (in, m.getChannel()) || ! (learning || taken (Kind::program, n))) return false;
        pressed (Kind::program, n);
        return true;
    }
    if (m.isController())
    {
        const int n = m.getControllerNumber();
        if (n == 0 || n == 32) return false;                      // bank select: part of a program change
        const bool down = m.getControllerValue() >= 64, was = in.partDown[(size_t) n];
        in.partDown[(size_t) n] = down;
        if (learning && down) { pressed (Kind::controller, n); return true; }
        if (! taken (Kind::controller, n)) return false;
        if (down && ! was) pressed (Kind::controller, n);         // a pedal that sweeps is one press as it passes half way
        return true;
    }
    if (m.isNoteOnOrOff())
    {
        // Keys are the keyboard's own: on the channel it plays on.
        const int n = m.getNoteNumber(), want = in.channel.load();
        if (want != 0 && m.getChannel() != want) return false;
        if (m.isNoteOff())
        {
            if (! in.partKeyHeld[(size_t) n]) return false;       // pressed before it was the part's: let go as it was played
            in.partKeyHeld[(size_t) n] = false;
            return true;
        }
        if (! learning && ! taken (Kind::key, n)) return false;
        in.partKeyHeld[(size_t) n] = true;
        pressed (Kind::key, n);
        return true;
    }
    return false;
}

void Engine::selectScene (int index)
{
    /* The song in play: the one last selected, or straight after a load the
       one the set list is on, which becomes the one in play. */
    const int songIndex = currentSongIndex();
    if (! songHasScenes (songIndex)) return;
    songInPlay = songIndex;
    const auto& song = setup.songs[(size_t) songIndex];
    if (index < 0 || index >= (int) song.markers.size()) return;
    currentScene = index;
    const auto actions = song.markers[(size_t) index].actions;      // a copy: an action may edit the setup
    const float fade = (float) song.markers[(size_t) index].fadeSeconds;
    restorePartPresets (actions);
    // A part without a tempo of its own plays at the song's, when another part changes it.
    const auto isTempo = [] (const ActionDef& a) { return a.kind == ActionDef::Kind::tempo; };
    if (song.tempoBpm > 0.0 && std::none_of (actions.begin(), actions.end(), isTempo)
        && std::any_of (song.markers.begin(), song.markers.end(), [&] (const MarkerDef& m) { return std::any_of (m.actions.begin(), m.actions.end(), isTempo); }))
        setTempoBpm (song.tempoBpm);
    for (const auto& a : actions) performAction (songIndex, a, fade);
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

int Engine::addScene (int songIndex, const String& name)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return -1;
    auto& s = setup.songs[(size_t) songIndex];
    MarkerDef m;
    m.name = name.isNotEmpty() ? name : tr ("Part {n}", { { "n", String ((int) s.markers.size() + 1) } });
    s.markers.push_back (m);
    const int index = (int) s.markers.size() - 1;
    captureScene (songIndex, index);
    if (songIndex == songInPlay && currentScene < 0) currentScene = index;
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
    return index;
}

bool Engine::partChangedLive() const
{
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        const auto& in = setup.inputs[(size_t) i];
        if (in.isTrack() || in.currentProgram < 0 || in.currentProgram >= (int) in.programs.size()) continue;
        const auto& prog = in.programs[(size_t) in.currentProgram];
        auto effectsDiffer = [&] (int chain)
        {
            const auto* c = prog.chainFor (chain);
            for (int e = 0; c != nullptr && e < (int) c->size(); ++e)
                if (effectBypassedNow (i, in.currentProgram, chain, e) != (*c)[(size_t) e].bypassed) return true;
            return false;
        };
        for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
        {
            const auto& slot = prog.slots[(size_t) sl];
            if (slotEnabledNow (i, in.currentProgram, sl) != slot.enabled
                || std::abs (slotGainDbNow (i, in.currentProgram, sl) - slot.gainDb) > 0.01f
                || effectsDiffer (ProgramDef::midiChainOf (sl)) || effectsDiffer (sl)) return true;
        }
        if (effectsDiffer (-1)) return true;
    }
    return false;
}

void Engine::captureScene (int songIndex, int sceneIndex)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    if (sceneIndex < 0 || sceneIndex >= (int) s.markers.size()) return;
    auto& actions = s.markers[(size_t) sceneIndex].actions;
    /* The program, instrument and effect actions go, replaced by what plays
       now: one program per input, then each of its instruments, on or off and
       at its level, and each effect, on or bypassed -- the scene's variation,
       all of it, so the scene sounds the same whatever the program was last
       saved as. Playing the scene later sets them for itself only
       (setSlotLive, setEffectLive). Parts and cues stay. */
    actions.erase (std::remove_if (actions.begin(), actions.end(), [] (const ActionDef& a)
        { return a.kind == ActionDef::Kind::program || a.kind == ActionDef::Kind::instrument || a.kind == ActionDef::Kind::effect; }), actions.end());
    std::vector<ActionDef> programs;
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
    {
        if (setup.inputs[(size_t) i].isTrack()) continue;         // the track's program follows the song
        ActionDef a;
        a.kind = ActionDef::Kind::program; a.input = i; a.program = setup.inputs[(size_t) i].currentProgram;
        if (a.program < 0) continue;
        programs.push_back (a);
        const auto& prog = setup.inputs[(size_t) i].programs[(size_t) a.program];
        auto effectsOf = [&] (int chain)
        {
            const auto* c = prog.chainFor (chain);
            for (int e = 0; c != nullptr && e < (int) c->size(); ++e)
            {
                ActionDef v;
                v.kind = ActionDef::Kind::effect; v.input = i; v.program = a.program; v.chain = chain; v.effect = e;
                v.on = ! effectBypassedNow (i, a.program, chain, e);
                programs.push_back (v);
            }
        };
        for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
        {
            const bool on = slotEnabledNow (i, a.program, sl);
            const float dB = slotGainDbNow (i, a.program, sl);
            ActionDef v;
            v.kind = ActionDef::Kind::instrument; v.input = i; v.program = a.program; v.slot = sl; v.on = on; v.gainDb = dB;
            programs.push_back (v);
            effectsOf (ProgramDef::midiChainOf (sl));
            effectsOf (sl);
        }
        effectsOf (-1);
    }
    actions.insert (actions.begin(), programs.begin(), programs.end());
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

void Engine::moveScene (int songIndex, int from, int to)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& m = setup.songs[(size_t) songIndex].markers;
    if (from < 0 || from >= (int) m.size() || to < 0 || to >= (int) m.size() || from == to) return;
    auto item = m[(size_t) from];
    m.erase (m.begin() + from);
    m.insert (m.begin() + to, item);
    if (songIndex == songInPlay && currentScene >= 0)
    {
        if (currentScene == from) currentScene = to;
        else if (from < currentScene && to >= currentScene) --currentScene;
        else if (from > currentScene && to <= currentScene) ++currentScene;
    }
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

//==============================================================================
// Backing tracks
//==============================================================================
void Engine::addSongStem (int songIndex, const StemDef& d)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    if (setup.songs[(size_t) songIndex].stems.empty() && ! setup.songs[(size_t) songIndex].click) spreadParts (songIndex);     // played by hand until now
    setup.songs[(size_t) songIndex].stems.push_back (d);
    if (d.isMidi()) ensureTrackProgram (songIndex);
    if (songIndex == trackSong) armTrack (songIndex);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

int Engine::ensureTrackProgram (int songIndex)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return -1;
    /* A MIDI file plays into the backing-track input, on the program this
       song selects there. The first file gives the song that program --
       named after it, with the General MIDI player, so the file plays at
       once -- and its parts are given other instruments from the song's
       Backing track window. */
    const int track = ensureTrackInput();
    auto& song = setup.songs[(size_t) songIndex];
    if (const int have = song.programFor (track); have >= 0) return have;
    auto& programs = setup.inputs[(size_t) track].programs;
    int p = -1;
    for (int i = 0; i < (int) programs.size() && p < 0; ++i)
        if (programs[(size_t) i].isEmpty() && programs[(size_t) i].name.isEmpty()) p = i;
    if (p < 0) p = InputDef::numPrograms - 1;
    if (song.programs.size() <= (size_t) track) song.programs.resize ((size_t) track + 1, -1);
    song.programs[(size_t) track] = p;
    setProgramName (track, p, song.name);
    addGmSlot (track, p);
    if (songIndex == trackSong) selectProgram (track, p);
    return p;
}

int Engine::ensureTrackInput()
{
    if (const int t = setup.trackInput(); t >= 0) return t;
    const int idx = addInput (InputDef::trackName, InputDef::Kind::track);
    setInputChannel (idx, 0);
    setInputRespondToProgramChange (idx, false);
    return idx;
}

void Engine::assignPart (int inputIndex, int program, int channel, int slot)
{
    if (! validInput (inputIndex) || ! validProgram (program) || channel < 1 || channel > 16) return;
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    for (int s = 0; s < (int) def.slots.size(); ++s)
    {
        const auto& sd = def.slots[(size_t) s];
        /* The chosen one takes the channel: an instrument that was hearing
           everything now hears this part alone, so the parts stay one each;
           one already on a few channels gets one more. The rest let it go. */
        if (s == slot && sd.hearsAll()) setSlotListensTo (inputIndex, program, s, 1 << (channel - 1));
        else                            setSlotHears (inputIndex, program, s, channel, s == slot);
    }
    notifyContent (inputIndex, program);
}

void Engine::setPartMuted (int inputIndex, int program, int channel, bool muted)
{
    // Set by hand (the song's window, the tablet): that is the part's own setting from now on, and no section's mute is undone over it.
    partMutesForSong.erase (std::remove_if (partMutesForSong.begin(), partMutesForSong.end(),
                                            [&] (const std::array<int, 4>& k) { return k[0] == inputIndex && k[1] == program && k[2] == channel; }),
                            partMutesForSong.end());
    applyPartMute (inputIndex, program, channel, muted);
}

void Engine::restorePartMutes()
{
    const auto was = std::move (partMutesForSong);
    partMutesForSong.clear();
    for (const auto& k : was)
        if (validInput (k[0]) && validProgram (k[1])) applyPartMute (k[0], k[1], k[2], k[3] != 0);
}

void Engine::applyPartMute (int inputIndex, int program, int channel, bool muted)
{
    if (channel < 1 || channel > 16) return;
    const int sl = partInstrument (inputIndex, program, channel);
    if (sl < 0) return;
    const auto& sd = setup.inputs[(size_t) inputIndex].programs[(size_t) program].slots[(size_t) sl];
    if (sd.isGm())
    {
        auto gc = sd.gmChannels[(size_t) channel - 1];
        gc.muted = muted;
        setGmChannel (inputIndex, program, sl, channel, gc);
    }
    else
        setSlotEnabledInSound (inputIndex, program, sl, ! muted);
}

bool Engine::isPartMuted (int inputIndex, int program, int channel) const
{
    if (channel < 1 || channel > 16) return true;
    const int sl = partInstrument (inputIndex, program, channel);
    if (sl < 0) return true;
    const auto& sd = setup.inputs[(size_t) inputIndex].programs[(size_t) program].slots[(size_t) sl];
    return sd.isGm() ? sd.gmChannels[(size_t) channel - 1].muted : ! sd.enabled;
}

int Engine::partInstrument (int inputIndex, int program, int channel) const
{
    if (! validInput (inputIndex) || ! validProgram (program)) return -1;
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    for (int s = 0; s < (int) def.slots.size(); ++s)
        if (def.slots[(size_t) s].hears (channel)) return s;
    return -1;
}

void Engine::removeSongStem (int songIndex, int stemIndex)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& stems = setup.songs[(size_t) songIndex].stems;
    if (stemIndex < 0 || stemIndex >= (int) stems.size()) return;
    stems.erase (stems.begin() + stemIndex);
    if (songIndex == trackSong) armTrack (songIndex);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongStem (int songIndex, int stemIndex, const StemDef& d)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& stems = setup.songs[(size_t) songIndex].stems;
    if (stemIndex < 0 || stemIndex >= (int) stems.size()) return;
    const auto& song = setup.songs[(size_t) songIndex];
    const bool fileChanged = stems[(size_t) stemIndex].file != d.file;
    const bool keyChanged = stems[(size_t) stemIndex].followsKey != d.followsKey && song.transposeTrack && song.transpose != 0;
    stems[(size_t) stemIndex] = d;
    if (songIndex != trackSong) return;
    /* A new output or level takes effect at once, even mid-song; only a
       different file, or one now moved with the key or no longer, needs the
       track loaded again (the shift is baked in). */
    if (! fileChanged && ! keyChanged && player != nullptr)
        player->setStemMix (stemIndex, d.output, d.gainDb);
    else
        armTrack (songIndex);
}

void Engine::setSongCountIn (int songIndex, int beats, int output)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    s.countInBeats = jlimit (0, 16, beats);
    s.countInOutput = jmax (0, output);
}

void Engine::setSongClick (int songIndex, bool on, int beatsPerBar)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    s.beatsPerBar = jlimit (1, 16, beatsPerBar);
    if (on && ! s.click && s.stems.empty()) spreadParts (songIndex);
    s.click = on;
    if (songIndex == trackSong)
    {
        if (player != nullptr) player->setClick (s.click, s.beatsPerBar, s.firstBeat);
        else if (on) armTrack (songIndex);                 // no files: the click alone is the track
    }
    if (songIndex == currentSongIndex()) beatsPerBarAtomic.store (s.beatsPerBar);
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

void Engine::setSongJumpAt (int songIndex, SongDef::JumpAt j)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    setup.songs[(size_t) songIndex].jumpAt = j;
    if (songIndex == trackSong && player != nullptr) player->setJumpAt (j);
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

void Engine::setSongFirstBeat (int songIndex, double seconds)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    s.firstBeat = jmax (0.0, seconds);
    if (songIndex == trackSong && player != nullptr) player->setClick (s.click, s.beatsPerBar, s.firstBeat);
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

void Engine::setSongStart (int songIndex, double seconds)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    auto& s = setup.songs[(size_t) songIndex];
    s.startSeconds = jmax (0.0, seconds);
    if (songIndex == trackSong && player != nullptr) player->setStart (s.startSeconds);
    listeners.call ([] (Listener& l) { l.transportChanged(); l.setupChanged(); });
}

bool Engine::isPresetForPart (int inputIndex, int program, int slot) const
{
    const ScopedLock sl (presetsLock);
    for (const auto& k : presetsForPart)
        if (k[0] == inputIndex && k[1] == program && k[2] == slot) return true;
    return false;
}

void Engine::restorePartPresets (const std::vector<ActionDef>& upcoming)
{
    std::vector<std::array<int, 3>> giveBack;
    {
        const ScopedLock sl (presetsLock);
        for (auto it = presetsForPart.begin(); it != presetsForPart.end();)
        {
            const auto& k = *it;
            const bool again = std::any_of (upcoming.begin(), upcoming.end(), [&] (const ActionDef& a)
            {
                return a.kind == ActionDef::Kind::preset && a.input == k[0] && a.slot == k[2]
                    && (a.program >= 0 ? a.program : (validInput (a.input) ? setup.inputs[(size_t) a.input].currentProgram : -1)) == k[1];
            });
            if (again) { ++it; continue; }
            giveBack.push_back (k);
            it = presetsForPart.erase (it);
        }
    }
    for (const auto& k : giveBack)
        if (auto* def = defFor (k[0], k[1]); def != nullptr && k[2] < (int) def->slots.size())
            if (auto* p = getPlugin (k[0], k[1], k[2]); p != nullptr && p->isAlive() && ! def->slots[(size_t) k[2]].state.isEmpty())
                p->setState (def->slots[(size_t) k[2]].state);
}

void Engine::performAction (int songIndex, const ActionDef& a, float fadeSeconds)
{
    switch (a.kind)
    {
        case ActionDef::Kind::program:
            if (validInput (a.input)) selectProgram (a.input, a.program);
            break;
        case ActionDef::Kind::part:
        {
            const int track = getTrackInput();
            if (track < 0 || songIndex < 0 || songIndex >= (int) setup.songs.size()) break;
            if (const int prog = setup.songs[(size_t) songIndex].programFor (track); prog >= 0)
            {
                // For the song as it plays: how the part was is kept, and given back at the next start (restorePartMutes).
                const bool known = std::any_of (partMutesForSong.begin(), partMutesForSong.end(),
                                                [&] (const std::array<int, 4>& k) { return k[0] == track && k[1] == prog && k[2] == a.channel; });
                if (! known && a.channel >= 1 && a.channel <= 16 && partInstrument (track, prog, a.channel) >= 0)
                    partMutesForSong.push_back ({ track, prog, a.channel, isPartMuted (track, prog, a.channel) ? 1 : 0 });
                applyPartMute (track, prog, a.channel, ! a.on);
            }
            break;
        }
        case ActionDef::Kind::effect:
            if (validInput (a.input))
                setEffectLive (a.input, a.program >= 0 ? a.program : setup.inputs[(size_t) a.input].currentProgram, a.chain, a.effect, a.on);
            break;
        case ActionDef::Kind::instrument:
            if (validInput (a.input))
                setSlotLive (a.input, a.program >= 0 ? a.program : setup.inputs[(size_t) a.input].currentProgram, a.slot, a.on, a.gainDb, fadeSeconds);
            break;
        case ActionDef::Kind::tempo:
            setTempoBpm (a.bpm);
            listeners.call ([] (Listener& l) { l.transportChanged(); });
            break;
        case ActionDef::Kind::preset:
            // For the part only: the sound keeps its own setting (see presetsForPart).
            if (validInput (a.input))
            {
                const int prog = a.program >= 0 ? a.program : setup.inputs[(size_t) a.input].currentProgram;
                if (auto* p = getPlugin (a.input, prog, a.slot); p != nullptr && p->isAlive())
                {
                    {
                        const ScopedLock sl (presetsLock);
                        if (! isPresetForPart (a.input, prog, a.slot)) presetsForPart.push_back ({ a.input, prog, a.slot });
                    }
                    p->setProgram (a.data1);
                }
            }
            break;
        case ActionDef::Kind::midi:
        {
            const int ch = jlimit (1, 16, a.channel);
            MidiMessage m = a.midiType == ActionDef::MidiType::programChange ? MidiMessage::programChange (ch, a.data1)
                          : a.midiType == ActionDef::MidiType::controller    ? MidiMessage::controllerEvent (ch, a.data1, a.data2)
                                                                             : MidiMessage::noteOn (ch, a.data1, (uint8) a.data2);
            sendMidiToDevice (a.portIdentifier, a.portName, m);
            if (a.midiType == ActionDef::MidiType::noteOn)
            {
                // A cue note is a press: let it go a moment later so a lighting desk sees a key, not a stuck one.
                if (const int port = midiOuts.portFor (a.portIdentifier, a.portName); port >= 0)
                {
                    // The queue has one writer, the audio thread, which writes under the lock: so does this.
                    const ScopedLock sl (lock);
                    midiOuts.push (port, MidiMessage::noteOff (ch, a.data1), Time::getMillisecondCounterHiRes() + 100.0);
                }
            }
            break;
        }
    }
}

/** "program 5, bank MSB 0", "controller 7 (volume) set to 100", "note C3 (60), velocity 100":
    the words a sound's actions and a song part's actions both use. */
static String describeMidiWhat (SoundMessage::Type type, int data1, int data2, int bankMsb, int bankLsb)
{
    switch (type)
    {
        case SoundMessage::Type::patch:
        {
            StringArray parts;
            if (data1 >= 0) parts.add (tr ("program {n}", { { "n", String (data1 + 1) } }));
            if (bankMsb >= 0) parts.add (tr ("bank MSB {n}", { { "n", String (bankMsb) } }));
            if (bankLsb >= 0) parts.add (tr ("bank LSB {n}", { { "n", String (bankLsb) } }));
            return parts.joinIntoString (", ");
        }
        case SoundMessage::Type::controller:
        {
            String name;
            switch (data1)
            {
                case 1: name = tr ("mod wheel"); break;   case 7: name = tr ("volume"); break;
                case 10: name = tr ("pan"); break;        case 11: name = tr ("expression"); break;
                case 64: name = tr ("sustain"); break;    case 91: name = tr ("reverb"); break;
                case 93: name = tr ("chorus"); break;     default: break;
            }
            if (name.isNotEmpty()) name = " (" + name + ")";
            return tr ("controller {controller} set to {value}", { { "controller", String (data1) + name }, { "value", String (data2) } });
        }
        case SoundMessage::Type::note:
            return tr ("note {note} ({number}), velocity {velocity}", { { "note", MidiMessage::getMidiNoteName (data1, true, true, 4) }, { "number", String (data1) }, { "velocity", String (data2) } });
    }
    return {};
}

String Engine::describeAction (const ActionDef& a) const
{
    switch (a.kind)
    {
        case ActionDef::Kind::program:
        {
            if (! validInput (a.input)) return tr ("a keyboard that is gone");
            const auto& in = setup.inputs[(size_t) a.input];
            const auto& pn = in.programs[(size_t) jlimit (0, InputDef::numPrograms - 1, a.program)].name;
            return tr ("{keyboard} to {sound}", { { "keyboard", in.name }, { "sound", String (a.program).paddedLeft ('0', 3) + (pn.isNotEmpty() ? " " + pn : String()) } });
        }
        case ActionDef::Kind::part:
            return tr (a.on ? "Unmute the part on channel {n}" : "Mute the part on channel {n}", { { "n", String (a.channel) } });
        case ActionDef::Kind::effect:
        {
            if (! validInput (a.input)) return tr ("an effect on a keyboard that is gone");
            const auto& in = setup.inputs[(size_t) a.input];
            const auto& prog = in.programs[(size_t) jlimit (0, InputDef::numPrograms - 1, a.program >= 0 ? a.program : in.currentProgram)];
            String what = tr ("effect {n}", { { "n", String (a.effect + 1) } });
            if (auto* chain = prog.chainFor (a.chain); chain != nullptr && a.effect < (int) chain->size())
                what = (*chain)[(size_t) a.effect].displayName();
            const String where = a.chain < 0 ? tr ("the whole sound")
                               : ProgramDef::slotOfChain (a.chain) < (int) prog.slots.size() ? prog.slots[(size_t) ProgramDef::slotOfChain (a.chain)].displayName()
                                                                                              : tr ("an instrument");
            return tr (a.on ? "Turn on {effect} ({where}) on {keyboard}" : "Bypass {effect} ({where}) on {keyboard}",
                       { { "effect", what }, { "where", where }, { "keyboard", in.name } });
        }
        case ActionDef::Kind::instrument:
        {
            if (! validInput (a.input)) return tr ("an instrument on a keyboard that is gone");
            const auto& in = setup.inputs[(size_t) a.input];
            const int p = jlimit (0, InputDef::numPrograms - 1, a.program >= 0 ? a.program : in.currentProgram);
            const auto& prog = in.programs[(size_t) p];
            const String what = a.slot < (int) prog.slots.size() ? prog.slots[(size_t) a.slot].displayName() : tr ("instrument {n}", { { "n", String (a.slot + 1) } });
            const String level = a.gainDb <= -59.9f ? tr ("silent") : (a.gainDb >= 0.0f ? "+" : "") + String (a.gainDb, 1) + " dB";
            return a.on ? tr ("{instrument} on {keyboard} plays at {level}", { { "instrument", what }, { "keyboard", in.name }, { "level", level } })
                        : tr ("Turn off {instrument} on {keyboard}", { { "instrument", what }, { "keyboard", in.name } });
        }
        case ActionDef::Kind::tempo:
            return tr ("Tempo to {bpm} BPM", { { "bpm", String (a.bpm, a.bpm == std::floor (a.bpm) ? 0 : 1) } });
        case ActionDef::Kind::preset:
        {
            if (! validInput (a.input)) return tr ("a preset on a keyboard that is gone");
            const auto& in = setup.inputs[(size_t) a.input];
            const int p = jlimit (0, InputDef::numPrograms - 1, a.program >= 0 ? a.program : in.currentProgram);
            const auto& prog = in.programs[(size_t) p];
            const String what = a.slot < (int) prog.slots.size() ? prog.slots[(size_t) a.slot].plugin.name : tr ("instrument {n}", { { "n", String (a.slot + 1) } });
            return tr ("{instrument} on {keyboard} to its preset {preset}", { { "instrument", what }, { "keyboard", in.name },
                                                                                  { "preset", String (a.data1 + 1) + (a.presetName.isNotEmpty() ? " " + a.presetName : String()) } });
        }
        case ActionDef::Kind::midi:
        {
            const auto type = a.midiType == ActionDef::MidiType::programChange ? SoundMessage::Type::patch
                            : a.midiType == ActionDef::MidiType::controller    ? SoundMessage::Type::controller
                                                                               : SoundMessage::Type::note;
            return tr ("Send {message} on channel {channel} to {device}", { { "message", describeMidiWhat (type, a.data1, a.data2, -1, -1) }, { "channel", String (a.channel) }, { "device", a.portName } });
        }
    }
    return {};
}

Array<MidiDeviceInfo> Engine::midiOutputDevices()
{
    Array<MidiDeviceInfo> out;
    for (const auto& d : MidiOutput::getAvailableDevices())
        if (! d.name.containsIgnoreCase ("Midi Through")) out.add (d);
    return out;
}

void Engine::sendMidiToDevice (const String& identifier, const String& name, const MidiMessage& m)
{
    if (const int port = midiOuts.portFor (identifier, name); port >= 0) midiOuts.sendNow (port, m);
}

void Engine::setSongTrackBpm (int songIndex, double bpm)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    const double before = stretchOf (setup.songs[(size_t) songIndex]);
    setup.songs[(size_t) songIndex].trackBpm = bpm <= 0.0 ? 0.0 : jlimit (20.0, 300.0, bpm);
    if (songIndex == trackSong && std::abs (stretchOf (setup.songs[(size_t) songIndex]) - before) > 1e-9) armTrack (songIndex);   // the stretch is baked in: read the files again
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongTransposeTrack (int songIndex, bool on)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    setup.songs[(size_t) songIndex].transposeTrack = on;
    if (songIndex == trackSong) armTrack (songIndex);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSongMarkers (int songIndex, const std::vector<MarkerDef>& markers)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    if (songIndex == songInPlay && currentScene >= 0)
    {
        /* The scene in play stays the scene in play when others are added or
           removed around it: found again by name and place. Gone, nothing is. */
        const auto& old = setup.songs[(size_t) songIndex].markers;
        int found = -1;
        if (currentScene < (int) old.size())
            for (int i = 0; i < (int) markers.size() && found < 0; ++i)
                if (markers[(size_t) i].name == old[(size_t) currentScene].name && std::abs (markers[(size_t) i].seconds - old[(size_t) currentScene].seconds) < 1e-6)
                    found = i;
        // The same number of parts is the same parts, one of them renamed or edited: it stays the one in play.
        if (found < 0 && markers.size() == old.size()) found = currentScene;
        currentScene = found;
    }
    setup.songs[(size_t) songIndex].markers = markers;
    refreshPartTriggers();
    if (songIndex == trackSong && player != nullptr)
    {
        const ScopedLock sl (lock);
        player->setMarkers (markers);
    }
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::queueTrackSection (int index)
{
    if (! hasTrack()) { selectScene (index); return; }        // a song played by hand: its scenes change at once
    if (player == nullptr) return;
    player->queueSection (index);
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::releaseVamp()
{
    if (player == nullptr) return;
    player->releaseVamp();
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::advanceTrack()
{
    if (! hasTrack())
    {
        if (currentScene + 1 < getSceneCount()) selectScene (currentScene + 1);
        return;
    }
    if (player == nullptr) return;
    player->advance();
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::setLinkEnabled (bool on)
{
    if (link == nullptr) return;
    if (on)
    {
        /* Join at the rig's tempo, told to Link before it is switched on:
           switching on makes Link reset its session on its own thread, keeping
           the session's tempo as it stands then. Told after, the reset could
           land second and put the old tempo back, and its tempo callback would
           carry the rig off to it. Both are queued to the same thread in order,
           so first the tempo, then the switch. Peers are not known yet at this
           point; when the sessions merge, Link settles the tempo and the tempo
           callback brings the rig along if it is not ours. */
        auto st = link->captureAppSessionState();
        st.setTempo (setup.tempoBpm, link->clock().micros());
        link->commitAppSessionState (st);
    }
    link->enable (on);
    settings.setValue ("linkEnabled", on);
    settings.saveIfNeeded();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setLinkStartStopSync (bool on)
{
    if (link == nullptr) return;
    link->enableStartStopSync (on);
    settings.setValue ("linkStartStop", on);
    settings.saveIfNeeded();
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

int64 Engine::linkStartDelay (int countInBeats, int beatsPerBar) const
{
    if (link == nullptr || ! link->isEnabled() || linkPeers.load() == 0) return 0;
    const double q = jmax (1, beatsPerBar);
    const auto st = link->captureAppSessionState();
    const auto at = link->clock().micros() + std::chrono::microseconds ((int64) (outputLatencyMs * 1000.0));
    double beats = q - st.phaseAtTime (at, q);                        // to the next bar line
    beats -= countInBeats;                                            // the count-in ends on it
    while (beats < 0.0) beats += q;
    return (int64) (beats * 60.0 / jmax (20.0, st.tempo()) * sampleRate);
}

Engine::LoopState Engine::getLoopState (int i) const
{
    return i >= 0 && i < (int) runtimes.size() ? (LoopState) runtimes[(size_t) i]->loop.state.load() : LoopState::empty;
}

int Engine::getLoopBars (int i) const
{
    return i >= 0 && i < (int) runtimes.size() ? runtimes[(size_t) i]->loop.bars.load() : 0;
}

void Engine::loopPedal (int i)
{
    if (i < 0 || i >= (int) runtimes.size()) return;
    runtimes[(size_t) i]->loop.command.store (1);
}

void Engine::loopClear (int i)
{
    if (i < 0 || i >= (int) runtimes.size()) return;
    runtimes[(size_t) i]->loop.command.store (2);
}

void Engine::loopStop (int i)
{
    if (i < 0 || i >= (int) runtimes.size()) return;
    runtimes[(size_t) i]->loop.command.store (3);
}


void Engine::loopProcess (InputRuntime& in, int numSamples, bool panicNow)
{
    auto& lp = in.loop;
    if (lp.events.capacity() == 0) return;                 // never sized: an input made before the looper (not expected)
    auto releaseHeld = [&]
    {
        for (int c = 0; c < 16; ++c)
            for (int k = 0; k < 128; ++k)
                if (lp.held[c][k]) { in.block.addEvent (MidiMessage::noteOff (c + 1, k), 0); lp.held[c][k] = 0; }
        // The pedals the loop put down come up with it: a stopped loop holds nothing.
        for (int which = 0; which < 2; ++which)
        {
            for (int c = 0; c < 16; ++c)
                if ((lp.pedalDown[which] >> c) & 1) in.block.addEvent (MidiMessage::controllerEvent (c + 1, which == 0 ? 64 : 66, 0), 0);
            lp.pedalDown[which] = 0;
        }
    };
    if (panicNow) { std::memset (lp.held, 0, sizeof (lp.held)); lp.pedalDown[0] = lp.pedalDown[1] = 0; }

    const double bpm = jmax (20.0, tempoAtomic.load (std::memory_order_relaxed));
    const int64 barSamples = jmax ((int64) 1, (int64) (sampleRate * 60.0 / bpm * jmax (1, beatsPerBarAtomic.load (std::memory_order_relaxed))));

    const int cmd = lp.command.exchange (0);
    auto st = (LoopState) lp.state.load();
    if (cmd == 2)
    {
        releaseHeld();
        lp.events.clear();
        lp.length = lp.pos = lp.recorded = 0;
        lp.bars.store (0);
        st = LoopState::empty;
    }
    else if (cmd == 3)
    {
        if (st == LoopState::playing) { releaseHeld(); st = LoopState::stopped; }
        else if (st == LoopState::recording) { lp.events.clear(); lp.recorded = 0; st = LoopState::empty; }
    }
    else if (cmd == 1)
    {
        switch (st)
        {
            case LoopState::empty:
                lp.events.clear();
                lp.recorded = 0;
                st = LoopState::recording;
                break;
            case LoopState::recording:
            {
                // Whole bars, the nearest; at least one. What was played past the end is dropped.
                const int64 bars = jmax ((int64) 1, (int64) std::llround ((double) lp.recorded / (double) barSamples));
                lp.length = bars * barSamples;
                /* Past the end: a note-off whose note-on is inside the loop
                   moves to the last sample, so the note is let go each pass;
                   anything else there is dropped. */
                for (auto& e : lp.events)
                    if (e.at >= lp.length && e.size == 3 && ((e.data[0] & 0xf0) == 0x80 || ((e.data[0] & 0xf0) == 0x90 && e.data[2] == 0)))
                        e.at = lp.length - 1;
                lp.events.erase (std::remove_if (lp.events.begin(), lp.events.end(), [&] (const InputRuntime::Looper::Ev& e) { return e.at >= lp.length; }), lp.events.end());
                std::stable_sort (lp.events.begin(), lp.events.end(), [] (const InputRuntime::Looper::Ev& a, const InputRuntime::Looper::Ev& b) { return a.at < b.at; });
                /* Whatever is still down at the end -- a key or the pedal held
                   through the press that closed the loop, whose release came
                   after it -- is let go on the last sample. Without this each
                   pass struck the note again and never released it, and a
                   pedal recorded down stayed down for good. */
                {
                    uint8 down[16][128] = {};
                    uint16 pedals[2] = {};
                    for (const auto& e : lp.events)
                    {
                        const MidiMessage m (e.data, (int) e.size);
                        const int c = m.getChannel() - 1;
                        if (c < 0 || c > 15) continue;
                        if (m.isNoteOn()) down[c][m.getNoteNumber()] = 1;
                        else if (m.isNoteOff()) down[c][m.getNoteNumber()] = 0;
                        else if (m.isController() && (m.getControllerNumber() == 64 || m.getControllerNumber() == 66))
                        {
                            auto& bits = pedals[m.getControllerNumber() == 64 ? 0 : 1];
                            if (m.getControllerValue() >= 64) bits |= (uint16) (1 << c); else bits &= (uint16) ~(1 << c);
                        }
                    }
                    auto add = [&] (const MidiMessage& m)
                    {
                        if (lp.events.size() >= lp.events.capacity()) return;       // never allocates here; closingRoom is kept for these
                        InputRuntime::Looper::Ev e;
                        e.at = lp.length - 1;
                        e.size = (uint8) m.getRawDataSize();
                        std::memcpy (e.data, m.getRawData(), e.size);
                        lp.events.push_back (e);
                    };
                    for (int c = 0; c < 16; ++c)
                    {
                        for (int k = 0; k < 128; ++k)
                            if (down[c][k]) add (MidiMessage::noteOff (c + 1, k));
                        for (int which = 0; which < 2; ++which)
                            if ((pedals[which] >> c) & 1) add (MidiMessage::controllerEvent (c + 1, which == 0 ? 64 : 66, 0));
                    }
                }
                lp.bars.store ((int) bars);
                lp.pos = 0;
                st = LoopState::playing;
                break;
            }
            case LoopState::playing:
                releaseHeld();
                st = LoopState::stopped;
                break;
            case LoopState::stopped:
                lp.pos = 0;
                st = LoopState::playing;
                break;
        }
    }
    lp.state.store ((int) st);

    if (st == LoopState::recording)
    {
        for (const auto meta : in.block)
        {
            const auto m = meta.getMessage();
            if (m.getRawDataSize() > 3 || m.isProgramChange() || m.getChannel() == 0) continue;
            if (lp.events.size() + InputRuntime::Looper::closingRoom >= lp.events.capacity()) break;      // full: the loop keeps what it has, never allocates here
            InputRuntime::Looper::Ev e;
            e.at = lp.recorded + meta.samplePosition;
            e.size = (uint8) m.getRawDataSize();
            std::memcpy (e.data, m.getRawData(), e.size);
            lp.events.push_back (e);
        }
        lp.recorded += numSamples;
    }
    else if (st == LoopState::playing && lp.length > 0)
    {
        auto play = [&] (int64 from, int64 to, int offset)
        {
            for (const auto& e : lp.events)
                if (e.at >= from && e.at < to)
                {
                    const int at = (int) (e.at - from) + offset;
                    in.block.addEvent (e.data, (int) e.size, at);
                    const MidiMessage m (e.data, (int) e.size);
                    if (m.getChannel() >= 1)
                    {
                        if (m.isNoteOn()) lp.held[m.getChannel() - 1][m.getNoteNumber()] = 1;
                        else if (m.isNoteOff()) lp.held[m.getChannel() - 1][m.getNoteNumber()] = 0;
                        else if (m.isController() && (m.getControllerNumber() == 64 || m.getControllerNumber() == 66))
                        {
                            auto& bits = lp.pedalDown[m.getControllerNumber() == 64 ? 0 : 1];
                            const auto bit = (uint16) (1 << (m.getChannel() - 1));
                            if (m.getControllerValue() >= 64) bits |= bit; else bits &= (uint16) ~bit;
                        }
                    }
                }
        };
        const int64 end = lp.pos + numSamples;
        if (end <= lp.length)
            play (lp.pos, end, 0);
        else
        {
            play (lp.pos, lp.length, 0);
            play (0, end - lp.length, (int) (lp.length - lp.pos));
        }
        lp.pos = end % lp.length;
    }
}


void Engine::armTrack (int songIndex)
{
    // Whatever is playing stops first, with its short fade, so a change of song never clicks.
    if (player != nullptr && player->isRunning())
    {
        player->stop();
        for (int i = 0; i < 20 && player->isRunning(); ++i) Thread::sleep (5);
    }

    // Read into memory on its own thread; Play before it is done waits for it.
    std::unique_ptr<SongPlayer> fresh;
    if (songIndex >= 0 && songIndex < (int) setup.songs.size()
        && (! setup.songs[(size_t) songIndex].stems.empty() || setup.songs[(size_t) songIndex].click))
    {
        fresh = std::make_unique<SongPlayer> (trackFormats, getChartsFolder(),
                                              setup.songs[(size_t) songIndex], sampleRate, blockSize);
        trackProblemsReported = false;
    }

    std::unique_ptr<SongPlayer> gone;
    {
        const ScopedLock sl (lock);
        gone = std::move (player);
        player = std::move (fresh);
        if (player != nullptr) player->clickGain.store (clickGainNow.load());
    }
    syncDesk();                 // the click's levels, onto the new player
    trackSong = songIndex;
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

File Engine::getGmSoundfont() const
{
    const auto path = settings.getValue ("gmSoundfont");
    return path.isNotEmpty() && File::isAbsolutePath (path) ? File (path) : File();
}

void Engine::setGmSoundfont (const File& f)
{
    settings.setValue ("gmSoundfont", f.getFullPathName());
    settings.saveIfNeeded();
    GmSynth::setNamingSoundfont (f);
    // Every GM player reads the new soundfont.
    for (auto& in : runtimes)
        for (auto& [p, rt] : in->loaded)
            for (auto& sd : rt->slots)
                if (sd->isGm) queueGmLoad (*sd);
}

void Engine::startTrack()
{
    if (player == nullptr || ! hasTrack()) return;
    if (player->isRunning()) return;
    if (! player->isReady())
        listeners.call ([] (Listener& l) { l.statusMessage (tr ("Backing track still loading -- it starts as soon as it is ready.")); });
    restorePartMutes();         // from the top: the parts as the sound has them, until a section says otherwise

    int beats = 0, output = 0;
    double bpm = setup.tempoBpm > 0.0 ? setup.tempoBpm : 120.0;
    if (trackSong >= 0 && trackSong < (int) setup.songs.size())
    {
        const auto& s = setup.songs[(size_t) trackSong];
        beats = s.countInBeats;
        output = s.countInOutput;
        if (s.tempoBpm > 0.0) bpm = s.tempoBpm;
    }
    const int bpb = trackSong >= 0 && trackSong < (int) setup.songs.size() ? setup.songs[(size_t) trackSong].beatsPerBar : 4;
    const bool onLinkBar = link != nullptr && link->isEnabled() && linkPeers.load() > 0;
    // Not loaded yet with Link on: the bar line is only worth computing when the files can actually start, so the start is held and placed by housekeeping.
    player->start (beats, 60.0 / bpm, output, onLinkBar ? (player->isReady() ? linkStartDelay (beats, bpb) : -1) : 0);
    linkStartBeats = beats; linkStartBpb = bpb;
    if (link != nullptr && link->isEnabled() && link->isStartStopSyncEnabled())
    {
        auto st = link->captureAppSessionState();
        if (! st.isPlaying()) { st.setIsPlaying (true, link->clock().micros()); link->commitAppSessionState (st); }
    }
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::stopTrack()
{
    if (player == nullptr || ! player->isRunning()) return;
    player->stop();
    if (link != nullptr && link->isEnabled() && link->isStartStopSyncEnabled())
    {
        auto st = link->captureAppSessionState();
        if (st.isPlaying()) { st.setIsPlaying (false, link->clock().micros()); link->commitAppSessionState (st); }
    }
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Engine::toggleTrack()
{
    if (isTrackRunning()) stopTrack(); else startTrack();
}


void Engine::resetPluginPositions()
{
    /* Bar one, beat one, for everything that could sync to the track: a
       tempo-synced delay or arpeggiator then lands on the track's beat
       rather than wherever its own count had wandered to. */
    for (auto& in : runtimes)
        for (auto& [prog, rt] : in->loaded)
        {
            for (auto& s : rt->slots)
            {
                if (s->plugin != nullptr) s->plugin->resetMusicalPosition();
                if (s->gm != nullptr) { s->gm->reset(); s->gmDirty.store (true); }   // the GM player starts the song clean
                for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch)
                {
                    if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
                    if (e->builtIn != nullptr) e->builtIn->restartTiming();      // not reset(): held notes must still get their note-offs
                }
            }
            for (auto& e : rt->effects) if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
        }
    for (auto& o : outputs)
        for (auto& e : o->chain.effects) if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
    for (auto& in : runtimes)
        if (in->rack != nullptr)
            for (auto& e : in->rack->effects) if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
    for (auto& sd : sends)
        for (auto& e : sd->chain.effects) if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
    for (auto& sh : sharedRuntimes)
        for (auto& sl : sh->slots)
        {
            if (sl->plugin != nullptr) sl->plugin->resetMusicalPosition();
            for (auto& e : sl->effects) if (e->plugin != nullptr) e->plugin->resetMusicalPosition();
        }
}

int Engine::addSet (const String& name)
{
    SetDef s;
    s.name = name.isNotEmpty() ? name : tr ("Set list {n}", { { "n", String ((int) setup.sets.size() + 1) } });
    setup.sets.push_back (std::move (s));
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return (int) setup.sets.size() - 1;
}

void Engine::removeSet (int setIndex)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;
    setup.sets.erase (setup.sets.begin() + setIndex);
    if (setup.currentSet == setIndex)      { setup.currentSet = -1; setup.currentSongInSet = -1; }
    else if (setup.currentSet > setIndex)  --setup.currentSet;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

int Engine::moveSet (int setIndex, int delta)
{
    const int n = (int) setup.sets.size();
    const int to = setIndex + delta;
    if (setIndex < 0 || setIndex >= n || to < 0 || to >= n) return setIndex;

    std::swap (setup.sets[(size_t) setIndex], setup.sets[(size_t) to]);

    // Keep playing the set you were playing, wherever it has moved to.
    if (setup.currentSet == setIndex)   setup.currentSet = to;
    else if (setup.currentSet == to)    setup.currentSet = setIndex;

    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return to;
}

void Engine::setSetName (int setIndex, const String& name)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;
    setup.sets[(size_t) setIndex].name = name;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSetSongs (int setIndex, const std::vector<int>& songIndices)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;

    std::vector<int> clean;
    for (int i : songIndices)
        if (i >= 0 && i < (int) setup.songs.size())
            clean.push_back (i);          // a song may appear twice: encores happen

    setup.sets[(size_t) setIndex].songs = std::move (clean);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::addSongToSet (int setIndex, int songIndex)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size() || songIndex < 0 || songIndex >= (int) setup.songs.size()) return;
    setup.sets[(size_t) setIndex].songs.push_back (songIndex);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::removeFromSet (int setIndex, int position)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;
    auto& songs = setup.sets[(size_t) setIndex].songs;
    if (position < 0 || position >= (int) songs.size()) return;
    songs.erase (songs.begin() + position);
    if (setup.currentSet == setIndex)
    {
        if (setup.currentSongInSet == position)     { setup.currentSongInSet = -1; setGap = position; }       // Next is the song that moved up into its place
        else if (setup.currentSongInSet < 0 && setGap > position) --setGap;
        else if (setup.currentSongInSet > position) --setup.currentSongInSet;
    }
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::moveInSet (int setIndex, int position, int delta)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;
    auto& songs = setup.sets[(size_t) setIndex].songs;
    const int to = position + delta;
    if (position < 0 || position >= (int) songs.size() || to < 0 || to >= (int) songs.size() || to == position) return;
    std::swap (songs[(size_t) position], songs[(size_t) to]);
    if (setup.currentSet == setIndex)
    {
        if (setup.currentSongInSet == position)  setup.currentSongInSet = to;
        else if (setup.currentSongInSet == to)   setup.currentSongInSet = position;
    }
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::placeInSet (int setIndex, int from, int to)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return;
    auto& songs = setup.sets[(size_t) setIndex].songs;
    if (from < 0 || from >= (int) songs.size()) return;
    to = jlimit (0, (int) songs.size() - 1, to);
    if (from == to) return;
    const int song = songs[(size_t) from];
    songs.erase (songs.begin() + from);
    songs.insert (songs.begin() + to, song);
    if (setup.currentSet == setIndex && setup.currentSongInSet >= 0)
    {
        auto& at = setup.currentSongInSet;
        if (at == from)                    at = to;
        else if (from < at && at <= to)    --at;
        else if (to <= at && at < from)    ++at;
    }
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

int Engine::duplicateSong (int songIndex, const String& name)
{
    if (songIndex < 0 || songIndex >= (int) setup.songs.size()) return -1;
    SongDef copy = setup.songs[(size_t) songIndex];
    copy.name = name.isNotEmpty() ? name : tr ("{name} copy", { { "name", copy.name } });
    // Its MIDI files get instruments of their own: the two are changed apart from here on.
    const int track = setup.trackInput();
    const int theirs = track >= 0 ? copy.programFor (track) : -1;
    if (theirs >= 0) copy.programs[(size_t) track] = -1;
    setup.songs.push_back (std::move (copy));
    const int at = (int) setup.songs.size() - 1;
    if (theirs >= 0)
        if (const int mine = ensureTrackProgram (at); mine >= 0 && mine != theirs)
        {
            auto sounds = captureProgram (track, theirs);
            sounds.name = setup.songs[(size_t) at].name;
            replaceProgram (track, mine, sounds);
        }
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return at;
}

bool Engine::spreadParts (int songIndex)
{
    auto& s = setup.songs[(size_t) songIndex];
    if (s.markers.size() < 2 || std::any_of (s.markers.begin(), s.markers.end(), [] (const MarkerDef& m) { return m.seconds > 0.0; })) return false;
    // Eight bars each, at the song's tempo: somewhere to drag them from
    const double eightBars = 8.0 * jmax (1, s.beatsPerBar) * 60.0 / (s.tempoBpm > 0.0 ? s.tempoBpm : jmax (20.0, setup.tempoBpm));
    for (size_t i = 0; i < s.markers.size(); ++i) s.markers[i].seconds = eightBars * (double) i;
    listeners.call ([] (Listener& l) { l.statusMessage (tr ("This song's parts are on the timeline now, eight bars each: drag each part's flag to where it starts.")); });
    return true;
}

int Engine::duplicateSet (int setIndex, const String& name)
{
    if (setIndex < 0 || setIndex >= (int) setup.sets.size()) return -1;
    SetDef copy = setup.sets[(size_t) setIndex];
    copy.name = name.isNotEmpty() ? name : tr ("{name} copy", { { "name", copy.name } });
    setup.sets.push_back (std::move (copy));
    listeners.call ([] (Listener& l) { l.setupChanged(); });
    return (int) setup.sets.size() - 1;
}

void Engine::selectSet (int setIndex)
{
    if (setIndex < -1 || setIndex >= (int) setup.sets.size() || setIndex == setup.currentSet) return;      // the one that is up already: where the show is in it stays
    setup.currentSet = setIndex;
    setup.currentSongInSet = -1;          // chosen, not started
    setGap = -1;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::selectSongInSet (int position)
{
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return;

    const auto& st = setup.sets[(size_t) setup.currentSet];
    if (position < 0 || position >= (int) st.songs.size()) return;

    setup.currentSongInSet = position;
    setGap = -1;
    selectSong (st.songs[(size_t) position]);
}

int Engine::nextInSet() const
{
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return -1;
    const int next = setup.currentSongInSet < 0 && setGap >= 0 ? setGap : setup.currentSongInSet + 1;
    return next < (int) setup.sets[(size_t) setup.currentSet].songs.size() ? next : -1;
}

void Engine::nextSong()
{
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return;
    const auto& st = setup.sets[(size_t) setup.currentSet];
    if (st.songs.empty()) return;

    /* Stops at the end rather than wrapping. Wrapping to the first number after
       the last one is the wrong thing to do to a band that has just finished. */
    const int next = setup.currentSongInSet < 0 && setGap >= 0 ? setGap : setup.currentSongInSet + 1;
    if (next < (int) st.songs.size()) selectSongInSet (next);
}

void Engine::previousSong()
{
    if (setup.currentSet < 0 || setup.currentSet >= (int) setup.sets.size()) return;
    const int at = setup.currentSongInSet < 0 && setGap >= 0 ? jmin (setGap, (int) setup.sets[(size_t) setup.currentSet].songs.size()) : setup.currentSongInSet;
    if (at > 0) selectSongInSet (at - 1);
}



//==============================================================================
void Engine::selectProgram (int inputIndex, int program)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;

    auto& def = setup.inputs[(size_t) inputIndex];
    auto& in = *runtimes[(size_t) inputIndex];
    def.currentProgram = program;

    auto* next = ensureProgramLoaded (inputIndex, program);

    /* Picked, it plays as saved: a scene that turned an instrument off or
       down did so for itself only (setSlotLive), and its own instrument
       actions come after its program actions, so a scene still lands as it
       was captured. */
    {
        const auto& progDef = def.programs[(size_t) program];
        auto restoreChain = [] (std::vector<std::unique_ptr<EffectRuntime>>& rt, const std::vector<EffectDef>& def)
        {
            for (size_t e = 0; e < rt.size() && e < def.size(); ++e) rt[e]->bypassed.store (def[e].bypassed);
        };
        for (size_t sl = 0; sl < next->slots.size() && sl < progDef.slots.size(); ++sl)
        {
            next->slots[sl]->enabled.store (progDef.slots[sl].enabled);
            next->slots[sl]->gain.store (Decibels::decibelsToGain (progDef.slots[sl].gainDb, -60.0f));
            restoreChain (next->slots[sl]->effects, progDef.slots[sl].effects);
            restoreChain (next->slots[sl]->midiEffects, progDef.slots[sl].midiEffects);
        }
        restoreChain (next->effects, progDef.effects);
    }

    // `active` only changes on this thread, so reading it outside the lock is safe.
    ProgramRuntime* const outgoing = in.active != next ? in.active : nullptr;

    {
        const ScopedLock sl (lock);
        if (in.active != next)
        {
            if (in.active != nullptr)
            {
                /* Leave it sounding. With a key or the pedal down it carries
                   on receiving the note-offs and pedals until the player lets
                   go, and only then starts its tail -- a pad held under the
                   change, or the pedal down over a bar line, is not cut. The
                   alternative releases everything now and lets the tail cover
                   the ringing out. */
                in.active->holding = setup.holdAcrossChange && in.active->anythingHeld();
                in.active->needsNotesOff = ! in.active->holding;
                in.active->releaseSamplesLeft = (int) (setup.releaseTailSeconds * sampleRate);
                if (! in.isReleasing (in.active))
                    in.releasing.push_back (in.active);
            }
            in.stopReleasing (next);
            next->holding = false;
            next->releaseSamplesLeft = 0;
            // Its knobs start again: wherever they are now, the sound's values are where it left them.
            for (auto& mp : next->mappings) mp.takeover.reset();
            in.active = next;
        }
    }
    /* The sound left says goodbye first -- a pedal board's effect off --, then the
       sound chosen: its devices to their patches, then its own messages after them,
       so a synth's volume lands on the patch and not before it. */
    if (outgoing != nullptr && validProgram (outgoing->program))
        sendSoundMessages (*outgoing, setup.inputs[(size_t) inputIndex].programs[(size_t) outgoing->program], true);
    sendPatches (*next, setup.inputs[(size_t) inputIndex].programs[(size_t) program]);
    sendSoundMessages (*next, setup.inputs[(size_t) inputIndex].programs[(size_t) program], false);
    ensureLentLoaded();                 // the programs its slots name on other inputs

    /* The outgoing program's state into the model, now that the new sound has
       taken over. Anything set inside a plugin's own window -- SWAM being
       told which controller is expression -- lives only in that process
       until it is captured, and switching away is the natural moment: the
       change already marks the setup dirty and brings the autosave forward.
       After the switch, never before it: a plugin slow to answer (a dialog
       up in its window, a big library to write out) held the change itself,
       up to thirty seconds, and was then put down while it still played.
       Only the plugins that may have changed, for a second at most each; one
       that does not answer in that keeps what the model has and is asked
       again by the autosave. It is still loaded: unloading comes later, on
       this thread. */
    if (outgoing != nullptr && captureProgramState (inputIndex, *outgoing, 1000, true))
    {
        const int left = outgoing->program;
        listeners.call ([=] (Listener& l) { l.pluginStateCaptured (inputIndex, left); });
    }

    listeners.call ([=] (Listener& l) { l.programChanged (inputIndex, program); });
}

void Engine::setProgramName (int inputIndex, int program, const String& name)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    setup.inputs[(size_t) inputIndex].programs[(size_t) program].name = name;
    // The slots elsewhere that play this program by name follow it.
    for (auto& in : setup.inputs)
        for (auto& p : in.programs)
            for (auto& sd : p.slots)
                if (sd.isInput() && sd.targetInput == inputIndex && sd.targetProgram == program) sd.targetProgramName = name;
}

void Engine::setProgramGroup (int inputIndex, int program, const String& group)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    const auto trimmed = group.trim();
    if (def.group == trimmed) return;
    def.group = trimmed;
    listeners.call ([=] (Listener& l) { l.programContentChanged (inputIndex, program); });
}

StringArray Engine::getProgramGroups (int inputIndex) const
{
    StringArray out;
    if (! validInput (inputIndex)) return out;
    for (const auto& p : setup.inputs[(size_t) inputIndex].programs)
        if (p.group.isNotEmpty())
            out.addIfNotAlreadyThere (p.group);
    return out;
}

void Engine::copyProgram (int inputIndex, int from, int to)
{
    if (! validInput (inputIndex) || ! validProgram (from) || ! validProgram (to) || from == to) return;
    if (auto* rt = getLoaded (inputIndex, from))
        captureProgramState (inputIndex, *rt);

    clearProgram (inputIndex, to);
    auto& in = setup.inputs[(size_t) inputIndex];
    in.programs[(size_t) to] = in.programs[(size_t) from];

    // If the destination is loaded (e.g. it's the active program), rebuild it live.
    if (getLoaded (inputIndex, to) != nullptr)
    {
        unloadProgram (*runtimes[(size_t) inputIndex], to);
        auto* prog = ensureProgramLoaded (inputIndex, to);
        const ScopedLock sl (lock);
        if (in.currentProgram == to)
            runtimes[(size_t) inputIndex]->active = prog;
    }
    notifyContent (inputIndex, to);
}

void Engine::moveProgram (int inputIndex, int from, int to)
{
    if (! validInput (inputIndex) || ! validProgram (from) || ! validProgram (to) || from == to) return;
    auto& rt = *runtimes[(size_t) inputIndex];
    auto& in = setup.inputs[(size_t) inputIndex];
    const auto other = [from, to] (int p) { return p == from ? to : p == to ? from : p; };

    // Both as they sound now, then out of the way: their plugins are made again at their new numbers.
    const bool loadedFrom = getLoaded (inputIndex, from) != nullptr, loadedTo = getLoaded (inputIndex, to) != nullptr;
    const int active = rt.active != nullptr ? rt.active->program : -1;
    unloadProgram (rt, from);       // each keeps what was changed in it (unloadProgram captures it)
    unloadProgram (rt, to);
    std::swap (in.programs[(size_t) from], in.programs[(size_t) to]);

    // Everything that names them by number follows: the songs, their parts' actions, and the sound the keyboard is on.
    for (auto& song : setup.songs)
    {
        if (inputIndex < (int) song.programs.size()) song.programs[(size_t) inputIndex] = other (song.programs[(size_t) inputIndex]);
        for (auto& marker : song.markers)
            for (auto& a : marker.actions)
                if ((a.kind == ActionDef::Kind::program || a.kind == ActionDef::Kind::effect || a.kind == ActionDef::Kind::instrument
                     || a.kind == ActionDef::Kind::preset) && a.input == inputIndex && a.program >= 0)
                    a.program = other (a.program);
    }
    in.currentProgram = other (in.currentProgram);
    // And the other keyboards' rows that play one of these two by number ("Upper: Strings").
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        for (int p = 0; p < (int) setup.inputs[(size_t) i].programs.size(); ++p)
        {
            auto& slots = setup.inputs[(size_t) i].programs[(size_t) p].slots;
            auto* lrt = getLoaded (i, p);
            for (int sIdx = 0; sIdx < (int) slots.size(); ++sIdx)
            {
                auto& sd = slots[(size_t) sIdx];
                if (! sd.isInput() || sd.targetInput != inputIndex || (sd.targetProgram != from && sd.targetProgram != to)) continue;
                sd.targetProgram = other (sd.targetProgram);
                if (lrt != nullptr && sIdx < (int) lrt->slots.size()) lrt->slots[(size_t) sIdx]->targetProgram.store (sd.targetProgram);
            }
        }

    if (loadedFrom || active == from) ensureProgramLoaded (inputIndex, to);
    if (loadedTo || active == to)     ensureProgramLoaded (inputIndex, from);
    if (active == from || active == to)
    {
        auto* now = getLoaded (inputIndex, other (active));
        const ScopedLock sl (lock);
        rt.active = now;
    }
    notifyContent (inputIndex, from);
    notifyContent (inputIndex, to);
    listeners.call ([&] (Listener& l) { l.programChanged (inputIndex, in.currentProgram); l.setupChanged(); });
}

ProgramDef Engine::captureProgram (int inputIndex, int program)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return {};
    if (auto* rt = getLoaded (inputIndex, program))
        captureProgramState (inputIndex, *rt);
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    // A shared instrument it plays goes with it as its own copy, as it sounds now.
    for (const auto& sd : def.slots)
        if (sd.isShared())
            if (auto* rt = getLoaded (sharedAddress, sd.sharedIndex))
                captureProgramState (sharedAddress, *rt);
    return setup.standalone (def);
}

void Engine::replaceProgram (int inputIndex, int program, const ProgramDef& def)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    clearProgram (inputIndex, program);
    auto& in = setup.inputs[(size_t) inputIndex];
    in.programs[(size_t) program] = def;
    if (getLoaded (inputIndex, program) != nullptr)
    {
        unloadProgram (*runtimes[(size_t) inputIndex], program);
        auto* prog = ensureProgramLoaded (inputIndex, program);
        const ScopedLock sl (lock);
        if (in.currentProgram == program)
            runtimes[(size_t) inputIndex]->active = prog;
    }
    notifyContent (inputIndex, program);
}

int Engine::addProgramAlongside (int inputIndex, int program, const ProgramDef& def)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return 0;
    if (auto* rt = getLoaded (inputIndex, program))
        captureProgramState (inputIndex, *rt);          // its own instruments as they sound now
    ProgramDef merged = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    const int base = (int) merged.slots.size();
    // A chain address of def's (a slot, or a slot's MIDI chain) moved past the program's own; -1 (def's whole-sound chain) has no place.
    auto moved = [base] (int address) { return address < 0 ? -1 : (ProgramDef::isMidiChain (address) ? ProgramDef::midiChainOf (ProgramDef::slotOfChain (address) + base) : address + base); };
    for (const auto& s : def.slots) merged.slots.push_back (s);
    for (auto m : def.mappings)
        if (m.slot >= 0) { m.slot = moved (m.slot); merged.mappings.push_back (m); }
    for (auto k : def.panel)
        if (k.slot >= 0)
        {
            k.slot = moved (k.slot);
            for (auto& t : k.targets) if (t.instrument() >= 0) t.effect = PanelKnob::Target::instrumentTarget (t.instrument() + base);
            merged.panel.push_back (k);
        }
    for (auto msg : def.messages)
    {
        if (msg.ownDevice()) msg.slot += base;
        merged.messages.push_back (msg);
    }
    if (merged.name.isEmpty()) merged.name = def.name;
    replaceProgram (inputIndex, program, merged);
    return (int) def.effects.size();
}

void Engine::clearProgram (int inputIndex, int program)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& in = *runtimes[(size_t) inputIndex];
    const bool wasActive = (in.active != nullptr && in.active->program == program);

    unloadProgram (in, program);
    setup.inputs[(size_t) inputIndex].programs[(size_t) program] = ProgramDef();

    if (wasActive)
    {
        auto* prog = ensureProgramLoaded (inputIndex, program);
        const ScopedLock sl (lock);
        in.active = prog;
    }
    notifyContent (inputIndex, program);
}

Engine::ProgramRuntime* Engine::ensureProgramLoaded (int inputIndex, int program)
{
    if (auto* rt = getLoaded (inputIndex, program))
        return rt;

    auto built = buildProgram (inputIndex, program);
    auto* raw = built.get();
    {
        const ScopedLock sl (lock);
        runtimes[(size_t) inputIndex]->loaded[program] = std::move (built);
    }
    notifyContent (inputIndex, program);
    return raw;
}

std::unique_ptr<Engine::ProgramRuntime> Engine::buildProgram (int inputIndex, int program)
{
    auto rt = std::make_unique<ProgramRuntime>();
    rt->program = program;
    rt->address.store (inputIndex);
    rt->exact = validInput (inputIndex) ? &runtimes[(size_t) inputIndex]->exact : nullptr;
    rt->mix.setSize (2, blockSize);
    rt->programMidi.ensureSize (2048);
    rt->sentMidi.ensureSize (isSharedAddress (inputIndex) ? 16384 : 2048);   // a shared instrument hears every sound that plays it
    rt->received.ensureSize (isSharedAddress (inputIndex) ? 16384 : 2048);

    const auto& def = *defFor (inputIndex, program);
    rt->inputGain.store (Decibels::decibelsToGain (def.inputGainDb, -60.0f));
    for (int s = 0; s < (int) def.slots.size(); ++s)
        rt->slots.push_back (buildSlot (inputIndex, program, s, def.slots[(size_t) s]));
    for (int e = 0; e < (int) def.effects.size(); ++e)
        rt->effects.push_back (buildEffect (inputIndex, program, -1, e, def.effects[(size_t) e]));

    applySendLevels (*rt, def);
    resolveMappings (*rt, def);
    return rt;
}

void Engine::applySendLevels (ProgramRuntime& rt, const ProgramDef& def)
{
    for (int k = 0; k < Setup::maxSends; ++k)
    {
        const auto sl = def.sendLevel (k);
        rt.sendGain[(size_t) k].store (sl.isUsed() ? Decibels::decibelsToGain (sl.gainDb, SendLevel::offDb) : 0.0f);
        rt.sendOn[(size_t) k].store (sl.on);
    }
}

std::unique_ptr<Engine::SlotRuntime> Engine::buildSlot (int inputIndex, int program, int slotIndex, const SlotDef& def)
{
    auto slot = std::make_unique<SlotRuntime> (*this, inputIndex, program, slotIndex);
    slot->applyDef (def);
    slot->stereo.setSize (2, blockSize);
    slot->midi.ensureSize (16384);
    nodeRegistry[slot->id] = slot.get();
    if (def.isExternal())
    {
        // No process to start: the instrument is the hardware, reached through its port.
        slot->external = true;
        slot->outPort.store (midiOuts.portFor (def.midiOutIdentifier, def.midiOutName));
    }
    else if (def.isGm())
    {
        slot->isGm = true;
        slot->gmSoundfont = def.gmSoundfont.isNotEmpty() && File::isAbsolutePath (def.gmSoundfont) ? File (def.gmSoundfont) : File();
        slot->gmMidi.ensureSize (32768);
        queueGmLoad (*slot);
    }
    else if (def.isInput())
        slot->isInputSlot = true;      // nothing to start: the notes go to another input
    else if (def.isShared())
        slot->isSharedSlot = true;     // nothing to start: the notes go to the shared instrument
    else
        queueLoad (*slot, def.plugin, def.state, def.stateFormat);
    for (int e = 0; e < (int) def.midiEffects.size(); ++e)
        slot->midiEffects.push_back (buildEffect (inputIndex, program, ProgramDef::midiChainOf (slotIndex), e, def.midiEffects[(size_t) e]));
    for (int e = 0; e < (int) def.effects.size(); ++e)
        slot->effects.push_back (buildEffect (inputIndex, program, slotIndex, e, def.effects[(size_t) e]));
    return slot;
}

std::unique_ptr<Engine::EffectRuntime> Engine::buildEffect (int inputIndex, int program, int slotIndex, int effectIndex, const EffectDef& def)
{
    auto fx = std::make_unique<EffectRuntime> (*this, inputIndex, program, slotIndex, effectIndex);
    fx->bypassed.store (def.bypassed);
    fx->sidechain.store (def.sidechain);
    fx->midi.ensureSize (2048);
    fx->produced.ensureSize (2048);
    nodeRegistry[fx->id] = fx.get();
    if (def.isSend())
    {
        fx->send = true;
        fx->sendChannel.store (def.channel);
        fx->outPort.store (midiOuts.portFor (def.portIdentifier, def.portName));
        return fx;
    }
    if (def.isBuiltIn())
    {
        fx->builtIn = MidiFx::create (effectiveEffectDef (def));
        return fx;
    }
    queueLoad (*fx, def.plugin, def.state, def.stateFormat);
    return fx;
}

void Engine::queueLoad (PluginNode& node, const PluginDescription& desc, const MemoryBlock& state, const String& stateFormat)
{
    node.loading.store (true);
    node.loadError.clear();
    ++pendingLoads;
    const bool bridged = PluginHost::isWineBridged (desc.fileOrIdentifier);   // filesystem look-up: outside the lock
    {
        std::lock_guard<std::mutex> l (loaderMutex);
        loadQueue.push_back ({ node.id, desc, state, stateFormat != desc.pluginFormatName ? stateFormat : String(), sampleRate, blockSize, bridged });
    }
    loaderCv.notify_one();
}

void Engine::queueGmLoad (SlotRuntime& slot)
{
    slot.loading.store (true);
    slot.loadError.clear();
    ++pendingLoads;
    LoadJob job;
    job.nodeId = slot.id;
    job.sampleRate = sampleRate;
    job.blockSize = blockSize;
    job.gm = true;
    // Its own soundfont; one that is not there (another computer) gives way to the rig's, and says so.
    if (slot.gmSoundfont.existsAsFile())
        job.soundfont = slot.gmSoundfont;
    else
    {
        job.soundfont = GmSynth::findSoundfont (getGmSoundfont());
        if (slot.gmSoundfont != File() && job.soundfont != File())
            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("Soundfont {file} is not on this computer: playing {other} instead",
                                                                      { { "file", slot.gmSoundfont.getFileName() }, { "other", job.soundfont.getFileName() } })); });
    }
    {
        std::lock_guard<std::mutex> l (loaderMutex);
        loadQueue.push_back (std::move (job));
    }
    loaderCv.notify_one();
}

/** Any wineserver on this machine means a Wine prefix is booted; the first bridged
    plugin then starts as fast as the rest and need not go alone. */
bool Engine::wineserverRunning()
{
    for (const auto& d : File ("/proc").findChildFiles (File::findDirectories, false))
        if (d.getFileName().containsOnly ("0123456789")
            && d.getChildFile ("comm").loadFileAsString().trim() == "wineserver")
            return true;
    return false;
}

bool Engine::takeJob (LoadJob& out)
{
    for (auto it = loadQueue.begin(); it != loadQueue.end(); ++it)
    {
        if (it->bridged)
        {
            const int limit = bridgedWarm ? bridgedParallel : 1;
            if (bridgedInFlight >= limit) continue;      // leave it for later, try a native one
            ++bridgedInFlight;
        }
        out = std::move (*it);
        loadQueue.erase (it);
        return true;
    }
    return false;
}

void Engine::loaderThreadFunc()
{
    for (;;)
    {
        LoadJob job;
        {
            std::unique_lock<std::mutex> l (loaderMutex);
            loaderCv.wait (l, [this, &job] { return loaderQuit.load() || takeJob (job); });
            if (loaderQuit.load()) return;
        }

        if (job.gm)
        {
            // The General MIDI player: a soundfont read, not a process.
            LoadResult result { job.nodeId, nullptr, nullptr, {}, job.sampleRate, job.blockSize };
            ++loadsInFlight;
            if (job.soundfont == File()) result.error = GmSynth::unavailableReason (getGmSoundfont());
            else result.gm = GmSynth::create (job.sampleRate, job.soundfont, result.error);
            {
                std::lock_guard<std::mutex> l (loaderMutex);
                loadResults.push_back (std::move (result));
            }
            --loadsInFlight;
            postEvent ({ Event::pluginLoaded, 0, 0, 0, 0, 0 });
            continue;
        }

        LoadResult result { job.nodeId, std::make_unique<RemotePlugin>(), nullptr, {}, job.sampleRate, job.blockSize };
        {
            std::lock_guard<std::mutex> l (loaderMutex);
            loadsInProgress.push_back (result.plugin.get());
        }
        ++loadsInFlight;

        if (! result.plugin->load (job.desc, job.sampleRate, job.blockSize, result.error))
        {
            if (const auto missing = PluginHost::brokenBridgeTarget (job.desc.fileOrIdentifier); missing.isNotEmpty())
                result.error << "  " << tr ("(its yabridge link points to a missing file: {file} -- reinstall the plugin, then run yabridgectl sync and rescan)", { { "file", missing } });
            {
                std::lock_guard<std::mutex> l (loaderMutex);
                loadsInProgress.erase (std::remove (loadsInProgress.begin(), loadsInProgress.end(), result.plugin.get()), loadsInProgress.end());
            }
            result.plugin->shutdown();
            result.plugin.reset();
        }
        else if (job.state.getSize() > 0 && job.stateFormat.isNotEmpty())
        {
            /* Saved by another version of the plugin (a sound made with the VST3,
               played here by the LV2): the bytes inside, given to this one the
               way it keeps them. A plugin that keeps its sound differently in
               each version keeps its own default sound instead, and says so. */
            MemoryBlock now, converted;
            const auto r = result.plugin->getState (now, 10000) ? convertPluginState (job.state, job.stateFormat, now, converted)
                                                               : Result::fail (tr ("it did not say what it is playing"));
            if (r.failed()) result.error = job.desc.name + ": " + r.getErrorMessage();
            else if (! result.plugin->setState (converted)) result.error = tr ("{name}: could not restore its saved state ({why})", { { "name", job.desc.name }, { "why", result.plugin->getLastError() } });
            else result.convertedState = std::move (converted);
        }
        else if (job.state.getSize() > 0 && ! result.plugin->setState (job.state))
        {
            result.error = tr ("{name}: could not restore its saved state ({why})", { { "name", job.desc.name }, { "why", result.plugin->getLastError() } });
        }

        const bool ok = result.plugin != nullptr;
        {
            std::lock_guard<std::mutex> l (loaderMutex);
            loadsInProgress.erase (std::remove (loadsInProgress.begin(), loadsInProgress.end(),
                                                ok ? result.plugin.get() : nullptr), loadsInProgress.end());
            if (job.bridged) { --bridgedInFlight; if (ok) bridgedWarm = true; }
            loadResults.push_back (std::move (result));
        }
        --loadsInFlight;
        loaderCv.notify_all();      // a bridged slot may have opened up
        postEvent ({ Event::pluginLoaded, 0, 0, 0, 0, 0 });
    }
}

void Engine::attachLoaded (LoadResult& r)
{
    --pendingLoads;
    auto it = nodeRegistry.find (r.nodeId);
    if (it == nodeRegistry.end())
    {
        // The node went away while its plugin was loading (program unloaded, slot removed).
        if (r.plugin != nullptr) r.plugin->shutdown();
        return;
    }
    auto* node = it->second;
    node->loading.store (false);

    if (auto* slot = dynamic_cast<SlotRuntime*> (node); slot != nullptr && slot->isGm)
    {
        if (r.gm == nullptr)
        {
            node->loadError = r.error;
            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("General MIDI player") + ": " + r.error); });
        }
        else
        {
            std::unique_ptr<GmSynth> old;
            {
                const ScopedLock sl (lock);
                old = std::move (slot->gm);
                slot->gm = std::move (r.gm);
                slot->gmDirty.store (true);
            }
        }
        notifyContent (node->inputIndex.load(), node->program);
        return;
    }

    if (r.plugin == nullptr)
    {
        node->loadError = r.error;
        // Into the log too: the red row's reason is otherwise only in its tooltip.
        std::fprintf (stderr, "[plugin] did not load: %s\n", r.error.toRawUTF8());
        /* A restart after a crash that did not load -- Wine still going down
           with the hosts it took along -- is tried again in a few seconds,
           within the same limit as the restarts themselves; it was tried
           once and then left off for good. */
        const auto now = Time::getMillisecondCounter();
        auto& times = restartTimes[node->id];
        times.erase (std::remove_if (times.begin(), times.end(), [now] (uint32 t) { return now - t > 60000; }), times.end());
        if (! times.empty() && (int) times.size() < maxAutoRestartsPerMinute)
        {
            times.push_back (now);
            loadRetries.emplace_back (node->id, now + 4000);
            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("The plugin did not start again ({why}). Trying once more...", { { "why", r.error } })); });
        }
        else
            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("Failed to load plugin: {why}", { { "why", r.error } })); });
    }
    else
    {
        if (r.error.isNotEmpty())
            listeners.call ([&] (Listener& l) { l.statusMessage (r.error); });
        if (r.sampleRate != sampleRate || r.blockSize != blockSize)
            r.plugin->prepare (sampleRate, blockSize);      // device changed while loading
        // A plugin that has just loaded knows nothing about the rig's tempo.
        r.plugin->setTempo (setup.tempoBpm, 4, 4);
        r.plugin->setListener (node);
        {
            const ScopedLock sl (lock);
            node->plugin = std::move (r.plugin);
        }
        // Its state as this version keeps it is what the definition holds from now on
        if (r.convertedState.getSize() > 0)
            if (auto* def = defFor (node->inputIndex.load(), node->program))
            {
                const int slotIndex = node->slotIndex.load(), effectIndex = node->effectIndex.load();
                auto* chain = slotIndex < 0 ? &def->effects : slotIndex < (int) def->slots.size() ? &def->slots[(size_t) slotIndex].effects : nullptr;
                if (effectIndex < 0 && slotIndex >= 0 && slotIndex < (int) def->slots.size())
                {
                    def->slots[(size_t) slotIndex].state = r.convertedState;
                    def->slots[(size_t) slotIndex].stateFormat.clear();
                }
                else if (effectIndex >= 0 && chain != nullptr && effectIndex < (int) chain->size())
                {
                    (*chain)[(size_t) effectIndex].state = r.convertedState;
                    (*chain)[(size_t) effectIndex].stateFormat.clear();
                }
            }
        /* Dead on arrival: its process went between loading and now (while its
           state was being set, say), before there was anyone to tell. Told
           now, so it is started again like any other that stops. */
        if (! node->plugin->isAlive())
            notePluginDied (node->inputIndex.load(), node->program, node->slotIndex.load(), node->effectIndex.load());
    }

    const int inputIndex = node->inputIndex.load();
    const int program = node->program;
    // Wherever it is -- a sound, or an input's, a send's or an output's chain: what turns its settings finds them now
    if (auto* def = defFor (inputIndex, program))
        if (auto* rt = getLoaded (inputIndex, program))
        {
            const ScopedLock sl (lock);
            resolveMappings (*rt, *def);
        }
    notifyContent (inputIndex, program);
}

void Engine::unloadProgram (InputRuntime& in, int program)
{
    std::unique_ptr<ProgramRuntime> rt;
    {
        const ScopedLock sl (lock);
        auto it = in.loaded.find (program);
        if (it == in.loaded.end()) return;
        rt = std::move (it->second);
        in.loaded.erase (it);
        if (in.active == rt.get()) in.active = nullptr;
        in.stopReleasing (rt.get());
    }

    // Find our input index to capture state into the right definition.
    // What changed, within three seconds a plugin: it is going anyway, and the screen must not wait on it.
    for (int i = 0; i < (int) runtimes.size(); ++i)
        if (runtimes[(size_t) i].get() == &in)
            captureProgramState (i, *rt, 3000, true);

    destroyProgramPlugins (*rt);
}

void Engine::destroyProgramPlugins (ProgramRuntime& rt, int patienceMs)
{
    for (auto& s : rt.slots)
    {
        for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) destroyNode (e.get(), patienceMs);
        destroyNode (s.get(), patienceMs);
    }
    for (auto& e : rt.effects) destroyNode (e.get(), patienceMs);
    rt.slots.clear();
    rt.effects.clear();
}

void Engine::destroyNode (PluginNode* node, int patienceMs)
{
    if (node == nullptr) return;
    nodeRegistry.erase (node->id);       // a load still in flight will be discarded on arrival
    node->loading.store (false);
    if (node->plugin == nullptr) return;
    node->plugin->setListener (nullptr);
    node->plugin->shutdown (patienceMs);
    node->plugin.reset();
}

bool Engine::captureProgramState (int inputIndex, ProgramRuntime& rt, int timeoutMs, bool onlyChanged)
{
    auto* defPtr = defFor (inputIndex, rt.program);
    if (defPtr == nullptr) return false;
    auto& def = *defPtr;

    bool changed = false;
    /* A sound saved by another version of its plugin that could not be
       converted here (stateFormat still set) keeps the bytes it came with:
       the plugin is playing its own default, and saving that would lose the
       shared sound for good -- a later StageRig that can convert it would
       find nothing left to convert. Once the player changes the plugin, what
       it plays is theirs, and it is kept the way this version keeps it. */
    auto capture = [&changed, timeoutMs, onlyChanged] (PluginNode& node, MemoryBlock& dest, String* stateFormat)
    {
        const bool unconverted = stateFormat != nullptr && stateFormat->isNotEmpty();
        MemoryBlock mb;
        bool got = false;
        if (captureFetched != nullptr)
        {
            // captureSetup's second pass: the answer is already here. (Asking was what cleared
            // "may have changed", so that is not looked at again.)
            if (auto it = captureFetched->find (&node); it != captureFetched->end()) { mb = std::move (it->second); captureFetched->erase (it); got = true; }
        }
        else if (node.alive() && ((! onlyChanged && ! unconverted) || node.plugin->stateMayHaveChanged()))
        {
            if (captureGather != nullptr) { captureGather->push_back (&node); return; }
            got = node.plugin->getState (mb, timeoutMs);
        }
        if (got && mb.getSize() > 0 && mb != dest)
        {
            dest = std::move (mb);
            if (stateFormat != nullptr) stateFormat->clear();
            changed = true;
        }
    };

    for (size_t s = 0; s < rt.slots.size() && s < def.slots.size(); ++s)
    {
        if (! isPresetForPart (inputIndex, rt.program, (int) s))      // a part's preset is not the sound's
            capture (*rt.slots[s], def.slots[s].state, &def.slots[s].stateFormat);
        auto& fxRt = rt.slots[s]->effects;
        auto& fxDef = def.slots[s].effects;
        for (size_t e = 0; e < fxRt.size() && e < fxDef.size(); ++e)
            capture (*fxRt[e], fxDef[e].state, &fxDef[e].stateFormat);
        auto& mRt = rt.slots[s]->midiEffects;
        auto& mDef = def.slots[s].midiEffects;
        for (size_t e = 0; e < mRt.size() && e < mDef.size(); ++e)
            capture (*mRt[e], mDef[e].state, &mDef[e].stateFormat);     // a send has no plugin: alive() is false and it is skipped
    }
    for (size_t e = 0; e < rt.effects.size() && e < def.effects.size(); ++e)
        capture (*rt.effects[e], def.effects[e].state, &def.effects[e].stateFormat);
    return changed;
}

//==============================================================================
// Slots
//==============================================================================
bool Engine::addSlot (int inputIndex, int program, const PluginDescription& desc, String& error)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;

    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    SlotDef sd;
    sd.plugin = desc;
    def.slots.push_back (sd);
    const int slotIndex = (int) def.slots.size() - 1;

    bool ok = true;
    if (auto* rt = getLoaded (inputIndex, program))
    {
        auto slot = buildSlot (inputIndex, program, slotIndex, sd);
        error.clear();     // loading continues in the background; failures arrive as status messages
        const ScopedLock sl (lock);
        rt->slots.push_back (std::move (slot));
    }
    matchSampledInstrument (inputIndex, program, slotIndex);
    notifyContent (inputIndex, program);
    return ok;
}

void Engine::removeSlot (int inputIndex, int program, int slotIndex)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;

    if (const auto& gone = def.slots[(size_t) slotIndex]; gone.isShared())
        releaseSharedChannel (gone.sharedIndex, gone.outChannel);

    // Fix up mappings that point at this or later slots.
    for (auto it = def.mappings.begin(); it != def.mappings.end();)
    {
        const int owner = ProgramDef::slotOfChain (it->slot);    // its MIDI chain goes with it
        if (owner == slotIndex)          it = def.mappings.erase (it);
        else { if (owner > slotIndex) --it->slot; ++it; }
    }
    for (auto it = def.panel.begin(); it != def.panel.end();)      // its panel goes with it
    {
        if (it->slot == slotIndex)       it = def.panel.erase (it);
        else { if (it->slot > slotIndex) --it->slot; ++it; }
    }
    for (auto& k : def.panel)      // and what the sound's own knobs turned on it
    {
        auto& ts = k.targets;
        ts.erase (std::remove_if (ts.begin(), ts.end(), [slotIndex] (const PanelKnob::Target& t) { return t.instrument() == slotIndex; }), ts.end());
        for (auto& t : ts) if (t.instrument() > slotIndex) t.effect = PanelKnob::Target::instrumentTarget (t.instrument() - 1);
    }
    for (auto it = def.messages.begin(); it != def.messages.end();)  // messages to its device go with it
    {
        if (it->ownDevice() && it->slot == slotIndex) it = def.messages.erase (it);
        else { if (it->slot > slotIndex) --it->slot; ++it; }
    }
    def.slots.erase (def.slots.begin() + slotIndex);

    // So do the parts' switches for its effects and its MIDI effects: gone with it, or down one with a later instrument's.
    fixEffectActions (setup, inputIndex, program, [=] (ActionDef& a)
    {
        if (a.chain < 0) return true;                               // the sound's own chain, a send's
        const int owner = ProgramDef::slotOfChain (a.chain);
        if (owner == slotIndex) return false;
        if (owner > slotIndex) --a.chain;
        return true;
    });
    // Scenes that turn this program's instruments on, off or to a level follow it.
    for (auto& song : setup.songs)
        for (auto& m : song.markers)
        {
            auto& acts = m.actions;
            auto here = [=] (const ActionDef& a) { return (a.kind == ActionDef::Kind::instrument || a.kind == ActionDef::Kind::preset) && a.input == inputIndex && a.program == program; };
            acts.erase (std::remove_if (acts.begin(), acts.end(), [&] (const ActionDef& a) { return here (a) && a.slot == slotIndex; }), acts.end());
            for (auto& a : acts) if (here (a) && a.slot > slotIndex) --a.slot;
        }

    if (auto* rt = getLoaded (inputIndex, program))
    {
        std::unique_ptr<SlotRuntime> removed;
        {
            const ScopedLock sl (lock);
            if (slotIndex < (int) rt->slots.size())
            {
                removed = std::move (rt->slots[(size_t) slotIndex]);
                rt->slots.erase (rt->slots.begin() + slotIndex);
                for (int s = slotIndex; s < (int) rt->slots.size(); ++s)
                {
                    rt->slots[(size_t) s]->slotIndex.store (s);
                    for (auto& e : rt->slots[(size_t) s]->effects) e->slotIndex.store (s);
                    for (auto& e : rt->slots[(size_t) s]->midiEffects) e->slotIndex.store (ProgramDef::midiChainOf (s));
                }
            }
            resolveMappings (*rt, def);
        }
        if (removed != nullptr)
        {
            for (auto* ch : { &removed->midiEffects, &removed->effects }) for (auto& e : *ch) destroyNode (e.get());
            destroyNode (removed.get());
        }
    }
    notifyContent (inputIndex, program);
}

#define PERF_SLOT_SETTER(name, field, expr)                                                    \
    void Engine::name (int inputIndex, int program, int slotIndex, decltype (SlotDef::field) v) \
    {                                                                                          \
        if (! validInput (inputIndex) || ! validProgram (program)) return;                     \
        auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];              \
        if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;                      \
        def.slots[(size_t) slotIndex].field = v;                                               \
        if (auto* rt = getLoaded (inputIndex, program))                                        \
            if (slotIndex < (int) rt->slots.size())                                            \
                rt->slots[(size_t) slotIndex]->expr;                                           \
    }

void Engine::setSlotPanelParams (int inputIndex, int program, int slotIndex, const std::vector<String>& ids)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    def.slots[(size_t) slotIndex].panelParams = ids;
    notifyContent (inputIndex, program);
}

void Engine::setSlotControlMap (int inputIndex, int program, int slotIndex, const String& name)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    def.slots[(size_t) slotIndex].controlMap = name;
    notifyContent (inputIndex, program);
}

PERF_SLOT_SETTER (setSlotEnabledInSound, enabled,  enabled.store (v))

bool Engine::editIsForThePart (int inputIndex, int program) const
{
    /* While a song with parts is in play, switching an instrument or effect on
       the sound that is playing, or setting an instrument's level, is part of
       setting up a part: it changes what plays now, for Capture or + Add part
       to keep, and leaves the sound as saved -- so another song using the same
       sound does not come up the way this song's outro left it. */
    return validInput (inputIndex) && setup.inputs[(size_t) inputIndex].currentProgram == program
        && songHasScenes (currentSongIndex());
}

void Engine::setSlotEnabled (int inputIndex, int program, int slotIndex, bool on)
{
    if (editIsForThePart (inputIndex, program)) setSlotLive (inputIndex, program, slotIndex, on, slotGainDbNow (inputIndex, program, slotIndex));
    else setSlotEnabledInSound (inputIndex, program, slotIndex, on);
}

void Engine::setSlotGainDb (int inputIndex, int program, int slotIndex, float dB)
{
    if (editIsForThePart (inputIndex, program)) setSlotLive (inputIndex, program, slotIndex, slotEnabledNow (inputIndex, program, slotIndex), dB);
    else setSlotGainDbInSound (inputIndex, program, slotIndex, dB);
}

void Engine::setSlotLive (int inputIndex, int program, int slotIndex, bool on, float gainDb, float fadeSeconds)
{
    auto* rt = getLoaded (inputIndex, program);
    if (rt == nullptr || slotIndex < 0 || slotIndex >= (int) rt->slots.size()) return;
    rt->slots[(size_t) slotIndex]->glideSeconds.store (jlimit (0.0f, 60.0f, fadeSeconds));
    rt->slots[(size_t) slotIndex]->enabled.store (on);
    rt->slots[(size_t) slotIndex]->gain.store (Decibels::decibelsToGain (jlimit (-60.0f, 12.0f, gainDb), -60.0f));
    listeners.call ([=] (Listener& l) { l.slotLiveChanged (inputIndex, program, slotIndex); });
}

void Engine::setEffectLive (int inputIndex, int program, int chain, int effect, bool on)
{
    auto* rt = getLoaded (inputIndex, program);
    if (rt == nullptr) return;
    auto* c = runtimeChainFor (*rt, chain);
    if (c == nullptr || effect < 0 || effect >= (int) c->size()) return;
    (*c)[(size_t) effect]->bypassed.store (! on);
    listeners.call ([=] (Listener& l) { l.slotLiveChanged (inputIndex, program, ProgramDef::slotOfChain (chain)); });
}

bool Engine::effectBypassedNow (int inputIndex, int program, int chain, int effect) const
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    auto& def = const_cast<ProgramDef&> (setup.inputs[(size_t) inputIndex].programs[(size_t) program]);
    const auto* dc = defChainFor (def, chain);
    if (dc == nullptr || effect < 0 || effect >= (int) dc->size()) return false;
    if (auto* rt = getLoaded (inputIndex, program))
        if (const auto* c = runtimeChainFor (*rt, chain); c != nullptr && effect < (int) c->size())
            return (*c)[(size_t) effect]->bypassed.load();
    return (*dc)[(size_t) effect].bypassed;
}

bool Engine::slotEnabledNow (int inputIndex, int program, int slotIndex) const
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return false;
    if (auto* rt = getLoaded (inputIndex, program); rt != nullptr && slotIndex < (int) rt->slots.size())
        return rt->slots[(size_t) slotIndex]->enabled.load();
    return def.slots[(size_t) slotIndex].enabled;
}

float Engine::slotGainDbNow (int inputIndex, int program, int slotIndex) const
{
    if (! validInput (inputIndex) || ! validProgram (program)) return 0.0f;
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return 0.0f;
    const float saved = def.slots[(size_t) slotIndex].gainDb;
    if (auto* rt = getLoaded (inputIndex, program); rt != nullptr && slotIndex < (int) rt->slots.size())
    {
        const float now = Decibels::gainToDecibels (rt->slots[(size_t) slotIndex]->gain.load(), -60.0f);
        return std::abs (now - saved) < 0.05f ? saved : now;      // as saved, not as the float round trip has it
    }
    return saved;
}
PERF_SLOT_SETTER (setSlotGainDbInSound, gainDb,     gain.store (Decibels::decibelsToGain (v, -60.0f)))
PERF_SLOT_SETTER (setSlotMatchDb,    matchDb,    match.store (Decibels::decibelsToGain (v)))
PERF_SLOT_SETTER (setSlotTranspose,  transpose,  transpose.store (v))

Engine::SlotRuntime* Engine::matchingNode() const
{
    if (matching.input < 0 || ! validInput (matching.input)) return nullptr;
    auto* rt = getLoaded (matching.input, matching.program);
    return rt != nullptr && matching.slot < (int) rt->slots.size() ? rt->slots[(size_t) matching.slot].get() : nullptr;
}

bool Engine::startLevelMatch (int inputIndex, int program, int slot)
{
    cancelLevelMatch();
    if (! validInput (inputIndex) || ! validProgram (program) || slot < 0) return false;
    matching = {};
    matching.input = inputIndex; matching.program = program; matching.slot = slot;
    auto* node = matchingNode();
    if (node == nullptr || node->isSharedSlot || node->isInputSlot) { matching = {}; return false; }
    node->listenedTenths.store (0);
    node->listening.store (SlotRuntime::asked, std::memory_order_release);
    return true;
}

void Engine::cancelLevelMatch()
{
    if (auto* node = matchingNode()) node->listening.store (SlotRuntime::off);
    matching = {};
}

Engine::LevelMatch Engine::levelMatch()
{
    auto* node = matchingNode();
    if (node == nullptr || node->listening.load() == SlotRuntime::off) { matching = {}; return {}; }   // the sound went, or its instrument
    auto m = matching;
    m.heard = jlimit (0.0f, 1.0f, (float) node->listenedTenths.load() / (float) matchTenths);
    if (node->listening.load (std::memory_order_acquire) == SlotRuntime::finished)
    {
        m.done = true;
        m.matchDb = Loudness::matchDb (node->heard.playing(), Loudness::playingTarget, node->heard.peakDb(), -3.0f);
        node->listening.store (SlotRuntime::off);
        matching = {};
    }
    return m;
}

File Engine::instrumentLevelsFile() const { return settings.getFile().getSiblingFile ("Instrument levels.json"); }

void Engine::matchSampledInstrument (int inputIndex, int program, int slot)
{
    if (! matchSampled || ! validInput (inputIndex) || ! validProgram (program)) return;
    const auto& slots = setup.inputs[(size_t) inputIndex].programs[(size_t) program].slots;
    if (slot < 0 || slot >= (int) slots.size() || slots[(size_t) slot].plugin.pluginFormatName != "SFZ") return;
    const File file (slots[(size_t) slot].plugin.fileOrIdentifier);
    if (! file.existsAsFile()) return;
    const String path = file.getFullPathName(), stamp = String (file.getLastModificationTime().toMilliseconds()) + "/" + String (file.getSize());

    const auto known = JSON::parse (instrumentLevelsFile());
    if (const auto was = known.getProperty (path, var()); was.getProperty ("file", var()).toString() == stamp)
    {
        setSlotMatchDb (inputIndex, program, slot, (float) (double) was.getProperty ("matchDb", 0.0));
        return;
    }
    if (matchPool == nullptr) matchPool = std::make_unique<ThreadPool> (ThreadPoolOptions().withThreadName ("level match").withNumberOfThreads (1).withDesiredThreadPriority (Thread::Priority::low));
    matchPool->addJob ([this, here = std::weak_ptr<bool> (stillHere), file, path, stamp, inputIndex, program, slot]
    {
        const float dB = matchForInstrument (file);
        MessageManager::callAsync ([this, here, path, stamp, inputIndex, program, slot, dB]
        {
            if (const auto h = here.lock(); h == nullptr || ! *h) return;
            auto all = JSON::parse (instrumentLevelsFile());
            if (all.getDynamicObject() == nullptr) all = var (new DynamicObject());
            auto* one = new DynamicObject();
            one->setProperty ("file", stamp);
            one->setProperty ("matchDb", dB);
            all.getDynamicObject()->setProperty (path, var (one));
            instrumentLevelsFile().replaceWithText (JSON::toString (all));
            if (! validInput (inputIndex)) return;
            // Where it was added, or wherever it has moved to since: that one alone, and not if it was matched by hand meanwhile
            const auto& now = setup.inputs[(size_t) inputIndex].programs[(size_t) program].slots;
            auto isIt = [&] (int s) { return s >= 0 && s < (int) now.size() && now[(size_t) s].plugin.fileOrIdentifier == path && now[(size_t) s].matchDb == 0.0f; };
            int at = slot;
            if (! isIt (at)) for (at = (int) now.size(); --at >= 0 && ! isIt (at);) {}
            if (at < 0) return;
            setSlotMatchDb (inputIndex, program, at, dB);
            notifyContent (inputIndex, program);
        });
    });
}
void Engine::setSlotOutChannel (int inputIndex, int program, int slotIndex, int channel)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    auto& sd = def.slots[(size_t) slotIndex];
    // A shared instrument is played on a channel of its own: never "the same channel".
    const int was = sd.outChannel;
    sd.outChannel = sd.isShared() ? jlimit (1, 16, channel) : jlimit (0, 16, channel);
    if (sd.isShared() && sd.outChannel != was) releaseSharedChannel (sd.sharedIndex, was);
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
            rt->slots[(size_t) slotIndex]->outChannel.store (sd.outChannel);
}
PERF_SLOT_SETTER (setSlotListensTo, listensTo, listensTo.store (v & SlotDef::kAllChannels))
PERF_SLOT_SETTER (setSlotHearsPedal, hearsPedal, hearsPedal.store (v))

void Engine::setSlotOutput (int inputIndex, int program, int slotIndex, int output)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    auto& sd = def.slots[(size_t) slotIndex];
    sd.output = output >= 0 && output < (int) setup.outputs.size() ? output : -1;
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
            rt->slots[(size_t) slotIndex]->output.store (sd.output);
}

void Engine::setSlotHears (int inputIndex, int program, int slotIndex, int channel, bool hears)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    auto sd = def.slots[(size_t) slotIndex];
    sd.setHears (channel, hears);
    setSlotListensTo (inputIndex, program, slotIndex, sd.listensTo);
}

bool Engine::addGmSlot (int inputIndex, int program)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    SlotDef sd;
    sd.kind = SlotDef::Kind::gm;
    def.slots.push_back (sd);
    const int slotIndex = (int) def.slots.size() - 1;
    if (auto* rt = getLoaded (inputIndex, program))
    {
        auto slot = buildSlot (inputIndex, program, slotIndex, sd);
        const ScopedLock sl (lock);
        rt->slots.push_back (std::move (slot));
    }
    notifyContent (inputIndex, program);
    return true;
}

bool Engine::addGmSound (int inputIndex, int program, int gmProgram)
{
    if (! addGmSlot (inputIndex, program)) return false;
    const int slot = (int) setup.inputs[(size_t) inputIndex].programs[(size_t) program].slots.size() - 1;
    const bool kit = GmSynth::isKitChoice (gmProgram);
    if (kit) setSlotOutChannel (inputIndex, program, slot, 10);
    for (int c = 1; c <= 16; ++c)
    {
        if (kit != (c == 10)) continue;
        SlotDef::GmChannel gc;
        gc.program = kit ? gmProgram - GmSynth::kitBase : gmProgram;
        setGmChannel (inputIndex, program, slot, c, gc);
    }
    return true;
}

void Engine::setGmSlotSoundfont (int inputIndex, int program, int slotIndex, const File& f)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size() || ! def.slots[(size_t) slotIndex].isGm()) return;
    def.slots[(size_t) slotIndex].gmSoundfont = f == File() ? String() : f.getFullPathName();
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
        {
            auto& s = *rt->slots[(size_t) slotIndex];
            s.gmSoundfont = f;
            queueGmLoad (s);       // the old one plays until the new one is read
        }
    notifyContent (inputIndex, program);
}

void Engine::setGmChannel (int inputIndex, int program, int slotIndex, int channel, const SlotDef::GmChannel& c)
{
    if (! validInput (inputIndex) || ! validProgram (program) || channel < 1 || channel > 16) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size() || ! def.slots[(size_t) slotIndex].isGm()) return;
    auto& gc = def.slots[(size_t) slotIndex].gmChannels[(size_t) channel - 1];
    gc.program = GmSynth::validCode (c.program);
    gc.volume = jlimit (-1, 127, c.volume);
    gc.pan = jlimit (-1, 127, c.pan);
    gc.muted = c.muted;
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
        {
            auto& s = *rt->slots[(size_t) slotIndex];
            s.gmProgram[channel - 1].store (gc.program);
            s.gmVolume[channel - 1].store (gc.volume);
            s.gmPan[channel - 1].store (gc.pan);
            s.gmMuted[channel - 1].store (gc.muted);
            s.gmDirty.store (true);
        }
}

bool Engine::addInputSlot (int inputIndex, int program, int targetInput, int targetProgram)
{
    if (! validInput (inputIndex) || ! validProgram (program) || ! validInput (targetInput) || targetInput == inputIndex) return false;
    if (targetProgram >= 0 && ! validProgram (targetProgram)) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    SlotDef sd;
    sd.kind = SlotDef::Kind::input;
    sd.targetInput = targetInput;
    sd.targetInputName = setup.inputs[(size_t) targetInput].name;
    sd.targetProgram = targetProgram;
    if (targetProgram >= 0) sd.targetProgramName = setup.inputs[(size_t) targetInput].programs[(size_t) targetProgram].name;
    else if (setup.inputs[(size_t) targetInput].isAudio()) sd.targetProgramName = tr ("Harmony and Vocoder");    // what hears notes there
    def.slots.push_back (sd);
    const int slotIndex = (int) def.slots.size() - 1;
    if (auto* rt = getLoaded (inputIndex, program))
    {
        auto slot = buildSlot (inputIndex, program, slotIndex, sd);
        const ScopedLock sl (lock);
        rt->slots.push_back (std::move (slot));
    }
    ensureLentLoaded();
    notifyContent (inputIndex, program);
    return true;
}

std::set<std::pair<int, int>> Engine::lentPrograms() const
{
    std::set<std::pair<int, int>> out;
    for (const auto& in : setup.inputs)
    {
        if (! validProgram (in.currentProgram)) continue;
        for (const auto& sd : in.programs[(size_t) in.currentProgram].slots)
            if (sd.isInput() && sd.targetProgram >= 0 && validInput (sd.targetInput) && validProgram (sd.targetProgram))
                out.insert ({ sd.targetInput, sd.targetProgram });
    }
    return out;
}

void Engine::ensureLentLoaded()
{
    for (const auto& [i, p] : lentPrograms())
        if (getLoaded (i, p) == nullptr)
            ensureProgramLoaded (i, p);
}

//==============================================================================
// Shared instruments
//==============================================================================
String Engine::uniqueSharedName (const String& base, int except) const
{
    auto taken = [&] (const String& n)
    {
        for (int k = 0; k < (int) setup.shared.size(); ++k)
            if (k != except && setup.shared[(size_t) k].name == n) return true;
        return false;
    };
    if (! taken (base)) return base;
    for (int i = 2;; ++i)
        if (const auto n = base + " (" + String (i) + ")"; ! taken (n)) return n;
}

int Engine::addSharedInstrument (int inputIndex, int program, const PluginDescription& desc)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return -1;
    ProgramDef def;
    def.name = uniqueSharedName (desc.name);
    SlotDef sd;
    sd.plugin = desc;
    def.slots.push_back (sd);
    setup.shared.push_back (def);
    const int k = (int) setup.shared.size() - 1;
    auto rt = buildProgram (sharedAddress, k);
    {
        const ScopedLock sl (lock);
        sharedRuntimes.push_back (std::move (rt));
    }
    addSharedSlot (inputIndex, program, k, 1);
    return k;
}

bool Engine::addSharedSlot (int inputIndex, int program, int shared, int channel)
{
    if (! validInput (inputIndex) || ! validProgram (program) || shared < 0 || shared >= (int) setup.shared.size()) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    SlotDef sd;
    sd.kind = SlotDef::Kind::shared;
    sd.sharedIndex = shared;
    sd.sharedName = setup.shared[(size_t) shared].name;
    sd.outChannel = jlimit (1, 16, channel);
    def.slots.push_back (sd);
    const int slotIndex = (int) def.slots.size() - 1;
    if (auto* rt = getLoaded (inputIndex, program))
    {
        auto slot = buildSlot (inputIndex, program, slotIndex, sd);
        const ScopedLock sl (lock);
        rt->slots.push_back (std::move (slot));
    }
    notifyContent (inputIndex, program);
    return true;
}

int Engine::shareSlot (int inputIndex, int program, int slotIndex)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return -1;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size() || ! def.slots[(size_t) slotIndex].isPlugin()) return -1;
    if (auto* node = getNode (inputIndex, program, slotIndex, -1); node != nullptr && node->loading.load()) return -1;

    // What it plays now goes with it, so the shared one sounds as this row did.
    if (auto* rt = getLoaded (inputIndex, program))
        captureProgramState (inputIndex, *rt, 10000);
    auto& sd = def.slots[(size_t) slotIndex];

    ProgramDef own;
    own.name = uniqueSharedName (sd.plugin.name);
    SlotDef moved = sd;
    moved.enabled = true;
    moved.transpose = 0;
    moved.lowKey = 0; moved.highKey = 127;
    moved.lowVelocity = 1; moved.highVelocity = 127;
    moved.velocityCurve = 0.0f;
    moved.velocityPoints.clear();
    moved.outChannel = 0;
    moved.listensTo = SlotDef::kAllChannels;
    moved.midiEffects.clear();          // the notes' chain stays with the row: it shapes what this sound sends
    own.slots.push_back (moved);
    setup.shared.push_back (own);
    const int k = (int) setup.shared.size() - 1;

    /* The row keeps its keys, velocities, transpose and MIDI chain, and
       sends on the channel it did (1 when it kept the incoming one); the
       plugin, its level, pan and effects are the shared instrument's now. */
    sd.kind = SlotDef::Kind::shared;
    sd.sharedIndex = k;
    sd.sharedName = own.name;
    sd.outChannel = sd.outChannel > 0 ? sd.outChannel : 1;
    sd.plugin = {};
    sd.state.reset();
    sd.stateFormat.clear();
    sd.soundName.clear();
    sd.soundFile.clear();
    sd.gainDb = 0.0f;
    sd.matchDb = 0.0f;
    sd.pan = 0.0f;
    sd.effects.clear();
    sd.panelParams.clear();
    sd.controlMap.clear();

    /* The running plugin moves across as it is -- nothing reloads, no note
       drops -- and the row gets a runtime that sends to it. */
    auto shared = std::make_unique<ProgramRuntime>();
    shared->program = k;
    shared->mix.setSize (2, blockSize);
    shared->programMidi.ensureSize (2048);
    shared->sentMidi.ensureSize (16384);
    shared->received.ensureSize (16384);
    std::unique_ptr<SlotRuntime> was;
    if (auto* rt = getLoaded (inputIndex, program); rt != nullptr && slotIndex < (int) rt->slots.size())
    {
        // The row's MIDI chain carries on as it is, running, in the row's new runtime.
        auto rowDef = sd;
        rowDef.midiEffects.clear();
        auto row = buildSlot (inputIndex, program, slotIndex, rowDef);
        const ScopedLock sl (lock);
        was = std::move (rt->slots[(size_t) slotIndex]);
        row->midiEffects = std::move (was->midiEffects);
        was->midiEffects.clear();
        rt->slots[(size_t) slotIndex] = std::move (row);
        resolveMappings (*rt, def);
    }
    if (was != nullptr)
    {
        was->inputIndex.store (sharedAddress);
        was->program.store (k);
        was->slotIndex.store (0);
        was->outChannel.store (0);
        was->listensTo.store (SlotDef::kAllChannels);
        was->transpose.store (0);
        was->lowKey.store (0); was->highKey.store (127);
        was->lowVelocity.store (1); was->highVelocity.store (127);
        was->velocityCurve.store (0.0f);
        was->velocityMapOn.store (false);
        was->enabled.store (true);
        for (auto& e : was->effects) { e->inputIndex.store (sharedAddress); e->program.store (k); e->slotIndex.store (0); }
        shared->slots.push_back (std::move (was));
    }
    else
        shared->slots.push_back (buildSlot (sharedAddress, k, 0, moved));
    {
        const ScopedLock sl (lock);
        sharedRuntimes.push_back (std::move (shared));
    }
    notifyContent (inputIndex, program);
    return k;
}

void Engine::removeSharedInstrument (int k)
{
    if (k < 0 || k >= (int) setup.shared.size() || setup.sharedUses (k) > 0) return;
    std::unique_ptr<ProgramRuntime> gone;
    {
        const ScopedLock sl (lock);
        if (k < (int) sharedRuntimes.size())
        {
            gone = std::move (sharedRuntimes[(size_t) k]);
            sharedRuntimes.erase (sharedRuntimes.begin() + k);
        }
        for (int j = k; j < (int) sharedRuntimes.size(); ++j)
        {
            auto& rt = *sharedRuntimes[(size_t) j];
            rt.program = j;
            for (auto& s : rt.slots)
            {
                s->program.store (j);
                for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) e->program.store (j);
            }
        }
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
            for (int p = 0; p < InputDef::numPrograms; ++p)
            {
                auto& pd = setup.inputs[(size_t) i].programs[(size_t) p];
                for (int s = 0; s < (int) pd.slots.size(); ++s)
                {
                    auto& sd = pd.slots[(size_t) s];
                    if (! sd.isShared() || sd.sharedIndex <= k) continue;
                    --sd.sharedIndex;
                    if (auto* rt = getLoaded (i, p); rt != nullptr && s < (int) rt->slots.size())
                        rt->slots[(size_t) s]->sharedIndex.store (sd.sharedIndex);
                }
            }
    }
    setup.shared.erase (setup.shared.begin() + k);
    if (gone != nullptr) destroyProgramPlugins (*gone);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::setSharedInstrumentName (int k, const String& name)
{
    if (k < 0 || k >= (int) setup.shared.size() || name.trim().isEmpty()) return;
    setup.shared[(size_t) k].name = uniqueSharedName (name.trim(), k);
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        for (int p = 0; p < InputDef::numPrograms; ++p)
            for (auto& sd : setup.inputs[(size_t) i].programs[(size_t) p].slots)
                if (sd.isShared() && sd.sharedIndex == k) sd.sharedName = setup.shared[(size_t) k].name;
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

void Engine::releaseSharedChannel (int k, int channel)
{
    /* A row that played it is going, or moving to another channel: what it
       held there is let go now, as nothing else will. */
    if (channel < 1 || channel > 16) return;
    const ScopedLock sl (lock);
    if (k < 0 || k >= (int) sharedRuntimes.size()) return;
    auto& to = sharedRuntimes[(size_t) k]->sentMidi;
    to.addEvent (MidiMessage::controllerEvent (channel, 64, 0), 0);
    to.addEvent (MidiMessage::allNotesOff (channel), 0);
}

void Engine::followShared (int& inputIndex, int& program, int& slot, int effect) const
{
    if (effect >= 0 || ! validInput (inputIndex) || ! validProgram (program)) return;
    const auto& pd = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slot < 0 || slot >= (int) pd.slots.size() || ! pd.slots[(size_t) slot].isShared()) return;
    const int k = pd.slots[(size_t) slot].sharedIndex;
    if (k < 0 || k >= (int) setup.shared.size()) return;
    inputIndex = sharedAddress;
    program = k;
    slot = 0;
}
PERF_SLOT_SETTER (setSlotVelocityCurve, velocityCurve, velocityCurve.store (jlimit (-1.0f, 1.0f, v)))
PERF_SLOT_SETTER (setSlotVelocityPoints, velocityPoints, setVelocityPoints (v))
PERF_SLOT_SETTER (setSlotPan,        pan,        pan.store (jlimit (-1.0f, 1.0f, v)))
#undef PERF_SLOT_SETTER

void Engine::setSlotVelocityRange (int inputIndex, int program, int slotIndex, int low, int high)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    low = jlimit (1, 127, low); high = jlimit (low, 127, high);
    def.slots[(size_t) slotIndex].lowVelocity = low;
    def.slots[(size_t) slotIndex].highVelocity = high;
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
        {
            rt->slots[(size_t) slotIndex]->lowVelocity.store (low);
            rt->slots[(size_t) slotIndex]->highVelocity.store (high);
        }
}

int Engine::curveVelocity (int velocity, float curve)
{
    // A gamma curve through (0,0) and (127,127): curve +1 -> exponent 1/4 (soft playing
    // comes out loud), -1 -> exponent 4 (it takes a hard hit to get loud).
    const float x = jlimit (0.0f, 1.0f, (float) velocity / 127.0f);
    const float gamma = std::pow (4.0f, -jlimit (-1.0f, 1.0f, curve));
    return jlimit (1, 127, (int) std::lround (127.0f * std::pow (x, gamma)));
}

void Engine::panGains (float pan, float& left, float& right)
{
    pan = jlimit (-1.0f, 1.0f, pan);
    left  = jmin (1.0f, 1.0f - pan);
    right = jmin (1.0f, 1.0f + pan);
}

void Engine::setSlotKeyRange (int inputIndex, int program, int slotIndex, int low, int high)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    low = jlimit (0, 127, low); high = jlimit (low, 127, high);
    def.slots[(size_t) slotIndex].lowKey = low;
    def.slots[(size_t) slotIndex].highKey = high;
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
        {
            rt->slots[(size_t) slotIndex]->lowKey.store (low);
            rt->slots[(size_t) slotIndex]->highKey.store (high);
        }
}

//==============================================================================
// Effects
//==============================================================================
std::vector<std::unique_ptr<Engine::EffectRuntime>>* Engine::runtimeChainFor (ProgramRuntime& rt, int slot) const
{
    if (slot < 0) return &rt.effects;
    const int s = ProgramDef::slotOfChain (slot);
    if (s >= (int) rt.slots.size()) return nullptr;
    return ProgramDef::isMidiChain (slot) ? &rt.slots[(size_t) s]->midiEffects : &rt.slots[(size_t) s]->effects;
}

std::vector<EffectDef>* Engine::defChainFor (ProgramDef& def, int slot) const
{
    if (slot < 0) return &def.effects;
    const int s = ProgramDef::slotOfChain (slot);
    if (s >= (int) def.slots.size()) return nullptr;
    return ProgramDef::isMidiChain (slot) ? &def.slots[(size_t) s].midiEffects : &def.slots[(size_t) s].effects;
}

void Engine::renumberChain (std::vector<std::unique_ptr<EffectRuntime>>& chain)
{
    for (int i = 0; i < (int) chain.size(); ++i)
        chain[(size_t) i]->effectIndex.store (i);
}

bool Engine::addEffect (int inputIndex, int program, int slot, const PluginDescription& desc, String& error)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return false;
    auto& def = *defPtr;
    auto* chainDef = defChainFor (def, slot);
    if (chainDef == nullptr) return false;

    EffectDef ed;
    ed.plugin = desc;
    chainDef->push_back (ed);
    const int effectIndex = (int) chainDef->size() - 1;

    bool ok = true;
    if (auto* rt = getLoaded (inputIndex, program))
        if (auto* chain = runtimeChainFor (*rt, slot))
        {
            auto fx = buildEffect (inputIndex, program, slot, effectIndex, ed);
            error.clear();
            const ScopedLock sl (lock);
            chain->push_back (std::move (fx));
        }
    notifyContent (inputIndex, program);
    return ok;
}

int Engine::addEffects (int inputIndex, int program, int slot, const std::vector<EffectDef>& effects, const std::vector<MappingDef>& mappings,
                        const std::vector<PanelKnob>& panel)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr || ProgramDef::isMidiChain (slot)) return 0;
    auto& def = *defPtr;
    auto* chainDef = defChainFor (def, slot);
    if (chainDef == nullptr) return 0;

    const int base = (int) chainDef->size();
    int added = 0;
    for (const auto& ed : effects)
    {
        if (ed.kind != EffectDef::Kind::plugin) continue;
        chainDef->push_back (ed);
        const int effectIndex = (int) chainDef->size() - 1;
        if (auto* rt = getLoaded (inputIndex, program))
            if (auto* chain = runtimeChainFor (*rt, slot))
            {
                auto fx = buildEffect (inputIndex, program, slot, effectIndex, ed);
                const ScopedLock sl (lock);
                chain->push_back (std::move (fx));
            }
        ++added;
    }
    if (added == (int) effects.size())      // each mapping's place holds only when nothing was skipped
        for (auto m : mappings)
        {
            if (m.effect < 0 || m.effect >= added) continue;
            m.slot = slot;
            m.effect += base;
            def.mappings.push_back (m);
        }
    if (added == (int) effects.size())
        for (auto k : panel)
        {
            k.slot = slot;
            auto& ts = k.targets;
            ts.erase (std::remove_if (ts.begin(), ts.end(), [added] (const PanelKnob::Target& t) { return t.effect < 0 || t.effect >= added; }), ts.end());
            for (auto& t : ts) t.effect += base;
            def.panel.push_back (k);
        }
    if (auto* rt = getLoaded (inputIndex, program)) { const ScopedLock sl (lock); resolveMappings (*rt, def); }
    notifyContent (inputIndex, program);
    return added;
}

bool Engine::captureEffects (int inputIndex, int program, int slot, std::vector<EffectDef>& effects, std::vector<MappingDef>& mappings,
                             std::vector<PanelKnob>* panel)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr || ProgramDef::isMidiChain (slot)) return false;
    if (auto* rt = getLoaded (inputIndex, program))
        captureProgramState (inputIndex, *rt);
    auto* chainDef = defChainFor (*defPtr, slot);
    if (chainDef == nullptr) return false;
    effects = *chainDef;
    mappings.clear();
    for (const auto& m : defPtr->mappings)
        if (m.slot == slot && m.effect >= 0 && m.effect < (int) effects.size()) mappings.push_back (m);
    if (panel != nullptr)
    {
        // The set goes without the sound's instruments: a knob that turned only those stays behind
        *panel = getPanel (inputIndex, program, slot);
        panel->erase (std::remove_if (panel->begin(), panel->end(), [] (const PanelKnob& k)
        {
            return ! k.targets.empty() && std::all_of (k.targets.begin(), k.targets.end(), [] (const PanelKnob::Target& t) { return t.instrument() >= 0; });
        }), panel->end());
    }
    return true;
}

void Engine::removeEffect (int inputIndex, int program, int slot, int effect)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    auto* chainDef = defChainFor (def, slot);
    if (chainDef == nullptr || effect < 0 || effect >= (int) chainDef->size()) return;

    for (auto it = def.mappings.begin(); it != def.mappings.end();)
    {
        if (it->slot == slot && it->effect == effect)       it = def.mappings.erase (it);
        else { if (it->slot == slot && it->effect > effect) --it->effect; ++it; }
    }
    for (auto& k : def.panel)       // a panel knob keeps its name and place, and loses what it turned on this effect
        if (k.slot == slot)
        {
            auto& ts = k.targets;
            ts.erase (std::remove_if (ts.begin(), ts.end(), [effect] (const PanelKnob::Target& t) { return t.effect == effect; }), ts.end());
            for (auto& t : ts) if (t.effect > effect) --t.effect;
        }
    if (ProgramDef::isMidiChain (slot))     // messages to a send block go with it
    {
        const int owner = ProgramDef::slotOfChain (slot);
        auto& ms = def.messages;
        ms.erase (std::remove_if (ms.begin(), ms.end(), [&] (const SoundMessage& m) { return m.slot == owner && m.effect == effect; }), ms.end());
        for (auto& m : ms) if (m.slot == owner && m.effect > effect) --m.effect;
    }
    fixEffectActions (setup, inputIndex, program, [=] (ActionDef& a)
    {
        if (a.chain != slot) return true;
        if (a.effect == effect) return false;
        if (a.effect > effect) --a.effect;
        return true;
    });
    const auto takenOff = (*chainDef)[(size_t) effect].plugin.name;
    chainDef->erase (chainDef->begin() + effect);
    if (isSendAddress (inputIndex))
        if (const int k = sendFromAddress (inputIndex); k >= 0 && k < (int) setup.sends.size()) setup.sends[(size_t) k].dropEffectName (k, takenOff);
    if (chainDef->empty())          // no effects left: its knobs go, but for one that turns an instrument
        def.panel.erase (std::remove_if (def.panel.begin(), def.panel.end(), [slot] (const PanelKnob& k)
        {
            return k.slot == slot && std::none_of (k.targets.begin(), k.targets.end(), [] (const PanelKnob::Target& t) { return t.instrument() >= 0; });
        }), def.panel.end());

    if (auto* rt = getLoaded (inputIndex, program))
    {
        std::unique_ptr<EffectRuntime> removed;
        {
            const ScopedLock sl (lock);
            if (auto* chain = runtimeChainFor (*rt, slot))
                if (effect < (int) chain->size())
                {
                    removed = std::move ((*chain)[(size_t) effect]);
                    chain->erase (chain->begin() + effect);
                    renumberChain (*chain);
                }
            resolveMappings (*rt, def);
        }
        destroyNode (removed.get());
    }
    notifyContent (inputIndex, program);
}

void Engine::moveEffect (int inputIndex, int program, int slot, int from, int to)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    auto* chainDef = defChainFor (def, slot);
    if (chainDef == nullptr) return;
    const int n = (int) chainDef->size();
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;

    auto moveItem = [] (auto& vec, int a, int b)
    {
        auto item = std::move (vec[(size_t) a]);
        vec.erase (vec.begin() + a);
        vec.insert (vec.begin() + b, std::move (item));
    };
    moveItem (*chainDef, from, to);
    fixEffectActions (setup, inputIndex, program, [=] (ActionDef& a)
    {
        if (a.chain != slot) return true;
        if (a.effect == from)                                    a.effect = to;
        else if (from < to && a.effect > from && a.effect <= to) --a.effect;
        else if (to < from && a.effect >= to && a.effect < from) ++a.effect;
        return true;
    });

    for (auto& m : def.mappings)
        if (m.slot == slot && m.effect >= 0)
        {
            if (m.effect == from)                       m.effect = to;
            else if (from < to && m.effect > from && m.effect <= to) --m.effect;
            else if (to < from && m.effect >= to && m.effect < from) ++m.effect;
        }
    for (auto& k : def.panel)
        if (k.slot == slot)
            for (auto& t : k.targets)
            {
                if (t.effect == from)                       t.effect = to;
                else if (from < to && t.effect > from && t.effect <= to) --t.effect;
                else if (to < from && t.effect >= to && t.effect < from) ++t.effect;
            }
    if (ProgramDef::isMidiChain (slot))
        for (auto& m : def.messages)
            if (m.ownDevice() && m.slot == ProgramDef::slotOfChain (slot) && m.effect >= 0)
            {
                if (m.effect == from)                       m.effect = to;
                else if (from < to && m.effect > from && m.effect <= to) --m.effect;
                else if (to < from && m.effect >= to && m.effect < from) ++m.effect;
            }

    if (auto* rt = getLoaded (inputIndex, program))
    {
        const ScopedLock sl (lock);
        if (auto* chain = runtimeChainFor (*rt, slot))
            if (from < (int) chain->size() && to < (int) chain->size())
            {
                moveItem (*chain, from, to);
                renumberChain (*chain);
            }
        resolveMappings (*rt, def);
    }
    notifyContent (inputIndex, program);
}

void Engine::setEffectBypassed (int inputIndex, int program, int slot, int effect, bool b)
{
    if (inputIndex >= 0 && editIsForThePart (inputIndex, program)) { setEffectLive (inputIndex, program, slot, effect, ! b); return; }
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    auto* chainDef = defChainFor (def, slot);
    if (chainDef == nullptr || effect < 0 || effect >= (int) chainDef->size()) return;
    (*chainDef)[(size_t) effect].bypassed = b;

    if (auto* rt = getLoaded (inputIndex, program))
        if (auto* chain = runtimeChainFor (*rt, slot))
            if (effect < (int) chain->size())
                (*chain)[(size_t) effect]->bypassed.store (b);
    for (const auto& k : def.panel)         // a switch of the player's that stands for it goes with it
        if (k.slot == slot && k.isSwitch && std::any_of (k.targets.begin(), k.targets.end(), [effect] (const PanelKnob::Target& t) { return t.isOnOff() && t.effect == effect; }))
        {
            panelKnobsMoved (inputIndex, program);
            break;
        }
}

void Engine::setEffectSidechain (int inputIndex, int program, int slot, int effect, int source)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto* chainDef = defChainFor (*defPtr, slot);
    if (chainDef == nullptr || effect < 0 || effect >= (int) chainDef->size()) return;
    source = jmax ((int) EffectDef::sidechainTrack, source);
    (*chainDef)[(size_t) effect].sidechain = source;
    if (auto* rt = getLoaded (inputIndex, program))
        if (auto* chain = runtimeChainFor (*rt, slot))
            if (effect < (int) chain->size())
                (*chain)[(size_t) effect]->sidechain.store (source);
}

bool Engine::effectHasSidechain (int inputIndex, int program, int slot, int effect) const
{
    if (effect < 0) return false;
    auto* p = getPlugin (inputIndex, program, slot, effect);
    return p != nullptr && p->isAlive() && p->hasSidechain();
}

Engine::PluginNode* Engine::getNode (int inputIndex, int program, int slot, int effect) const
{
    auto* rt = getLoaded (inputIndex, program);
    if (rt == nullptr) return nullptr;
    if (effect < 0)
    {
        if (slot < 0 || slot >= (int) rt->slots.size()) return nullptr;
        return rt->slots[(size_t) slot].get();
    }
    auto* chain = runtimeChainFor (*rt, slot);
    if (chain == nullptr || effect >= (int) chain->size()) return nullptr;
    return (*chain)[(size_t) effect].get();
}

RemotePlugin* Engine::getPlugin (int inputIndex, int program, int slot, int effect) const
{
    auto* node = getNode (inputIndex, program, slot, effect);
    return node != nullptr ? node->plugin.get() : nullptr;
}

String Engine::setPluginSound (int inputIndex, int program, int slot, int effect, const File& nksFile, const String& soundName)
{
    auto* p = getPlugin (inputIndex, program, slot, effect);
    if (p == nullptr || ! p->isAlive()) return tr ("The plugin is not running.");
    MemoryBlock now, state;
    if (! p->getState (now, 10000)) return tr ("The plugin did not answer.");
    if (const auto r = nksStateFor (nksFile, now, state); r.failed()) return r.getErrorMessage();
    if (const auto wrong = setPluginState (inputIndex, program, slot, effect, state, soundName); wrong.isNotEmpty()) return wrong;
    // The file is remembered: its knob pages are this sound's (a Kontakt instrument's own, not another's).
    if (auto* def = defFor (inputIndex, program); def != nullptr && effect < 0 && slot >= 0 && slot < (int) def->slots.size())
        def->slots[(size_t) slot].soundFile = nksFile.getFullPathName();
    return {};
}

String Engine::setPluginState (int inputIndex, int program, int slot, int effect, const MemoryBlock& state, const String& soundName)
{
    auto* p = getPlugin (inputIndex, program, slot, effect);
    if (p == nullptr || ! p->isAlive()) return tr ("The plugin is not running.");
    if (! p->setState (state)) return tr ("The plugin did not take the sound.");
    keepPluginState (inputIndex, program, slot, effect, soundName, state);
    return {};
}

String Engine::setPluginProgram (int inputIndex, int program, int slot, int effect, int index, const String& soundName)
{
    auto* p = getPlugin (inputIndex, program, slot, effect);
    if (p == nullptr || ! p->isAlive()) return tr ("The plugin is not running.");
    if (! p->setProgram (index)) return tr ("The plugin did not change its sound.");
    keepPluginState (inputIndex, program, slot, effect, soundName, {});
    return {};
}

String Engine::setPluginPreset (int inputIndex, int program, int slot, int effect, const ClapPreset& preset, const String& soundName)
{
    auto* p = getPlugin (inputIndex, program, slot, effect);
    if (p == nullptr || ! p->isAlive()) return tr ("The plugin is not running.");
    if (! p->loadPreset (preset))
    {
        const auto why = p->getLastError();
        return why.isNotEmpty() ? why : tr ("The plugin did not change its sound.");
    }
    keepPluginState (inputIndex, program, slot, effect, soundName, {});
    return {};
}

void Engine::keepPluginState (int inputIndex, int program, int slot, int effect, const String& soundName, const MemoryBlock& otherwise)
{
    auto* p = getPlugin (inputIndex, program, slot, effect);
    // Kept as the plugin now has it (its own form of the sound), so a reload is this sound.
    MemoryBlock kept;
    if (p == nullptr || ! p->getState (kept, 10000) || kept.getSize() == 0) kept = otherwise;
    if (kept.isEmpty()) return;
    if (auto* def = defFor (inputIndex, program))
    {
        if (effect < 0)
        {
            if (slot >= 0 && slot < (int) def->slots.size())
            {
                def->slots[(size_t) slot].state = std::move (kept);
                def->slots[(size_t) slot].stateFormat.clear();
                def->slots[(size_t) slot].soundName = soundName;
                def->slots[(size_t) slot].soundFile.clear();        // setPluginSound names it again, for a maker's file
            }
        }
        else if (auto* chain = const_cast<std::vector<EffectDef>*> (def->chainFor (slot)); chain != nullptr && effect < (int) chain->size())
        {
            (*chain)[(size_t) effect].state = std::move (kept);
            (*chain)[(size_t) effect].stateFormat.clear();
            (*chain)[(size_t) effect].soundName = soundName;
        }
    }
}

bool Engine::isPluginAlive (int inputIndex, int program, int slot, int effect) const
{
    followShared (inputIndex, program, slot, effect);
    auto* node = getNode (inputIndex, program, slot, effect);
    if (node != nullptr && effect < 0)
    {
        auto* s = static_cast<SlotRuntime*> (node);
        if (s->isSharedSlot) return false;          // its shared instrument is gone
        if (s->external)    return midiOuts.isOpen (s->outPort.load());
        if (s->isGm)        return s->gm != nullptr;
        if (s->isInputSlot) return validInput (s->targetInput.load());
    }
    if (node != nullptr && effect >= 0)
        if (auto* fx = static_cast<EffectRuntime*> (node); fx->send)
            return midiOuts.isOpen (fx->outPort.load());
    return node != nullptr && node->alive();
}

//==============================================================================
// External instruments
//==============================================================================
bool Engine::addExternalSlot (int inputIndex, int program, const MidiDeviceInfo& port)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    SlotDef sd;
    sd.kind = SlotDef::Kind::external;
    sd.midiOutIdentifier = port.identifier;
    sd.midiOutName = port.name;
    sd.outChannel = 1;                    // a hardware synth listens on one channel; 1 unless told
    def.slots.push_back (sd);
    const int slotIndex = (int) def.slots.size() - 1;
    if (auto* rt = getLoaded (inputIndex, program))
    {
        auto slot = buildSlot (inputIndex, program, slotIndex, sd);
        const ScopedLock sl (lock);
        rt->slots.push_back (std::move (slot));
    }
    notifyContent (inputIndex, program);
    return true;
}

void Engine::setSlotMidiOut (int inputIndex, int program, int slotIndex, const MidiDeviceInfo& port)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size() || ! def.slots[(size_t) slotIndex].isExternal()) return;
    auto& sd = def.slots[(size_t) slotIndex];
    sd.midiOutIdentifier = port.identifier;
    sd.midiOutName = port.name;
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
            rt->slots[(size_t) slotIndex]->outPort.store (midiOuts.portFor (port.identifier, port.name));
    notifyContent (inputIndex, program);
}

void Engine::setSlotPatch (int inputIndex, int program, int slotIndex, int msb, int lsb, int patch)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    auto& sd = def.slots[(size_t) slotIndex];
    sd.bankMsb = jlimit (-1, 127, msb);
    sd.bankLsb = jlimit (-1, 127, lsb);
    sd.patch   = jlimit (-1, 127, patch);
    // Playing now: the instrument changes at once, the way it will when the program is selected.
    if (auto* rt = getLoaded (inputIndex, program); rt != nullptr && runtimes[(size_t) inputIndex]->active == rt)
        sendPatches (*rt, def);
}

void Engine::setSlotReturn (int inputIndex, int program, int slotIndex, int left, int right)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    def.slots[(size_t) slotIndex].returnLeft = jlimit (-1, 63, left);
    def.slots[(size_t) slotIndex].returnRight = jlimit (-1, 63, right);
    if (left >= 0) ensureAudioInputsOpen();
    if (auto* rt = getLoaded (inputIndex, program))
        if (slotIndex < (int) rt->slots.size())
        {
            rt->slots[(size_t) slotIndex]->returnLeft.store (def.slots[(size_t) slotIndex].returnLeft);
            rt->slots[(size_t) slotIndex]->returnRight.store (def.slots[(size_t) slotIndex].returnRight);
        }
}

bool Engine::addMidiSend (int inputIndex, int program, int slotIndex, const MidiDeviceInfo& port)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return false;
    EffectDef ed;
    ed.kind = EffectDef::Kind::midiSend;
    ed.portIdentifier = port.identifier;
    ed.portName = port.name;
    auto& chainDef = def.slots[(size_t) slotIndex].midiEffects;
    chainDef.push_back (ed);
    const int chainAddress = ProgramDef::midiChainOf (slotIndex);
    if (auto* rt = getLoaded (inputIndex, program))
        if (auto* chain = runtimeChainFor (*rt, chainAddress))
        {
            auto fx = buildEffect (inputIndex, program, chainAddress, (int) chainDef.size() - 1, ed);
            const ScopedLock sl (lock);
            chain->push_back (std::move (fx));
        }
    notifyContent (inputIndex, program);
    return true;
}

bool Engine::addBuiltInMidiEffect (int inputIndex, int program, int slotIndex, EffectDef::Kind kind)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return false;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return false;
    EffectDef ed;
    ed.kind = kind;
    if (! ed.isBuiltIn()) return false;
    auto& chainDef = def.slots[(size_t) slotIndex].midiEffects;
    chainDef.push_back (ed);
    const int chainAddress = ProgramDef::midiChainOf (slotIndex);
    if (auto* rt = getLoaded (inputIndex, program))
        if (auto* chain = runtimeChainFor (*rt, chainAddress))
        {
            auto fx = buildEffect (inputIndex, program, chainAddress, (int) chainDef.size() - 1, ed);
            const ScopedLock sl (lock);
            chain->push_back (std::move (fx));
        }
    notifyContent (inputIndex, program);
    return true;
}

void Engine::setBuiltInMidiEffect (int inputIndex, int program, int slotIndex, int effect, const EffectDef& settings)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return;
    auto& chain = def.slots[(size_t) slotIndex].midiEffects;
    if (effect < 0 || effect >= (int) chain.size() || ! chain[(size_t) effect].isBuiltIn()) return;
    auto& ed = chain[(size_t) effect];
    ed.arpRate = settings.arpRate; ed.arpMode = settings.arpMode; ed.arpOctaves = settings.arpOctaves; ed.arpGate = settings.arpGate; ed.arpLatch = settings.arpLatch;
    ed.chordType = settings.chordType; ed.scaleRoot = settings.scaleRoot; ed.scaleMode = settings.scaleMode;
    ed.runNotes = settings.runNotes; ed.runBeats = settings.runBeats; ed.runDegree = settings.runDegree; ed.runDown = settings.runDown; ed.runToKey = settings.runToKey; ed.runHoldLast = settings.runHoldLast;
    ed.followSongKey = settings.followSongKey; ed.bandChords = settings.bandChords;
    ed.humanTimingMs = settings.humanTimingMs; ed.humanVelocity = settings.humanVelocity;
    ed.phraseNotes = settings.phraseNotes; ed.phraseName = settings.phraseName; ed.phraseBeats = settings.phraseBeats;
    ed.phraseRoot = settings.phraseRoot; ed.phraseStop = settings.phraseStop; ed.phraseLoop = settings.phraseLoop;
    ed.voicePick = settings.voicePick; ed.voiceShort = settings.voiceShort; ed.voiceGatherMs = settings.voiceGatherMs;
    ed.voiceLow = settings.voiceLow; ed.voiceHigh = settings.voiceHigh; ed.voiceTrill = settings.voiceTrill; ed.voiceTrillRate = settings.voiceTrillRate; ed.voiceBend = settings.voiceBend;
    ed.ctrlFrom = settings.ctrlFrom; ed.ctrlTo = settings.ctrlTo; ed.ctrlLow = settings.ctrlLow; ed.ctrlHigh = settings.ctrlHigh;
    ed.fallSteps = settings.fallSteps; ed.shakeSemitones = settings.shakeSemitones;
    if (auto* fx = static_cast<EffectRuntime*> (getNode (inputIndex, program, ProgramDef::midiChainOf (slotIndex), effect)))
        if (fx->builtIn != nullptr) fx->builtIn->configure (effectiveEffectDef (ed));
    notifyContent (inputIndex, program);
}

EffectDef* Engine::sendDefFor (int inputIndex, int program, int slotIndex, int effect)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return nullptr;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    if (slotIndex < 0 || slotIndex >= (int) def.slots.size()) return nullptr;
    auto& chain = def.slots[(size_t) slotIndex].midiEffects;
    if (effect < 0 || effect >= (int) chain.size() || ! chain[(size_t) effect].isSend()) return nullptr;
    return &chain[(size_t) effect];
}

Engine::EffectRuntime* Engine::sendRuntimeFor (int inputIndex, int program, int slotIndex, int effect) const
{
    auto* node = getNode (inputIndex, program, ProgramDef::midiChainOf (slotIndex), effect);
    auto* fx = static_cast<EffectRuntime*> (node);
    return fx != nullptr && fx->send ? fx : nullptr;
}

void Engine::setMidiSendPort (int inputIndex, int program, int slotIndex, int effect, const MidiDeviceInfo& port)
{
    auto* ed = sendDefFor (inputIndex, program, slotIndex, effect);
    if (ed == nullptr) return;
    ed->portIdentifier = port.identifier;
    ed->portName = port.name;
    if (auto* fx = sendRuntimeFor (inputIndex, program, slotIndex, effect))
        fx->outPort.store (midiOuts.portFor (port.identifier, port.name));
    notifyContent (inputIndex, program);
}

void Engine::setMidiSendChannel (int inputIndex, int program, int slotIndex, int effect, int channel)
{
    auto* ed = sendDefFor (inputIndex, program, slotIndex, effect);
    if (ed == nullptr) return;
    ed->channel = jlimit (0, 16, channel);
    if (auto* fx = sendRuntimeFor (inputIndex, program, slotIndex, effect))
        fx->sendChannel.store (ed->channel);
    notifyContent (inputIndex, program);
}

void Engine::setMidiSendPatch (int inputIndex, int program, int slotIndex, int effect, int msb, int lsb, int patch)
{
    auto* ed = sendDefFor (inputIndex, program, slotIndex, effect);
    if (ed == nullptr) return;
    ed->bankMsb = jlimit (-1, 127, msb);
    ed->bankLsb = jlimit (-1, 127, lsb);
    ed->patch   = jlimit (-1, 127, patch);
    if (auto* rt = getLoaded (inputIndex, program); rt != nullptr && runtimes[(size_t) inputIndex]->active == rt)
        sendPatches (*rt, setup.inputs[(size_t) inputIndex].programs[(size_t) program]);
    notifyContent (inputIndex, program);
}

void Engine::sendPatches (ProgramRuntime& rt, const ProgramDef& def)
{
    auto recall = [this] (int port, int ch, int msb, int lsb, int patch)
    {
        if (msb >= 0)   midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 0, msb));
        if (lsb >= 0)   midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 32, lsb));
        if (patch >= 0) midiOuts.sendNow (port, MidiMessage::programChange (ch, patch));
    };
    for (size_t s = 0; s < rt.slots.size() && s < def.slots.size(); ++s)
    {
        const auto& sd = def.slots[s];
        // A send's patch, on the channel it sends on: its own, else the slot's.
        for (size_t e = 0; e < rt.slots[s]->midiEffects.size() && e < sd.midiEffects.size(); ++e)
            if (const auto& md = sd.midiEffects[e]; md.isSend() && rt.slots[s]->midiEffects[e]->send && ! md.bypassed)
                recall (rt.slots[s]->midiEffects[e]->outPort.load(), md.channel > 0 ? md.channel : (sd.outChannel > 0 ? sd.outChannel : 1),
                        md.bankMsb, md.bankLsb, md.patch);
        if (! sd.isExternal() || ! rt.slots[s]->external) continue;
        const int port = rt.slots[s]->outPort.load();
        const int ch = sd.outChannel > 0 ? sd.outChannel : 1;
        if (sd.bankMsb >= 0) midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 0, sd.bankMsb));
        if (sd.bankLsb >= 0) midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 32, sd.bankLsb));
        if (sd.patch >= 0)   midiOuts.sendNow (port, MidiMessage::programChange (ch, sd.patch));
    }
}

//==============================================================================
std::vector<Engine::OwnDevice> Engine::ownMidiDevices (int inputIndex, int program) const
{
    std::vector<OwnDevice> out;
    if (! validInput (inputIndex) || ! validProgram (program)) return out;
    const auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    for (int s = 0; s < (int) def.slots.size(); ++s)
    {
        const auto& sd = def.slots[(size_t) s];
        const int ch = sd.outChannel > 0 ? sd.outChannel : 1;
        if (sd.isExternal())
            out.push_back ({ s, -1, tr ("{device} (instrument {n})", { { "device", sd.midiOutName }, { "n", String (s + 1) } }), ch });
        for (int e = 0; e < (int) sd.midiEffects.size(); ++e)
            if (const auto& md = sd.midiEffects[(size_t) e]; md.isSend())
                out.push_back ({ s, e, tr ("{device} (instrument {n}, also plays)", { { "device", md.portName }, { "n", String (s + 1) } }), md.channel > 0 ? md.channel : ch });
    }
    return out;
}

std::vector<SoundMessage> Engine::soundMessages (int inputIndex, int program) const
{
    if (! validInput (inputIndex) || ! validProgram (program)) return {};
    return setup.inputs[(size_t) inputIndex].programs[(size_t) program].messages;
}

void Engine::setSoundMessages (int inputIndex, int program, const std::vector<SoundMessage>& list)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    auto& def = setup.inputs[(size_t) inputIndex].programs[(size_t) program];
    def.messages = list;
    notifyContent (inputIndex, program);
}

std::pair<int, int> Engine::portAndChannelOf (ProgramRuntime*, const ProgramDef& def, const SoundMessage& m)
{
    if (! m.ownDevice()) return { midiOuts.portFor (m.portIdentifier, m.portName), jlimit (1, 16, m.channel) };
    if (m.slot >= (int) def.slots.size()) return { -1, 1 };
    const auto& sd = def.slots[(size_t) m.slot];
    const int ch = sd.outChannel > 0 ? sd.outChannel : 1;
    if (m.effect < 0)
        return sd.isExternal() ? std::pair<int, int> { midiOuts.portFor (sd.midiOutIdentifier, sd.midiOutName), ch } : std::pair<int, int> { -1, 1 };
    if (m.effect >= (int) sd.midiEffects.size()) return { -1, 1 };
    const auto& md = sd.midiEffects[(size_t) m.effect];
    if (! md.isSend() || md.bypassed) return { -1, 1 };     // a send switched off sends nothing
    return { midiOuts.portFor (md.portIdentifier, md.portName), md.channel > 0 ? md.channel : ch };
}

void Engine::sendSoundMessage (ProgramRuntime* rt, const ProgramDef& def, const SoundMessage& m)
{
    const auto [port, ch] = portAndChannelOf (rt, def, m);
    if (port < 0) return;
    switch (m.type)
    {
        case SoundMessage::Type::patch:
            if (m.bankMsb >= 0) midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 0, m.bankMsb));
            if (m.bankLsb >= 0) midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, 32, m.bankLsb));
            if (m.data1 >= 0)   midiOuts.sendNow (port, MidiMessage::programChange (ch, m.data1));
            break;
        case SoundMessage::Type::controller:
            midiOuts.sendNow (port, MidiMessage::controllerEvent (ch, m.data1, m.data2));
            break;
        case SoundMessage::Type::note:
        {
            midiOuts.sendNow (port, MidiMessage::noteOn (ch, m.data1, (uint8) jmax (1, m.data2)));
            // A press, let go a moment later, so a pedal board or a desk sees a key and not a stuck one.
            const ScopedLock sl (lock);     // the queue's one writer is the audio thread, under the lock
            midiOuts.push (port, MidiMessage::noteOff (ch, m.data1), Time::getMillisecondCounterHiRes() + 100.0);
            break;
        }
    }
}

void Engine::sendSoundMessages (ProgramRuntime& rt, const ProgramDef& def, bool whenLeft)
{
    for (const auto& m : def.messages)
        if (m.whenLeft == whenLeft) sendSoundMessage (&rt, def, m);
}

void Engine::sendSoundMessageNow (int inputIndex, int program, const SoundMessage& m)
{
    if (! validInput (inputIndex) || ! validProgram (program)) return;
    sendSoundMessage (getLoaded (inputIndex, program), setup.inputs[(size_t) inputIndex].programs[(size_t) program], m);
}

String Engine::describeSoundMessage (int inputIndex, int program, const SoundMessage& m) const
{
    const String what = describeMidiWhat (m.type, m.data1, m.data2, m.bankMsb, m.bankLsb);
    if (! m.ownDevice())
        return tr ("Send {message} on channel {channel} to {device}", { { "message", what }, { "channel", String (m.channel) }, { "device", m.portName.isNotEmpty() ? m.portName : tr ("(no device)") } });
    for (const auto& d : ownMidiDevices (inputIndex, program))
        if (d.slot == m.slot && d.effect == m.effect) return tr ("Send {message} to {device}", { { "message", what }, { "device", d.name } });
    return tr ("Send {message} to (an instrument no longer here)", { { "message", what } });
}

bool Engine::isPluginLoading (int inputIndex, int program, int slot, int effect) const
{
    followShared (inputIndex, program, slot, effect);
    auto* node = getNode (inputIndex, program, slot, effect);
    return node != nullptr && node->loading.load();
}

String Engine::getPluginLoadError (int inputIndex, int program, int slot, int effect) const
{
    followShared (inputIndex, program, slot, effect);
    auto* node = getNode (inputIndex, program, slot, effect);
    if (node == nullptr || node->loading.load()) return {};
    if (effect < 0)
    {
        auto* s = static_cast<SlotRuntime*> (node);
        if (s->isSharedSlot) return tr ("That shared instrument is gone: remove this and add another");
        if (s->external)
            return midiOuts.isOpen (s->outPort.load()) ? String() : tr ("MIDI port not connected: {port}", { { "port", midiOuts.getName (s->outPort.load()) } });
        if (s->isInputSlot)
            return validInput (s->targetInput.load()) ? String() : tr ("That input is gone: remove this and add another");
    }
    else if (auto* fx = static_cast<EffectRuntime*> (node); fx->send)
        return midiOuts.isOpen (fx->outPort.load()) ? String() : tr ("MIDI port not connected: {port}", { { "port", midiOuts.getName (fx->outPort.load()) } });
    if (node->plugin != nullptr && ! node->plugin->isAlive())
        return tr ("Plugin stopped: {why}", { { "why", node->plugin->getLastError() } });
    return node->loadError;
}

String Engine::replaceSlotPlugin (int inputIndex, int program, int slot, const PluginDescription& desc)
{
    auto* def = defFor (inputIndex, program);
    if (def == nullptr || slot < 0 || slot >= (int) def->slots.size() || ! def->slots[(size_t) slot].isPlugin()) return tr ("That instrument is not there.");
    if (auto* node = getNode (inputIndex, program, slot, -1); node != nullptr && node->loading.load()) return tr ("It is still loading: try again in a moment.");
    auto& sd = def->slots[(size_t) slot];
    sd.plugin = desc;
    sd.state.reset();          // the old one's settings mean nothing to the new
    sd.soundName.clear();
    reloadPlugin (inputIndex, program, slot);
    if (validInput (inputIndex))
    {
        setSlotMatchDb (inputIndex, program, slot, 0.0f);      // the old one's, too
        matchSampledInstrument (inputIndex, program, slot);
    }
    notifyContent (inputIndex, program);
    return {};
}

void Engine::reloadPlugin (int inputIndex, int program, int slot, int effect)
{
    followShared (inputIndex, program, slot, effect);
    auto* node = getNode (inputIndex, program, slot, effect);
    if (node != nullptr && effect < 0 && static_cast<SlotRuntime*> (node)->isGm)
    {
        if (! node->loading.load()) queueGmLoad (*static_cast<SlotRuntime*> (node));
        return;
    }
    if (node != nullptr && ((effect < 0 && (static_cast<SlotRuntime*> (node)->external || static_cast<SlotRuntime*> (node)->isInputSlot || static_cast<SlotRuntime*> (node)->isSharedSlot))
                            || (effect >= 0 && static_cast<EffectRuntime*> (node)->send)))
    {
        // An external instrument: "reload" is looking for its port again.
        midiOuts.refresh();
        notifyContent (inputIndex, program);
        return;
    }
    auto* defPtr = defFor (inputIndex, program);
    if (node == nullptr || defPtr == nullptr) return;
    auto& def = *defPtr;

    const PluginDescription* desc = nullptr;
    const MemoryBlock* state = nullptr;
    if (effect < 0)
    {
        if (slot < 0 || slot >= (int) def.slots.size()) return;
        desc = &def.slots[(size_t) slot].plugin;
        state = &def.slots[(size_t) slot].state;
    }
    else if (auto* chain = defChainFor (def, slot))
    {
        if (effect >= (int) chain->size()) return;
        desc = &(*chain)[(size_t) effect].plugin;
        state = &(*chain)[(size_t) effect].state;
    }
    if (desc == nullptr) return;

    if (node->loading.load()) return;

    // Detach the old process from the audio thread, then start a fresh one in the background.
    std::unique_ptr<RemotePlugin> old;
    {
        const ScopedLock sl (lock);
        old = std::move (node->plugin);
        if (auto* rt = getLoaded (inputIndex, program))
            resolveMappings (*rt, def);
    }
    if (old != nullptr) { old->setListener (nullptr); old->shutdown(); }

    nodeRegistry[node->id] = node;
    queueLoad (*node, *desc, *state);
    notifyContent (inputIndex, program);
}

//==============================================================================
// Mappings
//==============================================================================
void Engine::resolveMappings (ProgramRuntime& rt, const ProgramDef& def)
{
    std::vector<MappingRuntime> resolved;
    for (auto& m : def.mappings)
    {
        MappingRuntime mr;
        mr.def = m;

        PluginNode* node = nullptr;
        if (m.effect < 0)
        {
            if (m.slot >= 0 && m.slot < (int) rt.slots.size())
                node = rt.slots[(size_t) m.slot].get();
        }
        else if (auto* chain = runtimeChainFor (rt, m.slot))
        {
            if (m.effect < (int) chain->size())
                node = (*chain)[(size_t) m.effect].get();
        }

        if (m.paramId.startsWith ("#") && MappingDef::sendOf (m.slot) >= 0)
        {
            // The sound's send: on, off or its level, as an instrument's.
            mr.builtIn = m.paramId == "#on" ? MappingRuntime::onOff : m.paramId == "#toggle" ? MappingRuntime::toggle
                       : m.paramId == "#level" ? MappingRuntime::level : MappingRuntime::none;
            mr.sendIndex = MappingDef::sendOf (m.slot) < Setup::maxSends ? MappingDef::sendOf (m.slot) : -1;
            if (mr.sendIndex < 0) mr.builtIn = MappingRuntime::none;
        }
        else if (m.paramId.startsWith ("#"))
        {
            mr.builtIn = m.paramId == "#on" ? MappingRuntime::onOff : m.paramId == "#toggle" ? MappingRuntime::toggle
                       : m.paramId == "#level" ? MappingRuntime::level : MappingRuntime::none;
            if (m.effect < 0 && m.slot >= 0 && m.slot < (int) rt.slots.size()) mr.slotNode = rt.slots[(size_t) m.slot].get();
            else if (auto* chain = runtimeChainFor (rt, m.slot); chain != nullptr && m.effect >= 0 && m.effect < (int) chain->size())
                mr.effectNode = (*chain)[(size_t) m.effect].get();
            if (mr.builtIn == MappingRuntime::level && mr.slotNode == nullptr) mr.builtIn = MappingRuntime::none;   // a level is an instrument's
        }
        else if (node != nullptr && node->plugin != nullptr)
        {
            mr.plugin = node->plugin.get();
            mr.paramIndex = node->plugin->findParameterIndex (m.paramId);
            mr.resolveSteps();
        }
        resolved.push_back (mr);
    }
    /* A panel knob with a controller of its own: that controller turns each
       thing the knob turns, over the same range, on the audio thread as any
       mapping does. They come after the sound's own mappings, whose places in
       the list are the definition's. */
    std::map<int, int> knobsSeen;       // per chain: a knob's place among its chain's
    for (const auto& k : def.panel)
    {
        const int place = knobsSeen[k.slot]++;
        if (k.cc <= 0 || ProgramDef::isMidiChain (k.slot)) continue;
        auto* chain = runtimeChainFor (rt, k.slot);
        if (chain == nullptr) continue;
        if (k.isSwitch && k.latch)
        {
            // Switched on the message thread, where it stands and everything it turns are known
            if (k.targets.empty()) continue;
            MappingRuntime mr;
            mr.builtIn = MappingRuntime::panelPress;
            mr.panelKnob = place;
            mr.def.source = MappingDef::Source::CC;
            mr.def.number = k.cc;
            mr.def.slot = k.slot;
            resolved.push_back (mr);
            continue;
        }
        bool first = true;
        for (const auto& t : k.targets)
        {
            const int inst = t.instrument();
            if (inst >= 0 ? inst >= (int) rt.slots.size() || t.isOnOff() : t.effect < 0 || t.effect >= (int) chain->size()) continue;
            auto* node = inst >= 0 ? nullptr : (*chain)[(size_t) t.effect].get();
            auto* plugin = inst >= 0 ? (rt.slots[(size_t) inst] != nullptr ? rt.slots[(size_t) inst]->plugin.get() : nullptr) : node->plugin.get();
            MappingRuntime mr;
            if (first) { mr.panelKnob = place; first = false; }
            mr.def.source = MappingDef::Source::CC;
            mr.def.number = k.cc;
            mr.def.slot = k.slot;
            mr.def.effect = t.effect;
            mr.def.paramId = t.paramId;
            mr.def.paramName = t.paramName;
            mr.def.minValue = t.minValue;
            mr.def.maxValue = t.maxValue;
            if (t.isOnOff())
            {
                mr.builtIn = MappingRuntime::onOff;
                mr.effectNode = node;
            }
            else if (plugin != nullptr)
            {
                mr.plugin = plugin;
                mr.paramIndex = panelParamIndex (*plugin, t);
                mr.resolveSteps();
            }
            resolved.push_back (mr);
        }
    }
    rt.mappings = std::move (resolved);
}

void Engine::refreshRigPanelCCs()
{
    std::array<bool, 128> used {};
    auto look = [&used] (const ProgramDef& chain)
    {
        for (const auto& k : chain.panel)
            if (k.cc > 0 && k.cc < 128) used[(size_t) k.cc] = true;
    };
    for (const auto& o : setup.outputs) look (o.chain);
    for (const auto& sd : setup.sends)  look (sd.chain);
    for (size_t c = 0; c < used.size(); ++c) rigPanelCC[c].store (used[c]);
}

int Engine::panelTargetParam (int inputIndex, int program, int slot, const PanelKnob::Target& t) const
{
    if (auto* plugin = panelTargetPlugin (inputIndex, program, slot, t)) return panelParamIndex (*plugin, t);
    return -1;
}

RemotePlugin* Engine::panelTargetPlugin (int inputIndex, int program, int slot, const PanelKnob::Target& t) const
{
    if (const int inst = t.instrument(); inst >= 0) return getPlugin (inputIndex, program, inst);
    return t.effect >= 0 ? getPlugin (inputIndex, program, slot, t.effect) : nullptr;
}

void Engine::setPanel (int inputIndex, int program, int slot, const std::vector<PanelKnob>& knobs)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr || ProgramDef::isMidiChain (slot)) return;
    auto& def = *defPtr;
    const auto* chain = def.chainFor (slot);
    if (chain == nullptr) return;
    auto& all = def.panel;
    // In the place the chain's knobs had among the others, so nothing else's order changes
    auto at = std::find_if (all.begin(), all.end(), [slot] (const PanelKnob& k) { return k.slot == slot; });
    const auto where = at - all.begin();
    all.erase (std::remove_if (all.begin(), all.end(), [slot] (const PanelKnob& k) { return k.slot == slot; }), all.end());
    auto put = all.begin() + jmin ((ptrdiff_t) where, (ptrdiff_t) all.size());
    for (auto k : knobs)
    {
        k.slot = slot;
        k.value = jlimit (0.0f, 1.0f, k.value);
        auto& ts = k.targets;
        ts.erase (std::remove_if (ts.begin(), ts.end(), [&] (const PanelKnob::Target& t)
        {
            // An instrument: any of the sound's on its own panel, its own on one instrument's
            if (const int inst = t.instrument(); inst >= 0) return inst >= (int) def.slots.size() || (slot >= 0 && inst != slot) || t.isOnOff();
            return t.effect < 0 || t.effect >= (int) chain->size();
        }), ts.end());
        put = all.insert (put, k) + 1;
    }
    if (auto* rt = getLoaded (inputIndex, program)) { const ScopedLock sl (lock); resolveMappings (*rt, def); }
    notifyContent (inputIndex, program);
}

bool Engine::rigControllerInUse (int cc, int exceptAddress) const
{
    for (int o = 0; o < (int) setup.outputs.size(); ++o)
    {
        if (setup.outputs[(size_t) o].volumeCC == cc) return true;
        if (outputAddress (o) != exceptAddress)
            if (const auto* def = programAt (outputAddress (o), 0))
                for (const auto& k : def->panel) if (k.cc == cc) return true;
    }
    for (int k2 = 0; k2 < (int) setup.sends.size(); ++k2)
        if (sendAddress (k2) != exceptAddress)
            if (const auto* def = programAt (sendAddress (k2), 0))
                for (const auto& k : def->panel) if (k.cc == cc) return true;
    return false;
}

String Engine::givePanelController (int inputIndex, int program, int slot, int knob, int cc, bool together)
{
    auto knobs = getPanel (inputIndex, program, slot);
    if (! isPositiveAndBelow (knob, (int) knobs.size()) || cc < 0 || cc > 127) return tr ("That knob is not there any more.");
    auto& k = knobs[(size_t) knob];
    if (cc > 0 && ! together)
    {
        // On an output or a send it works from every keyboard: one already turning another of those, or an output's volume, is not taken from it
        if ((isOutputAddress (inputIndex) || isSendAddress (inputIndex)) && cc != k.cc && rigControllerInUse (cc, inputIndex))
            return tr ("CC {cc} already turns a knob on another output or shared effect, or an output's volume.", { { "cc", String (cc) } });
        for (int i = 0; i < (int) knobs.size(); ++i)
            if (i != knob && knobs[(size_t) i].cc == cc) return tr ("CC {cc} already turns {knob} here.", { { "cc", String (cc) }, { "knob", knobs[(size_t) i].name } });
    }
    // The sustain pedal and its kind come up again by themselves: a switch on one is switched by each press, unless told otherwise
    if (k.isSwitch && k.cc == 0 && cc >= 64 && cc <= 69) k.latch = true;
    k.cc = cc;
    setPanel (inputIndex, program, slot, knobs);
    return {};
}

std::vector<PanelKnob> Engine::getPanel (int inputIndex, int program, int slot) const
{
    std::vector<PanelKnob> out;
    if (const auto* def = defFor (inputIndex, program))
        for (const auto& k : def->panel)
            if (k.slot == slot) { out.push_back (k); out.back().value = panelValueNow (inputIndex, program, k); }
    return out;
}

bool Engine::panelOnTablet (int inputIndex, int program) const
{
    if (isOutputAddress (inputIndex)) return false;
    const auto* def = defFor (inputIndex, program);
    return def != nullptr && def->panelShownOnTablet (! isSendAddress (inputIndex));
}

void Engine::setPanelOnTablet (int inputIndex, int program, bool shown)
{
    if (isOutputAddress (inputIndex)) return;
    if (auto* def = defFor (inputIndex, program)) def->panelOnTablet = shown ? 1 : 0;
}

float Engine::panelValueNow (int inputIndex, int program, const PanelKnob& k) const
{
    if (! k.isSwitch) return k.value;
    const auto* def = defFor (inputIndex, program);
    const auto* chain = def != nullptr ? def->chainFor (k.slot) : nullptr;
    if (chain == nullptr) return k.value;
    for (const auto& t : k.targets)
        if (t.isOnOff() && t.effect >= 0 && t.effect < (int) chain->size())
        {
            const bool on = ! (validInput (inputIndex) ? effectBypassedNow (inputIndex, program, k.slot, t.effect) : (*chain)[(size_t) t.effect].bypassed);
            return on == (t.at (1.0f) >= 0.5f) ? 1.0f : 0.0f;
        }
    return k.value;
}

String Engine::panelTextNow (int inputIndex, int program, const PanelKnob& k) const
{
    if (k.isSwitch) return panelValueNow (inputIndex, program, k) >= 0.5f ? tr ("On") : tr ("Off");
    if (k.targets.size() != 1 || k.targets[0].isOnOff()) return {};
    const auto& t = k.targets[0];
    if (auto* plugin = panelTargetPlugin (inputIndex, program, k.slot, t))
        if (const int index = panelParamIndex (*plugin, t); index >= 0) return plugin->stepText (index, t.at (k.value));
    return {};
}

void Engine::panelKnobsMoved (int address, int program)
{
    // Gathered for a moment: a knob turned steadily redraws the screen's a few times a second, not on every step.
    panelMovedAt.insert ({ address, program });
    if (panelNotifyQueued) return;
    panelNotifyQueued = true;
    Timer::callAfterDelay (60, [this, here = stillHere]
    {
        if (! *here) return;
        panelNotifyQueued = false;
        const auto at = std::move (panelMovedAt);
        panelMovedAt.clear();
        for (const auto& [a, p] : at) notifyContent (a, p);
    });
}

void Engine::setPanelKnob (int inputIndex, int program, int slot, int knob, float value)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    PanelKnob* k = nullptr;
    int n = 0;
    for (auto& candidate : defPtr->panel)
        if (candidate.slot == slot && n++ == knob) { k = &candidate; break; }
    if (k == nullptr) return;
    k->value = jlimit (0.0f, 1.0f, value);
    if (k->isSwitch) k->value = k->value >= 0.5f ? 1.0f : 0.0f;
    const auto targets = k->targets;        // a copy: switching an effect on or off tells the listeners, who may change the panel
    const float v = k->value;
    for (const auto& t : targets)
    {
        if (t.isOnOff())
        {
            const bool off = t.at (v) < 0.5f;
            /* As it is now, not as the sound has it written: a song's part may
               have the effect on or off for itself, and the switch works on that. */
            if (const auto* chain = defPtr->chainFor (slot); chain != nullptr && t.effect >= 0 && t.effect < (int) chain->size())
            {
                const bool offNow = validInput (inputIndex) ? effectBypassedNow (inputIndex, program, slot, t.effect) : (*chain)[(size_t) t.effect].bypassed;
                if (offNow != off) setEffectBypassed (inputIndex, program, slot, t.effect, off);
            }
            continue;
        }
        if (auto* plugin = panelTargetPlugin (inputIndex, program, slot, t))
        {
            const int index = panelParamIndex (*plugin, t);
            if (index >= 0) plugin->setParameterValue (index, jlimit (0.0f, 1.0f, t.at (v)), 100);
        }
    }
}

void Engine::addMapping (int inputIndex, int program, const MappingDef& m)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    def.mappings.push_back (m);
    if (auto* rt = getLoaded (inputIndex, program)) { const ScopedLock sl (lock); resolveMappings (*rt, def); }
    notifyContent (inputIndex, program);
}

void Engine::updateMapping (int inputIndex, int program, int mappingIndex, const MappingDef& m)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    if (mappingIndex < 0 || mappingIndex >= (int) def.mappings.size()) return;
    def.mappings[(size_t) mappingIndex] = m;
    if (auto* rt = getLoaded (inputIndex, program)) { const ScopedLock sl (lock); resolveMappings (*rt, def); }
    notifyContent (inputIndex, program);
}

void Engine::removeMapping (int inputIndex, int program, int mappingIndex)
{
    auto* defPtr = defFor (inputIndex, program);
    if (defPtr == nullptr) return;
    auto& def = *defPtr;
    if (mappingIndex < 0 || mappingIndex >= (int) def.mappings.size()) return;
    def.mappings.erase (def.mappings.begin() + mappingIndex);
    if (auto* rt = getLoaded (inputIndex, program)) { const ScopedLock sl (lock); resolveMappings (*rt, def); }
    notifyContent (inputIndex, program);
}

void Engine::setLearnArmed (bool b) { learnArmed.store (b); }

void Engine::catchControls (Catching c)
{
    const ScopedLock sl (lock);
    for (auto& rt : runtimes) rt->lastCaught = -1;
    catching.store ((int) c);
}

bool Engine::catchControl (InputRuntime& in, int i, const MidiMessage& m, Catching c)
{
    using Kind = MarkerDef::Trigger::Kind;
    const int want = in.channel.load();
    const bool onChannel = want == 0 || m.getChannel() == want;
    // Once each, not at every step of a knob being turned
    auto tell = [&] (Kind kind, int number)
    {
        const int key = ((int) kind << 8) | number;
        if (std::exchange (in.lastCaught, key) != key) postEvent ({ Event::controlHeard, i, (int) kind, number, onChannel ? 1 : 0, 0 });
    };
    if (m.isController())
    {
        const int n = m.getControllerNumber(), value = m.getControllerValue();
        // Bank select, data entry and its addresses, and the channel's modes: sent along with other things, never a control
        if (n == 0 || n == 32 || n == 6 || n == 38 || (n >= 96 && n <= 101) || n >= 120) return false;
        if (n >= 64 && n <= 69 && value < 64) return false;                 // a pedal let go: what it holds is let go
        if (c == Catching::controls || value >= 64) tell (Kind::controller, n);
        return true;
    }
    if (m.isPitchWheel())
    {
        if (onChannel && std::abs (m.getPitchWheelValue() - 8192) > 2000) tell (Kind::none, 0);
        return false;                                                       // it comes back to the middle by itself
    }
    if (c != Catching::presses) return false;
    if (m.isNoteOn() && onChannel) { tell (Kind::key, m.getNoteNumber()); return true; }
    if (m.isProgramChange() && acceptsProgramChangeOn (in, m.getChannel())) { tell (Kind::program, m.getProgramChangeNumber()); return true; }
    return false;
}

void Engine::noteParameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex)
{
    // Can arrive on any thread; dedupe and hand off to the message thread.
    postEvent ({ Event::touched, inputIndex, program, slot, effect, paramIndex });
}

void Engine::noteEditorClosed (int inputIndex, int program)
{
    // Reader thread; the capture is an IPC round trip that belongs on the message thread.
    postEvent ({ Event::editorClosed, inputIndex, program, 0, 0, 0 });
}

void Engine::notePluginDied (int inputIndex, int program, int slot, int effect)
{
    pluginDeaths.fetch_add (1, std::memory_order_relaxed);
    postEvent ({ Event::pluginDied, inputIndex, program, slot, effect, 0 });
}

void Engine::panic() { panicRequested.store (true); }

//==============================================================================
// Events (MIDI/audio thread -> message thread)
//==============================================================================
void Engine::postEvent (const Event& e)
{
    {
        const ScopedLock sl (eventLock);
        if (e.type == Event::touched)
        {
            // Coalesce bursts of the same parameter moving.
            for (auto& p : pendingEvents)
                if (p.type == Event::touched && p.input == e.input && p.a == e.a && p.b == e.b && p.c == e.c && p.d == e.d)
                    return;
        }
        pendingEvents.push_back (e);
    }
    triggerAsyncUpdate();
}

void Engine::handleAsyncUpdate()
{
    /* The two lists trade places and keep their room, so posting from the audio
       and MIDI threads does not allocate (both are given room for 1024 at start). */
    auto& events = handlingEvents;
    events.clear();
    {
        const ScopedLock sl (eventLock);
        events.swap (pendingEvents);
    }

    for (auto& e : events)
    {
        switch (e.type)
        {
            case Event::programChange:
            {
                /* What the number picks is one setting for the whole setup (Setup::programChangesPick).
                   Part or song: from any keyboard, 1 the first, and a number past the last does
                   nothing -- a stray press cannot knock the show off where it is. Each says on the
                   status line what it did, since a keyboard's patch number alone does not tell. */
                // Both numbers: most devices label their buttons from 1 and send from 0.
                const String from = e.input >= 0 && e.input < (int) setup.inputs.size()
                                      ? tr ("{input}, program change {n} ({n1} on most devices)", { { "input", setup.inputs[(size_t) e.input].name }, { "n", String (e.a) }, { "n1", String (e.a + 1) } })
                                      : tr ("Program change {n} ({n1} on most devices)", { { "n", String (e.a) }, { "n1", String (e.a + 1) } });
                auto say = [this] (const String& msg) { listeners.call ([&] (Listener& l) { l.statusMessage (msg); }); };

                if (setup.programChangesPick == Setup::PcPicks::part)
                {
                    if (const int song = currentSongIndex(); songHasScenes (song))
                    {
                        const auto& marks = setup.songs[(size_t) song].markers;
                        if (e.a < getSceneCount())
                        {
                            selectScene (e.a);
                            say (from + ": " + tr ("part {n}, {name}", { { "n", String (e.a + 1) }, { "name", marks[(size_t) e.a].name } }));
                        }
                        else say (from + ": " + tr ("past the song's last part ({n}), so nothing changed", { { "n", String (getSceneCount()) } }));
                        break;
                    }
                    if (hasTrack() && getTrackSong() == currentSongIndex() && getTrackSectionCount() > 1)
                    {
                        // The number counts the song's parts, not the stretch before the first one.
                        bool found = false;
                        for (int sec = 0; sec < getTrackSectionCount(); ++sec)
                            if (getTrackSectionMarker (sec) == e.a)
                            {
                                queueTrackSection (sec);
                                say (from + ": " + tr ("part {n}, {name}", { { "n", String (e.a + 1) }, { "name", getTrackSectionName (sec) } }));
                                found = true;
                                break;
                            }
                        if (! found) say (from + ": " + tr ("past the song's last part, so nothing changed"));
                        break;
                    }
                }
                else if (setup.programChangesPick == Setup::PcPicks::song && ! setup.songs.empty())
                {
                    const bool inSet = setup.currentSet >= 0 && setup.currentSet < (int) setup.sets.size()
                                       && ! setup.sets[(size_t) setup.currentSet].songs.empty();
                    const int count = inSet ? (int) setup.sets[(size_t) setup.currentSet].songs.size() : (int) setup.songs.size();
                    if (e.a >= count)
                    {
                        say (from + ": " + (inSet ? tr ("past the set list's last song ({n}), so nothing changed", { { "n", String (count) } })
                                                  : tr ("past the song list's last song ({n}), so nothing changed", { { "n", String (count) } })));
                        break;
                    }
                    if (inSet) selectSongInSet (e.a);
                    else       selectSong (e.a);
                    const int song = currentSongIndex();
                    say (from + ": " + tr ("song {n}", { { "n", String (e.a + 1) } }) + (song >= 0 ? ", " + setup.songs[(size_t) song].name : String()));
                    break;
                }
                selectProgram (e.input, e.a);
                if (e.input >= 0 && e.input < (int) setup.inputs.size() && e.a >= 0 && e.a < (int) setup.inputs[(size_t) e.input].programs.size())
                {
                    const auto name = setup.inputs[(size_t) e.input].programs[(size_t) e.a].name;
                    say (from + ": " + tr ("sound {n}", { { "n", String (e.a).paddedLeft ('0', 3) } }) + (name.isNotEmpty() ? ", " + name : String()));
                }
                break;
            }

            case Event::pedalLearn:
            {
                // a: the pedal, b: the controller pressed. Say so: a pedal gives no feedback of its own.
                const auto pedal = (Pedal) e.a;
                String took;
                for (int p = 0; p < numPedals; ++p)
                    if (p != e.a && pedalCC[(size_t) p].load() == e.b) took = " " + tr ("(it was {job})", { { "job", pedalName ((Pedal) p) } });
                for (const auto& o : setup.outputs)
                    if (o.volumeCC == e.b) took = " " + tr ("(it was {job})", { { "job", tr ("{name} volume", { { "name", o.name } }) } });
                setPedalCC (pedal, e.b);
                const String msg = tr ("{job}: CC {cc}", { { "job", pedalName (pedal) }, { "cc", String (e.b) } }) + took;
                listeners.call ([&] (Listener& l) { l.statusMessage (msg); });
                if (pedal == Pedal::tapTempo) listeners.call ([cc = e.b] (Listener& l) { l.tapTempoLearned (cc); });
                break;
            }

            case Event::outputLearn:
                setOutputVolumeCC (e.input, e.a);
                listeners.call ([o = e.input, cc = e.a] (Listener& l) { l.outputVolumeLearned (o, cc); });
                break;

            case Event::panelMoved:
            {
                // a = program, b = the chain, c = which of its knobs, d = where, in 14 bits
                auto* def = defFor (e.input, e.a);
                if (def == nullptr) break;
                int n = 0;
                for (auto& k : def->panel)
                    if (k.slot == e.b && n++ == e.c)
                    {
                        k.value = jlimit (0.0f, 1.0f, (float) e.d / 16383.0f);
                        if (k.isSwitch) k.value = k.value >= 0.5f ? 1.0f : 0.0f;
                        break;
                    }
                panelKnobsMoved (e.input, e.a);
                break;
            }

            case Event::panelPressed:
            {
                // a = program, b = the chain, c = which of its knobs
                const auto knobs = getPanel (e.input, e.a, e.b);
                if (e.c < 0 || e.c >= (int) knobs.size()) break;
                setPanelKnob (e.input, e.a, e.b, e.c, knobs[(size_t) e.c].value >= 0.5f ? 0.0f : 1.0f);
                panelKnobsMoved (e.input, e.a);
                break;
            }

            case Event::rigPanelCC:
            {
                const int cc = e.a;
                if (cc <= 0 || cc > 127) break;
                rigPanelPending[(size_t) cc].store (false);
                const bool pressed = (rigPanelPresses[(size_t) cc].exchange (0) & 1) != 0;       // twice is back where it was
                const float v = (float) rigPanelValue[(size_t) cc].load() / 127.0f;
                auto turn = [&] (int address, const ProgramDef& chain)
                {
                    bool any = false;
                    int n = 0;
                    for (const auto& k : chain.panel)
                    {
                        if (k.slot != -1) continue;
                        if (k.cc == cc && ! (k.isSwitch && k.latch)) { setPanelKnob (address, 0, -1, n, v); any = true; }
                        else if (k.cc == cc && pressed) { setPanelKnob (address, 0, -1, n, panelValueNow (address, 0, k) >= 0.5f ? 0.0f : 1.0f); any = true; }
                        ++n;
                    }
                    if (any) notifyContent (address, 0);       // the knob on the screen goes with it
                };
                for (int o = 0; o < (int) setup.outputs.size(); ++o) turn (outputAddress (o), setup.outputs[(size_t) o].chain);
                for (int k = 0; k < (int) setup.sends.size(); ++k)   turn (sendAddress (k), setup.sends[(size_t) k].chain);
                break;
            }

            case Event::outputVolume:
                // The audio thread already moved the gain; this keeps the model and the fader with it.
                if (e.input >= 0 && e.input < (int) setup.outputs.size())
                {
                    // b: the exact place from a MIDI 2.0 keyboard, in 24 bits plus one, so the model lands where the gain did.
                    const float f = e.b > 0 ? (float) (e.b - 1) / 16777215.0f : (float) e.a / 127.0f;
                    auto& od = setup.outputs[(size_t) e.input];
                    od.gainDb = Decibels::gainToDecibels (f * f * Decibels::decibelsToGain (od.pedalTopDb), -60.0f);
                    listeners.call ([] (Listener& l) { l.outputsChanged(); });
                }
                break;

            case Event::tunerPedal:
                listeners.call ([&] (Listener& l) { l.tunerPedal (e.input); });
                break;

            case Event::tapTempo:
                if (const double bpm = tapTempo(); bpm > 0.0)
                    listeners.call ([bpm] (Listener& l)
                        { l.statusMessage (tr ("Tempo {bpm} bpm", { { "bpm", String (bpm, 1) } })); });
                break;

            case Event::transport:
                if (! hasTrack())
                    listeners.call ([] (Listener& l) { l.statusMessage (tr ("This song has no backing track.")); });
                else
                    toggleTrack();
                break;

            case Event::linkTempo:
                // A peer changed the tempo: the rig follows, and tells the plugins.
                if (const double bpm = linkTempoFromPeer.load(); bpm > 0.0) setTempoBpm (bpm);    // which tells the listeners
                break;

            case Event::clockTempo:
                // The followed clock's tempo: the rig takes it, and tells the plugins.
                if (const double bpm = clockInTempo.load(); bpm > 0.0) setTempoBpm (bpm);
                break;

            case Event::clockStartStop:
                if (setup.clockInStartStop && hasTrack())
                {
                    if (e.a != 0 && ! isTrackRunning()) startTrack();
                    else if (e.a == 0 && isTrackRunning()) stopTrack();
                }
                break;

            case Event::linkStartStop:
                if (link != nullptr && link->isEnabled() && link->isStartStopSyncEnabled() && hasTrack())
                {
                    if (e.a != 0 && ! isTrackRunning()) startTrack();
                    else if (e.a == 0 && isTrackRunning()) stopTrack();
                }
                break;

            case Event::partLearn:
            {
                MarkerDef::Trigger t;
                t.kind = (MarkerDef::Trigger::Kind) e.a; t.input = e.input; t.number = e.b;
                if (partLearnSong < 0 || partLearnSong >= (int) setup.songs.size()) break;
                const auto& markers = setup.songs[(size_t) partLearnSong].markers;
                if (partLearnPart < 0 || partLearnPart >= (int) markers.size()) break;
                String took;
                for (int p = 0; p < (int) markers.size(); ++p)
                    if (p != partLearnPart && markers[(size_t) p].trigger == t) took = " " + tr ("(it was {job})", { { "job", markers[(size_t) p].name } });
                if (took.isEmpty() && t.kind == MarkerDef::Trigger::Kind::controller)
                {
                    if (t.number == 64) took = ". " + tr ("That is the sustain pedal: it holds no notes on that keyboard while this song is up");
                    for (int p = 0; p < numPedals; ++p)
                        if (pedalCC[(size_t) p].load() == t.number) took = ". " + tr ("Its other job, {job}, waits while this song is up", { { "job", pedalName ((Pedal) p) } });
                }
                const String msg = markers[(size_t) partLearnPart].name + ": " + describeTrigger (t) + took;
                setPartTrigger (partLearnSong, partLearnPart, t);
                listeners.call ([&] (Listener& l) { l.statusMessage (msg); });
                break;
            }

            case Event::partTrigger:
            {
                MarkerDef::Trigger t;
                t.kind = (MarkerDef::Trigger::Kind) e.a; t.input = e.input; t.number = e.b;
                const int song = currentSongIndex();
                if (song < 0) break;
                const auto& markers = setup.songs[(size_t) song].markers;
                for (int p = 0; p < (int) markers.size(); ++p)
                {
                    if (! (markers[(size_t) p].trigger == t)) continue;
                    const String name = markers[(size_t) p].name;
                    if (songHasScenes (song)) selectScene (p);
                    else if (hasTrack() && getTrackSong() == song)
                    {
                        for (int sec = 0; sec < getTrackSectionCount(); ++sec)
                            if (getTrackSectionMarker (sec) == p) { queueTrackSection (sec); break; }
                    }
                    listeners.call ([&] (Listener& l) { l.statusMessage (tr ("Part {n}, {name}", { { "n", String (p + 1) }, { "name", name } })); });
                    break;
                }
                break;
            }

            case Event::sectionPedal:
                if (hasTrack())
                {
                    advanceTrack();
                    const int q = getQueuedTrackSection();
                    const auto msg = isTrackVamping() ? tr ("Vamp: released at the end of this pass")
                                   : q >= 0 ? tr ("Next: {part}", { { "part", getTrackSectionName (q) } }) : tr ("No part after this one");
                    listeners.call ([msg] (Listener& l) { l.statusMessage (msg); });
                }
                else if (getSceneCount() > 0)
                {
                    const bool last = currentScene + 1 >= getSceneCount();
                    advanceTrack();
                    const auto msg = last ? tr ("Last part") : setup.songs[(size_t) currentSongIndex()].markers[(size_t) currentScene].name + "  (" + String (currentScene + 1) + "/" + String (getSceneCount()) + ")";
                    listeners.call ([msg] (Listener& l) { l.statusMessage (msg); });
                }
                break;

            case Event::trackFinished:
                listeners.call ([] (Listener& l) { l.transportChanged(); });
                break;

            case Event::surfaceKnob:
                listeners.call ([&e] (Listener& l) { l.surfaceKnob (e.input, e.a, e.b, e.c != 0, e.d > 0 ? (float) (e.d - 1) / 16777215.0f : -1.0f); });
                break;
            case Event::surfaceButton:
                listeners.call ([&e] (Listener& l) { l.surfaceButton (e.input, e.a); });
                break;
            case Event::surfaceLearn:
                listeners.call ([&e] (Listener& l) { l.surfaceLearned (e.input, e.a, e.b); });
                break;

            case Event::mappedSwitch:
            {
                // a = program, b = slot (or chain address), c = effect (-1 = the instrument), d = on / off or a level in dB
                auto* defPtr = defFor (e.input, e.a);
                if (defPtr == nullptr) break;
                auto& def = *defPtr;
                if (const int k = MappingDef::sendOf (e.b); k >= 0 && e.c < 0)
                {
                    // A send: switched, or its level, packed as an instrument's is.
                    if (k >= Setup::maxSends) break;
                    if ((int) def.sends.size() <= k) def.sends.resize ((size_t) k + 1);
                    if (e.d >= 900) def.sends[(size_t) k].gainDb = jmax (SendLevel::offDb, (float) (e.d - 1000));
                    else            def.sends[(size_t) k].on = e.d != 0;
                }
                else if (e.c < 0)
                {
                    if (e.b < 0 || e.b >= (int) def.slots.size()) break;
                    auto& sd = def.slots[(size_t) e.b];
                    if (e.d >= 900) sd.gainDb = (float) (e.d - 1000);      // a level, packed as 1000 + dB
                    else            sd.enabled = e.d != 0;
                }
                else if (auto* chain = defChainFor (def, e.b); chain != nullptr && e.c < (int) chain->size())
                    (*chain)[(size_t) e.c].bypassed = e.d == 0;
                notifyContent (e.input, e.a);
                break;
            }

            case Event::sectionEntered:
                if (trackSong >= 0 && trackSong < (int) setup.songs.size())
                {
                    const int mk = getTrackSectionMarker (e.input);
                    const auto& song = setup.songs[(size_t) trackSong];
                    if (mk >= 0 && mk < (int) song.markers.size())
                    {
                        const auto actions = song.markers[(size_t) mk].actions;      // a copy: an action may edit the setup
                        restorePartPresets (actions);
                        // As for a song played by hand: a part without a tempo of its own goes back to the song's.
                        const auto isTempo = [] (const ActionDef& a) { return a.kind == ActionDef::Kind::tempo; };
                        if (song.tempoBpm > 0.0 && std::none_of (actions.begin(), actions.end(), isTempo)
                            && std::any_of (song.markers.begin(), song.markers.end(), [&] (const MarkerDef& m) { return std::any_of (m.actions.begin(), m.actions.end(), isTempo); }))
                            setTempoBpm (song.tempoBpm);
                        const float fade = (float) song.markers[(size_t) mk].fadeSeconds;
                        for (const auto& a : actions) performAction (trackSong, a, fade);
                    }
                }
                break;

            case Event::songStep:
            {
                if (setup.currentSet < 0)
                {
                    listeners.call ([] (Listener& l)
                        { l.statusMessage (tr ("No set list chosen: choose one under Set list...")); });
                    break;
                }
                const int wasAt = setup.currentSongInSet;
                if (e.a > 0) nextSong(); else previousSong();
                if (wasAt >= 0 && setup.currentSongInSet == wasAt)
                {
                    const auto msg = e.a > 0 ? tr ("End of the set list.") : tr ("Start of the set list.");
                    listeners.call ([msg] (Listener& l) { l.statusMessage (msg); });
                    break;
                }

                // Say where we are: a footswitch gives no feedback of its own.
                const auto& st = setup.sets[(size_t) setup.currentSet];
                const int pos = setup.currentSongInSet;
                if (pos >= 0 && pos < (int) st.songs.size())
                {
                    const auto& sg = setup.songs[(size_t) st.songs[(size_t) pos]];
                    const String msg = String (pos + 1) + "/" + String ((int) st.songs.size())
                                     + "  " + sg.name;
                    listeners.call ([msg] (Listener& l) { l.statusMessage (msg); });
                }
                else if (e.a > 0)
                {
                    listeners.call ([] (Listener& l) { l.statusMessage (tr ("End of the set list.")); });
                }
                break;
            }

            case Event::controlTeach:
                listeners.call ([&] (Listener& l) { l.controlTaught (e.input, e.a); });
                break;
            case Event::learn:
                // c: 1 + a keyboard knob; d: 1 + a rig pedal -- a controller with a job already, said and not taken.
                if (e.d > 0)
                {
                    const String msg = tr ("CC {cc} is the {job} pedal (Controls, Everywhere): press another. Still waiting...", { { "cc", String (e.b) }, { "job", pedalName ((Pedal) (e.d - 1)) } });
                    listeners.call ([&] (Listener& l) { l.statusMessage (msg); });
                }
                else if (e.c > 0) listeners.call ([&] (Listener& l) { l.learnedKeyboardKnob (e.input, e.c - 1); });
                else              listeners.call ([&] (Listener& l) { l.learnReceived (e.input, (MappingDef::Source) e.a, e.b); });
                break;

            case Event::controlHeard:
                listeners.call ([&] (Listener& l) { l.controlHeard (e.input, (MarkerDef::Trigger::Kind) e.a, e.b, e.c != 0); });
                break;

            case Event::touched:
                lastTouched = { e.input, e.a, e.b, e.c, e.d };
                listeners.call ([&] (Listener& l) { l.parameterTouched (e.input, e.a, e.b, e.c, e.d); });
                break;

            case Event::editorClosed:
                /* The window is where a plugin's own settings get changed, and
                   closing it is as near to "done" as there is. Capture the
                   program's state now and say the program changed, which marks
                   the setup dirty for the next autosave. Byte-comparing the
                   state would not do: SWAM and Kontakt return a different blob
                   on every read, so a real change and no change look alike. */
                if (auto* rt = getLoaded (e.input, e.a))
                {
                    captureProgramState (e.input, *rt, 5000);
                    listeners.call ([&] (Listener& l) { l.programContentChanged (e.input, e.a); });
                }
                break;

            case Event::pluginLoaded:
            {
                std::vector<LoadResult> done;
                {
                    std::lock_guard<std::mutex> l (loaderMutex);
                    done.swap (loadResults);
                }
                for (auto& r : done) attachLoaded (r);
                break;
            }

            case Event::pluginDied:
                if (auto* node = getNode (e.input, e.a, e.b, e.c))
                    if (node->plugin != nullptr && ! node->plugin->isAlive())
                    {
                        /* Started again at once, with its saved state, so the
                           sound comes back without anyone leaving the keys.
                           One that keeps dying is left off: a plugin that
                           crashes on load would otherwise restart for ever. */
                        const auto name = node->plugin->getName();
                        const auto why = node->plugin->getLastError();
                        const auto now = Time::getMillisecondCounter();
                        auto& times = restartTimes[node->id];
                        times.erase (std::remove_if (times.begin(), times.end(), [now] (uint32 t) { return now - t > 60000; }), times.end());
                        if ((int) times.size() < maxAutoRestartsPerMinute)
                        {
                            times.push_back (now);
                            ++autoRestarts;
                            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("{name} stopped ({why}). Restarting it...", { { "name", name }, { "why", why } })); });
                            reloadPlugin (e.input, e.a, e.b, e.c);
                        }
                        else
                        {
                            listeners.call ([&] (Listener& l) { l.statusMessage (tr ("{name} stopped again ({why}) after {n} restarts in a minute, so it is left off. Use Reload on that plugin to try again.",
                                                                                     { { "name", name }, { "why", why }, { "n", String (maxAutoRestartsPerMinute) } })); });
                            notifyContent (e.input, e.a);
                        }
                    }
                break;
        }
    }
}

//==============================================================================
// Housekeeping: unload idle programs, or preload everything.
//==============================================================================
void Engine::timerCallback() { housekeeping(); }

/** The memory the system can still give without swapping, in MB: Linux's
    MemAvailable. -1 where it cannot be told (then preloading is not held back). */
static int availableMemoryMB()
{
   #if JUCE_LINUX
    StringArray lines;
    File ("/proc/meminfo").readLines (lines);
    for (const auto& l : lines)
        if (l.startsWith ("MemAvailable:"))
            return (int) (l.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue() / 1024);
   #endif
    return -1;
}

void Engine::housekeeping()
{
    if (auto* l = liveness) l->heartbeatMs.store (livenessNowMs(), std::memory_order_relaxed);
    watchForStalls();
    if (takeBroken.exchange (false)) { const NewTake take (*this); }
    refreshPartTriggers();                  // whatever changed the song in play, or its parts
    watchAudioDevice();
    watchUsbReconnects();
    /* The Windows plugins' audio threads, raised above their own background
       threads (LowLatency::raiseBridgedAudioThreads): looked for every few
       seconds, as a plugin's appears only once it has loaded and started. */
    if (++bridgedRaiseTick % 6 == 0 && LowLatency::realtimeSchedulingAvailable())
        if (const int n = LowLatency::raiseBridgedAudioThreads (80); n > 0)
            std::fprintf (stderr, "[audio] %d Windows plugin audio thread%s raised to realtime priority 80\n", n, n == 1 ? "" : "s");
    /* Which plugin answered late, in the log: the device's underruns are there already, and a
       plugin late for its block is the other way sound breaks up -- silent in every counter the
       sound system keeps. Every few seconds, each plugin's blocks since it was last said. */
    if (bridgedRaiseTick % 7 == 0)
        for (auto& [id, node] : nodeRegistry)
        {
            ignoreUnused (id);
            if (node->plugin == nullptr || node->loading.load()) { node->lateSaid = 0; continue; }
            const int late = node->plugin->getMissedBlocks();
            if (late < node->lateSaid) node->lateSaid = 0;      // started again
            if (late > node->lateSaid)
                std::fprintf (stderr, "[audio] %s answered late for %d block%s (%d since it loaded)%s\n", node->plugin->getName().toRawUTF8(),
                              late - node->lateSaid, late - node->lateSaid == 1 ? "" : "s", late,
                              settings.getBoolValue ("performanceMode", true) ? "" : "; performance power mode is off");
            node->lateSaid = late;
        }
    // Restarts that did not load, tried again.
    for (size_t i = 0; i < loadRetries.size();)
    {
        if ((int32) (Time::getMillisecondCounter() - loadRetries[i].second) < 0) { ++i; continue; }
        const auto id = loadRetries[i].first;
        loadRetries.erase (loadRetries.begin() + (long) i);
        if (auto it = nodeRegistry.find (id); it != nodeRegistry.end())
            if (auto* node = it->second; node->plugin == nullptr && ! node->loading.load())
                reloadPlugin (node->inputIndex.load(), node->program, node->slotIndex.load(), node->effectIndex.load());
    }
    {
        // A minute of late-block counts, for the pre-show check.
        const auto now = Time::getMillisecondCounter();
        lateHistory.emplace_back (now, lateBlocks.load());
        while (lateHistory.size() > 1 && now - lateHistory.front().first > 60000)
            lateHistory.erase (lateHistory.begin());
    }

    // A Play held for Link until the files were ready: place it on the next shared bar line now.
    if (player != nullptr && player->isHoldingStart() && player->isReady())
        player->releaseStart (linkStartDelay (linkStartBeats, linkStartBpb));


    if (! trackProblemsReported && player != nullptr && player->isReady())
    {
        trackProblemsReported = true;
        if (const auto p = player->getProblems(); p.isNotEmpty())
            listeners.call ([p] (Listener& l) { l.statusMessage (tr ("Backing track: {problem}", { { "problem", p } })); });
        listeners.call ([] (Listener& l) { l.transportChanged(); });
    }
    ensureLentLoaded();                 // a program named by a slot but not yet loaded (cleared and refilled, say)
    const auto lent = lentPrograms();
    for (int i = 0; i < (int) runtimes.size(); ++i)
    {
        auto& in = *runtimes[(size_t) i];
        auto& def = setup.inputs[(size_t) i];

        if (setup.preloadAllPrograms)
        {
            /* Held back while memory is short: a set bigger than the computer
               would otherwise push it into swap mid-show. What is loaded
               stays; the rest loads when chosen, as with Free up memory. */
            if (i == 0)
            {
                const int mb = availableMemoryMB();
                const bool short_ = mb >= 0 && mb < preloadReserveMB;
                if (short_ && ! preloadHeldForMemory)
                    listeners.call ([] (Listener& l) { l.statusMessage (tr ("Memory is low, so the sounds not loaded yet will load when you choose them. "
                                                                            "Close other applications, or tick Options > Inputs > Free up memory.")); });
                preloadHeldForMemory = short_;
            }
            if (preloadHeldForMemory) continue;
            // Keep the loader pool fed (about two programs per worker in flight), a few
            // programs per tick so the message thread stays responsive.
            int started = 0;
            for (int p = 0; p < InputDef::numPrograms && started < loaderThreadCount
                            && pendingLoads.load() < loaderThreadCount * 2; ++p)
                if (! def.programs[(size_t) p].isEmpty() && getLoaded (i, p) == nullptr)
                {
                    ensureProgramLoaded (i, p);
                    ++started;
                }
        }
        else
        {
            std::vector<int> idle;
            {
                const ScopedLock sl (lock);
                for (auto& [p, rt] : in.loaded)
                    if (rt.get() != in.active && ! in.isReleasing (rt.get()) && lent.count ({ i, p }) == 0)
                        idle.push_back (p);
            }
            for (int p : idle)
            {
                unloadProgram (in, p);
                notifyContent (i, p);
            }
        }
    }
}

//==============================================================================
// MIDI thread
//==============================================================================
void Engine::handleIncomingMidiMessage (MidiInput* source, const MidiMessage& m)
{
    receiveMidi (source->getIdentifier(), m, -1);
}

void Engine::receiveMidi (const String& id, const MidiMessage& m, int64 exact)
{
    if (m.getChannel() == 0) return;    // sysex / realtime: ignored

    const ScopedLock sl (lock);
    for (int i = 0; i < (int) runtimes.size(); ++i)
    {
        auto& in = *runtimes[(size_t) i];
        if (in.deviceIdentifier == id)
            fromDevice (in, i, m, exact);
        else if (in.extraIdentifiers.contains (id))
        {
            /* One of the keyboard's extra controllers: as if the keyboard sent
               it, so on its channel -- whatever channel the box was set to. A
               program change does the same, unless the input names the one
               channel it takes them on: then the box's own channel decides,
               which is how its program changes are kept out, or let in alone. */
            MidiMessage c (m);
            const int notes = in.channel.load(), pc = in.programChangeChannel.load();
            const int to = m.isProgramChange() && pc != InputDef::pcChannelSameAsNotes ? 0 : notes;
            if (to >= 1 && to <= 16) c.setChannel (to);
            sawMidi (in, i, m, c.getChannel() != m.getChannel() ? c.getChannel() : 0, in.extraIdentifiers.indexOf (id));
            if (teachControl (i, c)) continue;
            c = swappedControl (in, c);
            recorder.writeMidi (i, c);
            routeMidi (in, i, c, -1);
        }
    }
}

/** MIDI thread, under the lock: a message from the input's own keyboard. */
void Engine::fromDevice (InputRuntime& in, int i, const MidiMessage& m, int64 exact)
{
    sawMidi (in, i, m, 0, -1);
    if (teachControl (i, m)) return;
    const auto heard = swappedControl (in, m);
    recorder.writeMidi (i, heard);
    routeMidi (in, i, heard, exact);
}

void Engine::receiveFromKeyboard (int inputIndex, const MidiMessage& m)
{
    if (m.getChannel() == 0) return;
    const ScopedLock sl (lock);
    if (inputIndex >= 0 && inputIndex < (int) runtimes.size()) fromDevice (*runtimes[(size_t) inputIndex], inputIndex, m, -1);
}

/** MIDI thread: a controller as the setup knows it, when this keyboard sends it
    under another number (InputDef::controlSwaps). Anything else as it came. */
MidiMessage Engine::swappedControl (InputRuntime& in, const MidiMessage& m) const
{
    if (! m.isController()) return m;
    const int to = in.ccSwap[(size_t) jlimit (0, 127, m.getControllerNumber())].load (std::memory_order_relaxed);
    if (to < 0) return m;
    auto c = MidiMessage::controllerEvent (m.getChannel(), to, m.getControllerValue());
    c.setTimeStamp (m.getTimeStamp());
    return c;
}

/** MIDI thread: while the Controls window waits for a controller of this input,
    the first one moved is reported, as the keyboard sent it, and does nothing else. */
bool Engine::teachControl (int i, const MidiMessage& m)
{
    if (! m.isController() || controlTeachInput.load() != i) return false;
    int expected = i;
    if (! controlTeachInput.compare_exchange_strong (expected, -1)) return false;
    postEvent ({ Event::controlTeach, i, m.getControllerNumber() });
    return true;
}

/** MIDI thread, under the lock: counted for the list's light, and kept for the
    monitor while it is open -- as the device sent it, with what became of it. */
void Engine::sawMidi (InputRuntime& in, int i, const MidiMessage& asSent, int movedTo, int extra)
{
    in.midiSeen.fetch_add (1, std::memory_order_relaxed);
    if (! monitorOn.load (std::memory_order_relaxed) || asSent.getRawDataSize() > 3) return;

    const int ch = movedTo > 0 ? movedTo : asSent.getChannel();
    const int notes = in.channel.load();
    auto what = MidiSeen::What::plain;
    int wants = 0;
    if (asSent.isProgramChange())
    {
        const int pc = in.programChangeChannel.load();
        if (! in.respondToProgramChange.load())      what = MidiSeen::What::respondOff;
        else if (acceptsProgramChangeOn (in, ch))    what = MidiSeen::What::accepted;
        else { what = MidiSeen::What::wrongProgramChannel; wants = pc == InputDef::pcChannelSameAsNotes ? notes : pc; }
    }
    else if (notes != 0 && ch != notes) { what = MidiSeen::What::otherChannel; wants = notes; }

    SeenRaw r {};
    r.timeMs = Time::getMillisecondCounterHiRes();
    r.input = i;
    r.size = (uint8) asSent.getRawDataSize();
    std::memcpy (r.bytes, asSent.getRawData(), r.size);
    r.movedTo = (int8) movedTo; r.extra = (int8) jlimit (-1, 127, extra); r.what = (int8) what; r.wants = (int8) wants;
    const SpinLock::ScopedLockType sl (seenLock);
    seen[(size_t) (seenCount % seenSize)] = r;
    ++seenCount;
}

uint32 Engine::getInputMidiCount (int inputIndex) const
{
    if (! validInput (inputIndex) || inputIndex >= (int) runtimes.size()) return 0;
    return runtimes[(size_t) inputIndex]->midiSeen.load (std::memory_order_relaxed);
}

void Engine::setMidiMonitor (bool on) { monitorOn.store (on); }

uint64 Engine::readMidiSeen (std::vector<MidiSeen>& out, uint64 since) const
{
    std::vector<SeenRaw> raw;
    uint64 newest = 0;
    {
        const SpinLock::ScopedLockType sl (seenLock);
        newest = seenCount;
        const uint64 from = jmax (since, newest > (uint64) seenSize ? newest - (uint64) seenSize : (uint64) 0);
        raw.reserve ((size_t) (newest - jmin (newest, from)));
        for (uint64 k = from; k < newest; ++k) raw.push_back (seen[(size_t) (k % seenSize)]);
    }
    if (raw.empty()) return newest;

    // Which added controller: the port's name, looked up here and not on the MIDI thread.
    const auto devices = MidiInput::getAvailableDevices();
    for (const auto& r : raw)
    {
        MidiSeen m;
        m.timeMs = r.timeMs; m.input = r.input;
        m.message = MidiMessage (r.bytes, (int) r.size);
        m.movedToChannel = r.movedTo; m.what = (MidiSeen::What) r.what; m.wants = r.wants;
        if (r.extra >= 0)
        {
            String id;
            {
                const ScopedLock sl (lock);
                if (r.input >= 0 && r.input < (int) runtimes.size()) id = runtimes[(size_t) r.input]->extraIdentifiers[r.extra];
            }
            for (const auto& d : devices) if (d.identifier == id) m.controller = d.name;
            if (m.controller.isEmpty()) m.controller = tr ("an added controller");
        }
        out.push_back (std::move (m));
    }
    return newest;
}

void Engine::injectMidi (int inputIndex, const MidiMessage& m)
{
    if (m.getChannel() == 0) return;
    MidiMessage stamped (m);
    if (stamped.getTimeStamp() <= 0.0)
        stamped.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);

    const ScopedLock sl (lock);
    if (inputIndex >= 0 && inputIndex < (int) runtimes.size()) sawMidi (*runtimes[(size_t) inputIndex], inputIndex, stamped, 0, -1);
    if (inputIndex >= 0 && inputIndex < (int) runtimes.size()) recorder.writeMidi (inputIndex, stamped);
    if (inputIndex >= 0 && inputIndex < (int) runtimes.size())
        routeMidi (*runtimes[(size_t) inputIndex], inputIndex, stamped);
}

void Engine::injectMidi2 (int inputIndex, const universal_midi_packets::View& v)
{
    universal_midi_packets::SingleGroupMidi1ToBytestreamTranslator translator (256);
    Midi2Inputs::translate (v, Time::getMillisecondCounterHiRes() * 0.001, translator, [this, inputIndex] (const MidiMessage& m, int64 exact)
    {
        if (m.getChannel() == 0) return;
        const ScopedLock sl (lock);
        if (inputIndex < 0 || inputIndex >= (int) runtimes.size()) return;
        sawMidi (*runtimes[(size_t) inputIndex], inputIndex, m, 0, -1);
        recorder.writeMidi (inputIndex, m);
        routeMidi (*runtimes[(size_t) inputIndex], inputIndex, m, exact);
    });
}

/** Does a Program Change on `ch` belong to this input?  Same-as-notes follows the
    note channel (and omni accepts everything, as it already does for notes); Any
    accepts the whole port; otherwise it must match exactly. */
bool Engine::acceptsProgramChangeOn (const InputRuntime& in, int ch)
{
    const int pc = in.programChangeChannel.load();
    if (pc == InputDef::pcChannelAny) return true;
    if (pc == InputDef::pcChannelSameAsNotes)
    {
        const int want = in.channel.load();
        return want == 0 || ch == want;
    }
    return ch == pc;
}

void Engine::routeMidi (InputRuntime& in, int i, const MidiMessage& m, int64 exact)
{
    const int ch = m.getChannel();
    const int want = in.channel.load();
    if (exact >= 0) in.exact.store (m, (uint32_t) exact);
    const float exactValue = exact >= 0 ? (float) ((double) exact / 4294967295.0) : -1.0f;

    // The Learn window is listening: it hears the control, and nothing else does.
    if (const auto c = (Catching) catching.load (std::memory_order_relaxed); c != Catching::none && catchControl (in, i, m, c)) return;

    // A control given to one of the song's parts is that part's alone while the song is up.
    if (takePartTrigger (in, i, m)) return;

    // Program Change is filtered on its own channel, which is not always the one the
    // keyboard plays on, so this is tested before the note filter would drop it.
    /* Learning the tap controller comes first, and outside the channel filter
       for the same reason the tap itself is: the pedal you press to teach it is
       the pedal you will press to use it, whatever channel it happens to send
       on. Ahead of the tap check so an assigned controller can be reassigned. */
    if (m.isController() && m.getControllerValue() >= 64)
    {
        const int cc = m.getControllerNumber();
        if (const int learning = pedalLearning.load(); learning >= 0)
        {
            pedalLearning.store (-1);
            postEvent ({ Event::pedalLearn, i, learning, cc, 0, 0 });
            return;
        }

        /* The pedals themselves, outside the channel filter and whatever is
           loaded -- a footswitch has to work all night. Only the press counts.
           While a mapping or a keyboard's control is being learned, a pedal's
           press is reported, not acted on: that controller has a job already. */
        for (int p = 0; p < numPedals && cc > 0; ++p)      // CC 0 is bank select, never a pedal
            if (pedalCC[(size_t) p].load (std::memory_order_relaxed) == cc)
            {
                if (learnArmed.load() || surfaceLearnInput.load() == i)
                    postEvent ({ Event::learn, i, (int) MappingDef::Source::CC, cc, 0, 1 + p });
                else
                {
                    /* Upper and Lower on one keyboard's two channels both hear its
                       footswitch: the press is one press, not a step per keyboard.
                       Nobody presses a switch twice inside 60 ms; a bouncing one does. */
                    const double now = Time::getMillisecondCounterHiRes();
                    if (now - pedalPressedAt[(size_t) p].load (std::memory_order_relaxed) >= 60.0)
                    {
                        pedalPressedAt[(size_t) p].store (now, std::memory_order_relaxed);
                        pedalPressed (i, in, (Pedal) p);
                    }
                }
                return;
            }
    }

    if (m.isController())
    {
        /* An output's volume control, and learning one: like the pedals, it
           works on any input and channel, because a master fader belongs to
           the rig and not to one sound. Any value: a fader is not a press. */
        if (const int learn = outputLearn.load (std::memory_order_relaxed); learn >= 0)
        {
            outputLearn.store (-1);
            postEvent ({ Event::outputLearn, learn, m.getControllerNumber(), 0, 0, 0 });
            return;
        }
        const int cc = m.getControllerNumber();
        if (cc > 0 && cc < 128 && rigPanelCC[(size_t) cc].load (std::memory_order_relaxed))
        {
            // A panel knob on an output's or a send's effects: turned on the message thread, the newest value only
            rigPanelValue[(size_t) cc].store (m.getControllerValue(), std::memory_order_relaxed);
            const bool high = m.getControllerValue() >= 64;
            if (! rigPanelHigh[(size_t) cc].exchange (high) && high) rigPanelPresses[(size_t) cc].fetch_add (1);
            if (! rigPanelPending[(size_t) cc].exchange (true)) postEvent ({ Event::rigPanelCC, i, cc, 0, 0, 0 });
            /* Not used up: the same controller still reaches the sounds (and an
               output's volume), so a master knob on the mod wheel never silently
               takes the wheel away from every synth. */
        }
        for (int o = 0; o < (int) outputs.size(); ++o)
            if (cc > 0 && outputs[(size_t) o]->volumeCC.load (std::memory_order_relaxed) == cc)
            {
                auto& out = *outputs[(size_t) o];
                const float knob = exactValue >= 0.0f ? exactValue : (float) m.getControllerValue() / 127.0f;
                // Where the pedal's travel has the volume now: it may have been moved on the screen or by a part.
                const float top = jmax (1.0f, out.pedalTop.load (std::memory_order_relaxed));
                const float f = out.volumeTakeover.move (knob, std::sqrt (jmax (0.0f, out.gain.load (std::memory_order_relaxed)) / top),
                                                         perf::takeoverTolerance (0), takeoverOf (i), Time::getMillisecondCounter());
                if (f < 0.0f) return;                              // waiting for the fader to reach the volume
                out.gain.store (f * f * top);    // a fader's taper (half way is 12 dB under the top), up to the pedal's top
                postEvent ({ Event::outputVolume, o, roundToInt (f * 127.0f), (int) (f * 16777215.0f) + 1, 0, 0 });
                return;
            }
    }

    if (m.isProgramChange())
    {
        if (in.respondToProgramChange.load() && acceptsProgramChangeOn (in, ch))
            postEvent ({ Event::programChange, i, m.getProgramChangeNumber(), 0, 0, 0 });
        return;
    }

    if (want != 0 && ch != want) return;

    /* The keyboard's own knobs and buttons, as it was taught them: they work
       the instrument (Surfaces.h), and never reach it as controllers. A
       button's release is swallowed with its press. */
    if (m.isController())
    {
        const int cc = m.getControllerNumber(), value = m.getControllerValue();
        // Teaching: CC 0 is Bank Select, sent with a program change -- never a knob or button, so it is not the one.
        if (cc > 0 && surfaceLearnInput.load (std::memory_order_relaxed) == i)
        {
            surfaceLearnInput.store (-1);
            postEvent ({ Event::surfaceLearn, i, cc, value, 0, 0 });
            return;
        }
        if (cc > 0)
        {
            for (int k = 0; k < SurfaceControls::numKnobs; ++k)
                if (const int taught = in.knobCC[(size_t) k].load (std::memory_order_relaxed);
                    cc == in.heardCC[(size_t) k].load (std::memory_order_relaxed))
                {
                    // Waiting to learn a mapping: this is a keyboard knob, which is never one. Said, not taken.
                    if (learnArmed.load()) { learnArmed = false; postEvent ({ Event::learn, i, (int) MappingDef::Source::CC, cc, 1 + k, 0 }); return; }
                    // A knob told what to send (the spare controllers) sends where it is.
                    const bool relative = taught == cc && in.knobsRelative.load (std::memory_order_relaxed);
                    // d: the exact place, in 24 bits plus one, from a MIDI 2.0 keyboard.
                    postEvent ({ Event::surfaceKnob, i, k, relative ? value - 64 : value, relative ? 1 : 0,
                                 exact >= 0 && ! relative ? (int) (exact >> 8) + 1 : 0 });
                    return;
                }
            for (int a = 0; a < SurfaceControls::numActions; ++a)
                if (in.buttonCC[(size_t) a].load (std::memory_order_relaxed) == cc)
                {
                    if (value >= 64) postEvent ({ Event::surfaceButton, i, a, 0, 0, 0 });
                    return;
                }
        }
    }

    /* The message that is learned does nothing else: a footswitch taught to a
       second layer would otherwise also flip the first one it already
       switches, and the two would be out of step from then on. */
    if (learnArmed.load())
    {
        if (m.isController())            { learnArmed = false; postEvent ({ Event::learn, i, (int) MappingDef::Source::CC, m.getControllerNumber(), 0, 0 }); return; }
        else if (m.isPitchWheel())       { learnArmed = false; postEvent ({ Event::learn, i, (int) MappingDef::Source::PitchBend, 0, 0, 0 }); return; }
        else if (m.isChannelPressure())  { learnArmed = false; postEvent ({ Event::learn, i, (int) MappingDef::Source::ChannelPressure, 0, 0, 0 }); return; }
    }

    in.collector.addMessageToQueue (m);
}

// A test asks for blocks when it pleases: not a device running late (lastCallbackMs).
void Engine::renderBlockForTesting (float* const* out, int numOut, int numSamples)
{
    lastCallbackMs = 0.0;
    audioDeviceIOCallbackWithContext (nullptr, 0, out, numOut, numSamples, {});
}

void Engine::renderBlockForTesting (const float* const* in, int numIn, float* const* out, int numOut, int numSamples)
{
    lastCallbackMs = 0.0;
    audioDeviceIOCallbackWithContext (in, numIn, out, numOut, numSamples, {});
}

//==============================================================================
// Audio thread
//==============================================================================
void Engine::audioDeviceAboutToStart (AudioIODevice* device)
{
    outputLatencyMs = device->getCurrentSampleRate() > 0.0
                    ? (device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples()) * 1000.0 / device->getCurrentSampleRate()
                    : 0.0;
    sampleRate = device->getCurrentSampleRate();
    blockSize  = device->getCurrentBufferSizeSamples();
    audioStartedAt.store (Time::getMillisecondCounter());
    /* A device starting (again): not an underrun, but whatever was held while
       there was no sound is let go, as its note-offs may be lost. Its thread
       is a new one, to be made realtime whatever its handle looks like. */
    promoteAudioThread.store (true);
    lastCallbackMs = 0.0;
    {
        const ScopedLock sl (lock);
        for (auto& rt : runtimes) rt->deviceLost.store (true, std::memory_order_release);
    }

    /* The same rate and buffer as last time (a device reconnected, a port
       linked or unlinked): the plugins are ready as they are. Preparing them
       again is a round trip to every plugin host in turn, with the sound off,
       and would throw away the note-offs queued meanwhile. */
    if (sampleRate == preparedRate && blockSize == preparedBlock) return;
    preparedRate = sampleRate;
    preparedBlock = blockSize;

    const ScopedLock sl (lock);
    /* A take is made at one rate, for blocks up to one size: it stops here, and
       housekeeping() goes on in a new one. */
    if (recorder.isTaking()) { recorder.disarm(); recordInputsFrom.store (-1); takeBroken.store (true); }
    auto prep = [this] (PluginNode& node) { if (node.alive()) node.plugin->prepare (sampleRate, blockSize); };
    for (auto& in : runtimes)
    {
        in->collector.reset (sampleRate);
        for (auto& [p, rt] : in->loaded)
        {
            rt->mix.setSize (2, blockSize, false, false, true);
            for (auto& s : rt->slots)
            {
                s->stereo.setSize (2, blockSize, false, false, true);
                if (s->isGm && ! s->loading.load()) queueGmLoad (*s);     // a synth is made for one rate
                prep (*s);
                for (auto* ch : { &s->midiEffects, &s->effects }) for (auto& e : *ch) prep (*e);
            }
            for (auto& e : rt->effects) prep (*e);
        }
    }
    tapMix.setSize (2, blockSize, false, false, true);
    soloMix.setSize (2, blockSize, false, false, true);
    houseMix.setSize (2, blockSize, false, false, true);
    directMix.setSize (2, blockSize, false, false, true);
    clickMix.setSize (2, blockSize, false, false, true);
    trackSide.setSize (2, blockSize, false, false, true);
    for (auto& in : runtimes) in->sideBuf.setSize (2, blockSize, false, false, true);
    for (int i = 0; i < (int) runtimes.size(); ++i) syncNotches (i);       // the notches are worked out for a sample rate
    for (auto& o : outputs)
    {
        o->mix.setSize (2, blockSize, false, false, true);
        o->chain.mix.setSize (2, blockSize, false, false, true);
        for (auto& e : o->chain.effects)
            if (e->alive()) e->plugin->prepare (sampleRate, blockSize);
    }
    for (auto& in : runtimes)
        if (in->rack != nullptr)
        {
            in->rack->mix.setSize (2, blockSize, false, false, true);
            in->rackSound.setSize (2, blockSize, false, false, true);
            for (auto& e : in->rack->effects) prep (*e);
        }
    for (auto& sd : sends)
    {
        sd->mix.setSize (2, blockSize, false, false, true);
        sd->chain.mix.setSize (2, blockSize, false, false, true);
        for (auto& e : sd->chain.effects) prep (*e);
    }
    for (auto& sh : sharedRuntimes)
    {
        sh->mix.setSize (2, blockSize, false, false, true);
        for (auto& sl : sh->slots)
        {
            sl->stereo.setSize (2, blockSize, false, false, true);
            prep (*sl);
            for (auto* ch : { &sl->midiEffects, &sl->effects }) for (auto& e : *ch) prep (*e);
        }
    }
    if (player != nullptr) player->prepare (sampleRate, blockSize);
}

void Engine::audioDeviceStopped() {}

void Engine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                               float* const* out, int numOut, int numSamples,
                                               const AudioIODeviceCallbackContext&)
{
    ++callbackCount;
    /* JUCE's ALSA thread is an ordinary high-priority thread, while the plugin
       hosts' audio threads are realtime and wait on it -- so the rig ran at the
       priority of its least urgent part, and a busy desktop could hold the
       whole block up: the occasional burst of static on a direct ALSA device.
       Promoted here, on the thread itself, the first time it calls, and again
       whenever the device comes back on a new thread. PipeWire's thread is
       already realtime and is left alone. */
    /* For testing the stall watch only: STAGERIG_TEST_STALL=<seconds> makes the
       callbacks go quiet for ten seconds from then, as a stuck device would. */
    if (stallTestFrom != 0)
    {
        const auto t = Time::getMillisecondCounter();
        if (t >= stallTestFrom && t < stallTestFrom + 10000)
        {
            for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) FloatVectorOperations::clear (out[c], numSamples);
            return;
        }
    }
    /* Only a block with sound in it counts as the audio moving: a device stuck
       calling with nothing to play (see SteadyBufferDevice) is a stall. */
    if (numSamples <= 0) return;
    audioCallbacks.fetch_add (1, std::memory_order_relaxed);
    /* A block asked for much later than the one before it was due: the device
       ran dry meanwhile (an underrun -- a click, or a gap). Counted here, where
       it is heard, as the device types count only some of theirs. After half a
       second of nothing, the keys released meanwhile may never have been
       heard of (the collector keeps a second of messages and no more): every
       note and pedal held is let go, as when a keyboard goes away. */
    bool longGap = false;
    {
        const double nowMs = Time::getMillisecondCounterHiRes();
        const double dueMs = sampleRate > 0.0 ? 1000.0 * numSamples / sampleRate : 0.0;
        if (lastCallbackMs > 0.0 && dueMs > 0.0)
        {
            const double gap = nowMs - lastCallbackMs;
            if (gap > 3.0 * dueMs + 3.0) deviceXruns.fetch_add (1, std::memory_order_relaxed);
            longGap = gap > 500.0;
        }
        lastCallbackMs = nowMs;
    }
    if (auto* l = liveness) l->audioCalls.fetch_add (1, std::memory_order_relaxed);
    /* A device opened again runs on a new thread, and a new thread is often
       given the very handle the old one had: told apart by the handle alone,
       it was taken for the old, promoted one, and the rig played at desktop
       priority from its first reconnection until it was restarted -- clicks
       whenever anything else was busy. So: asked for at every device start,
       and looked at again every few hundred blocks whatever was concluded
       before (PipeWire, too, raises its own thread a moment after its first
       cycles). */
    if (promoteAudioThread.exchange (false, std::memory_order_acq_rel)
        || ! callbackThreadKnown || ! pthread_equal (callbackThread, pthread_self())
        || ++realtimeRecheck % 512 == 0)
    {
        callbackThread = pthread_self();
        callbackThreadKnown = true;
        audioThreadRealtime.store (LowLatency::currentThreadIsRealtime() || LowLatency::makeCurrentThreadRealtime (85));
    }

    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr)
            FloatVectorOperations::clear (out[c], numSamples);

    const double periodSecs = numSamples / jmax (1.0, sampleRate);
    const auto lockAskedAt = std::chrono::steady_clock::now();
    const int lateAtStart = lateBlocks.load (std::memory_order_relaxed);
    struct CountBadBlock
    {
        Engine& e; int before;
        ~CountBadBlock() { if (e.lateBlocks.load (std::memory_order_relaxed) != before) e.badBlocks.fetch_add (1, std::memory_order_relaxed); }
    } countBadBlock { *this, lateAtStart };
    lastBlockSamples.store (numSamples, std::memory_order_relaxed);

    /* External instruments' notes are timed to be heard with the audio this
       callback is making: it leaves the speakers one block and the device's
       output latency from now. */
    const double callbackStartMs = Time::getMillisecondCounterHiRes();

    /* Numbers too small to hear cost many times an ordinary one to work with:
       a filter or a ramp dying away could make a quiet moment the busiest.
       Taken as zero on this thread, for the length of the callback. */
    const ScopedNoDenormals noDenormals;
    const ScopedLock sl (lock);
    /* Every plugin process must answer within this block; late ones are silenced
       for it. The instruments, which all work at once, have until 65 % of the
       block; the effects after them until 85 %: an instrument that is late then
       costs its own sound, and not also every effect and every other input after
       it, which used to find the time already spent. Where shared effects or an
       output's own come after the inputs' effects, those keep a twentieth of the
       block each: one input's effect that is stuck must not use up the time of
       the whole band's reverb and limiter. And when the rest of
       StageRig held this thread up on its way in (a song being changed), the
       time is counted from here, or that one block would have had none at all. */
    {
        const double waited = std::chrono::duration<double> (std::chrono::steady_clock::now() - lockAskedAt).count();
        const int us = (int) (waited * 1.0e6);
        if (us > lockWaitMaxUs.load (std::memory_order_relaxed)) lockWaitMaxUs.store (us, std::memory_order_relaxed);
        instrumentDeadline = ipc::monotonicDeadline (jmax (0.001, jmax (0.65 * periodSecs - waited, 0.45 * periodSecs)));
        auto by = [&] (double part) { return ipc::monotonicDeadline (jmax (0.001, jmax (part * periodSecs - waited, (part - 0.2) * periodSecs))); };
        auto works = [] (const auto& list)
        {
            for (auto& one : list)
                for (auto& fx : one->chain.effects)
                    if (fx->alive() && ! fx->bypassed.load (std::memory_order_relaxed)) return true;
            return false;
        };
        const double forOutputs = works (outputs) ? 0.05 : 0.0, forSends = works (sends) ? 0.05 : 0.0;
        inputsDeadline = by (0.85 - forOutputs - forSends);
        sendsDeadline  = by (0.85 - forOutputs);
        blockDeadline  = by (0.85);
    }
    if (longGap)
        for (auto& rt : runtimes) rt->deviceLost.store (true, std::memory_order_release);
    bool panicNow = panicRequested.exchange (false);

    // With Link on, the tempo the audio side uses is the session's, this block.
    if (link != nullptr && link->isEnabled())
        tempoAtomic.store (link->captureAudioSessionState().tempo(), std::memory_order_relaxed);

    // PipeWire's JACK client may deliver a larger block than jack_get_buffer_size
    // reported at start (another app forcing the graph quantum), so split anything
    // bigger than what the buffers and plugins were prepared for.
    const int maxChunk = jmax (1, blockSize);
    numOut = jmin (numOut, 32);
    numIn = in != nullptr ? jmin (numIn, 32) : 0;
    for (int start = 0; start < numSamples; start += maxChunk)
    {
        const int n = jmin (maxChunk, numSamples - start);
        float* chunk[32];
        const float* inChunk[32];
        for (int c = 0; c < numOut; ++c)
            chunk[c] = out[c] != nullptr ? out[c] + start : nullptr;
        for (int c = 0; c < numIn; ++c)
        {
            inChunk[c] = in[c] != nullptr ? in[c] + start : nullptr;
            /* Not a number, or infinite, on a device channel (another program
               feeding it, a driver gone wrong): taken as silence for this block.
               Let in, it would stay for good in a notch filter and in every
               effect's delay lines. x * 0 is 0 for every real number only. */
            if (inChunk[c] != nullptr)
            {
                float poison = 0.0f;
                for (int i = 0; i < n; ++i) poison += inChunk[c][i] * 0.0f;
                if (poison != 0.0f) inChunk[c] = nullptr;
            }
        }
        chunkIn = inChunk;
        chunkNumIn = numIn;
        chunkStartMs = callbackStartMs + outputLatencyMs + start * 1000.0 / sampleRate;

        /* Each input lands on its output's mix; each output then runs its
           master chain, takes its volume, and goes to its two device channels.
           With the one default output on channels 1-2 this is what the single
           sum used to be, one chain and one multiply later. */
        for (auto& o : outputs)
            o->mix.clear (0, n);
        for (auto& sd : sends)
            sd->mix.clear (0, n);
        /* The backing track first: its audio onto the outputs, ahead of their
           master effects, and its MIDI into the inputs this same block. */
        const bool clickApart = player != nullptr && clickMix.getNumSamples() >= n;
        if (clickApart) clickMix.clear (0, n);
        if (player != nullptr)
        {
            float* trackOut[16][2];
            const int numTrackOutputs = jmin ((int) outputs.size(), 16);
            for (int o = 0; o < numTrackOutputs; ++o)
            {
                trackOut[o][0] = outputs[(size_t) o]->mix.getWritePointer (0);
                trackOut[o][1] = outputs[(size_t) o]->mix.getWritePointer (1);
            }
            MidiBuffer* trackMidi = nullptr;
            for (auto& rt : runtimes) if (rt->track.load (std::memory_order_relaxed)) trackMidi = &rt->trackMidi;
            const auto happened = player->render (trackOut, numTrackOutputs, trackMidi, n, clickApart ? clickMix.getWritePointer (0) : nullptr);
            if (happened == SongPlayer::Happened::stemsStarted)
                resetPluginPositions();
            else if (happened == SongPlayer::Happened::ended || happened == SongPlayer::Happened::stopped)
                postEvent ({ Event::trackFinished, 0, 0, 0, 0, 0 });
            sendClock (n, chunkStartMs, happened == SongPlayer::Happened::stemsStarted,
                       happened == SongPlayer::Happened::ended || happened == SongPlayer::Happened::stopped);

            if (player->getState() == SongPlayer::State::playing) markSounding();

            /* Entering a section -- at Play, at a jump, or by playing into it
               -- fires its actions. A vamp going round stays in its section
               and fires nothing more. */
            const int sec = player->getState() == SongPlayer::State::playing ? player->getCurrentSection() : -1;
            if (sec != lastTrackSection)
            {
                lastTrackSection = sec;
                if (sec >= 0) postEvent ({ Event::sectionEntered, sec, 0, 0, 0, 0 });
            }
        }
        else
        {
            lastTrackSection = -1;
            sendClock (n, chunkStartMs, false, false);
        }

        /* The backing track's audio, for a sidechain that listens to it: like
           the monitors below, it is all the outputs hold so far. */
        if (trackSide.getNumSamples() >= n)
        {
            trackSide.clear (0, n);
            if (player != nullptr)
                for (auto& o : outputs)
                    if (! o->monitor.load (std::memory_order_relaxed))
                    {
                        trackSide.addFrom (0, 0, o->mix, 0, 0, n);
                        trackSide.addFrom (1, 0, o->mix, 1, 0, n);
                    }
        }

        /* The monitor mixes: an output marked as one hears, besides what is
           sent to it, the backing track, every input and the send effects, each
           at its own level there. The track is all the house's outputs hold so
           far, so it is taken from them now. */
        const bool monitors = anyMonitor.load (std::memory_order_relaxed) && tapMix.getNumSamples() >= n;
        auto toMonitors = [&] (const AudioBuffer<float>& from, int home, auto&& stepFor, float preFrom = 1.0f, float preTo = 1.0f)
        {
            for (int m = 1; m < (int) outputs.size() && m < maxMonitorOutputs; ++m)
            {
                auto& mon = *outputs[(size_t) m];
                if (m == home || ! mon.monitor.load (std::memory_order_relaxed)) continue;
                const Glide::Step g = stepFor (mon, m);
                const float a = g.from * preFrom, b = g.to * preTo;
                if (a <= 0.0f && b <= 0.0f) continue;
                mon.mix.addFromWithRamp (0, 0, from.getReadPointer (0), n, a, b);
                mon.mix.addFromWithRamp (1, 0, from.getReadPointer (1), n, a, b);
            }
        };
        if (monitors)
            for (auto& o : outputs)
                o->trackStep = o->trackGlide.to (o->monTrack.load (std::memory_order_relaxed));
        if (monitors && player != nullptr)
            for (auto& o : outputs)
                if (! o->monitor.load (std::memory_order_relaxed))
                    toMonitors (o->mix, -1, [] (OutputRuntime& mon, int) { return mon.trackStep; });
        /* The click last, so it is in no mix but those that asked: the output the song
           sends it to, and each monitor mix at its own Click level. */
        const bool clickSounding = clickHeard;
        clickHeard = clickApart && clickMix.getMagnitude (0, n) > 0.0f;
        if (clickApart)
            for (int m = 0; m < (int) outputs.size(); ++m)
            {
                const bool chosen = m == player->getClickOutput();
                // Not since it last sounded: its first beat after a change of output is whole, not on its way in
                if (! clickSounding) outputs[(size_t) m]->clickGlide.was = -1.0f;
                const auto g = outputs[(size_t) m]->clickGlide.to (chosen ? 1.0f : m < SongPlayer::maxClickOutputs ? player->clickTo[m].load (std::memory_order_relaxed) : 0.0f);
                if (g.from <= 0.0f && g.to <= 0.0f) continue;
                for (int c = 0; c < 2; ++c) outputs[(size_t) m]->mix.addFromWithRamp (c, 0, clickMix.getReadPointer (0), n, g.from, g.to);
            }

        /* Which programs are lent this block: named by a slot of a program
           that is current (or still sounding). Those play whether or not
           their own input is on them. */
        for (auto& rt : runtimes)
            for (auto& [p, prog] : rt->loaded) prog->lent = false;
        for (auto& rt : runtimes)
        {
            auto mark = [this] (const ProgramRuntime* prog)
            {
                if (prog == nullptr) return;
                for (auto& slot : prog->slots)
                {
                    if (! slot->isInputSlot) continue;
                    const int t = slot->targetInput.load (std::memory_order_relaxed), p = slot->targetProgram.load (std::memory_order_relaxed);
                    if (t < 0 || t >= (int) runtimes.size() || p < 0) continue;
                    if (auto it = runtimes[(size_t) t]->loaded.find (p); it != runtimes[(size_t) t]->loaded.end()) it->second->lent = true;
                }
            };
            mark (rt->active);
            for (auto* prog : rt->releasing) mark (prog);
        }

        /* Solo, listened to on an output of its own: the soloed channels are gathered
           here as they play, ahead of their faders, and that output plays them alone. */
        const int soloTo = soloOut.load (std::memory_order_relaxed);
        const bool soloListen = soloCount.load (std::memory_order_relaxed) > 0 && soloTo >= 0 && soloTo < (int) outputs.size()
                                && soloMix.getNumSamples() >= n;
        if (soloListen) soloMix.clear (0, n);
        for (auto& sh : sharedRuntimes) { sh->feedGain = -1.0f; sh->feedSolo = false; }
        const int recordInputs = recordInputsFrom.load (std::memory_order_relaxed);
        /* Every input's instruments are started before any is waited for: three
           keyboards' sounds take as long as the slowest, not as long as all three. */
        /* STAGERIG_SERIAL_INPUTS=1, for comparing only: one input at a time, as it was. */
        static const bool oneAtATime = std::getenv ("STAGERIG_SERIAL_INPUTS") != nullptr;
        if (! outputs.empty() && ! oneAtATime)
        {
            for (auto& rt : runtimes)
                beginInput (*rt, inChunk, numIn, n, panicNow);
            // ...and the shared instruments, now that every input has sent them its notes.
            static const MidiBuffer nothing;
            for (auto& sh : sharedRuntimes)
            {
                sh->received.clear();
                sh->received.swapWith (sh->sentMidi);
                beginProgram (*sh, nothing, &sh->received, n, panicNow, false);
            }
        }
        size_t inputsRun = 0;            // those whose plugins have all played this block (runInputs)
        bool sharedRun = false;
        for (auto& rt : runtimes)
        {
            if (outputs.empty()) break;
            /* Its plugins, and those of every input after it that can go along: a band's
               effects take as long as its longest chain, not as long as all of them. */
            if (const auto index = (size_t) (&rt - runtimes.data()); index >= inputsRun)
                inputsRun = runInputs (index, inChunk, numIn, n, panicNow, oneAtATime, sharedRun);
            int idx = rt->output.load (std::memory_order_relaxed);
            if (idx < 0 || idx >= (int) outputs.size()) idx = 0;
            /* The desk's channel: its level (with its groups' and its mute) and the mute
               alone, each gliding from where the last block left it. */
            deskTo = rt->chanGain.load (std::memory_order_relaxed);
            deskPreTo = rt->chanPre.load (std::memory_order_relaxed);
            deskFrom = rt->chanGainWas < 0.0f ? deskTo : rt->chanGainWas;
            deskPreFrom = rt->chanPreWas < 0.0f ? deskPreTo : rt->chanPreWas;
            rt->chanGainWas = deskTo;
            rt->chanPreWas = deskPreTo;
            const float gate = rt->chanGate.load (std::memory_order_relaxed);
            // A shared instrument it plays is heard at this channel's level (the loudest, where several play it)
            if (! sharedRuntimes.empty())
                for (auto& [p, prog] : rt->loaded)
                    if (prog.get() == rt->active || prog->lent || rt->isReleasing (prog.get()))
                        for (auto& slot : prog->slots)
                            if (const int k = slot->isSharedSlot ? slot->sharedIndex.load (std::memory_order_relaxed) : -1; k >= 0 && k < (int) sharedRuntimes.size()
                                    && slot->enabled.load (std::memory_order_relaxed))
                            {
                                auto& sh = *sharedRuntimes[(size_t) k];
                                sh.feedGain = jmax (sh.feedGain, deskTo);
                                sh.feedSolo = sh.feedSolo || rt->solo.load (std::memory_order_relaxed);
                            }
            for (int k = 0; k < Setup::maxSends; ++k)
            {
                chanSendTo[k] = k < (int) sends.size() ? rt->chanSend[k].load (std::memory_order_relaxed) * (rt->chanSendPre[k].load (std::memory_order_relaxed) ? gate : deskTo) : 0.0f;
                chanSendFrom[k] = rt->chanSendWas[k] < 0.0f ? chanSendTo[k] : rt->chanSendWas[k];
                rt->chanSendWas[k] = chanSendTo[k];
            }
            /* Played into a buffer of its own, then onto its output (and into each
               monitor mix): kept there for the block, it is what a sidechain listening
               to this input hears. */
            AudioBuffer<float>* ownBuf = rt->sideBuf.getNumSamples() >= n ? &rt->sideBuf : tapMix.getNumSamples() >= n ? &tapMix : nullptr;
            rt->sideSamples = ownBuf == &rt->sideBuf ? n : 0;
            if (ownBuf != nullptr)
            {
                auto& own = *ownBuf;
                own.clear (0, n);
                float* ownOut[2] = { own.getWritePointer (0), own.getWritePointer (1) };
                Glide::Step mon[maxMonitorOutputs];
                for (int m = 0; m < maxMonitorOutputs; ++m)
                {
                    mon[m] = rt->monGlide[m].to (rt->monGain[m].load (std::memory_order_relaxed));
                    tapFrom[m] = mon[m].from; tapTo[m] = mon[m].to;
                }
                float pl = 1.0f, pr = 1.0f;
                panGains (rt->chanPan.load (std::memory_order_relaxed), pl, pr);
                const auto panL = rt->panLeft.to (pl), panR = rt->panRight.to (pr);
                deskPanFrom[0] = panL.from; deskPanTo[0] = panL.to; deskPanFrom[1] = panR.from; deskPanTo[1] = panR.to;
                tapping = monitors;
                collectDirect = directMix.getNumSamples() >= n;
                directUsed = false;
                processInput (*rt, ownOut, 2, n, panicNow);
                tapping = collectDirect = false;
                auto& home = *outputs[(size_t) idx];
                // A monitor mix hears the input ahead of its fader, at its level there; the house, at the fader.
                const bool homeIsMonitor = monitors && home.monitor.load (std::memory_order_relaxed) && idx < maxMonitorOutputs;
                const float from = homeIsMonitor ? mon[idx].from * deskPreFrom : deskFrom, to = homeIsMonitor ? mon[idx].to * deskPreTo : deskTo;
                if (from > 0.0f || to > 0.0f)
                {
                    home.mix.addFromWithRamp (0, 0, own.getReadPointer (0), n, from * panL.from, to * panL.to);
                    home.mix.addFromWithRamp (1, 0, own.getReadPointer (1), n, from * panR.from, to * panR.to);
                }
                /* The channel's own sends, whatever sound it is on. One after the fader follows the
                   pan too, so the effect sits where the player does. */
                for (int k = 0; k < (int) sends.size() && k < Setup::maxSends; ++k)
                {
                    if (chanSendFrom[k] <= 0.0f && chanSendTo[k] <= 0.0f) continue;
                    auto& bus = sends[(size_t) k]->mix;
                    if (bus.getNumSamples() < n) continue;
                    const bool pre = rt->chanSendPre[k].load (std::memory_order_relaxed);
                    bus.addFromWithRamp (0, 0, own.getReadPointer (0), n, chanSendFrom[k] * (pre ? 1.0f : panL.from), chanSendTo[k] * (pre ? 1.0f : panL.to));
                    bus.addFromWithRamp (1, 0, own.getReadPointer (1), n, chanSendFrom[k] * (pre ? 1.0f : panR.from), chanSendTo[k] * (pre ? 1.0f : panR.to));
                }
                if (monitors) toMonitors (own, idx, [&mon] (OutputRuntime&, int m) { return mon[m]; }, deskPreFrom, deskPreTo);
                /* It has gone where it goes. Its instruments with an output of their own join it now, for
                   whoever wants the whole player: the meters, a solo, its recorded file, a sidechain. */
                if (directUsed) for (int c = 0; c < 2; ++c) own.addFrom (c, 0, directMix, c, 0, n);
                const float whole = own.getMagnitude (0, n);
                notePeak (rt->prePeak, whole * jmax (deskPreFrom, deskPreTo));
                notePeak (rt->chanPeak, whole * jmax (from, to));
                if (recordInputs >= 0)      // each input on its own, ahead of its fader
                    recorder.writeAudio (recordInputs + (int) (&rt - runtimes.data()), own.getReadPointer (0), own.getReadPointer (1), 1.0f, n);
                if (soloListen && rt->solo.load (std::memory_order_relaxed))
                {
                    soloMix.addFrom (0, 0, own, 0, 0, n);
                    soloMix.addFrom (1, 0, own, 1, 0, n);
                }
                for (int c = 0; c < 2; ++c) deskPanFrom[c] = deskPanTo[c] = 1.0f;
                deskFrom = deskTo = deskPreFrom = deskPreTo = 1.0f;
                for (int k = 0; k < Setup::maxSends; ++k) chanSendFrom[k] = chanSendTo[k] = 0.0f;
                continue;
            }
            float* busOut[2] = { outputs[(size_t) idx]->mix.getWritePointer (0), outputs[(size_t) idx]->mix.getWritePointer (1) };
            processInput (*rt, busOut, 2, n, panicNow);
            deskFrom = deskTo = deskPreFrom = deskPreTo = 1.0f;
            for (int k = 0; k < Setup::maxSends; ++k) chanSendFrom[k] = chanSendTo[k] = 0.0f;
        }

        /* The shared instruments, once each, after every input has sent them
           its notes for this block: on the first output, like the backing
           track's own sound would be. */
        if (! outputs.empty())
        {
            static const MidiBuffer none;
            const bool apart = tapMix.getNumSamples() >= n;
            if (! sharedRun && ! sharedRuntimes.empty())
            {
                for (auto& sh : sharedRuntimes)
                {
                    if (! sh->begun)
                    {
                        sh->received.clear();
                        sh->received.swapWith (sh->sentMidi);
                    }
                    startProgram (*sh, none, &sh->received, nullptr, nullptr, n, panicNow, false);
                }
                runWave (n, inputsDeadline, [this] (Wave& w) { bool all = true; for (auto& sh : sharedRuntimes) all = stepProgram (*sh, w) && all; return all; });
            }
            for (auto& sh : sharedRuntimes)
            {
                // At the level of the channels playing it; with none of them playing (a tail), where it was
                const auto desk = sh->deskGlide.to (sh->feedGain >= 0.0f ? sh->feedGain : sh->deskGlide.was >= 0.0f ? sh->deskGlide.was : 1.0f);
                deskFrom = desk.from; deskTo = desk.to;
                for (int m = 0; m < maxMonitorOutputs; ++m)
                {
                    const auto g = m < (int) outputs.size() ? outputs[(size_t) m]->trackStep : Glide::Step { 0.0f, 0.0f };
                    tapFrom[m] = g.from; tapTo[m] = g.to;
                }
                tapping = monitors;
                float* busOut[2] = { outputs[0]->mix.getWritePointer (0), outputs[0]->mix.getWritePointer (1) };
                if (apart) { tapMix.clear (0, n); busOut[0] = tapMix.getWritePointer (0); busOut[1] = tapMix.getWritePointer (1); }
                finishProgram (*sh, busOut, 2, n);
                noteSounding (*sh, n);
                tapping = false;
                deskFrom = deskTo = 1.0f;
                if (! apart) continue;
                for (int c = 0; c < 2; ++c) outputs[0]->mix.addFromWithRamp (c, 0, tapMix.getReadPointer (c), n, desk.from, desk.to);
                if (soloListen && sh->feedSolo)
                    for (int c = 0; c < 2; ++c) soloMix.addFrom (c, 0, tapMix, c, 0, n);
                // With the backing track in a monitor mix: they are the band's, not one player's
                if (monitors) toMonitors (tapMix, 0, [] (OutputRuntime& mon, int) { return mon.trackStep; });
            }
        }

        static const MidiBuffer noMidi;
        /* The send effects, once every sound has sent them this block: each
           through its chain onto its output, ahead of the master effects. All
           their chains at once, and then they are mixed in their order. */
        if (! outputs.empty() && ! sends.empty())
        {
            for (auto& sd : sends)
            {
                sd->view.setDataToReferTo (sd->mix.getArrayOfWritePointers(), 2, n);
                sd->run.start (sd->chain.effects, noMidi, sd->view);
            }
            const size_t count = jmin (sends.size(), (size_t) Setup::maxSends), together = oneAtATime ? 1 : count;
            for (size_t from = 0; from < count; from += together)
                runWave (n, sendsDeadline, [this, from, together] (Wave& w)
                {
                    bool all = true;
                    for (size_t k = from; k < from + together; ++k) all = stepChain (sends[k]->run, w) && all;
                    return all;
                });
        }
        for (size_t k = 0; k < sends.size() && k < (size_t) Setup::maxSends; ++k)
        {
            auto& sd = sends[k];
            if (outputs.empty()) break;
            /* No effect on it that is running -- none at all, switched off, or not loaded -- and nothing comes
               back: what a send is given is the sound itself again, which would only make it louder. */
            const auto& own = sd->chain.effects;
            const bool sounds = std::any_of (own.begin(), own.end(), [] (const auto& fx) { return fx->alive() && ! fx->bypassed.load (std::memory_order_relaxed); });
            const auto on = sd->onGlide.to (sounds ? 1.0f : 0.0f);      // back on, it comes up over a block
            if (! sounds) continue;
            auto& view = sd->view;
            int o = sd->output.load (std::memory_order_relaxed);
            if (o < 0 || o >= (int) outputs.size()) o = 0;
            auto g = sd->gainGlide.to (sd->gain.load (std::memory_order_relaxed));
            g.from *= on.from; g.to *= on.to;
            notePeak (sd->peak, view.getMagnitude (0, n) * jmax (g.from, g.to));
            outputs[(size_t) o]->mix.addFromWithRamp (0, 0, view.getReadPointer (0), n, g.from, g.to);
            outputs[(size_t) o]->mix.addFromWithRamp (1, 0, view.getReadPointer (1), n, g.from, g.to);
            // The monitor mixes ahead of the return's fader, each at its own level: moving it in the house moves nobody's ears
            if (monitors) toMonitors (view, o, [k] (OutputRuntime& mon, int) { return mon.monSendGlide[k].to (mon.monSend[k].load (std::memory_order_relaxed)); }, on.from, on.to);
        }
        /* The outputs' own effects, all at once as well -- but the first output ahead of the
           others while one of them plays the house: it is the first one's finished sound. */
        const bool houseHeard = std::any_of (outputs.begin(), outputs.end(), [] (const auto& o)
            { return o->houseGlide.was > 0.0f || (o->hearsHouse.load (std::memory_order_relaxed) && o->monitor.load (std::memory_order_relaxed)); });
        auto startOutput = [&] (int outIndex)
        {
            auto& out = *outputs[(size_t) outIndex];
            auto& view = out.view;
            view.setDataToReferTo (out.mix.getArrayOfWritePointers(), 2, n);
            // In place of what it holds, crossed over within the block so the switch is not a click
            auto instead = [&] (Glide& fade, bool on, const AudioBuffer<float>* what)
            {
                if (fade.was < 0.0f) fade.was = 0.0f;
                const auto f = fade.to (on ? 1.0f : 0.0f);
                if (f.from <= 0.0f && f.to <= 0.0f) return;
                view.applyGainRamp (0, n, 1.0f - f.from, 1.0f - f.to);
                if (what != nullptr) for (int c = 0; c < 2; ++c) view.addFromWithRamp (c, 0, what->getReadPointer (c), n, f.from, f.to);
            };
            // A monitor mix listening to the house: what the first output just sent, in place of its own mix
            instead (out.houseGlide, outIndex > 0 && out.hearsHouse.load (std::memory_order_relaxed) && out.monitor.load (std::memory_order_relaxed) && houseMix.getNumSamples() >= n, &houseMix);
            // The listening output, while anything is soloed: those channels and nothing else, the house included
            instead (out.soloGlide, soloListen && outIndex == soloTo, soloListen ? &soloMix : nullptr);
            out.run.start (out.chain.effects, noMidi, view);
        };
        size_t outputsRun = 0;
        for (auto& o : outputs)
        {
            const int outIndex = (int) (&o - outputs.data());
            if ((size_t) outIndex >= outputsRun)
            {
                const auto from = outputsRun;
                outputsRun = (houseHeard && from == 0) || oneAtATime ? from + 1 : outputs.size();
                for (size_t k = from; k < outputsRun; ++k) startOutput ((int) k);
                runWave (n, blockDeadline, [this, from, outputsRun] (Wave& w)
                {
                    bool all = true;
                    for (size_t k = from; k < outputsRun; ++k) all = stepChain (outputs[k]->run, w) && all;
                    return all;
                });
            }
            auto& view = o->view;
            const auto volume = o->gainGlide.to (o->gain.load (std::memory_order_relaxed));
            if (volume.from == volume.to) view.applyGain (volume.to); else view.applyGainRamp (0, n, volume.from, volume.to);
            constexpr float g = 1.0f;               // the view is at its volume from here on
            if (outIndex == 0 && houseMix.getNumSamples() >= n)
            {
                houseMix.copyFrom (0, 0, view.getReadPointer (0), n, g);
                houseMix.copyFrom (1, 0, view.getReadPointer (1), n, g);
            }
            notePeak (o->peak, view.getMagnitude (0, n) * g);
            {
                // The main window's meter: each side as it leaves, falling 20 dB a second
                auto side = [&] (int ch) { const float p = view.getMagnitude (ch, 0, n) * g; return std::isfinite (p) ? p : 1.0f; };
                const float pl = side (0), pr = side (1);
                const float fall = std::exp (-2.3026f * (float) n / (float) jmax (1.0, sampleRate));
                o->levelL.store (jmax (pl, o->levelL.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed);
                o->levelR.store (jmax (pr, o->levelR.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed);
                if (pl >= 0.999f || pr >= 0.999f) o->clipMs.store (Time::getMillisecondCounter(), std::memory_order_relaxed);
            }
            const int l = o->left.load (std::memory_order_relaxed);
            const int r = o->right.load (std::memory_order_relaxed);
            if (l >= 0 && l < numOut && chunk[l] != nullptr) FloatVectorOperations::addWithMultiply (chunk[l], view.getReadPointer (0), g, n);
            if (r >= 0 && r < numOut && chunk[r] != nullptr) FloatVectorOperations::addWithMultiply (chunk[r], view.getReadPointer (1), g, n);
            recorder.writeAudio ((int) (&o - outputs.data()), view.getReadPointer (0), view.getReadPointer (1), g, n);
        }
        panicNow = false;
    }
    warmIdleSounds (numSamples);
    guardOutputs (out, numOut, numSamples);
}

/* A sound that is loaded and waiting -- the next song's piano -- is given a
   block of silence to work on every second or so, and nobody waits for it.
   Left untouched since it was loaded, a plugin did its first real work on the
   first note of its song: memory to fetch, threads to wake, and that block
   came late -- a click on the downbeat, once per song a night. This way the
   first note finds it as ready as the hundredth. One sound per turn, a turn
   every fiftieth of a second, in order; what it makes is never listened to.
   STAGERIG_NO_WARM=1 turns it off, for comparing. */
void Engine::warmIdleSounds (int numSamples)
{
    static const bool off = std::getenv ("STAGERIG_NO_WARM") != nullptr;
    if (off || sampleRate <= 0.0) return;
    warmSamples += numSamples;
    if (warmSamples < (int) (sampleRate * 0.02)) return;
    warmSamples = 0;

    int idle = 0;
    ProgramRuntime* pick = nullptr;
    for (auto& in : runtimes)
        for (auto& [p, rt] : in->loaded)
        {
            if (rt.get() == in->active || rt->lent || in->isReleasing (rt.get())) continue;
            if (idle++ == warmCursor) pick = rt.get();
        }
    if (pick == nullptr) { warmCursor = 0; return; }
    ++warmCursor;

    static const MidiBuffer nothing;
    const int n = jmin (numSamples, jmax (1, blockSize));
    auto warm = [&] (PluginNode& node)
    {
        if (node.loading.load (std::memory_order_relaxed) || node.plugin == nullptr || ! node.plugin->isAlive()) return;
        node.plugin->beginProcess (nullptr, nullptr, nothing, n);
    };
    for (auto& slot : pick->slots)
    {
        warm (*slot);
        for (auto& fx : slot->effects) warm (*fx);
    }
    for (auto& fx : pick->effects) warm (*fx);
}

void Engine::guardOutputs (float* const* out, int numOut, int numSamples)
{
    const float release = 1.0f - std::exp (-1.0f / (float) (0.1 * jmax (8000.0, sampleRate)));
    bool limited = false, silenced = false;
    for (int c = 0; c < jmin (numOut, 32); ++c)
    {
        float* d = out[c];
        if (d == nullptr) continue;
        float g = guardGain[c];
        for (int i = 0; i < numSamples; ++i)
        {
            float x = d[i];
            if (! std::isfinite (x)) { x = 0.0f; silenced = true; }
            if (g < 1.0f) g = g > 0.9999f ? 1.0f : g + (1.0f - g) * release;      // let go first...
            const float a = std::abs (x);
            if (a * g > safetyCeiling) { g = safetyCeiling / a; limited = true; } // ...then never over
            d[i] = x * g;
        }
        guardGain[c] = g;
    }
    if (limited)  guardLimited.fetch_add (1, std::memory_order_relaxed);
    if (silenced) guardSilenced.fetch_add (1, std::memory_order_relaxed);
}

/* An input's block in three steps, so that every input's plugins work at the
   same time, each in its own process: beginInput gathers its MIDI, hears an
   audio input's signal and starts its sound's instruments; runInputs takes all
   the inputs' instruments and effects through together; processInput mixes what
   came out, one input after another. Nothing in the first step waits for a
   plugin but a sound's MIDI effects. */
void Engine::beginInput (InputRuntime& in, const float* const* audioIn, int numIn, int numSamples, bool panicNow)
{
    in.block.clear();
    in.collector.removeNextBlockOfMessages (in.block, numSamples);
    if (in.deviceLost.exchange (false, std::memory_order_acq_rel))
    {
        // Its keyboard went away mid-note: every note and pedal it held is let go, here and in a tail.
        std::memset (in.noteShift, 0, sizeof (in.noteShift));
        in.shiftedHeld = 0;
        if (in.active != nullptr) in.active->needsNotesOff = true;
        for (auto* p : in.releasing) p->needsNotesOff = true;
    }
    if (const bool muted = in.notesMuted.load (std::memory_order_relaxed) && ! in.audio.load (std::memory_order_relaxed)
                           && ! in.track.load (std::memory_order_relaxed); muted || in.wasMuted)
    {
        /* Muted: the keys' new notes go no further. What they were holding is
           let go as the mute comes on; pedals, knobs and program changes pass. */
        if (muted && ! in.wasMuted)
        {
            if (in.active != nullptr) in.active->needsNotesOff = true;
            for (auto* p : in.releasing) p->needsNotesOff = true;
        }
        in.wasMuted = muted;
        if (muted)
        {
            in.holdBlock.clear();
            for (const auto meta : in.block)
                if (const auto m = meta.getMessage(); ! m.isNoteOn())
                    in.holdBlock.addEvent (meta.data, meta.numBytes, meta.samplePosition);
            in.block.swapWith (in.holdBlock);
        }
    }
    if (! in.trackMidi.isEmpty())
    {
        // The songs' MIDI files, every channel as the file has it: the slots sort them out.
        in.block.addEvents (in.trackMidi, 0, -1, 0);
        in.trackMidi.clear();
    }
    /* The transpose: the keys shifted on the way in -- never the backing
       track, whose parts are its own, and never an audio input. A note held
       across a change is let go at the key it started on. */
    if (! in.track.load (std::memory_order_relaxed) && ! in.audio.load (std::memory_order_relaxed))
    {
        if (panicNow) { std::memset (in.noteShift, 0, sizeof (in.noteShift)); in.shiftedHeld = 0; }
        const int t = liveTranspose.load (std::memory_order_relaxed);
        if (t != 0 || in.shiftedHeld > 0)
        {
            in.shifted.clear();
            for (const auto meta : in.block)
            {
                auto m = meta.getMessage();
                const int c = m.getChannel() - 1;
                if (c >= 0 && c < 16 && m.isNoteOn())
                {
                    const int k = m.getNoteNumber(), nk = k + t;
                    if (nk < 0 || nk > 127) continue;
                    if (in.noteShift[c][k] != 0) --in.shiftedHeld;     // retriggered while held: the old shift is forgotten
                    in.noteShift[c][k] = (int8_t) t;
                    if (t != 0) ++in.shiftedHeld;
                    m.setNoteNumber (nk);
                }
                else if (c >= 0 && c < 16 && m.isNoteOff())
                {
                    const int k = m.getNoteNumber(), s = in.noteShift[c][k];
                    if (s != 0) { --in.shiftedHeld; in.noteShift[c][k] = 0; }
                    m.setNoteNumber (jlimit (0, 127, k + s));
                }
                in.shifted.addEvent (m, meta.samplePosition);
            }
            in.block.swapWith (in.shifted);
        }
    }

    // The looper: records what the keys just played, or plays it round. Not for the track or an audio input.
    if (! in.track.load (std::memory_order_relaxed) && ! in.audio.load (std::memory_order_relaxed))
        loopProcess (in, numSamples, panicNow);

    /* A keyboard's notes, kept for a microphone that hears them; and a
       microphone hearing a keyboard's. Inputs play in turn, so one listed
       before its keyboard hears the keys a block late -- a few milliseconds --
       and every block's notes are heard exactly once either way. */
    if (in.audio.load (std::memory_order_relaxed))
    {
        in.heardNotes.clear();
        const int from = in.notesFrom.load (std::memory_order_relaxed);
        if (from >= 0 && from < (int) runtimes.size() && runtimes[(size_t) from].get() != &in)
        {
            for (const auto meta : runtimes[(size_t) from]->notesOut)
                in.heardNotes.addEvent (meta.data, meta.numBytes, jlimit (0, jmax (0, numSamples - 1), meta.samplePosition));
            if (panicNow) for (int c = 1; c <= 16; ++c) in.heardNotes.addEvent (MidiMessage::allNotesOff (c), 0);
            in.block.addEvents (in.heardNotes, 0, -1, 0);
        }
    }
    else if (! in.track.load (std::memory_order_relaxed))
    {
        in.notesOut.clear();
        for (const auto meta : in.block)
        {
            const auto m = meta.getMessage();
            // ...and its two wheels, which the Vocoder's lead sound bends and shakes with
            if (m.isNoteOnOrOff() || m.isSustainPedalOn() || m.isSustainPedalOff() || m.isAllNotesOff() || m.isAllSoundOff()
                || m.isPitchWheel() || m.isControllerOfType (1))
                in.notesOut.addEvent (meta.data, meta.numBytes, meta.samplePosition);
        }
        if (panicNow) in.notesOut.addEvent (MidiMessage::allNotesOff (1), 0);
    }

    /* Another input's "its sounds" slot sent these, already on the channel
       they play on (see the sending side). Kept apart from the keys' own
       MIDI: played, never passed on to a third input. What was sent to the
       program that is current is the input's; what was sent to a program
       lent by name is that program's. */
    auto receive = [] (MidiBuffer& sent, MidiBuffer& received)
    {
        received.clear();
        received.swapWith (sent);
    };
    receive (in.sentMidi, in.received);
    for (auto& [p, rt] : in.loaded)
        if (rt.get() != in.active) receive (rt->sentMidi, rt->received);
    /* Sent to a microphone -- a part of the backing track's MIDI file, or a
       keyboard's sound -- they are notes it hears, as a keyboard's it
       follows are: its Harmony or Vocoder plays from them. */
    if (in.audio.load (std::memory_order_relaxed) && ! in.received.isEmpty())
    {
        for (const auto meta : in.received)
        {
            const auto m = meta.getMessage();
            if (! (m.isNoteOnOrOff() || m.isSustainPedalOn() || m.isSustainPedalOff() || m.isAllNotesOff() || m.isAllSoundOff()
                   || m.isPitchWheel() || m.isControllerOfType (1))) continue;
            const int pos = jlimit (0, jmax (0, numSamples - 1), meta.samplePosition);
            in.heardNotes.addEvent (meta.data, meta.numBytes, pos);
            in.block.addEvent (meta.data, meta.numBytes, pos);
        }
        in.received.clear();
    }

    /* The input's own effects. Their mappings come first, on the keys' own
       MIDI, and what they take for themselves goes no further. */
    ProgramRuntime* rack = in.rack != nullptr && (! in.rack->effects.empty() || ! in.rack->mappings.empty()) ? in.rack.get() : nullptr;
    if (rack != nullptr && ! rack->mappings.empty())
    {
        in.rackPassed.clear();
        for (const auto meta : in.block)
        {
            const auto m = meta.getMessage();
            if (! applyMappings (*rack, m)) in.rackPassed.addEvent (m, meta.samplePosition);
        }
        in.block.swapWith (in.rackPassed);
    }

    /* An audio input's signal goes to the program that is current. One left
       behind by a change gets silence instead and rings out: a delay or
       reverb finishing is the tail, exactly as a released note is. */
    const float* inL = nullptr;
    const float* inR = nullptr;
    if (in.audio.load (std::memory_order_relaxed))
    {
        const int l = in.audioLeft.load (std::memory_order_relaxed);
        const int r = in.audioRight.load (std::memory_order_relaxed);
        if (l >= 0 && l < numIn) inL = audioIn[l];
        if (r >= 0 && r < numIn) inR = audioIn[r];
        if (inL == nullptr) inL = inR;          // a stale left channel: at least pass something

        // Its chords, heard, for an input that follows them
        if (in.chords != nullptr)
        {
            in.notesOut.clear();
            if (in.chordsWanted.load (std::memory_order_relaxed))
            {
                if (in.chordsRate != sampleRate) { in.chords->prepare (sampleRate); in.chordsRate = sampleRate; }
                if (inL != nullptr) in.chords->process (inL, inR != inL ? inR : nullptr, numSamples, in.notesOut);
                if (panicNow) in.chords->letGo (in.notesOut);
            }
            else if (in.chords->root() >= 0) in.chords->letGo (in.notesOut);
        }

        /* Its notches, ahead of everything: the ring cut where it comes in, so the
           house and every monitor mix are rid of it. And what is left, kept for the
           feedback finder while it listens. */
        if (const int notches = in.numNotches.load (std::memory_order_relaxed); notches > 0 && inL != nullptr && in.notchBuf.getNumSamples() >= numSamples)
        {
            const bool two = inR != nullptr && inR != inL;
            in.notchBuf.copyFrom (0, 0, inL, numSamples);
            if (two) in.notchBuf.copyFrom (1, 0, inR, numSamples);
            for (int k = 0; k < notches; ++k)
            {
                in.notch[k][0].processSamples (in.notchBuf.getWritePointer (0), numSamples);
                if (two) in.notch[k][1].processSamples (in.notchBuf.getWritePointer (1), numSamples);
            }
            inL = in.notchBuf.getReadPointer (0);
            inR = two ? in.notchBuf.getReadPointer (1) : (inR != nullptr ? inL : nullptr);
        }
        if (findFeedback.load (std::memory_order_relaxed) && inL != nullptr)
        {
            auto w = in.ringWritten.load (std::memory_order_relaxed);
            const bool two = inR != nullptr && inR != inL;
            for (int i = 0; i < numSamples; ++i)
                in.ring[(size_t) ((w + (uint32_t) i) % (uint32_t) InputRuntime::ringSize)] = two ? 0.5f * (inL[i] + inR[i]) : inL[i];
            in.ringWritten.store (w + (uint32_t) numSamples, std::memory_order_release);
        }

        // The meter: what arrives, before the program's trim.
        if (inL != nullptr)
        {
            auto peakOf = [numSamples] (const float* p)
            {
                const auto mm = FloatVectorOperations::findMinAndMax (p, numSamples);
                const float peak = jmax (std::abs (mm.getStart()), std::abs (mm.getEnd()));
                return std::isfinite (peak) ? peak : 1.0f;      // garbage reads as clipping, never sticks at infinity
            };
            const float pl = peakOf (inL);
            const float pr = inR != nullptr ? peakOf (inR) : pl;
            const float fall = std::exp (-2.3026f * (float) numSamples / (float) jmax (1.0, sampleRate));   // 20 dB per second
            in.levelL.store (jmax (pl, in.levelL.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed);
            in.levelR.store (jmax (pr, in.levelR.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed);
            if (pl >= 0.999f || pr >= 0.999f)
                in.clipMs.store (Time::getMillisecondCounter(), std::memory_order_relaxed);
        }

        // The tuner hears what arrives; muted, the sound hears nothing while it does.
        if (in.tuning.load (std::memory_order_relaxed) && inL != nullptr)
        {
            auto w = tunerWritten.load (std::memory_order_relaxed);
            for (int i = 0; i < numSamples; ++i)
                tunerRing[(size_t) ((w + (uint32_t) i) % (uint32_t) tunerRingSize)] = inL[i];
            tunerWritten.store (w + (uint32_t) numSamples, std::memory_order_release);
            if (in.tuneMuted.load (std::memory_order_relaxed)) inL = inR = nullptr;
        }
    }

    in.sigL = inL;
    in.sigR = inR;
    in.begun = true;
    /* The sound's instruments start now, ahead of the input's own effects and
       of every other input's: they need only the notes. */
    const bool fromTrack = in.track.load (std::memory_order_relaxed);
    if (in.active != nullptr)
        beginProgram (*in.active, in.block, &in.received, numSamples, panicNow, fromTrack);

    /* The sounds just left, still ringing: begun here as well, so that what
       they let go of -- on a shared instrument, on another keyboard's sound --
       goes out in the block of the change, and never after the new sound's
       first notes. */
    static const MidiBuffer emptyMidi;
    bool holdBlockBuilt = false;
    for (auto* p : in.releasing)
    {
        const MidiBuffer* midi = &emptyMidi;
        if (p->holding)
        {
            // Everything but new notes: the note-offs and pedal it is waiting for, and the wheels.
            if (! holdBlockBuilt)
            {
                in.holdBlock.clear();
                for (const auto meta : in.block)
                    if (const auto m = meta.getMessage(); ! m.isNoteOn())
                        in.holdBlock.addEvent (m, meta.samplePosition);
                holdBlockBuilt = true;
            }
            midi = &in.holdBlock;
        }
        /* What another keyboard was playing on this keyboard's sound of the
           moment is held here too: its release arrives addressed to "the
           current sound", which is now the next one. The sound left holding
           hears it as well, or it would wait for that key for ever. */
        if (p->holding)
            for (const auto meta : in.received)
                if (const auto m = meta.getMessage(); ! m.isNoteOn())
                    p->received.addEvent (m, meta.samplePosition);
        beginProgram (*p, *midi, &p->received, numSamples, panicNow, fromTrack);
    }
}

/** Audio thread: the input's plugins given this block's work: its sounds, and its own effects where they come first. */
void Engine::startInput (InputRuntime& in, const float* const* audioIn, int numIn, int numSamples, bool panicNow)
{
    if (! in.begun) beginInput (in, audioIn, numIn, numSamples, panicNow);
    in.begun = false;
    in.playing.clear();
    static const MidiBuffer emptyMidi;

    /* The input's effects: an audio input's signal goes through them first,
       and the sound gets what comes out (a gate before the amp). A keyboard's
       sounds are gathered instead, and go through them at the end. */
    const bool rackEffects = in.rack != nullptr && ! in.rack->effects.empty() && in.rackSound.getNumSamples() >= numSamples;
    in.rackStarted = false;
    in.rackPlace = ! rackEffects ? InputRuntime::Rack::none
                 : ! in.audio.load (std::memory_order_relaxed) ? InputRuntime::Rack::last
                 : in.sigL != nullptr ? InputRuntime::Rack::first : InputRuntime::Rack::none;
    if (in.rackPlace == InputRuntime::Rack::first)
    {
        startProgram (*in.rack, in.heardNotes, nullptr, in.sigL, in.sigR, numSamples, panicNow, false);
        in.rackStarted = true;
    }

    const bool fromTrack = in.track.load (std::memory_order_relaxed);
    if (in.active != nullptr)
    {
        startProgram (*in.active, in.block, &in.received, in.sigL, in.sigR, numSamples, panicNow, fromTrack);
        in.active->signalReady = in.rackPlace != InputRuntime::Rack::first;
        in.playing.push_back (in.active);
    }
    for (auto* p : in.releasing)
    {
        startProgram (*p, emptyMidi, &p->received, nullptr, nullptr, numSamples, panicNow, fromTrack);
        in.playing.push_back (p);
    }
    /* The programs lent to other inputs play on, beside the current one,
       hearing only what was sent to them: a MIDI file's part on "Upper:
       Strings" while Upper's keys are on the piano. */
    for (auto& [p, rt] : in.loaded)
        if (rt->lent && rt.get() != in.active && ! in.isReleasing (rt.get()))
        {
            startProgram (*rt, emptyMidi, &rt->received, nullptr, nullptr, numSamples, panicNow, false);
            in.playing.push_back (rt.get());
        }
}

/** Audio thread: takes the input as far as it can go without waiting. True when all its plugins have played. */
bool Engine::stepInput (InputRuntime& in, Wave& w)
{
    if (in.rackPlace == InputRuntime::Rack::first && in.active != nullptr && ! in.active->signalReady)
    {
        if (stepProgram (*in.rack, w))
        {
            in.active->signalL = in.rack->view.getReadPointer (0);
            in.active->signalR = in.rack->view.getReadPointer (1);
            in.active->signalReady = true;
        }
    }
    else if (in.rackPlace == InputRuntime::Rack::first && ! stepProgram (*in.rack, w)) return false;

    bool all = true;
    for (auto* p : in.playing) all = stepProgram (*p, w) && all;
    if (! all) return false;
    if (in.rackPlace != InputRuntime::Rack::last) return true;
    if (! in.rackStarted)
    {
        static const MidiBuffer emptyMidi;
        for (int c = 0; c < 2; ++c)
        {
            FloatVectorOperations::clear (in.rackSound.getWritePointer (c), w.numSamples);
            for (auto* p : in.playing) in.rackSound.addFrom (c, 0, p->view, c, 0, w.numSamples);
        }
        startProgram (*in.rack, emptyMidi, nullptr, in.rackSound.getReadPointer (0), in.rackSound.getReadPointer (1), w.numSamples, panicThisBlock, false);
        in.rackStarted = w.moved = true;
    }
    return stepProgram (*in.rack, w);
}

/* An input whose effects listen (sidechain) to one before it has to wait for that one's
   finished sound: it, and whoever follows it, go in the next round. Listening to one
   after it, it hears the block before, as it always did. */
bool Engine::hearsInput (const ProgramRuntime& prog, int from, int to)
{
    auto any = [from, to] (const std::vector<std::unique_ptr<EffectRuntime>>& chain)
    {
        for (auto& fx : chain)
            if (const int source = fx->sidechain.load (std::memory_order_relaxed); source >= from && source < to) return true;
        return false;
    };
    if (any (prog.effects)) return true;
    for (auto& slot : prog.slots) if (any (slot->effects)) return true;
    return false;
}

/** Audio thread: plays the plugins of input `first` and of as many after it as can go side by side -- and, when that is
    all of them, the shared instruments' (`sharedToo`). Returns the first input that was not played. */
size_t Engine::runInputs (size_t first, const float* const* audioIn, int numIn, int numSamples, bool panicNow, bool oneAtATime, bool& sharedToo)
{
    panicThisBlock = panicNow;
    size_t last = first;
    do startInput (*runtimes[last++], audioIn, numIn, numSamples, panicNow);
    while (last < runtimes.size() && ! oneAtATime && ! inputHearsInput (*runtimes[last], (int) first, (int) last));

    sharedToo = last == runtimes.size() && ! oneAtATime && ! sharedRuntimes.empty();
    for (auto& sh : sharedRuntimes) sharedToo = sharedToo && sh->begun && ! hearsInput (*sh, (int) first, (int) last);
    if (sharedToo)
    {
        static const MidiBuffer none;
        for (auto& sh : sharedRuntimes) startProgram (*sh, none, &sh->received, nullptr, nullptr, numSamples, panicNow, false);
    }
    const bool withShared = sharedToo;
    runWave (numSamples, inputsDeadline, [this, first, last, withShared] (Wave& w)
    {
        bool all = true;
        for (size_t i = first; i < last; ++i) all = stepInput (*runtimes[i], w) && all;
        if (withShared) for (auto& sh : sharedRuntimes) all = stepProgram (*sh, w) && all;
        return all;
    });
    return last;
}

bool Engine::inputHearsInput (const InputRuntime& in, int from, int to)
{
    if (in.rack != nullptr && hearsInput (*in.rack, from, to)) return true;
    for (auto& [p, rt] : in.loaded)
        if ((rt.get() == in.active || rt->lent || in.isReleasing (rt.get())) && hearsInput (*rt, from, to)) return true;
    return false;
}

/* Goes round everything in `step` until all of it is through. A turn in which nothing got
   further waits for the plugin that was asked first; should that one take its time, a
   moment on each in turn, so one stuck plugin holds up its own chain and no other. */
template <typename Step>
void Engine::runWave (int numSamples, const timespec& deadline, Step&& step)
{
    Wave w;
    w.numSamples = numSamples;
    w.deadline = deadline;
    auto passed = [] (const timespec& now, const timespec& t) { return now.tv_sec > t.tv_sec || (now.tv_sec == t.tv_sec && now.tv_nsec >= t.tv_nsec); };
    int turn = 0;
    for (;;)
    {
        timespec now {};
        ::clock_gettime (CLOCK_MONOTONIC, &now);
        w.instrumentsLate = passed (now, instrumentDeadline);
        w.effectsLate = passed (now, deadline);
        w.moved = false;
        w.numPending = 0;
        if (step (w)) return;
        w.first = false;
        if (w.moved) continue;
        if (w.numPending == 0) return;           // cannot be: nobody to wait for, and not through
        auto until = w.instrumentsLate ? deadline : instrumentDeadline;
        if (w.numPending > 1)
        {
            constexpr long moment = 50000;       // nanoseconds
            timespec soon = now;
            if ((soon.tv_nsec += moment) >= 1000000000L) { soon.tv_nsec -= 1000000000L; ++soon.tv_sec; }
            if (! passed (soon, until)) until = soon;
        }
        if (w.pending[turn % w.numPending]->waitForBlock (until)) turn = 0; else ++turn;
    }
}

void Engine::markSounding()
{
    lastSoundMs.store (jmax ((uint32) 1, Time::getMillisecondCounter()), std::memory_order_relaxed);
}

/** Audio thread: a sound that has played this block: whether the autosave should wait for it (getQuietMs, countsAsPlaying). */
void Engine::noteSounding (const ProgramRuntime& prog, int numSamples)
{
    const auto now = Time::getMillisecondCounter();
    if (prog.anythingHeld()) { lastHeldMs = now; markSounding(); return; }

    float peak = 0.0f;
    auto listen = [&peak, numSamples] (const AudioBuffer<float>& b)
    {
        if (b.getNumChannels() > 0 && b.getNumSamples() >= numSamples) peak = jmax (peak, b.getMagnitude (0, numSamples));
    };
    listen (prog.view);
    for (auto& s : prog.slots) if (s->sounds && s->goesTo >= 0) listen (s->stereo);       // on an output of its own: not in the sound's mix
    if (countsAsPlaying (false, peak, lastHeldMs == 0 ? -1 : (int64) (now - lastHeldMs))) markSounding();
}

/** Audio thread: an input whose plugins have played: its sounds to where they go, in the order the inputs are in. */
void Engine::processInput (InputRuntime& in, float* const* out, int numOut, int numSamples, bool panicNow)
{
    const bool gathered = in.rackPlace == InputRuntime::Rack::last;
    if (in.rackPlace == InputRuntime::Rack::first) finishProgram (*in.rack, nullptr, 0, numSamples);
    for (auto* p : in.playing) finishProgram (*p, out, gathered ? 0 : numOut, numSamples);
    if (gathered) finishProgram (*in.rack, out, numOut, numSamples);
    // Not an audio input's: an open microphone is never silent.
    if (! in.audio.load (std::memory_order_relaxed))
    {
        for (auto* p : in.playing) noteSounding (*p, numSamples);
        if (gathered) noteSounding (*in.rack, numSamples);
    }

    for (auto it = in.releasing.begin(); it != in.releasing.end();)
    {
        auto* p = *it;
        if (p->holding && ! panicNow && p->anythingHeld()) { ++it; continue; }    // still held: the tail waits
        p->holding = false;
        p->releaseSamplesLeft -= numSamples;
        if (p->releaseSamplesLeft <= 0 || panicNow)
            it = in.releasing.erase (it);
        else
            ++it;
    }
}

static inline float normalisedValueOf (const MidiMessage& m, MappingDef::Source s, const ExactValues* exact)
{
    if (exact != nullptr)
        if (const float e = exact->read (m); e >= 0.0f) return e;
    switch (s)
    {
        case MappingDef::Source::CC:              return m.getControllerValue() / 127.0f;
        case MappingDef::Source::PitchBend:       return m.getPitchWheelValue() / 16383.0f;
        case MappingDef::Source::ChannelPressure: return m.getChannelPressureValue() / 127.0f;
    }
    return 0.0f;
}

static inline bool mappingMatches (const MappingDef& d, const MidiMessage& m)
{
    switch (d.source)
    {
        case MappingDef::Source::CC:              return m.isController() && m.getControllerNumber() == d.number;
        case MappingDef::Source::PitchBend:       return m.isPitchWheel();
        case MappingDef::Source::ChannelPressure: return m.isChannelPressure();
    }
    return false;
}

static void addNotesOff (MidiBuffer& midi, bool allSoundOff)
{
    for (int ch = 1; ch <= 16; ++ch)
    {
        midi.addEvent (MidiMessage::controllerEvent (ch, 64, 0), 0);   // sustain off
        midi.addEvent (MidiMessage::allNotesOff (ch), 0);
        if (allSoundOff)
            midi.addEvent (MidiMessage::allSoundOff (ch), 0);
    }
}

/* An input processed earlier in the block is heard this block; one processed
   later, from the block before -- a few milliseconds, which a compressor's
   attack does not notice. */
bool Engine::sidechainFor (int source, int numSamples, const float*& left, const float*& right) const
{
    if (source == EffectDef::sidechainTrack)
    {
        if (trackSide.getNumSamples() < numSamples) return false;
        left = trackSide.getReadPointer (0); right = trackSide.getReadPointer (1);
        return true;
    }
    if (source < 0 || source >= (int) runtimes.size()) return false;
    const auto& in = *runtimes[(size_t) source];
    if (in.sideSamples <= 0 || in.sideBuf.getNumSamples() < numSamples) return false;
    left = in.sideBuf.getReadPointer (0); right = in.sideBuf.getReadPointer (1);
    return true;
}

/** Audio thread: takes a chain as far as it can go without waiting. True at its end. */
bool Engine::stepChain (ChainRun& run, Wave& w)
{
    for (;;)
    {
        if (run.waiting != nullptr)
        {
            auto& plugin = *run.waiting->plugin;
            if (! w.effectsLate && ! plugin.blockReady()) { w.waitFor (plugin); return false; }
            /* Late, or stuck: the sound goes past it as it came, for this block.
               Silence here was every instrument behind an output's effect gone
               quiet for as long as one effect took to be found dead. */
            if (! plugin.finishProcess (run.sound->getWritePointer (0), run.sound->getWritePointer (1), w.deadline))
                lateBlocks.fetch_add (1);
            run.waiting = nullptr;
            w.moved = true;
        }
        if (run.at >= run.effects->size()) return true;
        auto& fx = *(*run.effects)[run.at++];
        if (! fx.alive() || fx.bypassed.load()) continue;
        const float* scL = nullptr;
        const float* scR = nullptr;
        if (const int source = fx.sidechain.load (std::memory_order_relaxed); source != EffectDef::sidechainNone)
            if (! sidechainFor (source, w.numSamples, scL, scR)) scL = scR = nullptr;
        fx.plugin->beginProcess (run.sound->getReadPointer (0), run.sound->getReadPointer (1), *run.midi, w.numSamples, scL, scR);
        run.waiting = &fx;
        w.moved = true;
    }
}

/* The notes a row gave out and its pedal, let go one by one on the channels
   they went out on -- for a row whose notes land where others play too (a
   MIDI device, another keyboard's sound): every-note-off on all sixteen
   channels there would cut what the other player is holding. */
template <typename Slot>
static void letGoSent (Slot& slot)
{
    for (int c = 0; c < 16; ++c)
    {
        for (int k = 0; k < 128; ++k)
            if (auto& sent = slot.sentAs[c][k]; sent != 0)
            {
                const int was = sent - 1;
                sent = 0;
                slot.midi.addEvent (MidiMessage::noteOff (jlimit (1, 16, was >> 7), was & 127), 0);
            }
        if ((slot.sustainSent & (1 << c)) != 0)
            slot.midi.addEvent (MidiMessage::controllerEvent (c + 1, 64, 0), 0);
    }
    slot.sustainSent = 0;
}

void Engine::runMidiChains (ProgramRuntime& prog, int numSamples, bool notesOffNow, bool panicNow)
{
    /* Block k of every slot's chain runs at once -- each processor is its own
       process, so they work in parallel, as the instruments do -- and the
       slots then hand on what came out to block k + 1. A chain of three costs
       three round trips, however many slots have one. */
    size_t depth = 0;
    for (auto& slot : prog.slots) depth = jmax (depth, slot->midiEffects.size());

    // One effect that is on: the slot's MIDI through it.
    auto runOne = [&] (SlotRuntime& slot, EffectRuntime& fx, bool ownOnly)
    {
        if (fx.builtIn != nullptr)
        {
            fx.produced.clear();
            fx.builtIn->process (slot.midi, fx.produced, numSamples, sampleRate, tempoAtomic.load (std::memory_order_relaxed));
            slot.midi.swapWith (fx.produced);
            if (notesOffNow) { fx.builtIn->reset(); if (! ownOnly) addNotesOff (slot.midi, panicNow); }
            return;
        }

        // Not running (still loading, or crashed): the notes go past it, as if bypassed.
        if (! fx.alive()) return;
        if (fx.plugin->finishProcess (nullptr, nullptr, blockDeadline, &fx.produced))
            slot.midi.swapWith (fx.produced);
        else
        {
            /* Late: what it was given goes on past it, less the note-ons
               (it has not said what to play for them) -- the note-offs
               and pedals must reach the sound, or its notes hang. */
            fx.produced.clear();
            for (const auto meta : slot.midi)
                if (! ((meta.data[0] & 0xf0) == 0x90 && meta.numBytes == 3 && meta.data[2] != 0))
                    fx.produced.addEvent (meta.data, meta.numBytes, meta.samplePosition);
            slot.midi.swapWith (fx.produced);
            lateBlocks.fetch_add (1);
        }
        /* A processor need not pass on notes-off it was given (an
           arpeggiator answers with silence, not with CC 123): what comes
           after must hear them all the same. */
        if (notesOffNow && ! ownOnly) addNotesOff (slot.midi, panicNow);
    };

    for (size_t k = 0; k < depth; ++k)
    {
        for (auto& slot : prog.slots)
            if (k < slot->midiEffects.size())
            {
                auto& fx = *slot->midiEffects[k];
                fx.bypassedNow = fx.bypassed.load();        // read once: the same answer for both halves of the block
                if (! fx.send && ! fx.bypassedNow && fx.alive())
                    fx.plugin->beginProcess (nullptr, nullptr, slot->midi, numSamples);
            }

        for (auto& slot : prog.slots)
        {
            if (k >= slot->midiEffects.size()) continue;
            auto& fx = *slot->midiEffects[k];
            /* Switched on or off with notes down: what was sounding past it
               is let go, note by note -- a chord's added notes, the
               arpeggiator's last one, and the key's own note when an effect
               that would rename its release comes on. Nothing is left
               behind; a key still down plays again when it is struck again. */
            const bool switched = fx.bypassedNow != fx.wasBypassed;
            fx.wasBypassed = fx.bypassedNow;
            /* A change of sound lets go of what this sound played. Where the
               notes land on something others play too -- a send's port, a
               MIDI device, another keyboard's sound -- that is the notes and
               pedals that went there, one by one; all-notes-off on every
               channel is for the sound's own instruments, and for Panic. */
            const bool ownOnly = notesOffNow && ! panicNow && (fx.send || slot->external || slot->isInputSlot);
            if (notesOffNow && ! ownOnly) fx.out.clear();

            if (fx.send)
            {
                const int port = fx.outPort.load (std::memory_order_relaxed);
                if ((ownOnly || (switched && fx.bypassedNow)) && port >= 0)
                    fx.out.letGo ([&] (const MidiMessage& off) { midiOuts.push (port, off, chunkStartMs); });
                if (fx.bypassedNow || port < 0) continue;
                // A copy goes out of the port; the MIDI carries on unchanged.
                const int ch = fx.sendChannel.load (std::memory_order_relaxed);
                for (const auto meta : slot->midi)
                {
                    auto mm = meta.getMessage();
                    // The sixteen channels' notes-off made for this change stay here: the port has had its own, above.
                    if (ownOnly && (mm.isAllNotesOff() || mm.isAllSoundOff() || (mm.isController() && mm.getControllerNumber() == 64 && mm.getControllerValue() < 64)))
                        continue;
                    if (ch > 0 && mm.getChannel() > 0) mm.setChannel (ch);
                    fx.out.note (mm);
                    midiOuts.push (port, mm, chunkStartMs + meta.samplePosition * 1000.0 / sampleRate);
                }
                continue;
            }

            if (switched && fx.builtIn != nullptr) fx.builtIn->reset();
            if (! fx.bypassedNow) runOne (*slot, fx, ownOnly);
            if (switched || ownOnly)
            {
                fx.produced.clear();
                fx.out.letGo ([&] (const MidiMessage& off) { fx.produced.addEvent (off, 0); });
                fx.produced.addEvents (slot->midi, 0, -1, 0);
                slot->midi.swapWith (fx.produced);
            }
            for (const auto meta : slot->midi) fx.out.note (meta.getMessage());
        }
    }
}

/* How a keyboard's knobs take over a value that is somewhere else: its own
   choice, or the rig's. */
perf::TakeoverMode Engine::takeoverOf (int address) const
{
    if (address >= 0 && address < (int) runtimes.size())
        if (const int own = runtimes[(size_t) address]->takeover.load (std::memory_order_relaxed); own >= 0)
            return perf::takeoverModeOf (own);
    return perf::takeoverModeOf (rigTakeover.load (std::memory_order_relaxed));
}

void Engine::setKnobTakeover (int mode)
{
    setup.knobTakeover = jlimit (0, 2, mode);
    rigTakeover.store (setup.knobTakeover, std::memory_order_relaxed);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

/* A program's mappings, for one message: what they move is moved, and the
   answer is whether one of them took the message for itself. */
bool Engine::applyMappings (ProgramRuntime& prog, const MidiMessage& m)
{
    bool consumed = false;
    const auto mode = takeoverOf (prog.address.load (std::memory_order_relaxed));
    const auto ms = Time::getMillisecondCounter();
    for (auto& map : prog.mappings)
    {
        if (! mappingMatches (map.def, m)) continue;
        /* A knob or fader that is not where the value is waits for it (or
           closes the gap, or jumps: the keyboard's TakeoverMode). `now` is
           the value as it stands, 0..1 in the value's own terms; the knob's
           place in the mapping's range is compared with it. A pedal's switch,
           the wheels and pressure go straight through. */
        auto taken = [&] (float norm, float now, int steps) -> float
        {
            const float span = map.def.maxValue - map.def.minValue;
            const bool pedal = map.def.number >= 64 && map.def.number <= 69;      // sustain and its kind: up or down, with nowhere to wait
            if (map.def.source != MappingDef::Source::CC || pedal || std::abs (span) < 1.0e-4f) return norm;
            return map.takeover.move (norm, (now - map.def.minValue) / span, perf::takeoverTolerance (steps), mode, ms);
        };
        auto moved = [&] (float norm)        // the knob on the screen goes where the controller put it
        {
            if (map.panelKnob >= 0)
                postEvent ({ Event::panelMoved, prog.address.load (std::memory_order_relaxed), prog.program, map.def.slot, map.panelKnob,
                             roundToInt (norm * 16383.0f) });
        };
        if (map.builtIn == MappingRuntime::panelPress)
        {
            const bool high = normalisedValueOf (m, map.def.source, prog.exact) >= 0.5f;
            if (high && ! map.wasHigh)
                postEvent ({ Event::panelPressed, prog.address.load (std::memory_order_relaxed), prog.program, map.def.slot, map.panelKnob, 0 });
            map.wasHigh = high;
            consumed = true;
            continue;
        }
        if (map.builtIn != MappingRuntime::none)
        {
            /* The instrument or effect itself. Changed here, at once, and
               told to the message thread so the setup and the panel agree. */
            if (map.sendIndex >= 0)
            {
                // The sound's send to a send effect: switched, or its level.
                const auto k = (size_t) map.sendIndex;
                float norm = normalisedValueOf (m, map.def.source, prog.exact);
                if (map.builtIn == MappingRuntime::level)
                {
                    const float g = prog.sendGain[k].load (std::memory_order_relaxed);
                    norm = taken (norm, g <= 0.0f ? 0.0f : (Decibels::gainToDecibels (g, -60.0f) + 60.0f) / 72.0f, 0);
                    if (norm < 0.0f) { if (! map.def.passThrough) consumed = true; continue; }
                }
                moved (norm);
                const float value = jlimit (0.0f, 1.0f, map.def.minValue + (map.def.maxValue - map.def.minValue) * norm);
                const bool high = value >= 0.5f;
                int d = -1;
                if (map.builtIn == MappingRuntime::onOff) { prog.sendOn[k].store (high); d = high ? 1 : 0; }
                else if (map.builtIn == MappingRuntime::toggle)
                {
                    if (high && ! map.wasHigh) { const bool on = ! prog.sendOn[k].load(); prog.sendOn[k].store (on); d = on ? 1 : 0; }
                    map.wasHigh = high;
                }
                else if (map.builtIn == MappingRuntime::level)
                {
                    const int levelDb = roundToInt (-60.0f + 72.0f * value);
                    prog.sendGain[k].store (levelDb <= (int) SendLevel::offDb ? 0.0f : Decibels::decibelsToGain ((float) levelDb, SendLevel::offDb));
                    d = 1000 + levelDb;
                }
                if (d >= 0) postEvent ({ Event::mappedSwitch, prog.address.load (std::memory_order_relaxed), prog.program, map.def.slot, -1, d });
                if (! map.def.passThrough) consumed = true;
                continue;
            }
            if (map.slotNode == nullptr && map.effectNode == nullptr) continue;
            float norm = normalisedValueOf (m, map.def.source, prog.exact);
            if (map.builtIn == MappingRuntime::level && map.slotNode != nullptr)
            {
                const float g = map.slotNode->gain.load (std::memory_order_relaxed);
                norm = taken (norm, g <= 0.0f ? 0.0f : (Decibels::gainToDecibels (g, -60.0f) + 60.0f) / 72.0f, 0);
                if (norm < 0.0f) { if (! map.def.passThrough) consumed = true; continue; }
            }
            moved (norm);
            const float value = jlimit (0.0f, 1.0f, map.def.minValue + (map.def.maxValue - map.def.minValue) * norm);
            const bool high = value >= 0.5f;
            bool apply = false, on = false;
            int levelDb = 0;
            if (map.builtIn == MappingRuntime::onOff) { apply = true; on = high; }
            else if (map.builtIn == MappingRuntime::toggle)
            {
                if (high && ! map.wasHigh)
                {
                    apply = true;
                    on = map.slotNode != nullptr ? ! map.slotNode->enabled.load() : map.effectNode->bypassed.load();
                }
                map.wasHigh = high;
            }
            else if (map.builtIn == MappingRuntime::level)
            {
                apply = true;
                levelDb = roundToInt (-60.0f + 72.0f * value);          // the fader's travel: -60 dB to +12
            }
            if (apply)
            {
                if (map.builtIn == MappingRuntime::level) map.slotNode->gain.store (Decibels::decibelsToGain ((float) levelDb, -60.0f));
                else if (map.slotNode != nullptr) map.slotNode->enabled.store (on);
                else map.effectNode->bypassed.store (! on);
                const PluginNode* node = map.slotNode != nullptr ? static_cast<const PluginNode*> (map.slotNode) : map.effectNode;
                postEvent ({ Event::mappedSwitch, node->inputIndex.load (std::memory_order_relaxed), prog.program, map.def.slot, map.def.effect,
                             map.builtIn == MappingRuntime::level ? 1000 + levelDb : (on ? 1 : 0) });
            }
            if (! map.def.passThrough) consumed = true;
            continue;
        }
        if (map.plugin == nullptr || map.paramIndex < 0 || ! map.plugin->isAlive()) { moved (normalisedValueOf (m, map.def.source, prog.exact)); continue; }
        float norm = normalisedValueOf (m, map.def.source, prog.exact);
        if (map.def.toggle)
        {
            // Each press flips it: to whichever end of the mapping's range it is not at
            const bool high = norm >= 0.5f;
            if (high && ! map.wasHigh)
            {
                const float now = map.plugin->getCachedParameterValue (map.paramIndex);
                const bool atMax = std::abs (now - map.def.maxValue) < std::abs (now - map.def.minValue);
                moved (atMax ? 0.0f : 1.0f);
                map.plugin->queueParameterChange (map.paramIndex, jlimit (0.0f, 1.0f, atMax ? map.def.minValue : map.def.maxValue));
            }
            map.wasHigh = high;
            if (! map.def.passThrough) consumed = true;
            continue;
        }
        if (map.paramSteps != 2)       // a two-state parameter is a switch: it never waits
            norm = taken (norm, map.plugin->getCachedParameterValue (map.paramIndex), map.paramSteps);
        if (norm < 0.0f) { if (! map.def.passThrough) consumed = true; continue; }
        moved (norm);
        const float value = map.def.minValue + (map.def.maxValue - map.def.minValue) * norm;
        map.plugin->queueParameterChange (map.paramIndex, jlimit (0.0f, 1.0f, value));
        if (! map.def.passThrough) consumed = true;
    }
    return consumed;
}

/* A row that plays another input's sound: its notes go to that input, heard
   in that input's next block (or this one, if it comes later) -- by its
   current program, or by the program named here when that is a different one.
   Sent as the block begins, so an input further down has them before it starts. */
void Engine::sendToInput (SlotRuntime& slot)
{
    if (const int t = slot.targetInput.load (std::memory_order_relaxed); t >= 0 && t < (int) runtimes.size() && ! slot.midi.isEmpty())
    {
        auto& target = *runtimes[(size_t) t];
        const int p = slot.targetProgram.load (std::memory_order_relaxed);
        MidiBuffer* dest = nullptr;
        if (p < 0 || (target.active != nullptr && target.active->program == p))
            dest = &target.sentMidi;
        else if (auto it = target.loaded.find (p); it != target.loaded.end())
            dest = &it->second->sentMidi;
        /* On that keyboard's own channel, so they play as its keys
           would -- unless this row names a channel of its own. */
        const int ch = target.channel.load (std::memory_order_relaxed);
        if (dest == nullptr) {}
        else if (ch <= 0 || slot.outChannel.load (std::memory_order_relaxed) > 0)
            dest->addEvents (slot.midi, 0, -1, 0);
        else
            for (const auto meta : slot.midi)
            {
                auto m = meta.getMessage();
                if (m.getChannel() > 0) m.setChannel (ch);
                dest->addEvent (m, meta.samplePosition);
            }
    }
}

/* A row that plays a shared instrument: its notes go there, heard this block
   when this sound is one that begins the block (the shared instruments start
   once every input has begun), the next otherwise. Only its own channel:
   notes-off made for all sixteen must not stop what the other sounds play on
   theirs. Switched off, it lets go of what it was holding there -- the shared
   instrument's sound is not this row's to silence. */
void Engine::sendToShared (SlotRuntime& slot)
{
    const int k = slot.sharedIndex.load (std::memory_order_relaxed);
    if (k >= 0 && k < (int) sharedRuntimes.size())
    {
        auto& target = sharedRuntimes[(size_t) k]->sentMidi;
        const int ch = jlimit (1, 16, slot.outChannel.load (std::memory_order_relaxed));
        const bool on = slot.enabled.load (std::memory_order_relaxed);
        if (! on && slot.sharedWasOn)
        {
            target.addEvent (MidiMessage::controllerEvent (ch, 64, 0), 0);
            target.addEvent (MidiMessage::allNotesOff (ch), 0);
        }
        slot.sharedWasOn = on;
        for (const auto meta : slot.midi)
        {
            const auto m = meta.getMessage();
            if (m.getChannel() > 0 && m.getChannel() != ch) continue;
            target.addEvent (m, meta.samplePosition);
        }
    }
}

void Engine::beginProgram (ProgramRuntime& prog, const MidiBuffer& in, const MidiBuffer* received, int numSamples, bool panicNow, bool fromTrack)
{
    prog.begun = true;
    for (auto& slot : prog.slots)
        slot->midi.clear();
    prog.programMidi.clear();

    const bool notesOffNow = prog.needsNotesOff || panicNow;
    if (notesOffNow)
    {
        prog.needsNotesOff = false;
        prog.holding = false;
        prog.clearHeld();
        for (auto& slot : prog.slots)
        {
            /* A MIDI device's row, or another keyboard's sound: only what this
               row played there is let go (letGoSent). Panic stops everything. */
            if (! panicNow && (slot->external || slot->isInputSlot)) letGoSent (*slot);
            else addNotesOff (slot->midi, panicNow);
            std::memset (slot->sentAs, 0, sizeof (slot->sentAs));
            slot->sustainSent = 0;
        }
        addNotesOff (prog.programMidi, panicNow);
    }

    // Route incoming MIDI: mappings first, then per-slot filtering.
    auto route = [&] (const MidiMessage& m, int pos, bool fromOtherInput)
    {
        prog.track (m);

        if (applyMappings (prog, m)) return;

        prog.programMidi.addEvent (m, pos);

        for (auto& slot : prog.slots)
        {
            if (! slot->playable()) continue;
            /* Switched off, it still hears the release of what it played --
               the key let go, the pedal let up -- and nothing new: a chord
               held through a part that turns its layer off does not stay
               down inside the instrument. */
            const bool on = slot->enabled.load();
            if (! on)
            {
                const bool keyUp = m.isNoteOff() && m.getChannel() > 0 && slot->sentAs[m.getChannel() - 1][m.getNoteNumber()] != 0;
                const bool pedalUp = m.isController() && m.getControllerNumber() == 64 && m.getControllerValue() < 64 && slot->sustainSent != 0;
                if (! keyUp && ! pedalUp) continue;
            }
            // Only the channels it listens to; channel-less messages reach every slot.
            if (! slot->hears (m.getChannel())) continue;
            // What another keyboard's program handed us is played here, not handed on again.
            if (fromOtherInput && slot->isInputSlot) continue;
            /* A MIDI file's program changes and bank selects choose the GM
               player's instruments; your own sounds keep their patches. */
            if (fromTrack && ! slot->isGm && (m.isProgramChange() || (m.isController() && (m.getControllerNumber() == 0 || m.getControllerNumber() == 32))))
                continue;

            MidiMessage mm (m);
            const int oc = slot->outChannel.load();
            if (mm.isNoteOnOrOff())
            {
                const int key = mm.getNoteNumber();
                auto& sent = slot->sentAs[jlimit (1, 16, mm.getChannel()) - 1][key];
                if (mm.isNoteOff() && sent != 0)
                {
                    // The release of a key this slot played: the note it was given, wherever the settings are now.
                    const int was = sent - 1;
                    sent = 0;
                    mm.setNoteNumber (was & 127);
                    mm.setChannel (jlimit (1, 16, was >> 7));
                    slot->midi.addEvent (mm, pos);
                    continue;
                }
                int note = key;
                if (note < slot->lowKey.load() || note > slot->highKey.load()) continue;
                note += slot->transpose.load();
                if (note < 0 || note > 127) continue;
                mm.setNoteNumber (note);
                if (oc > 0) mm.setChannel (oc);
                if (mm.isNoteOn())
                {
                    // Velocity layer: note-ons outside the range never reach this slot.
                    // Note-offs always pass, so nothing can hang.
                    const int v = mm.getVelocity();
                    if (v < slot->lowVelocity.load() || v > slot->highVelocity.load()) continue;
                    // The drawn curve, then the bar's bend on top of it: a quick softer or harder.
                    const bool mapped = slot->velocityMapOn.load (std::memory_order_relaxed);
                    const float curve = slot->velocityCurve.load (std::memory_order_relaxed);
                    if (mapped || curve != 0.0f)
                    {
                        int out = mapped ? (int) slot->velocityMap[(size_t) jlimit (0, 127, v)].load (std::memory_order_relaxed) : v;
                        if (curve != 0.0f) out = curveVelocity (out, curve);
                        mm.setVelocity ((float) out / 127.0f);
                    }
                    if (sent != 0 && sent - 1 != ((mm.getChannel() << 7) | note))
                    {
                        // The key again before its release got here, and the settings moved between: the first note is let go.
                        const int was = sent - 1;
                        slot->midi.addEvent (MidiMessage::noteOff (jlimit (1, 16, was >> 7), was & 127), pos);
                    }
                    sent = (uint16_t) (((mm.getChannel() << 7) | note) + 1);
                }
                slot->midi.addEvent (mm, pos);
                continue;
            }
            if (oc > 0) mm.setChannel (oc);
            if (mm.isController() && mm.getControllerNumber() == 64 && mm.getChannel() > 0)
            {
                const auto bit = (uint16_t) (1 << (mm.getChannel() - 1));
                const bool deaf = ! slot->hearsPedal.load (std::memory_order_relaxed);      // not held by the pedal: only let go, if it was down when that was chosen
                if (mm.getControllerValue() >= 64)
                {
                    if (deaf) continue;
                    slot->sustainSent |= bit;
                }
                else if ((! on || deaf) && (slot->sustainSent & bit) == 0) continue;     // off, and this pedal was never down here
                else slot->sustainSent &= (uint16_t) ~bit;
            }
            slot->midi.addEvent (mm, pos);
        }
    };
    for (const auto meta : in) route (meta.getMessage(), meta.samplePosition, false);
    if (received != nullptr)
        for (const auto meta : *received) route (meta.getMessage(), meta.samplePosition, true);

    /* A MIDI device's row or another keyboard's, switched off: its sound is
       not ours to fade, so what it was playing is let go there and then --
       the notes it was given and the pedal, on their own channels only. */
    for (auto& slot : prog.slots)
    {
        const bool on = slot->enabled.load (std::memory_order_relaxed);
        if (! on && slot->wasOn && (slot->external || slot->isInputSlot))
            letGoSent (*slot);
        slot->wasOn = on;
    }

    // Each slot's MIDI chain, then its sound hears what comes out of it.
    runMidiChains (prog, numSamples, notesOffNow, panicNow);

    for (auto& slot : prog.slots)
    {
        if (slot->stereo.getNumSamples() < numSamples) slot->stereo.setSize (2, numSamples, false, false, true);
        if (slot->isInputSlot) sendToInput (*slot);
        else if (slot->isSharedSlot) sendToShared (*slot);
        else if (slot->alive())
            slot->plugin->beginProcess (nullptr, nullptr, slot->midi, numSamples);
    }
}

/** Audio thread: a sound's block started: its instruments have their notes (beginProgram), the rest waits for stepProgram. */
void Engine::startProgram (ProgramRuntime& prog, const MidiBuffer& in, const MidiBuffer* received, const float* inL, const float* inR,
                           int numSamples, bool panicNow, bool fromTrack)
{
    if (! prog.begun) beginProgram (prog, in, received, numSamples, panicNow, fromTrack);
    prog.begun = false;
    if (prog.mix.getNumSamples() < numSamples) prog.mix.setSize (2, numSamples, false, false, true);
    prog.view.setDataToReferTo (prog.mix.getArrayOfWritePointers(), 2, numSamples);
    prog.signalL = inL;
    prog.signalR = inR;
    prog.signalReady = true;
    prog.stage = ProgramRuntime::Stage::slots;

    // What it sends to the send effects this block: a level moved, or a pedal's on and off, glides
    for (int k = 0; k < Setup::maxSends; ++k)
        prog.sendStep[k] = prog.sendGlide[(size_t) k].to (prog.sendOn[(size_t) k].load (std::memory_order_relaxed) ? prog.sendGain[(size_t) k].load (std::memory_order_relaxed) : 0.0f);

    for (auto& slot : prog.slots)
    {
        slot->sounds = false;
        slot->goesTo = -1;
        // Another input's sounds, a shared instrument: its notes went out as the block began (sendToInput, sendToShared)
        slot->stage = slot->isGm || slot->external ? SlotRuntime::Stage::render
                    : slot->isInputSlot || slot->isSharedSlot || ! slot->alive() ? SlotRuntime::Stage::done
                    : SlotRuntime::Stage::instrument;
    }
}

/** Audio thread: an instrument and its effects, as far as they go without waiting. True when they have played. */
bool Engine::stepSlot (SlotRuntime& slot, Wave& w)
{
    using Stage = SlotRuntime::Stage;
    const int n = w.numSamples;
    auto end = [&] { slot.stage = Stage::done; return true; };
    auto& stereo = slot.stereo;
    if (slot.stage == Stage::instrument)
    {
        if (! w.instrumentsLate && ! slot.plugin->blockReady()) { w.waitFor (*slot.plugin); return false; }
        w.moved = true;
        if (! slot.plugin->finishProcess (stereo.getWritePointer (0), stereo.getWritePointer (1), instrumentDeadline))
        {
            lateBlocks.fetch_add (1);
            return end();
        }
        slot.stage = Stage::chain;
        slot.run.start (slot.effects, slot.midi, stereo);
    }
    else if (slot.stage == Stage::render)
    {
        if (w.first) { w.moved = true; return false; }       // worked out here, once everyone else has something to do
        w.moved = true;
        if (slot.isGm)
        {
            if (slot.gm == nullptr) return end();
            prepareGmMidi (slot, n);
            stereo.clear();
            slot.gm->renderAdding (slot.gmMidi, stereo.getWritePointer (0), stereo.getWritePointer (1), n, 1.0f, 1.0f);
        }
        else
        {
            /* Its notes leave for the port, each at the moment its sample
               will be heard; its sound, if it comes back on interface
               inputs, joins the mix from here like a plugin's would. */
            if (const int port = slot.outPort.load (std::memory_order_relaxed); port >= 0)
                for (const auto meta : slot.midi)
                    midiOuts.push (port, meta.getMessage(), chunkStartMs + meta.samplePosition * 1000.0 / sampleRate);

            stereo.clear();
            const int l = slot.returnLeft.load (std::memory_order_relaxed);
            const int r = slot.returnRight.load (std::memory_order_relaxed);
            if (l < 0 || l >= chunkNumIn || chunkIn == nullptr || chunkIn[l] == nullptr) return end();
            stereo.copyFrom (0, 0, chunkIn[l], n);
            stereo.copyFrom (1, 0, (r >= 0 && r < chunkNumIn && chunkIn[r] != nullptr) ? chunkIn[r] : chunkIn[l], n);
        }
        slot.stage = Stage::chain;
        slot.run.start (slot.effects, slot.midi, stereo);
    }
    if (slot.stage == Stage::chain)
    {
        if (! stepChain (slot.run, w)) return false;
        slot.sounds = true;
        return end();
    }
    return true;
}

/** Audio thread: a sound as far as it goes without waiting: each instrument through its effects, all of them mixed, and the sound's own effects. */
bool Engine::stepProgram (ProgramRuntime& prog, Wave& w)
{
    if (prog.stage == ProgramRuntime::Stage::slots)
    {
        bool all = true;
        for (auto& slot : prog.slots) all = stepSlot (*slot, w) && all;
        if (! all || ! prog.signalReady) return false;
        mixProgram (prog, w.numSamples);
        prog.run.start (prog.effects, prog.programMidi, prog.view);
        prog.stage = ProgramRuntime::Stage::chain;
        w.moved = true;
    }
    if (prog.stage == ProgramRuntime::Stage::chain)
    {
        if (! stepChain (prog.run, w)) return false;
        prog.stage = ProgramRuntime::Stage::done;
    }
    return true;
}

/** Audio thread: an audio input's signal and the instruments that have played, at their levels, into the sound's mix. */
void Engine::mixProgram (ProgramRuntime& prog, int n)
{
    auto& mix = prog.view;
    mix.clear();
    // An audio input: the signal, trimmed, is what the program's chain works on.
    if (prog.signalL != nullptr)
    {
        const auto g = prog.trimGlide.to (prog.inputGain.load (std::memory_order_relaxed));
        mix.addFromWithRamp (0, 0, prog.signalL, n, g.from, g.to);
        mix.addFromWithRamp (1, 0, prog.signalR != nullptr ? prog.signalR : prog.signalL, n, g.from, g.to);
    }

    const uint32 mixNowMs = callbackCount;       // which callback this is: a slot not mixed in the last one was not playing
    for (auto& slot : prog.slots)
    {
        if (! slot->sounds) continue;
        /* Its level moves to where it should be instead of jumping there:
           in a moment for an ordinary change (no click), over the part's
           fade time when a part asked for one. A sound that was not playing
           starts where it should be. */
        if (const int l = slot->listening.load (std::memory_order_acquire); l == SlotRuntime::asked || l == SlotRuntime::on)
        {
            if (l == SlotRuntime::asked)
            {
                slot->heard.prepare (sampleRate);
                int was = SlotRuntime::asked;
                slot->listening.compare_exchange_strong (was, SlotRuntime::on);
            }
            slot->heard.add (slot->stereo.getReadPointer (0), slot->stereo.getReadPointer (1), n);
            slot->listenedTenths.store (slot->heard.tenthsHeard(), std::memory_order_relaxed);
            if (slot->heard.tenthsHeard() >= matchTenths)
            {
                int was = SlotRuntime::on;
                slot->listening.compare_exchange_strong (was, SlotRuntime::finished, std::memory_order_release);
            }
        }
        const float target = slot->enabled.load() ? slot->gain.load() * slot->match.load (std::memory_order_relaxed) : 0.0f;
        if (slot->shownGain < 0.0f || mixNowMs - slot->mixedAtMs > 1)
            slot->shownGain = slot->glideTarget = target;
        slot->mixedAtMs = mixNowMs;
        if (target != slot->glideTarget)
        {
            slot->glideTarget = target;
            const float secs = jmax (0.01f, slot->glideSeconds.load (std::memory_order_relaxed));
            slot->glideStep = std::abs (target - slot->shownGain) / (secs * (float) sampleRate);
        }
        const float from = slot->shownGain;
        float to = from;
        if (from != target)
        {
            const float d = slot->glideStep * (float) n;
            to = target > from ? jmin (target, from + d) : jmax (target, from - d);
            if (d <= 0.0f) to = target;
        }
        slot->shownGain = to;
        if (from <= 0.0f && to <= 0.0f) { slot->sounds = false; continue; }
        notePeak (slot->peak, slot->stereo.getMagnitude (0, n) * jmax (from, to));
        float pl = 1.0f, pr = 1.0f;
        panGains (slot->pan.load(), pl, pr);
        const float plFrom = slot->panLWas < 0.0f ? pl : slot->panLWas, prFrom = slot->panRWas < 0.0f ? pr : slot->panRWas;
        slot->panLWas = pl; slot->panRWas = pr;
        slot->levelFrom = from; slot->levelTo = to;
        slot->panFrom[0] = plFrom; slot->panFrom[1] = prFrom;
        slot->panTo[0] = pl; slot->panTo[1] = pr;
        /* On an output of its own it goes there past the sound's and the keyboard's effects (finishProgram). */
        if (const int own = slot->output.load (std::memory_order_relaxed); own >= 0 && own < (int) outputs.size()
                && outputs[(size_t) own]->mix.getNumSamples() >= n)
            slot->goesTo = own;
        else
            slot->addInto (mix, n, 1.0f, 1.0f);
    }
}

/** Audio thread: a sound that has played, sent where it goes -- at the levels of the channel whose turn it is on the desk. */
void Engine::finishProgram (ProgramRuntime& prog, float* const* out, int numOut, int numSamples)
{
    /* The instruments on an output of their own go there now, and to the sound's sends
       from here: the piano on 1-2, the organ on 3-4, both in the one reverb. */
    for (auto& s : prog.slots)
    {
        const auto& slot = *s;
        if (! slot.sounds || slot.goesTo < 0) continue;
        slot.addInto (outputs[(size_t) slot.goesTo]->mix, numSamples, deskFrom, deskTo, deskPanFrom, deskPanTo);      // at its channel's level and pan on the desk
        if (collectDirect)
        {
            if (! directUsed) directMix.clear (0, numSamples);
            directUsed = true;
            slot.addInto (directMix, numSamples, 1.0f, 1.0f);
        }
        if (tapping)        // and into the monitor mixes, at its input's level there
            for (int m = 1; m < (int) outputs.size() && m < maxMonitorOutputs; ++m)
                if (m != slot.goesTo && outputs[(size_t) m]->monitor.load (std::memory_order_relaxed))
                    if (tapFrom[m] > 0.0f || tapTo[m] > 0.0f) slot.addInto (outputs[(size_t) m]->mix, numSamples, tapFrom[m] * deskPreFrom, tapTo[m] * deskPreTo);
        for (int k = 0; k < (int) sends.size() && k < Setup::maxSends; ++k)
        {
            if (sends[(size_t) k]->mix.getNumSamples() < numSamples) continue;
            if (const auto g = prog.sendStep[k]; g.from > 0.0f || g.to > 0.0f) slot.addInto (sends[(size_t) k]->mix, numSamples, g.from * deskFrom, g.to * deskTo);
            // and its channel's own sends
            if (chanSendFrom[k] > 0.0f || chanSendTo[k] > 0.0f) slot.addInto (sends[(size_t) k]->mix, numSamples, chanSendFrom[k], chanSendTo[k]);
        }
    }

    const auto& mix = prog.view;
    // What the sound sends to the send effects: all of it, after its own effects.
    for (int k = 0; k < (int) sends.size() && k < Setup::maxSends; ++k)
    {
        const auto g = prog.sendStep[k];
        if (g.from <= 0.0f && g.to <= 0.0f) continue;
        auto& bus = sends[(size_t) k]->mix;
        if (bus.getNumSamples() < numSamples) continue;
        // What goes to a send effect follows the channel's fader on the desk.
        if (deskFrom <= 0.0f && deskTo <= 0.0f) continue;
        bus.addFromWithRamp (0, 0, mix.getReadPointer (0), numSamples, g.from * deskFrom, g.to * deskTo);
        bus.addFromWithRamp (1, 0, mix.getReadPointer (1), numSamples, g.from * deskFrom, g.to * deskTo);
    }

    for (int c = 0; c < jmin (numOut, 2); ++c)
        if (out[c] != nullptr)
            FloatVectorOperations::add (out[c], mix.getReadPointer (c), numSamples);
}

void Engine::prepareGmMidi (SlotRuntime& slot, int numSamples)
{
    ignoreUnused (numSamples);
    auto& out = slot.gmMidi;
    out.clear();
    /* The mixer's choices first, when they have changed: the instrument
       (bank 0 and a program change, the kit on channel 10), volume, pan,
       and every note off on a channel that was just muted. */
    if (slot.gmDirty.exchange (false))
        for (int c = 0; c < 16; ++c)
        {
            if (const int p = slot.gmProgram[c].load (std::memory_order_relaxed); p >= 0)
            {
                // The bank first (a GS variation's, else 0), then the program: FluidSynth takes CC 0 as the bank
                if (c != 9) { out.addEvent (MidiMessage::controllerEvent (c + 1, 0, GmSynth::bankOf (p)), 0); out.addEvent (MidiMessage::controllerEvent (c + 1, 32, 0), 0); }
                out.addEvent (MidiMessage::programChange (c + 1, GmSynth::programOf (p)), 0);
            }
            if (const int v = slot.gmVolume[c].load (std::memory_order_relaxed); v >= 0) out.addEvent (MidiMessage::controllerEvent (c + 1, 7, v), 0);
            if (const int p = slot.gmPan[c].load (std::memory_order_relaxed); p >= 0)    out.addEvent (MidiMessage::controllerEvent (c + 1, 10, p), 0);
            if (slot.gmMuted[c].load (std::memory_order_relaxed)) out.addEvent (MidiMessage::allNotesOff (c + 1), 0);
        }
    for (const auto meta : slot.midi)
    {
        const auto m = meta.getMessage();
        const int c = m.getChannel() - 1;
        if (c >= 0 && c < 16)
        {
            if (slot.gmMuted[c].load (std::memory_order_relaxed) && m.isNoteOn()) continue;
            // What the mixer sets, the file does not get to change.
            if (slot.gmProgram[c].load (std::memory_order_relaxed) >= 0
                && (m.isProgramChange() || (m.isController() && (m.getControllerNumber() == 0 || m.getControllerNumber() == 32)))) continue;
            if (m.isController() && m.getControllerNumber() == 7  && slot.gmVolume[c].load (std::memory_order_relaxed) >= 0) continue;
            if (m.isController() && m.getControllerNumber() == 10 && slot.gmPan[c].load (std::memory_order_relaxed) >= 0) continue;
        }
        out.addEvent (m, meta.samplePosition);
    }
}


//==============================================================================
// Staying up
//==============================================================================
void Engine::watchForStalls()
{
    auto check = [this] (PluginNode& node)
    {
        if (node.plugin == nullptr || node.loading.load()) return;
        node.plugin->killIfStalled (node.plugin->isEditorOpen() ? stalledPluginEditorOpenMs : stalledPluginMs);
        // A kill is a death: the plugin's listener posts it, and the restart follows from there.
    };
    auto walk = [&] (ProgramRuntime& rt)
    {
        for (auto& sl : rt.slots)
        {
            check (*sl);
            for (auto* ch : { &sl->midiEffects, &sl->effects }) for (auto& e : *ch) check (*e);
        }
        for (auto& e : rt.effects) check (*e);
    };
    for (auto& in : runtimes)
        for (auto& [p, rt] : in->loaded) walk (*rt);
    for (auto& o : outputs) walk (o->chain);
    for (auto& sh : sharedRuntimes) walk (*sh);
    for (auto& in : runtimes) if (in->rack != nullptr) walk (*in->rack);
    for (auto& sd : sends) walk (sd->chain);
}

juce::var Engine::getLatePlugins() const
{
    Array<var> list;
    auto note = [&list] (PluginNode& node, const String& where)
    {
        if (node.plugin == nullptr) return;
        const int missed = node.plugin->getMissedBlocks();
        if (missed <= 0) return;
        DynamicObject::Ptr o = new DynamicObject();
        o->setProperty ("name", node.plugin->getName());
        o->setProperty ("where", where);
        o->setProperty ("late", missed);
        list.add (var (o.get()));
    };
    auto walk = [&] (ProgramRuntime& rt, const String& where)
    {
        for (auto& sl : rt.slots)
        {
            note (*sl, where + " instrument");
            for (auto& e : sl->midiEffects) note (*e, where + " MIDI effect");
            for (auto& e : sl->effects) note (*e, where + " instrument effect");
        }
        for (auto& e : rt.effects) note (*e, where + " effect");
    };
    for (int i = 0; i < (int) runtimes.size(); ++i)
    {
        const String name = i < (int) setup.inputs.size() ? setup.inputs[(size_t) i].name : String (i);
        for (auto& [p, rt] : runtimes[(size_t) i]->loaded) walk (*rt, name + " " + String (p + 1));
        if (runtimes[(size_t) i]->rack != nullptr) walk (*runtimes[(size_t) i]->rack, name + " input");
    }
    for (int i = 0; i < (int) outputs.size(); ++i) walk (outputs[(size_t) i]->chain, "output " + String (i + 1));
    for (auto& sh : sharedRuntimes) walk (*sh, "shared");
    for (int i = 0; i < (int) sends.size(); ++i) walk (sends[(size_t) i]->chain, "send " + String (i + 1));
    return var (list);
}

int Engine::getRecentLateBlocks() const
{
    if (lateHistory.empty()) return 0;
    return lateBlocks.load() - lateHistory.front().second;
}

String Engine::LivePosition::toString() const
{
    StringArray progs;
    for (int p : programs) progs.add (String (p));
    return String (set) + ";" + String (songInSet) + ";" + String (song) + ";" + String (scene) + ";"
         + progs.joinIntoString (",") + ";" + String (tempoBpm, 3);
}

Engine::LivePosition Engine::LivePosition::fromString (const String& text)
{
    LivePosition p;
    const auto parts = StringArray::fromTokens (text, ";", "");
    if (parts.size() < 6) return p;
    p.set = parts[0].getIntValue();
    p.songInSet = parts[1].getIntValue();
    p.song = parts[2].getIntValue();
    p.scene = parts[3].getIntValue();
    for (auto& t : StringArray::fromTokens (parts[4], ",", ""))
        if (t.isNotEmpty()) p.programs.push_back (t.getIntValue());
    p.tempoBpm = parts[5].getDoubleValue();
    return p;
}

Engine::LivePosition Engine::getLivePosition() const
{
    LivePosition p;
    p.set = setup.currentSet;
    p.songInSet = setup.currentSongInSet;
    p.song = songInPlay;
    p.scene = currentScene;
    for (auto& in : setup.inputs) p.programs.push_back (in.currentProgram);
    p.tempoBpm = setup.tempoBpm;
    return p;
}

void Engine::restoreLivePosition (const LivePosition& p)
{
    /* The song first, as Next would choose it -- its programs, its tempo,
       its track armed -- then the scene, then whatever each keyboard had
       been moved to since, then the tempo as it was last tapped. */
    if (p.set >= 0 && p.set < (int) setup.sets.size())
    {
        setup.currentSet = p.set;
        const auto& st = setup.sets[(size_t) p.set];
        setup.currentSongInSet = p.songInSet >= 0 && p.songInSet < (int) st.songs.size() ? p.songInSet : -1;
    }
    if (p.song >= 0 && p.song < (int) setup.songs.size())
        selectSong (p.song, jmax (0, p.scene));
    if (p.scene >= 0 && p.scene != currentScene && p.scene < getSceneCount())
        selectScene (p.scene);
    /* Only if it was kept with these inputs: a file replaced by another of the
       same name (an older copy, say) would have its first input put on the
       other one's sound, and its song at the other one's tempo. */
    const bool sameInputs = p.programs.size() == setup.inputs.size();
    for (int i = 0; sameInputs && i < (int) setup.inputs.size(); ++i)
        if (validProgram (p.programs[(size_t) i]) && setup.inputs[(size_t) i].currentProgram != p.programs[(size_t) i])
            selectProgram (i, p.programs[(size_t) i]);
    if (sameInputs && p.tempoBpm > 0.0 && std::abs (p.tempoBpm - setup.tempoBpm) > 0.001)
        setTempoBpm (p.tempoBpm);
    listeners.call ([] (Listener& l) { l.setupChanged(); });
}

std::vector<Engine::CheckItem> Engine::showCheck() const
{
    std::vector<CheckItem> items;
    auto add = [&items] (CheckItem::Level l, const String& t) { items.push_back ({ l, t }); };

    // The audio interface, first: nothing else matters without it.
    auto* dev = const_cast<DeviceManager&> (deviceManager).getCurrentAudioDevice();
    if (dev == nullptr)
        add (CheckItem::problem, tr ("No audio interface is open. Open Audio... and choose one."));
    else
    {
        const int block = lastBlockSamples.load() > 0 ? lastBlockSamples.load() : dev->getCurrentBufferSizeSamples();
        // By the name it is chosen by in Audio..., not the driver's ("...; Direct hardware device without any conversions").
        const auto chosen = const_cast<DeviceManager&> (deviceManager).getAudioDeviceSetup().outputDeviceName;
        add (CheckItem::good, tr ("Audio: {device}, {rate} Hz, {n} samples ({ms} ms)",
                                  { { "device", chosen.isNotEmpty() ? chosen : dev->getName() }, { "rate", String (roundToInt (dev->getCurrentSampleRate())) },
                                    { "n", String (block) }, { "ms", String (1000.0 * block / jmax (1.0, dev->getCurrentSampleRate()), 1) } }));
        if (! audioThreadRealtime.load())
            add (CheckItem::problem, tr ("The audio is not running at realtime priority, so a busy computer can break it up. "
                                         "Add yourself to the audio group (or install the realtime limits) and log in again."));
    }
    for (auto& w : deviceWarnings (false))      // realtime is said once, above
        add (CheckItem::warning, w);
    if (! settings.getBoolValue ("performanceMode", true))
        add (CheckItem::problem, tr ("Performance power mode is off, so the processor can slow down between notes and the sound crackle. Turn it on in Audio...: Keep the processor at full speed."));

    if (const int late = getRecentLateBlocks(); late > 0)
        add (CheckItem::warning, trn (late, "{n} audio block was late in the last minute: a plugin is not keeping up. Raise the buffer size in Audio..., or look for the plugin that is loading.",
                                            "{n} audio blocks were late in the last minute: a plugin is not keeping up. Raise the buffer size in Audio..., or look for the plugin that is loading."));
    if (const double cpu = getCpuUsage(); cpu > 0.7)
        add (CheckItem::warning, tr ("The audio is using {percent}% of its time. A heavy patch could tip it over.", { { "percent", String (roundToInt (cpu * 100.0)) } }));

    // The keyboards and the MIDI devices the rig sends to.
    const auto available = MidiInput::getAvailableDevices();
    auto present = [&available] (const String& id, const String& name)
    {
        for (auto& d : available) if (name.isNotEmpty() ? d.name == name : d.identifier == id) return true;    // as openMidiDevices finds it
        return false;
    };
    int keyboardsOk = 0;
    for (auto& in : setup.inputs)
    {
        if (in.isTrack() || in.midiDeviceIdentifier.isEmpty()) continue;
        if (present (in.midiDeviceIdentifier, in.midiDeviceName)) ++keyboardsOk;
        else add (CheckItem::problem, tr ("{input}: its MIDI device, {device}, is not connected. Plug it in or switch it on: StageRig picks it up by itself.",
                                          { { "input", in.name }, { "device", in.midiDeviceName.isNotEmpty() ? in.midiDeviceName : in.midiDeviceIdentifier } }));
    }
    if (keyboardsOk > 0)
        add (CheckItem::good, trn (keyboardsOk, "{n} MIDI device connected", "{n} MIDI devices connected"));
    const auto outs = MidiOutput::getAvailableDevices();
    for (auto& c : setup.clockOut)
    {
        bool found = false;
        for (auto& d : outs) if (d.identifier == c.identifier || d.name == c.name) found = true;
        if (! found) add (CheckItem::warning, tr ("MIDI clock goes to {name}, which is not connected.", { { "name", c.name } }));
    }

    // Every plugin in the show: the ones loaded, and the files of the ones that are not.
    int pluginsOk = 0, notLoaded = 0, loadingNow = 0;
    StringArray missingFiles;
    auto fileMissing = [] (const PluginDescription& d)
    {
        if (d.fileOrIdentifier.isEmpty() || ! File::isAbsolutePath (d.fileOrIdentifier)) return false;   // LV2 URIs and the like
        // A CLAP's is "<bundle>|<plugin id>": the bundle is the file.
        const auto path = d.pluginFormatName == ClapPluginFormat::getFormatName() ? ClapPluginFormat::pathFromIdentifier (d.fileOrIdentifier)
                                                                                  : d.fileOrIdentifier;
        return ! File (path).exists();
    };
    auto inspect = [&] (int input, int program, ProgramRuntime* rt, const ProgramDef& cdef, const String& where)
    {
        auto& def = const_cast<ProgramDef&> (cdef);
        auto look = [&] (const PluginDescription& d, PluginNode* node, int slot, int effect)
        {
            if (d.name.isEmpty() && d.fileOrIdentifier.isEmpty()) return;     // a built-in, an external instrument
            if (fileMissing (d)) { missingFiles.addIfNotAlreadyThere (tr ("{plugin} in {where}", { { "plugin", d.name }, { "where", where } })); return; }
            if (rt == nullptr || node == nullptr) { ++notLoaded; return; }
            if (node->loading.load()) { ++loadingNow; return; }
            const auto err = getPluginLoadError (input, program, slot, effect);
            if (err.isNotEmpty()) add (CheckItem::problem, tr ("{plugin} in {where}: {error}. Press Reload on it.", { { "plugin", d.name }, { "where", where }, { "error", err } }));
            else if (node->plugin != nullptr)
            {
                ++pluginsOk;
                /* A plugin that looks ahead plays late by that much, on top of
                   the buffer: worth knowing before it is under your hands. */
                const double ms = node->plugin->getLatencySamples() * 1000.0 / jmax (1.0, sampleRate);
                if (ms >= 3.0)
                    add (CheckItem::warning, tr ("{plugin} in {where} adds {ms} ms of delay of its own, on top of the buffer. Look for a low-latency or live mode in it, or keep it for sounds where that is not felt.",
                                                 { { "plugin", d.name }, { "where", where }, { "ms", String (ms, 1) } }));
            }
        };
        for (int si = 0; si < (int) def.slots.size(); ++si)
        {
            const auto& sd = def.slots[(size_t) si];
            PluginNode* sn = rt != nullptr && si < (int) rt->slots.size() ? rt->slots[(size_t) si].get() : nullptr;
            look (sd.plugin, sn, si, -1);
            for (int chainSlot : { si, ProgramDef::midiChainOf (si) })
                if (auto* chain = defChainFor (def, chainSlot))
                {
                    auto* rchain = rt != nullptr ? runtimeChainFor (*rt, chainSlot) : nullptr;
                    for (int ei = 0; ei < (int) chain->size(); ++ei)
                        look ((*chain)[(size_t) ei].plugin, rchain != nullptr && ei < (int) rchain->size() ? (*rchain)[(size_t) ei].get() : nullptr, chainSlot, ei);
                }
        }
        if (auto* chain = defChainFor (def, -1))
        {
            auto* rchain = rt != nullptr ? runtimeChainFor (*rt, -1) : nullptr;
            for (int ei = 0; ei < (int) chain->size(); ++ei)
                look ((*chain)[(size_t) ei].plugin, rchain != nullptr && ei < (int) rchain->size() ? (*rchain)[(size_t) ei].get() : nullptr, -1, ei);
        }
    };
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        for (int p = 0; p < InputDef::numPrograms; ++p)
        {
            const auto& def = setup.inputs[(size_t) i].programs[(size_t) p];
            if (def.isEmpty()) continue;
            inspect (i, p, getLoaded (i, p), def, setup.inputs[(size_t) i].name + " " + String (p + 1).paddedLeft ('0', 3)
                                                   + (def.name.isNotEmpty() ? " " + def.name : String()));
        }
    for (int o = 0; o < (int) setup.outputs.size(); ++o)
        inspect (outputAddress (o), 0, getLoaded (outputAddress (o), 0), setup.outputs[(size_t) o].chain, tr ("{name}'s master effects", { { "name", setup.outputs[(size_t) o].name } }));
    for (int k = 0; k < (int) setup.shared.size(); ++k)
        inspect (sharedAddress, k, getLoaded (sharedAddress, k), setup.shared[(size_t) k], tr ("{name} (shared)", { { "name", setup.shared[(size_t) k].name } }));
    for (int i = 0; i < (int) setup.inputs.size(); ++i)
        if (! setup.inputs[(size_t) i].rack.effects.empty())
            inspect (inputRackAddress (i), 0, getLoaded (inputRackAddress (i), 0), setup.inputs[(size_t) i].rack, tr ("{name}'s input effects", { { "name", setup.inputs[(size_t) i].name } }));
    for (int k = 0; k < (int) setup.sends.size(); ++k)
        inspect (sendAddress (k), 0, getLoaded (sendAddress (k), 0), setup.sends[(size_t) k].chain, tr ("the shared effect {name}", { { "name", setup.sends[(size_t) k].name } }));

    for (auto& m : missingFiles) add (CheckItem::problem, tr ("Plugin not installed: {plugin}.", { { "plugin", m } }));
    if (pluginsOk > 0) add (CheckItem::good, trn (pluginsOk, "{n} plugin running", "{n} plugins running"));
    if (loadingNow > 0) add (CheckItem::warning, trn (loadingNow, "{n} plugin is still loading. Check again in a moment.", "{n} plugins are still loading. Check again in a moment."));
    if (notLoaded > 0 && ! setup.preloadAllPrograms)
        add (CheckItem::warning, trn (notLoaded, "{n} plugin loads only when its sound is chosen, which can take seconds on stage. Untick Options > Inputs > Free up memory to keep every sound loaded.",
                                                 "{n} plugins load only when their sounds are chosen, which can take seconds on stage. Untick Options > Inputs > Free up memory to keep every sound loaded."));
    else if (notLoaded > 0 && preloadHeldForMemory)
        add (CheckItem::warning, trn (notLoaded, "{n} plugin is not loaded because memory is low: it loads when its sound is chosen, which can take seconds on stage. Close other applications, or use fewer or lighter plugins.",
                                                 "{n} plugins are not loaded because memory is low: each loads when its sound is chosen, which can take seconds on stage. Close other applications, or use fewer or lighter plugins."));

    // The songs about to be played: the set if one is chosen, else all of them.
    std::vector<int> songs;
    if (setup.currentSet >= 0 && setup.currentSet < (int) setup.sets.size()) songs = setup.sets[(size_t) setup.currentSet].songs;
    else for (int i = 0; i < (int) setup.songs.size(); ++i) songs.push_back (i);
    const auto folder = getChartsFolder();
    int filesOk = 0;
    for (int si : songs)
    {
        if (si < 0 || si >= (int) setup.songs.size()) continue;
        const auto& song = setup.songs[(size_t) si];
        for (auto& st : song.stems)
            if (folder.getChildFile (st.file).existsAsFile()) ++filesOk;
            else add (CheckItem::problem, tr ("{song}: its backing-track file {file} is missing.", { { "song", song.name }, { "file", st.file } }));
        for (auto& c : song.charts)
            if (folder.getChildFile (c.file).existsAsFile()) ++filesOk;
            else add (CheckItem::warning, tr ("{song}: its chart {chart} is missing.", { { "song", song.name }, { "chart", c.displayName() } }));
    }
    if (filesOk > 0) add (CheckItem::good, trn (filesOk, "{n} backing-track or chart file found", "{n} backing-track and chart files found"));

    // Tonight so far.
    if (autoRestarts > 0)
        add (CheckItem::warning, trn (autoRestarts, "{n} plugin has crashed and been restarted since StageRig started. The status bar named it; consider a different plugin for that sound.",
                                                    "{n} plugins have crashed and been restarted since StageRig started. The status bar named them; consider different plugins for those sounds."));
    if (const int g = guardSilenced.load(); g > 0)
        add (CheckItem::warning, trn (g, "A plugin sent out broken audio (not a number) once; the safety guard silenced it.", "A plugin sent out broken audio (not a number) {n} times; the safety guard silenced it."));
    if (const int g = guardLimited.load(); g > 0)
        add (CheckItem::warning, trn (g, "The safety guard turned the output down in {n} audio block: something is reaching full scale. Lower the master volume, or the loudest sound.",
                                         "The safety guard turned the output down in {n} audio blocks: something is reaching full scale. Lower the master volume, or the loudest sound."));

   #if JUCE_LINUX
    // On battery: a laptop that dies at the encore, or slows itself down to save power.
    for (auto& ps : File ("/sys/class/power_supply").findChildFiles (File::findDirectories, false))
        if (ps.getChildFile ("type").loadFileAsString().trim() == "Mains" && ps.getChildFile ("online").loadFileAsString().trim() == "0")
            add (CheckItem::warning, tr ("The computer is running on battery. Plug in the power supply."));
   #endif

    // Room for the recording, if there is one.
    const auto recFolder = getRecordingsFolder();
    const auto free = recFolder.getParentDirectory().getBytesFreeOnVolume();
    if (free > 0 && free < (int64) 2 * 1024 * 1024 * 1024)
        add (CheckItem::warning, tr ("Only {size} free on the disk: a recording of the gig would run out.", { { "size", File::descriptionOfSizeInBytes (free) } }));

    std::stable_sort (items.begin(), items.end(), [] (const CheckItem& a, const CheckItem& b) { return a.level > b.level; });
    return items;
}

} // namespace perf
