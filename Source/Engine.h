#pragma once

#include <array>

#include "Tuner.h"
#include "Takeover.h"
#include "Model.h"
#include "PluginHost.h"
#include "RemotePlugin.h"
#include "SongPlayer.h"
#include "MidiOuts.h"
#include "Recorder.h"
#include "MidiFx.h"
#include <ableton/Link.hpp>
#include "GmSynth.h"
#include "Midi2Inputs.h"
#include "ClockFollower.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <set>
#include <pthread.h>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace perf
{

/**
    The audio/MIDI engine.

    Owns the Setup document plus the live plugin instances for every loaded program.
    All public methods must be called from the message thread. Audio and MIDI
    callbacks run on their own threads and touch only the runtime structures,
    guarded by a single lock that is held for the duration of each audio block.

    Signal flow per program:
        for each slot:   MIDI -> [MIDI chain] -> sound -> [effect chain] -> * gain  --+
                                                                                       +-> sum -> [program effect chain] -> out
    A slot's sound is a plugin or an external instrument (a MIDI port, its
    audio back on interface inputs). Its MIDI chain holds
    MIDI processor plugins and MIDI sends.

    Plugins are addressed by (slot, effect): slot >= 0 selects a slot's effect
    chain, ProgramDef::midiChainOf (slot) its MIDI chain, slot == -1 the
    program-level chain; effect == -1 means the slot's sound itself.
*/
class Engine : private juce::AudioIODeviceCallback,
               private juce::MidiInputCallback,
               private juce::AsyncUpdater,
               private juce::Timer,
               private juce::ChangeListener
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        /** Inputs added/removed or a whole setup loaded. */
        virtual void setupChanged() {}
        /** A MIDI device was reconnected under its old port number: anything holding its ports opens them again. */
        virtual void midiDevicesReconnected() {}
        /** An output was added, removed or changed, or a master chain's plugin loaded or died. */
        virtual void outputsChanged() {}
        /** The send effects changed: added, removed, renamed, their effects. */
        virtual void sendsChanged() {}
        /** The mixing desk: a channel's level, mute, pan or groups, a group, or the click's level changed. */
        virtual void deskChanged() {}
        /** An input's own effects (InputDef::rack) changed: added, removed, moved, bypassed, loaded. */
        virtual void inputEffectsChanged (int /*input*/) {}
        virtual void outputVolumeLearned (int output, int cc) { juce::ignoreUnused (output, cc); }
        /** The active program of an input changed (via MIDI or UI). */
        virtual void programChanged (int inputIndex, int program) { juce::ignoreUnused (inputIndex, program); }
        /** Slots, effects or mappings of a program were edited, or its load state changed. */
        virtual void programContentChanged (int inputIndex, int program) { juce::ignoreUnused (inputIndex, program); }
        /** A program just left held plugins changed in their own windows, now in the setup: a change to save. */
        virtual void pluginStateCaptured (int inputIndex, int program) { juce::ignoreUnused (inputIndex, program); }
        /** A scene turned an instrument on or off, or to a level, or an effect on or bypassed, for now (Engine::setSlotLive, setEffectLive). */
        virtual void slotLiveChanged (int inputIndex, int program, int slot) { juce::ignoreUnused (inputIndex, program, slot); }
        /** A MIDI controller arrived while learn mode was armed. */
        virtual void learnReceived (int inputIndex, MappingDef::Source source, int number) { juce::ignoreUnused (inputIndex, source, number); }
        /** armLearn() waited for a controller and the one moved is one of the keyboard's eight knobs,
            which follow the instrument (SurfaceHub) and are never a mapping. */
        virtual void learnedKeyboardKnob (int inputIndex, int knob) { juce::ignoreUnused (inputIndex, knob); }
        /** A controller was pressed while waiting to learn the tap controller. */
        virtual void tapTempoLearned (int cc) { juce::ignoreUnused (cc); }
        /** armControlTeach() heard a controller: its number as the keyboard sends it. */
        virtual void controlTaught (int inputIndex, int incomingCC) { juce::ignoreUnused (inputIndex, incomingCC); }
        /** The tuner pedal was pressed on this input: open the tuner, or close it. */
        virtual void tunerPedal (int input) { juce::ignoreUnused (input); }
        /** The user touched a parameter in a plugin GUI (effect == -1 for an instrument). */
        virtual void parameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex) { juce::ignoreUnused (inputIndex, program, slot, effect, paramIndex); }
        virtual void statusMessage (const juce::String&) {}
        /** The backing track was armed, started, stopped or came to its end. */
        virtual void transportChanged() {}
        /** A knob taught in the input's SurfaceControls moved: `value` is where it
            is (0..127), or for relative knobs the steps it moved (+ right, - left).
            `exact` is where it is at full resolution, 0..1, from a keyboard
            speaking MIDI 2.0; otherwise -1. */
        virtual void surfaceKnob (int inputIndex, int knob, int value, bool relative, float exact) { juce::ignoreUnused (inputIndex, knob, value, relative, exact); }
        /** A button taught as a controller in the input's SurfaceControls was pressed. */
        virtual void surfaceButton (int inputIndex, int action) { juce::ignoreUnused (inputIndex, action); }
        /** catchControls() heard a control: a controller (or, when presses are caught, a key or a program
            button) of an input, by its number. `onChannel`: on the channel the input plays on, so its
            sounds would hear it. Kind none is the pitch wheel, which can be given nothing here. */
        virtual void controlHeard (int inputIndex, MarkerDef::Trigger::Kind kind, int number, bool onChannel) { juce::ignoreUnused (inputIndex, kind, number, onChannel); }
        /** A controller moved on the input while armSurfaceLearn() waited for one. */
        virtual void surfaceLearned (int inputIndex, int cc, int value) { juce::ignoreUnused (inputIndex, cc, value); }
    };

    /** @param startAudioDevice  pass false for headless tests; blocks are then rendered
                                 manually with renderBlockForTesting(). */
    Engine (PluginHost&, juce::PropertiesFile& settings, bool startAudioDevice = true);
    ~Engine() override;

    juce::AudioDeviceManager& getDeviceManager()    { return deviceManager; }
    PluginHost& getPluginHost()                     { return host; }

    /** Closes and reopens the current audio device (picks up a new PIPEWIRE_LATENCY). */
    void restartAudioDevice();
    /** Reopen audio in Audio...: the devices as chosen, an input that was left out or away included. */
    void reopenAudioAsChosen();
    /** Audio... open or closed. While someone is choosing there (see
        noteAudioWindowTouched) the device chosen is the choice, and the audio
        watch keeps its hands off. */
    void setAudioWindowOpen (bool isOpen)
    {
        audioWindowOpen = isOpen;
        if (isOpen) { benchedInput = {}; awayInput = {}; noteAudioWindowTouched(); }
        else changeListenerCallback (nullptr);
    }
    /** A click in the Audio window (or a list it dropped down). The window
        merely left open is not someone choosing: a device that drops out
        then is gone back to, not taken for the new choice -- a rig played
        with Audio... still open recovers as any other. */
    void noteAudioWindowTouched()                        { audioTouchedAt = juce::Time::getMillisecondCounter(); }

    //==============================================================================
    // Setup document
    const Setup& getSetup() const                   { return setup; }
    /** The definition at an address: a program, an output's master chain, an
        input's own effects, a shared instrument. Null when there is none. */
    const ProgramDef* findDef (int inputIndex, int program) const   { return defFor (inputIndex, program); }
    void loadSetup (Setup newSetup);
    /** Pulls the live plugin states into the model and returns a snapshot for saving. */
    /** `budgetMs` >= 0 bounds the whole capture: hosts that have stopped
        answering share one deadline instead of each costing a full wait. The
        model keeps whatever it last had for a plugin that does not answer. */
    /** `onlyChanged` asks only the plugins whose state may have changed since
        it was last read (RemotePlugin::stateMayHaveChanged): the autosave's
        way, because asking nineteen plugins at once stalls the ones that
        lock their audio to serialise -- a few seconds of static every
        minute. A save or a quit asks everything. */
    Setup captureSetup (int budgetMs = -1, bool onlyChanged = false, int quietMs = 0, bool* waiting = nullptr);
    /** `quietMs` > 0 makes captureSetup leave every plugin alone unless the
        keyboards and the backing track have been quiet for that long, because
        a plugin asked for its state mid-phrase is heard doing it. `waiting`
        says whether a plugin was passed over, so the caller can come back.
        This is the time since something was last held, heard or playing. */
    int getQuietMs() const;
    /** Whether a sound counts as being played: a key or pedal down does, and so
        does anything plainly heard, held or not (a latched arpeggio). Something
        faint does only as a tail, for a while after the last key (`sinceHeldMs`,
        -1: none yet): a synth's hiss or an amp's hum never stops, and would keep
        its plugin's state from ever being read. */
    static bool countsAsPlaying (bool held, float peak, juce::int64 sinceHeldMs)
    {
        constexpr float plainlyHeard = 2.0e-3f, faint = 1.0e-4f;       // -54 dB, -80 dB
        constexpr int longestTailMs = 15000;
        return held || peak > plainlyHeard || (peak > faint && sinceHeldMs >= 0 && sinceHeldMs < longestTailMs);
    }
    void setPreloadAllPrograms (bool);
    void setReleaseTailSeconds (double);
    /** Whether a program change leaves the outgoing program's held notes and
        sustain pedal to the player (it keeps sounding, taking note-offs and
        pedals but no new notes, and its tail starts when the last is let go),
        or releases everything at the change and lets the tail cover it. */
    void setHoldAcrossChange (bool);
    void setProgramChangesPick (Setup::PcPicks);

    // Tempo ----------------------------------------------------------------------
    /** One tempo for the whole rig, handed to every plugin so tempo-synced
        delays and arpeggiators have something to sync to. */
    double getTempoBpm() const                      { return setup.tempoBpm; }
    void setTempoBpm (double bpm);

    /** Registers one tap and returns the tempo it implies, or 0 while there are
        not yet enough taps to be sure. Sets the tempo itself once it is. */
    double tapTempo();

    /** Forgets the taps so far, so the next tap starts a fresh count. */
    void resetTapTempo();

    /** Announces a parameter change as a plugin's own callback would, so the
        path from "a plugin moved something" to "the tablet notices" can be
        tested without a plugin. */
    void notifyParameterTouchedForTesting (int inputIndex, int program, int slot, int effect, int paramIndex)
    { noteParameterTouched (inputIndex, program, slot, effect, paramIndex); }

    /** The rig's pedals: one job each, from a footswitch or button that sends
        a controller, on any input and any channel and in every program --
        these jobs belong to the rig, not to one sound. Only the press counts
        (a value of 64 or more). 0 = nothing assigned. One controller, one
        job: teaching a pedal a controller another pedal had takes it away
        from that one, and from an output's volume. */
    enum class Pedal { tapTempo, nextSong, prevSong, transport, section, looper, looperClear, tuner, count };
    static constexpr int numPedals = (int) Pedal::count;
    static juce::String pedalName (Pedal);                  // as the Pedals window says it: "Tap tempo", "Next song"...
    int  getPedalCC (Pedal) const;
    /** What a knob that reports where it is does when the value it turns is
        elsewhere (perf::TakeoverMode as 0 pickup, 1 scale, 2 jump): the rig's,
        for every keyboard that does not choose its own (SurfaceControls::takeover). */
    int  getKnobTakeover() const                    { return setup.knobTakeover; }
    void setKnobTakeover (int mode);
    /** The mode a keyboard's knobs work in: its own, or the rig's. Any thread. */
    perf::TakeoverMode takeoverOf (int inputIndex) const;
    void setPedalCC (Pedal, int cc);                        // 0 forgets
    /** The tablets' bookmarks (Setup::bookmarks): each address checked and
        made one a tablet can open, any that cannot be left out; at most
        Setup::maxBookmarks. Message thread. */
    void setBookmarks (std::vector<Setup::Bookmark>);
    /** Waits for the next press on any input and makes its controller the
        pedal's, so you press the pedal rather than look up what it sends; the
        listeners' statusMessage says so, and tapTempoLearned for the tap. One
        at a time: arming one lets go of any other waiting. */
    void armPedalLearn (Pedal);
    bool isPedalLearnArmed (Pedal p) const          { return pedalLearning.load() == (int) p; }
    bool isAnyPedalLearnArmed() const               { return pedalLearning.load() >= 0; }

    int getTapTempoCC() const                       { return getPedalCC (Pedal::tapTempo); }

    /** Ableton Link: the tempo and the beat shared over the network with
        anything else that has Link -- Live or Bitwig on another laptop, a
        phone's loop app, a DJ's software. On, the rig's tempo and Link's are
        one number, from whichever side changed it last, and Play on the
        backing track waits for the next shared bar line. With start/stop
        sync, Play and Stop go both ways too. Message thread. */
    void setLinkEnabled (bool on);
    bool isLinkEnabled() const                      { return link != nullptr && link->isEnabled(); }
    void setLinkStartStopSync (bool on);
    bool isLinkStartStopSync() const                { return link != nullptr && link->isStartStopSyncEnabled(); }
    int  getLinkPeers() const                       { return linkPeers.load(); }
    double getLinkTempoForTesting() const           { return link != nullptr ? link->captureAppSessionState().tempo() : 0.0; }

    /** MIDI clock out: 24 ticks a beat at the rig's tempo to these devices,
        with Start when the backing track starts and Stop when it stops, so
        a drum machine or an arpeggiator on a hardware synth keeps time with
        the rig. Message thread. */
    const std::vector<Setup::MidiPortRef>& getClockOut() const { return setup.clockOut; }
    bool sendsClockTo (const juce::String& identifier) const;
    void setClockTo (const juce::MidiDeviceInfo&, bool on);

    /** MIDI clock in: the rig's tempo follows this device's clock -- a drum
        machine or a sequencer that is the band's time. The tempo only: the
        rig takes its speed and not its bar lines. An empty device follows
        none. Message thread. */
    void setClockFrom (const juce::MidiDeviceInfo&);
    const Setup::MidiPortRef& getClockFrom() const  { return setup.clockIn; }
    /** Its Start and Stop also start and stop the backing track. */
    void setClockStartStop (bool on);
    bool isClockStartStop() const                   { return setup.clockInStartStop; }
    /** A device is followed and its clock is ticking now. Any thread. */
    bool isClockArriving() const;
    /** The devices a clock can come from. */
    static juce::Array<juce::MidiDeviceInfo> midiClockSources();
    /** One realtime message from the followed device (clock, Start, Continue, Stop); `seconds` is when it came. Its port's thread, or a test. */
    void clockInMessage (const juce::MidiMessage&, double seconds);
    /** Ticks produced since the engine started, for tests. */
    int  getClockTicksForTesting() const            { return clockTicks.load(); }

    /** Recording the gig: every output to a WAV as it leaves for the desk,
        and what the keyboards sent to a MIDI file, in a dated folder beside
        the setup. Message thread. */
    bool startRecording (juce::String& error);
    void stopRecording();
    bool isRecording() const                        { return recorder.isRecording(); }
    double getRecordingSeconds() const              { return recorder.elapsedSeconds(); }
    juce::File getRecordingFolder() const           { return recorder.getFolder(); }
    /** Where takes go: "<setup>.recordings/" beside the setup file. */
    juce::File getRecordingsFolder() const;
    void setTapTempoCC (int cc)                     { setPedalCC (Pedal::tapTempo, cc); }
    void armTapTempoLearn (bool b)                  { if (b) armPedalLearn (Pedal::tapTempo); else if (isPedalLearnArmed (Pedal::tapTempo)) cancelPedalLearns(); }
    bool isTapTempoLearnArmed() const               { return isPedalLearnArmed (Pedal::tapTempo); }

    /** Lets go of every pedal, button and knob learn that is waiting: the tap,
        the song, transport, section and looper pedals, an output's volume, and
        a keyboard's own controls. One learn at a time, and none once the
        window that started it is closed. The mappings' Learn MIDI has its own
        switch and is left alone. */
    void cancelPedalLearns();

    //==============================================================================
    // Inputs
    int  addInput (const juce::String& name, InputDef::Kind kind = InputDef::Kind::midi);
    void removeInput (int inputIndex);
    /** An audio input hears another input's keys (InputDef::notesFromName) -- or, another
        audio input's, the chords it plays; empty for none. */
    void setInputNotesFrom (int inputIndex, const juce::String& inputName);
    /** The chord an audio input is heard playing, for those that follow it: "Am"; empty when none. */
    juce::String chordHeard (int inputIndex) const;
    /** Which of the open device input channels an audio input listens to; right = -1 for mono. */
    void setInputAudioChannels (int inputIndex, int left, int right);
    /** An audio input program's trim, applied to the signal before its chain. */
    void setProgramInputGainDb (int inputIndex, int program, float dB);
    /** The device's open input channels, in the order an audio input counts
        them. Empty when no input device is open. */
    juce::StringArray getAudioInputChannelNames() const;
    //==============================================================================
    // Outputs: device channel pairs, each with a master chain and a volume.
    /** A master chain is addressed like a program's chain -- addEffect,
        getPlugin, openPluginEditor and the rest take (input, program) -- with
        this in place of the input index and 0 as the program. Negative, so it
        can never be mistaken for an input. */
    static int  outputAddress (int output)       { return -1 - output; }
    static bool isOutputAddress (int input)      { return input < 0 && input > sharedAddress; }
    /** The shared instruments (Setup::shared) are addressed the same way:
        this in place of the input, the shared instrument's index as the
        program, and slot 0. */
    static constexpr int sharedAddress = -1000000;
    static bool isSharedAddress (int input)      { return input == sharedAddress; }
    static int  outputFromAddress (int input)    { return -1 - input; }
    /** An input's own effects (InputDef::effects), the same way: this in
        place of the input, program 0, the rack's chain as slot -1. They stay
        whatever sound the input is on. */
    static constexpr int inputRackBase = -2000000;
    static int  inputRackAddress (int input)     { return inputRackBase - input; }
    static bool isInputRackAddress (int input)   { return input <= inputRackBase && input > sendAddressBase; }
    static int  inputFromRackAddress (int input) { return inputRackBase - input; }
    /** A send effect's chain (Setup::sends), the same way again. */
    static constexpr int sendAddressBase = -3000000;
    static int  sendAddress (int send)           { return sendAddressBase - send; }
    static bool isSendAddress (int input)        { return input <= sendAddressBase; }
    static int  sendFromAddress (int input)      { return sendAddressBase - input; }

    /** Send effects: a reverb or delay the setup shares, fed by each sound's
        send level. Returns the new send's index, or -1 when there are
        Setup::maxSends already. */
    int  addSend (const juce::String& name);
    /** Its plugins go, and every sound forgets its level for it. */
    void removeSend (int send);
    void setSendName (int send, const juce::String&);
    void setSendOutput (int send, int output);
    void setSendReturnDb (int send, float dB);
    /** How much of this sound goes to send `send`, and whether that is on. */
    void setProgramSend (int inputIndex, int program, int send, SendLevel);
    /** Tells every listener the sends have changed, for a change made from outside the engine. */
    void sendsWereChanged() { listeners.call ([] (Listener& l) { l.sendsChanged(); }); }

    /** The tuner: listens to one audio input (-1: none). Muted, the input's
        sound is silent while it listens -- tails ring out. */
    void setTuner (int inputIndex, bool muteWhileTuning);
    int  getTunerInput() const                    { return tunerInput; }
    bool isTunerMuting() const                    { return tunerMute; }
    /** The pitch of what the tuner input has played lately. Message thread. */
    Tuner::Reading readTuner();

    int  addOutput (const juce::String& name, int left, int right);
    /** The last output cannot be removed; inputs on a removed one land on the first. */
    void removeOutput (int output);
    void setOutputName (int output, const juce::String&);
    void setOutputChannels (int output, int left, int right);
    void setOutputGainDb (int output, float dB);
    /** A monitor mix, for in-ears (OutputDef::monitor): the output also hears
        every input, the backing track and the send effects, each at a level
        of its own in this mix. Never the first output. */
    void setOutputMonitor (int output, bool monitor);
    /** What a monitor mix is made of besides the inputs. */
    enum MonitorSource { monitorTrack = -1, monitorClick = -3 };
    /** ...and each send effect: heard there ahead of its return's fader, which is the house's. */
    static constexpr int monitorSend (int send) { return -100 - send; }
    static constexpr int sendOfMonitor (int source) { return source <= -100 ? -100 - source : -1; }
    /** A source's level in a monitor mix, -60 (off) to +12 dB: an input's number, a MonitorSource or monitorSend(). */
    void setMonitorLevel (int output, int source, float dB);
    /** A monitor mix listening to the house instead: while on, the output plays what
        leaves the first output (after its master effects and volume), at its own
        volume, and not its mix -- to check the house sound from the stage. For now,
        never saved. */
    void setOutputHearsHouse (int output, bool on);
    bool outputHearsHouse (int output) const;
    /** The loudest the input has been since last asked, ahead of its fader: what the monitor mixes are given. */
    float takeInputPrePeak (int inputIndex);
    float getMonitorLevel (int output, int source) const;
    /** The mixing desk. An input is a channel: its level in the house whatever
        sound it is on (-60 off to +12 dB; what it sends to the send effects
        follows it), its mute, its place left to right, and the groups it is in
        (a bit each). The monitor mixes hear the input ahead of its level and its
        mute: neither reaches them. */
    void setInputLevelDb (int inputIndex, float dB);
    void setInputMuted (int inputIndex, bool muted);
    void setInputPan (int inputIndex, float pan);
    void setInputGroups (int inputIndex, int mask);
    /** The channel's own send to a send effect (InputDef::channelSends): -60 is off;
        after the fader, or ahead of it. */
    void setInputSendDb (int inputIndex, int send, float dB);
    void setInputSendPre (int inputIndex, int send, bool pre);
    /** Solo: hear these channels alone. With a listening output chosen (an output
        for the engineer's headphones) that output plays the soloed channels by
        themselves, as they are ahead of their faders, and the house is untouched.
        With none (-1) it is in place: the other channels go quiet in the house.
        Solos are for now, never saved; where they are listened to is. */
    void setInputSolo (int inputIndex, bool solo);
    bool isInputSolo (int inputIndex) const;
    bool anySolo() const                            { return soloCount.load() > 0; }
    void clearSolos();
    void setSoloOutput (int output);
    /** A song's own mix: on, the song takes the house faders and mutes as
        they are now and brings them back whenever it is chosen; off, it
        plays on the setup's mix again. */
    void setSongOwnMix (int songIndex, bool on);
    bool songHasOwnMix (int songIndex) const;
    /** The loudest the input has been in the house since last asked, after its level (1 = full scale). */
    float takeInputPeak (int inputIndex);
    /** A group: one fader and one mute over the inputs in it. The new one's number, or -1 at the limit. */
    int addMixGroup (const juce::String& name);
    void removeMixGroup (int group);
    void setMixGroupName (int group, const juce::String&);
    void setMixGroupLevelDb (int group, float dB);
    void setMixGroupMuted (int group, bool muted);
    /** Finding feedback. While it is on, every audio input is listened to for a
        ring: one steady, narrow tone standing well clear of everything around
        it. `ringing()` is the one heard now (input -1: none). A notch is a
        narrow cut at that frequency on that input, ahead of its effects; one
        added where there is one already makes that one deeper. */
    struct Ringing { int input = -1; float hz = 0.0f; };
    void setFindFeedback (bool on);
    bool isFindingFeedback() const                  { return findFeedback.load(); }
    Ringing ringing() const                         { return heardRinging; }
    /** One look at every audio input, now: the clearest ring, heard for however short a time. Message thread. */
    Ringing listenForRinging();
    void addInputNotch (int inputIndex, float hz);
    void removeInputNotch (int inputIndex, int notch);
    /** The click's and the count-in's level, -60 (off) to +12 dB. */
    void setClickDb (float dB);
    /** Whether a recording keeps each input on its own as well (from the next one started). */
    void setRecordInputs (bool on)                  { setup.recordInputs = on; }
    /** For the mixer's meters: the loudest an instrument, a send effect's
        return or an output has been since last asked (1 = full scale). */
    float takeSlotPeak (int inputIndex, int program, int slot);
    float takeSendPeak (int send);
    float takeOutputPeak (int output);
    /** A controller, on any input and channel, that moves this output's volume; 0 = none. */
    void setOutputVolumeCC (int output, int cc);
    /** How loud the output is with its volume pedal all the way up: 0 dB (as before) to +12 dB. */
    void setOutputPedalTopDb (int output, float dB);
    /** The next controller to arrive becomes that output's volume control. -1 cancels. */
    void armOutputVolumeLearn (int output);
    bool isOutputVolumeLearnArmed() const        { return outputLearn.load() >= 0; }
    void setInputOutput (int inputIndex, int output);
    /** The device's open output channels, in callback order. */
    juce::StringArray getAudioOutputChannelNames() const;
    /** Opens at least this many device output channels, best effort. */
    bool ensureAudioOutputsOpen (int channelsNeeded);

    /** What is wrong with the device setup, if anything, in plain words: a
        buffer too small for a hardware interface, input and output on
        different devices. Empty when all is well. */
    juce::StringArray deviceWarnings (bool withRealtime = true) const;

    /** An audio input's level before its trim: the peak on each side, falling
        at 20 dB a second, and whether it clipped within the last two seconds.
        Zero for a keyboard input. Read from any thread. */
    struct InputLevel { float left = 0.0f, right = 0.0f; bool clipped = false; };
    InputLevel getInputLevel (int inputIndex) const;
    /** The same for an output, as it leaves StageRig: after its effects and its level. Looking does not reset it. */
    InputLevel getOutputLevel (int output) const;
    /** How many MIDI messages this input has taken in since the start, from its
        keyboard and its added controllers: it only ever counts up, so a light
        that blinks watches it change. Read from any thread. */
    juce::uint32 getInputMidiCount (int inputIndex) const;

    /** One message as an input heard it, for the MIDI monitor. */
    struct MidiSeen
    {
        enum class What { plain, accepted, respondOff, wrongProgramChannel, otherChannel };
        double timeMs = 0.0;             // Time::getMillisecondCounterHiRes when it came
        int input = 0;
        juce::MidiMessage message;       // as the device sent it, on the channel it sent it on
        int movedToChannel = 0;          // an added controller's message, moved to this channel; 0 = where it came
        juce::String controller;         // the added controller it came from; empty = the input's own keyboard
        What what = What::plain;         // a program change: accepted or why not; anything else off the input's channel: otherChannel
        int wants = 0;                   // the channel the input wanted instead (wrongProgramChannel, otherChannel)
    };
    /** The monitor is open: messages are kept (the last thousand) while it is. */
    void setMidiMonitor (bool on);
    /** Appends the messages kept after number `since` and returns the newest's number, to ask from next time. */
    juce::uint64 readMidiSeen (std::vector<MidiSeen>& out, juce::uint64 since) const;
    /** Opens the device's inputs if none are, best effort: the output device's
        own inputs, with its default channels. False when that cannot be done,
        in which case Audio settings is where to choose one. */
    bool ensureAudioInputsOpen();
    void setInputName (int inputIndex, const juce::String&);
    void setInputMidiDevice (int inputIndex, const juce::MidiDeviceInfo&);
    void setInputProgramChangeChannel (int inputIndex, int channel);
    void setInputChannel (int inputIndex, int channel);
    /** The keyboard's extra controllers, by device name: see InputDef::extraDeviceNames. */
    void setInputExtraDevices (int inputIndex, const juce::StringArray& names);
    /** A keyboard swapped for another (InputDef::controlSwaps): what arrives as
        `from` is heard as `to`. Replaces the input's whole list. */
    void setInputControlSwaps (int inputIndex, const std::map<int, int>& swaps);
    void setInputControlNames (int inputIndex, const std::map<int, juce::String>& names);
    /** The next controller moved on this input's keyboard is reported, as it
        arrives and before any swap, to the listeners' controlTaught -- and does
        nothing else. -1 stops waiting. */
    void armControlTeach (int inputIndex);
    int  getControlTeachInput() const { return controlTeachInput.load(); }
    /** Every controller number the setup gives a job to on this input -- its
        sounds' mappings, the panel knobs' controllers, the keyboard's knobs and
        buttons, the rig's pedals -- each with what it does there, for the
        Controls window. */
    struct ControlUse { int cc = 0; juce::StringArray jobs; };
    /** One job a control has been given: what the Learn window teaches, says
        is taken already, and forgets, and the Learned list shows. */
    struct ControlJob
    {
        enum class Kind { mapping, panelKnob, pedal, outputVolume, songPart, physicalKnob, button };
        using By = MarkerDef::Trigger::Kind;
        Kind kind = Kind::panelKnob;
        int input = -1;                       // the input whose control it is; -1: a control of any of them
        By by = By::none;                     // what works it: none (nothing yet), a key, a controller, a program button
        int number = 0;
        juce::String button;                  // a keyboard's own button that is not MIDI (SurfaceControls::buttons)
        /* mapping: address, program, place in the list. panelKnob: address, program, chain, place in the chain.
           pedal: Pedal. outputVolume: the output. songPart: song, part. physicalKnob: knob. button: SurfaceControls::Action. */
        int a = 0, b = 0, c = 0, d = 0;
        juce::String what, where;             // "Drive"; "sound 003 Rock Organ on Upper"

        bool isSame (const ControlJob& o) const
        {
            return kind == o.kind && a == o.a && b == o.b && c == o.c && d == o.d
                && (input == o.input || (kind != Kind::physicalKnob && kind != Kind::button));
        }
        bool isTaught() const { return by != By::none || button.isNotEmpty(); }
    };
    /** Every job taught, on every input: the sounds', the inputs' own effects', the outputs' and sends', the rig's and the songs'. */
    std::vector<ControlJob> controlJobs() const;
    /** The job goes back to having no control. */
    void forgetControlJob (const ControlJob&);
    /** What a new control `by` / `number` on `input` for `job` means for a job that control has:
        nothing; they can work together; the other loses it; the other waits while this one has it
        (one is heard ahead of the other); or this one waits for the other (a song's part, while its song is up). */
    enum class Meets { no, together, takes, otherWaits, thisWaits };
    Meets howTheyMeet (const ControlJob& job, int input, ControlJob::By by, int number, const ControlJob& other) const;

    /** While something other than `none` is caught, controls are told to
        controlHeard and do nothing else: `controls`, any controller moved;
        `pedals`, a controller past half way; `presses`, that, a key or a
        program button. A sustain pedal let go is always let through. */
    enum class Catching { none, controls, pedals, presses };
    void catchControls (Catching);
    std::vector<ControlUse> controlUses (int inputIndex) const;
    /** Which of them are plugged in and heard now. */
    juce::StringArray getInputExtraDevicesHeard (int inputIndex) const;
    void setInputRespondToProgramChange (int inputIndex, bool);
    /** Left out of the Stage and Perform views and the tablet (InputDef::hiddenOnStage). */
    void setInputHiddenOnStage (int inputIndex, bool);
    /** A keyboard's notes not played (InputDef::notesMuted); what it is holding is let go. */
    void setInputNotesMuted (int inputIndex, bool);
    /** The input's keyboard has been told to send SurfaceControls::autoKnobCC.. for
        its untaught knobs (MIDI-CI): those controllers turn the knobs. Not saved. */
    void setInputAutoKnobs (int inputIndex, bool);
    bool isInputAutoKnobs (int inputIndex) const;
    /** The keyboard knob (0..7) this controller on the input turns, taught or told, or -1. */
    int keyboardKnobFor (int inputIndex, int cc) const;
    /** Hears the input's keyboard as MIDI 1.0 even when it speaks MIDI 2.0 (InputDef::midi1Only). */
    void setInputMidi1Only (int inputIndex, bool);
    /** Whether this MIDI input belongs to a keyboard speaking MIDI 2.0. */
    static bool isMidi2Device (const juce::String& identifier)      { return Midi2Inputs::isMidi2 (identifier); }
    /** Whether the input's keyboard is being heard as MIDI 2.0 now. */
    bool isInputHeardAsMidi2 (int inputIndex) const;
    /** The keyboard's knobs and buttons (Model.h's SurfaceControls). */
    void setInputControls (int inputIndex, const SurfaceControls&);
    /** The next controller on that input is reported to surfaceLearned()
        instead of playing; -1 stops waiting. */
    void armSurfaceLearn (int inputIndex)          { surfaceLearnInput.store (inputIndex); }
    int  getSurfaceLearnInput() const              { return surfaceLearnInput.load(); }
    /** Re-scans MIDI devices and re-opens the ones the setup refers to (hot-plug). */
    void refreshMidiDevices();

    //==============================================================================
    // Programs
    void selectProgram (int inputIndex, int program);

    //==============================================================================
    // Songs and sets
    //
    // A program is a sound; a song is the moment the band starts playing. One
    // song sets every keyboard at once and brings its own tempo, because that
    // is what "the next number" means on stage.

    const std::vector<SongDef>& getSongs() const { return setup.songs; }
    const std::vector<SetDef>&  getSets()  const { return setup.sets; }

    int addSong (const juce::String& name);            // returns its index
    int addSong (const SongDef&);                      // one made elsewhere (SongFiles), whole
    void removeSong (int songIndex);

    /** Moves a song within the master list. Every set holds indices into that
        list, so they are rewritten to follow: reordering songs must never
        change what a set plays. Returns where it ended up. */
    int moveSong (int songIndex, int delta);
    void setSongName (int songIndex, const juce::String&);
    void setSongNotes (int songIndex, const juce::String&);
    void setSongTempo (int songIndex, double bpm);     // 0 = leave the tempo alone
    /** The song's transpose, moving what it moves now (see SongDef::transposeMovesChart). */
    void setSongTranspose (int songIndex, int semitones);
    /** The song's transpose from its written key, and whether it moves the
        chart (shown in the key played, keyboards as they are) or the keyboards
        (chart as written, notes shifted). The song in play follows at once. */
    void setSongShift (int songIndex, int semitones, bool movesChart);
    /** True when one of the song's chord charts names its key, so it can be
        shown in another. Read from the files, kept until they change. */
    bool songChartCanMove (int songIndex) const;
    /** The song's key: its root (0 = C .. 11 = B, -1 = none) and scale (an index
        into MidiFx::scaleModes). The Scale and Run effects that follow the song's
        key take it up when the song is selected -- now, if it is the song in play
        -- and a chord chart that names its key is shown in it. */
    void setSongKey (int songIndex, int root, int mode);
    /** The key the effects are in for the song in play: its key moved by the
        live transpose, as the notes they hear are. False when it has none. */
    bool keyInPlay (int& root, int& mode) const;
    /** `d` as the engine runs it: a Scale or Run that follows the song's key is in the key in play. */
    EffectDef effectiveEffectDef (const EffectDef& d) const;
    /** The keyboards' notes shifted by this many semitones on the way in: the
        song's setting, or a change made on the night. The backing track and
        the audio inputs are not shifted. A note held across a change is let
        go at the key it started on. */
    void setTranspose (int semitones);
    int  getTranspose() const { return liveTranspose.load(); }
    /** The song in play -- the set's current one -- or -1. */
    int  currentSongIndex() const;
    void setSongProgram (int songIndex, int inputIndex, int program);   // -1 = leave that input alone

    /** Fills a song from what is loaded right now: every input's current
        program, and the current tempo. Building a set is then "get the sound
        right, press Capture". */
    void captureSong (int songIndex, bool keepLeftAlone = false);   // keepLeftAlone: a keyboard the song leaves alone stays left alone
    void addSongChart (int songIndex, const ChartRef&);
    void removeSongChart (int songIndex, int chartIndex);
    /** The key a Guitar Pro chart is written in (ChartRef::writtenIn): 0..11, or -1 for what the file says. */
    void setSongChartWrittenIn (int songIndex, int chartIndex, int majorTonic);
    /** Whether a Guitar Pro chart going up moves its fret numbers (true) or marks a capo (ChartRef::moveFrets). */
    void setSongChartMoveFrets (int songIndex, int chartIndex, bool moveFrets);
    /** Whose chart it is (ChartRef::stand), or with a part from 0 whose that part of it is (ChartRef::partStands);
        an empty name gives it back to everyone. */
    void setSongChartStand (int songIndex, int chartIndex, const juce::String& stand, int part = -1);

    /** The file the setup was loaded from or last saved to, or none. The
        charts folder sits beside it, so both the desktop and the tablet
        server derive the same place from here. */
    /** Also makes the current song's track ready again: its files live beside this file. */
    void setSetupFile (const juce::File& f);
    juce::File getSetupFile() const          { return setupFile; }
    juce::File getChartsFolder() const       { return chartsFolderFor (setupFile); }
    /** A chart or backing-track file of the setup, by the name the setup keeps for it: in the charts
        folder itself, or no file at all. A setup from someone else may name anything (../../.ssh/...),
        and what is named is shown on the screen and written to on Save. */
    juce::File chartFile (const juce::String& name) const
    {
        const auto folder = getChartsFolder();
        if (folder == juce::File() || name.isEmpty() || name.containsAnyOf ("/\\") || name.startsWithChar ('.')) return {};
        const auto f = folder.getChildFile (name);
        return f.isAChildOf (folder) ? f : juce::File();
    }

    /** Selects every input's program for this song and applies its tempo.
        Inputs the song leaves at -1 are not touched. */
    void selectSong (int songIndex, int scene = 0);     // scene: for a song played by hand, the one to open on

    int addSet (const juce::String& name);
    void removeSet (int setIndex);

    /** Moves a set within the list. Returns its new index. */
    int moveSet (int setIndex, int delta);
    void setSetName (int setIndex, const juce::String&);
    void setSetSongs (int setIndex, const std::vector<int>& songIndices);
    /** Set-list editing a step at a time, as from the stand: a song put on the
        end, one taken out, one moved a step. The position being played follows
        the song it was on; taking that song out leaves no position (the song
        itself keeps playing). */
    void addSongToSet (int setIndex, int songIndex);
    void removeFromSet (int setIndex, int position);
    void moveInSet (int setIndex, int position, int delta);
    /** A copy of a set list under a new name -- last gig's set with three changes. Returns its index, or -1. */
    int duplicateSet (int setIndex, const juce::String& name);
    /** A song in a set list put straight at another place in it. The song in play keeps its place. */
    void placeInSet (int setIndex, int from, int to);
    /** A copy of a song, with instruments of its own for its MIDI files. Its number, or -1. */
    int duplicateSong (int songIndex, const juce::String& name = {});
    /** The song that Next goes to, as a place in the set list being played; -1 at its end, or with none. */
    int nextInSet() const;

    /** Which set is being played and how far into it. -1 = none. */
    int getCurrentSet() const        { return setup.currentSet; }
    int getCurrentSongInSet() const  { return setup.currentSongInSet; }
    void selectSet (int setIndex);
    void selectSongInSet (int position);
    void nextSong();
    void previousSong();

    /** Footswitches that step through the set: Pedal::nextSong and prevSong. */
    int  getNextSongCC() const                      { return getPedalCC (Pedal::nextSong); }
    int  getPrevSongCC() const                      { return getPedalCC (Pedal::prevSong); }
    void setNextSongCC (int cc)                     { setPedalCC (Pedal::nextSong, cc); }
    void setPrevSongCC (int cc)                     { setPedalCC (Pedal::prevSong, cc); }
    void armSongLearn (bool forNext)                { armPedalLearn (forNext ? Pedal::nextSong : Pedal::prevSong); }
    bool isSongLearnArmed() const                   { return isPedalLearnArmed (Pedal::nextSong) || isPedalLearnArmed (Pedal::prevSong); }
    bool isSongLearnArmed (bool forNext) const      { return isPedalLearnArmed (forNext ? Pedal::nextSong : Pedal::prevSong); }

    //==============================================================================
    // Backing tracks: a song's stems, played from the folder beside the setup.
    void addSongStem (int songIndex, const StemDef&);
    void removeSongStem (int songIndex, int stemIndex);
    void setSongStem (int songIndex, int stemIndex, const StemDef&);
    void setSongCountIn (int songIndex, int beats, int output);
    void setSongMarkers (int songIndex, const std::vector<MarkerDef>&);
    /** The click through the song, and its accent; takes effect at once if the song is the one armed. */
    void setSongClick (int songIndex, bool on, int beatsPerBar);
    /** When a part asked for takes over while the song's backing track plays. */
    void setSongJumpAt (int songIndex, SongDef::JumpAt);
    /** Where beat 1 of bar 1 falls in the song's files (seconds): the click and the count-in line up with it. */
    void setSongFirstBeat (int songIndex, double seconds);
    /** Where Play from the top begins in the song's files (seconds); 0 = the first sound. */
    void setSongStart (int songIndex, double seconds);
    /** The tempo the song's audio files were made at (0 = unknown). With the
        song's tempo set to something else, the files play stretched to it. */
    void setSongTrackBpm (int songIndex, double bpm);
    /** The song's tempo, its files' tempo and its first beat in one edit: the files are re-read once, if the stretch changed. */
    void setSongTempoAndFiles (int songIndex, double tempoBpm, double trackBpm, double firstBeat);
    /** Whether the song's transpose also moves its files' pitch. */
    void setSongTransposeTrack (int songIndex, bool on);
    /** How the armed track is playing against its files: 1 = as they are. */
    double getTrackTimeScale() const                { return player != nullptr ? player->getTimeScale() : 1.0; }
    int    getTrackPitchSemitones() const           { return player != nullptr ? player->getPitchSemitones() : 0; }
    /** Where the armed track will start from while stopped (seconds). */
    double getTrackCue() const                      { return player != nullptr ? player->getCueSeconds() : 0.0; }

    /** The song whose track is ready to play: the one selected last, or -1. */
    int  getTrackSong() const                       { return trackSong; }
    bool hasTrack() const                           { return player != nullptr && (player->hasStems() || player->hasClick()); }
    /** False while the stems are still being read into memory. */
    bool isTrackReady() const                       { return player != nullptr && player->isReady(); }
    float getTrackLoadProgress() const              { return player != nullptr ? player->getLoadProgress() : 0.0f; }
    bool isTrackRunning() const                     { return player != nullptr && player->isRunning(); }
    bool isTrackCountingIn() const                  { return player != nullptr && player->getState() == SongPlayer::State::countIn; }
    double getTrackPosition() const                 { return player != nullptr ? player->getPositionSeconds() : 0.0; }
    double getTrackLength() const                   { return player != nullptr ? player->getLengthSeconds() : 0.0; }
    /** Starts the armed song's track from the top, after its count-in. */
    void startTrack();
    void stopTrack();
    void toggleTrack();

    /** Sections of the armed track. A section asked for while playing comes
        when the current one ends; while stopped, it is where Play starts. */
    int  getTrackSectionCount() const               { return player != nullptr ? player->getNumSections() : 0; }
    juce::String getTrackSectionName (int i) const  { return player != nullptr ? player->getSectionName (i) : juce::String(); }
    double getTrackSectionStart (int i) const       { return player != nullptr ? player->getSectionStart (i) : 0.0; }
    bool isTrackSectionVamp (int i) const           { return player != nullptr && player->isSectionVamp (i); }
    int  getTrackSectionMarker (int i) const        { return player != nullptr ? player->getSectionMarker (i) : -1; }
    /** Does what one action says, now: the section's cue sheet, one line. Also for trying one out from the window. */
    void performAction (int songIndex, const ActionDef&, float fadeSeconds = 0.0f);
    /** A line of words for an action, for the window and the tablet. */
    juce::String describeAction (const ActionDef&) const;
    /** Message thread: the MIDI output ports StageRig can send to, for choosing one. */
    /** The MIDI outputs worth offering: the system's own "Midi Through" loopback
        is left out -- it is always there, goes nowhere, and looks like a choice. */
    static juce::Array<juce::MidiDeviceInfo> midiOutputDevices();
    void sendMidiToDevice (const juce::String& identifier, const juce::String& name, const juce::MidiMessage&);
    int  getTrackSection() const                    { return player != nullptr ? player->getCurrentSection() : -1; }
    int  getQueuedTrackSection() const              { return player != nullptr ? player->getQueuedSection() : -1; }
    bool isTrackVamping() const                     { return player != nullptr && player->isVamping(); }
    void queueTrackSection (int index);
    void releaseVamp();
    /** One pedal: releases a vamp, or else queues the next section. For a song with scenes, the next scene. */
    void advanceTrack();

    /** Scenes: a song played by hand -- no backing track, no click -- uses
        its sections as scenes: verse, chorus, solo, each a list of actions
        (every keyboard's program, a part, an effect, a cue) that happen at
        once when the scene is chosen, from Next, the section footswitch or
        the tablet. Entering the song enters its first scene. */
    bool songHasScenes (int songIndex) const;
    /** True while an instrument is on or off, or at a level, or an effect is on or bypassed, for now only: what plays is not quite the sounds as saved. */
    bool partChangedLive() const;
    int  getScene() const                           { return currentScene; }     // the scene in play, or -1
    int  getSceneCount() const;                                                  // of the song in play
    void selectScene (int index);                                                // does its actions now
    /** A new scene at the end, named, holding the programs loaded now; returns its index. */
    int  addScene (int songIndex, const juce::String& name);
    /** The scene's program actions become the programs loaded now (other actions kept). */
    void captureScene (int songIndex, int sceneIndex);
    void moveScene (int songIndex, int from, int to);
    /** A part's own trigger (MarkerDef::Trigger): waits for the next key, pad,
        button, pedal or program button on any input and gives it to that part,
        taking it from another part of the song that had it. Message thread. */
    void armPartLearn (int songIndex, int part);
    void cancelPartLearn()                                  { partLearning.store (false); }
    bool isPartLearnArmed (int songIndex, int part) const   { return partLearning.load() && partLearnSong == songIndex && partLearnPart == part; }
    void setPartTrigger (int songIndex, int part, MarkerDef::Trigger);
    /** "C2 on Upper"; empty for none. */
    juce::String describeTrigger (const MarkerDef::Trigger&) const;

    int  getSectionCC() const                       { return getPedalCC (Pedal::section); }
    void setSectionCC (int cc)                      { setPedalCC (Pedal::section, cc); }
    void armSectionLearn()                          { armPedalLearn (Pedal::section); }
    bool isSectionLearnArmed() const                { return isPedalLearnArmed (Pedal::section); }

    /** Looping a passage on a keyboard: record what you play, and it goes
        round in whole bars at the rig's tempo while you play over it. One
        pedal does it all -- press to record, press to play, press to stop,
        press to play again -- and a second clears. The pedal works on the
        keyboard it is pressed on; the button on the panel on the selected one. */
    enum class LoopState { empty, recording, playing, stopped };
    LoopState getLoopState (int inputIndex) const;
    int  getLoopBars (int inputIndex) const;
    void loopPedal (int inputIndex);
    void loopClear (int inputIndex);
    void loopStop (int inputIndex);
    int  getLooperCC() const                        { return getPedalCC (Pedal::looper); }
    int  getLooperClearCC() const                   { return getPedalCC (Pedal::looperClear); }
    void setLooperCC (int cc)                       { setPedalCC (Pedal::looper, cc); }
    void setLooperClearCC (int cc)                  { setPedalCC (Pedal::looperClear, cc); }
    void armLooperLearn (bool clearPedal)           { armPedalLearn (clearPedal ? Pedal::looperClear : Pedal::looper); }
    bool isLooperLearnArmed (bool clearPedal) const { return isPedalLearnArmed (clearPedal ? Pedal::looperClear : Pedal::looper); }
    /** The backing-track input: where the songs' MIDI files play. -1 while none. */
    int  getTrackInput() const                      { return setup.trackInput(); }
    /** Makes the backing-track input if there is none, and returns its index. */
    int  ensureTrackInput();
    /** The song's program on the backing-track input, made (named after the
        song, with the General MIDI player) if the song has none yet. */
    int  ensureTrackProgram (int songIndex);
    /** The one instrument of `program` that plays channel `channel`: it
        listens to it (alone, if it was hearing every channel) and every
        other one stops. -1 = none plays it. */
    void assignPart (int inputIndex, int program, int channel, int slot);
    /** Which instrument of `program` plays `channel`, or -1 (the first found). */
    int  partInstrument (int inputIndex, int program, int channel) const;
    /** A part's mute: the GM player's channel mute when it plays the part, else the instrument's enable. */
    void setPartMuted (int inputIndex, int program, int channel, bool muted);
    bool isPartMuted (int inputIndex, int program, int channel) const;

    /** While stopped: the armed track starts from here (seconds) on the next Play. */
    void cueTrack (double seconds)                  { if (player != nullptr) player->cue (seconds); }
    /** Reads a song's files again (after the MIDI editor saved one), if it is the armed song. */
    void reloadTrack (int songIndex)                { if (songIndex == trackSong) armTrack (songIndex); }
    /** Loads (or reloads) the track for this song, stopping whatever was playing. */
    void armTrack (int songIndex);

    /** The General MIDI soundfont MIDI stems play through; empty = the system's
        (FluidR3_GM). Kept in the settings, as it belongs to the machine. */
    juce::File getGmSoundfont() const;
    void setGmSoundfont (const juce::File&);

    int  getTransportCC() const                     { return getPedalCC (Pedal::transport); }
    void setTransportCC (int cc)                    { setPedalCC (Pedal::transport, cc); }
    void armTransportLearn()                        { armPedalLearn (Pedal::transport); }
    bool isTransportLearnArmed() const              { return isPedalLearnArmed (Pedal::transport); }
    void setProgramName (int inputIndex, int program, const juce::String&);

    /** The program's category ("Organs", "Strings"), or empty for ungrouped. */
    void setProgramGroup (int inputIndex, int program, const juce::String&);

    /** Every group name in use on this input, in the order the programs appear,
        so a picker can offer what is already there rather than inviting
        "Organ", "organs" and "Organ " as three separate groups. */
    juce::StringArray getProgramGroups (int inputIndex) const;
    bool isProgramLoaded (int inputIndex, int program) const;
    /** Whether the input's program in play holds a key or the sustain pedal (as the audio thread last saw it; for tests). */
    bool isHoldingNotes (int inputIndex) const;
    void copyProgram (int inputIndex, int from, int to);
    /** Sound `from` to number `to`, and whatever was at `to` to `from` (nothing,
        for an empty one): a move. The songs, their parts' actions and the
        sound the keyboard is on follow it, so nothing plays anything else. */
    void moveProgram (int inputIndex, int from, int to);
    void clearProgram (int inputIndex, int program);
    /** The program as it sounds now, its plugins' state pulled in: to save it as a sound. */
    ProgramDef captureProgram (int inputIndex, int program);
    /** Puts `def` in place of the program, rebuilt at once if it is loaded: a sound opened. */
    void replaceProgram (int inputIndex, int program, const ProgramDef& def);
    /** `def`'s instruments added after the program's own, with their effects,
        mappings, panel knobs and actions; the program's own stay as they sound
        now. What belongs to `def` as a whole -- its own effects on the summed
        sound, its sends, its name -- is not taken; returns how many of its
        whole-sound effects were left out. */
    int addProgramAlongside (int inputIndex, int program, const ProgramDef& def);

    //==============================================================================
    // Slots (instruments)
    bool addSlot (int inputIndex, int program, const juce::PluginDescription&, juce::String& error);
    void removeSlot (int inputIndex, int program, int slot);
    /** An instrument on or off, and its level. While a song with parts is in play these change
        the sound that is playing for now only (see editIsForThePart); otherwise the sound itself. */
    void setSlotEnabled   (int inputIndex, int program, int slot, bool);
    bool editIsForThePart (int inputIndex, int program) const;
    void setSlotGainDb    (int inputIndex, int program, int slot, float);
    /** What brings an instrument to the loudness of the others (SlotDef::matchDb), under its level. */
    void setSlotMatchDb   (int inputIndex, int program, int slot, float);
    /** Listens to an instrument as it is played, until cancelled or it has heard
        enough; levelMatch() then says so once, and what it would be matched by. */
    bool startLevelMatch  (int inputIndex, int program, int slot);
    void cancelLevelMatch();
    struct LevelMatch { int input = -1, program = -1, slot = -1; float heard = 0.0f; bool done = false; float matchDb = 0.0f; };
    /** The one under way: `input` -1 when there is none. `heard` runs from 0 to 1. */
    LevelMatch levelMatch();
    /** A sampled instrument just added (or put in another's place) is matched by
        itself, from its files, in the background; what each came to is kept beside the settings. */
    void setMatchSampledInstruments (bool b) { matchSampled = b; }
    /** The same, always on the sound itself. */
    void setSlotEnabledInSound (int inputIndex, int program, int slot, bool);
    void setSlotGainDbInSound  (int inputIndex, int program, int slot, float);
    /** A scene's instrument action: on or off and at a level for now, the
        program as saved left as it is (selectProgram puts it back). */
    void setSlotLive (int inputIndex, int program, int slot, bool on, float gainDb, float fadeSeconds = 0.0f);
    /** What the instrument does now: a scene's live setting, else as saved. */
    bool  slotEnabledNow (int inputIndex, int program, int slot) const;
    float slotGainDbNow  (int inputIndex, int program, int slot) const;
    /** A scene's effect action: bypassed or on for now, the program as saved left as it is. */
    void setEffectLive (int inputIndex, int program, int chain, int effect, bool on);
    bool effectBypassedNow (int inputIndex, int program, int chain, int effect) const;
    void setSlotTranspose (int inputIndex, int program, int slot, int);
    void setSlotKeyRange  (int inputIndex, int program, int slot, int low, int high);
    void setSlotVelocityRange (int inputIndex, int program, int slot, int low, int high);
    void setSlotVelocityCurve (int inputIndex, int program, int slot, float curve);   // -1..1
    /** A curve drawn by points (SlotDef::velocityPoints), in place of the one above; empty goes back to it. */
    void setSlotVelocityPoints (int inputIndex, int program, int slot, std::vector<SlotDef::VelocityPoint> points);
    void setSlotPan       (int inputIndex, int program, int slot, float pan);         // -1..1
    /** The parameters on the Stage view's front panel for this instrument, by id; empty picks them by name. */
    void setSlotPanelParams (int inputIndex, int program, int slot, const std::vector<juce::String>& ids);
    /** The controller setup the instrument uses, by name; empty for the plugin's first (ControlMaps.h). */
    void setSlotControlMap (int inputIndex, int program, int slot, const juce::String& name);
    /** Velocity after a slot's curve: 0 leaves it, >0 lifts soft playing, <0 tames it. 1..127 in and out. */
    static int curveVelocity (int velocity, float curve);
    /** Left/right gains for a pan position: a balance law, unity in the centre. */
    static void panGains (float pan, float& left, float& right);
    void setSlotOutChannel(int inputIndex, int program, int slot, int);
    /** An output of its own for an instrument (-1: its keyboard's): it goes there straight, past the sound's and the keyboard's effects. */
    void setSlotOutput    (int inputIndex, int program, int slot, int output);
    /** Which incoming channels the slot listens to: a mask, bit 0 = channel 1 (SlotDef::listensTo). */
    void setSlotListensTo (int inputIndex, int program, int slot, int channelMask);
    /** Whether the sustain pedal holds the slot (SlotDef::hearsPedal). */
    void setSlotHearsPedal (int inputIndex, int program, int slot, bool);
    void setSlotHears (int inputIndex, int program, int slot, int channel, bool hears);

    // Other kinds of instrument -------------------------------------------------
    /** The built-in General MIDI player: a multitimbral instrument, the
        file's (or its own mixer's) instrument on each channel. */
    bool addGmSlot (int inputIndex, int program);
    /** A General MIDI player playing one sound (a GmSound's program): an
        instrument on every channel but 10, or a kit, the keyboard's notes sent to channel 10. */
    bool addGmSound (int inputIndex, int program, int gmProgram);
    /** The GM player's mixer for one channel: instrument, volume, pan, mute over the file's. */
    void setGmChannel (int inputIndex, int program, int slot, int channel, const SlotDef::GmChannel&);
    /** The soundfont one General MIDI player reads; File() for the rig's usual one. It is read again at once. */
    void setGmSlotSoundfont (int inputIndex, int program, int slot, const juce::File&);
    /** Another input's sounds: the slot's notes go to that input's current program. */
    /** An instrument that is another input's sounds: its program number
        `targetProgram`, or whatever that input is playing (-1). */
    bool addInputSlot (int inputIndex, int program, int targetInput, int targetProgram = -1);

    // Shared instruments: one plugin for the whole setup, played from any sound --
    /** A new shared instrument, the plugin loading at once, and a row in the
        program that plays it on channel 1. Returns its index, or -1. */
    int  addSharedInstrument (int inputIndex, int program, const juce::PluginDescription&);
    /** A row that plays shared instrument `shared` on `channel` (1-16). */
    bool addSharedSlot (int inputIndex, int program, int shared, int channel);
    /** The plugin of a plugin row becomes a shared instrument, as it is (its
        state, level, pan and effects); the row plays it on the channel it
        sent to, or 1. Returns its index, or -1. */
    int  shareSlot (int inputIndex, int program, int slot);
    /** A shared instrument no row plays any more goes, its plugin unloaded. */
    void removeSharedInstrument (int shared);
    /** Its name in the rows: the plugin's, made unique ("Kontakt 8 (2)"). */
    void setSharedInstrumentName (int shared, const juce::String&);

    // External instruments: a slot played through a MIDI output port ------------
    bool addExternalSlot (int inputIndex, int program, const juce::MidiDeviceInfo&);
    void setSlotMidiOut (int inputIndex, int program, int slot, const juce::MidiDeviceInfo&);
    /** Bank select and program change sent when the program is selected (and now, if it is); -1 = not sent. */
    void setSlotPatch (int inputIndex, int program, int slot, int bankMsb, int bankLsb, int patch);
    /** The interface inputs the instrument's audio comes back on; -1 = none. */
    void setSlotReturn (int inputIndex, int program, int slot, int left, int right);

    // A slot's MIDI chain: what its notes go through before the sound --------
    //
    // Addressed as any chain, with ProgramDef::midiChainOf (slot) for the slot:
    // addEffect (in, prog, midiChainOf (slot), plugin) puts a MIDI processor
    // there, and remove/move/bypass, getPlugin and the editors work as for an
    // effect. A send has functions of its own:
    bool addMidiSend (int inputIndex, int program, int slot, const juce::MidiDeviceInfo&);
    void setMidiSendPort (int inputIndex, int program, int slot, int effect, const juce::MidiDeviceInfo&);
    /** 0 = as the MIDI arrives at the send, 1..16 = rechannelled for its port. */
    void setMidiSendChannel (int inputIndex, int program, int slot, int effect, int channel);
    /** A built-in MIDI effect (arpeggiator, chord, scale) at the end of a slot's MIDI chain. */
    bool addBuiltInMidiEffect (int inputIndex, int program, int slot, EffectDef::Kind kind);
    /** Its settings, from `def`'s arp/chord/scale fields; takes effect at once. */
    void setBuiltInMidiEffect (int inputIndex, int program, int slot, int effect, const EffectDef& def);
    /** Sent from the port when the program is selected, as an external instrument's patch; -1 = not sent. */
    void setMidiSendPatch (int inputIndex, int program, int slot, int effect, int bankMsb, int bankLsb, int patch);
    /** A sound's actions: the MIDI it sends as it is chosen (after its instruments'
        patches) and as it is left (SoundMessage). Stored as given; nothing is sent
        on storing -- Send now in the window does that. */
    std::vector<SoundMessage> soundMessages (int inputIndex, int program) const;
    void setSoundMessages (int inputIndex, int program, const std::vector<SoundMessage>&);
    /** The sound's own MIDI devices a message can go to: (slot, effect) with a name. */
    struct OwnDevice { int slot = -1, effect = -1; juce::String name; int channel = 1; };
    std::vector<OwnDevice> ownMidiDevices (int inputIndex, int program) const;
    /** "Montage (instrument 2): program 10, bank MSB 63" */
    juce::String describeSoundMessage (int inputIndex, int program, const SoundMessage&) const;
    /** Sends one message now, to check the device answers. */
    void sendSoundMessageNow (int inputIndex, int program, const SoundMessage&);


    //==============================================================================
    // Effects. slot == -1 addresses the program-level chain.
    bool addEffect (int inputIndex, int program, int slot, const juce::PluginDescription&, juce::String& error);
    void removeEffect (int inputIndex, int program, int slot, int effect);
    /** Ready effects (EffectChains): puts each plugin effect after what the chain
        holds, set as it was kept, and the mappings on them with it -- each one's
        `effect` an index into `effects`. Returns how many were added. */
    int addEffects (int inputIndex, int program, int slot, const std::vector<EffectDef>& effects, const std::vector<MappingDef>& mappings,
                    const std::vector<PanelKnob>& panel = {});
    /** A chain as it sounds now, its plugins' state pulled in, and the mappings
        on its effects (each one's `effect` an index into `effects`): to keep it. */
    bool captureEffects (int inputIndex, int program, int slot, std::vector<EffectDef>& effects, std::vector<MappingDef>& mappings,
                         std::vector<PanelKnob>* panel = nullptr);

    /** A chain's own panel (PanelKnob): its knobs and switches, in order.
        setPanel puts `knobs` in place of the chain's; setPanelKnob turns one,
        by its place among the chain's, moving everything it turns. */
    std::vector<PanelKnob> getPanel (int inputIndex, int program, int slot) const;
    void setPanel (int inputIndex, int program, int slot, const std::vector<PanelKnob>& knobs);
    void setPanelKnob (int inputIndex, int program, int slot, int knob, float value);
    /** Gives a panel knob the controller that turns it too (0: none). Empty when done;
        otherwise what `cc` is busy with, and nothing is changed -- unless `together`: the
        player was told, and wants it to do both. */
    juce::String givePanelController (int inputIndex, int program, int slot, int knob, int cc, bool together = false);
    /** Whether a controller already turns another output's or send's panel knob, or an output's volume. */
    bool rigControllerInUse (int cc, int exceptAddress) const;
    /** Whether a program's, an input's or a send's panel knobs are on the tablet
        (ProgramDef::panelOnTablet, with what its kind of chain does unasked:
        a send's stay off it, an output's always do). */
    bool panelOnTablet (int inputIndex, int program) const;
    void setPanelOnTablet (int inputIndex, int program, bool shown);
    /** Where a knob stands now. A switch that turns an effect on and off stands
        where the effect does, whatever switched it: its own row, a pedal, a song's part. */
    float panelValueNow (int inputIndex, int program, const PanelKnob&) const;
    /** What it stands at, in words: "On", "Off", the place of a setting that
        has a few ("C3"); empty for a knob that runs smoothly. */
    juce::String panelTextNow (int inputIndex, int program, const PanelKnob&) const;
    /** A panel knob moved from outside the screen (a keyboard knob, the tablet):
        the screens showing that program's panel are told, shortly, once. */
    void panelKnobsMoved (int address, int program);
    /** Which of its plugin's parameters a panel knob's target is, found by id then by name; -1: not there (or not loaded). */
    int panelTargetParam (int inputIndex, int program, int slot, const PanelKnob::Target&) const;
    /** The plugin a panel knob's target is a setting of: an effect of the chain, or an instrument before it. */
    RemotePlugin* panelTargetPlugin (int inputIndex, int program, int slot, const PanelKnob::Target&) const;
    /** What an address holds, as the setup has it: a sound, or the one program
        that is an output's, an input's or a send's chain. Null: no such place. */
    const ProgramDef* programAt (int address, int program) const { return defFor (address, program); }
    /** Moves an effect within its chain. */
    void moveEffect (int inputIndex, int program, int slot, int from, int to);
    void setEffectBypassed (int inputIndex, int program, int slot, int effect, bool);
    /** What the effect's sidechain input hears (EffectDef::sidechain): saved with it, heard from the next block. */
    void setEffectSidechain (int inputIndex, int program, int slot, int effect, int source);
    /** Whether the loaded effect has a sidechain input (false while it loads, or for none). */
    bool effectHasSidechain (int inputIndex, int program, int slot, int effect) const;

    /** Any plugin in a program: effect == -1 is the instrument of `slot`; slot == -1 the
        program chain. Returns nullptr if the program isn't loaded or the plugin failed to
        start; a plugin whose process died is returned but reports isAlive() == false. */
    RemotePlugin* getPlugin (int inputIndex, int program, int slot, int effect = -1) const;
    /** Opens a plugin's own window -- the one way, wherever it is asked for --
        titled "<input> / 007  Sound / <plugin>" (or "Output ... / effect n /
        ..."), and returns what went wrong, or nothing. A window already open
        is left as it is. The title it got is given back when asked. */
    juce::String openPluginWindow (int inputIndex, int program, int slot, int effect, juce::String* titleOut = nullptr);
    bool isPluginAlive (int inputIndex, int program, int slot, int effect = -1) const;
    /** True while the plugin's process is being started on the loader thread. */
    bool isPluginLoading (int inputIndex, int program, int slot, int effect = -1) const;
    /** True while any plugin is still loading. */
    bool hasPendingLoads() const                    { return pendingLoads.load() > 0; }
    /** Plugins being loaded right now (queued ones not counted). */
    int getLoadsInFlight() const                    { return loadsInFlight.load(); }
    int getParallelLoads() const                    { return loaderThreadCount; }
    juce::String getPluginLoadError (int inputIndex, int program, int slot, int effect = -1) const;
    /** Gives a plugin one of its maker's sounds (an NKS preset, from
        ControlMapLibrary::soundsFor): it plays it at once, and the program
        keeps it, under that name. Returns what went wrong, or nothing. */
    juce::String setPluginSound (int inputIndex, int program, int slot, int effect, const juce::File& nksFile, const juce::String& soundName);
    /** Gives a plugin a state of its own, as it was (the sound before choosing another), kept the same way. */
    juce::String setPluginState (int inputIndex, int program, int slot, int effect, const juce::MemoryBlock&, const juce::String& soundName);
    /** Switches a plugin to one of its own programs (RemotePlugin::getProgramNames), kept the same way. */
    juce::String setPluginProgram (int inputIndex, int program, int slot, int effect, int index, const juce::String& soundName);
    /** Gives a CLAP plugin one of the sounds it lists (RemotePlugin::getPresets), kept the same way. */
    juce::String setPluginPreset (int inputIndex, int program, int slot, int effect, const ClapPreset&, const juce::String& soundName);
    /** The plugin's state now, into the program under that name (`otherwise` if it cannot be read). */
    void keepPluginState (int inputIndex, int program, int slot, int effect, const juce::String& soundName, const juce::MemoryBlock& otherwise = {});
    /** Exchanges an instrument's plugin for another in place (the sampler's
        instrument for a different one): its level, effects and place in the
        program stay, its own settings start afresh. Returns what went wrong, or nothing. */
    juce::String replaceSlotPlugin (int inputIndex, int program, int slot, const juce::PluginDescription&);
    /** Restarts a plugin that failed or crashed, from its saved definition and state. */
    void reloadPlugin (int inputIndex, int program, int slot, int effect = -1);

    //==============================================================================
    // Mappings
    void addMapping    (int inputIndex, int program, const MappingDef&);
    void updateMapping (int inputIndex, int program, int mappingIndex, const MappingDef&);
    void removeMapping (int inputIndex, int program, int mappingIndex);

    /** Arms MIDI learn: the next CC / pitch bend / aftertouch on any input fires
        Listener::learnReceived and disarms. */
    void setLearnArmed (bool);
    bool isLearnArmed() const                       { return learnArmed.load(); }

    struct TouchedParam { int inputIndex = -1, program = -1, slot = -1, effect = -1, paramIndex = -1; bool valid() const { return paramIndex >= 0; } };
    TouchedParam getLastTouchedParam() const        { return lastTouched; }

    //==============================================================================
    /** All notes off + all sound off on every loaded plugin. */
    void panic();

    /** Feeds a MIDI message into an input as if it had arrived from its device
        (channel filter, program change and learn handling all apply). Thread-safe. */
    void injectMidi (int inputIndex, const juce::MidiMessage&);
    /** As if the input's own keyboard sent it, swaps and all (InputDef::controlSwaps):
        what the MIDI thread does with a message from the device. For tests. */
    void receiveFromKeyboard (int inputIndex, const juce::MidiMessage&);
    /** A MIDI 2.0 message, as if the input's keyboard spoke MIDI 2.0 and sent it. */
    void injectMidi2 (int inputIndex, const juce::universal_midi_packets::View&);

    /** Renders one block exactly as the audio callback would. Only for tests /
        offline use when constructed with startAudioDevice = false. */
    void renderBlockForTesting (float* const* out, int numOut, int numSamples);
    /** The same, with device input: what an audio input would hear. */
    void renderBlockForTesting (const float* const* in, int numIn, float* const* out, int numOut, int numSamples);

    double getSampleRate() const                    { return sampleRate; }
    double getCpuUsage() const                      { return deviceManager.getCpuUsage(); }
    /** Blocks in which at least one plugin process missed its deadline. */
    int getLateBlockCount() const                   { return lateBlocks.load(); }
    /** Times the audio device ran dry (underruns: a block asked for late, a click or a gap), since the start. */
    int getDeviceXrunCount() const                  { return deviceXruns.load(); }
    /** Times a plugin's process died or was stopped for stalling, since the start. */
    /** Every plugin that has been late for a block since it was loaded: name, where it sits, how often. Message thread. */
    juce::var getLatePlugins() const;
    /** Audio blocks in which anything at all was late, and the longest the audio
        thread has had to wait for the rest of StageRig before starting a block. */
    int getBadBlockCount() const                    { return badBlocks.load(); }
    int getLockWaitMaxUs() const                    { return lockWaitMaxUs.load(); }
    int getPluginDeathCount() const                 { return pluginDeaths.load(); }
    /** Audio callbacks since the start: standing still, the device has stopped asking. */
    int getAudioCallbackCount() const               { return (int) audioCallbacks.load(); }
    bool isAudioThreadRealtime() const              { return audioThreadRealtime.load(); }

    //==============================================================================
    // Staying up
    /** The last thing between the rig and the PA: every device output is
        checked as it leaves. A sample that is not a number (a plugin gone
        wrong) becomes silence, and anything over the ceiling is turned down
        to it, instantly, recovering over a tenth of a second -- so a
        feedback squeal, a mis-set gain or a broken plugin reaches the
        audience and the in-ears no louder than full scale. Below the
        ceiling it does nothing at all. Always on. */
    static constexpr float safetyCeiling = 0.97f;    // -0.26 dBFS
    /** Blocks in which the guard turned something down, and in which it
        silenced samples that were not numbers, since StageRig started. */
    int getGuardLimitedBlocks() const               { return guardLimited.load(); }
    int getGuardSilencedBlocks() const              { return guardSilenced.load(); }

    /** A plugin that crashes, or stops processing audio (see
        RemotePlugin::killIfStalled), is started again by itself, with its
        saved state, on the program it was in -- up to this many times in a
        minute; one that keeps dying is left off and says so. */
    static constexpr int maxAutoRestartsPerMinute = 3;
    static constexpr int stalledPluginMs = 5000;           // no audio from its host this long: stuck
    static constexpr int stalledPluginEditorOpenMs = 20000; // more patience while its window is open
    /** Plugins restarted by themselves since StageRig started. */
    int getAutoRestartCount() const                 { return autoRestarts; }

    /** Where the show is: the set, the song, the scene, every input's
        program and the tempo. Kept by the window as it changes, so a
        StageRig restarted after a crash comes back exactly there. */
    struct LivePosition
    {
        int set = -1, songInSet = -1, song = -1, scene = -1;
        std::vector<int> programs;
        double tempoBpm = 0.0;
        juce::String toString() const;
        static LivePosition fromString (const juce::String&);
        bool operator== (const LivePosition& o) const
        { return set == o.set && songInSet == o.songInSet && song == o.song && scene == o.scene && programs == o.programs && tempoBpm == o.tempoBpm; }
    };
    LivePosition getLivePosition() const;
    /** Back to it, as far as the setup still allows; the track is armed, not started. */
    void restoreLivePosition (const LivePosition&);

    /** The pre-show check: everything that can be known before the first
        song, in the order a player would fix it. */
    struct CheckItem
    {
        enum Level { good, warning, problem };
        Level level = good;
        juce::String text;
    };
    std::vector<CheckItem> showCheck() const;
    /** Changes whenever songs are renumbered -- one deleted or moved, another
        setup opened. A window open on a song by its number compares it with
        what it was when it opened, and closes rather than write to whichever
        song has that number now. */
    int getSongNumbering() const                    { return songNumbering; }
    /** Blocks late in the last minute: what the rig is doing now, not
        while the plugins were loading. */
    int getRecentLateBlocks() const;
    /** Samples per block actually delivered by the device (PipeWire's JACK
        client reports its default 1024 via jack_get_buffer_size even while
        the graph runs a smaller quantum; this is the real number). 0 until
        the first callback. */
    int getLastBlockSize() const                    { return lastBlockSamples.load(); }

    void addListener (Listener* l)                  { listeners.add (l); }
    void removeListener (Listener* l)               { listeners.remove (l); }

private:
    //==============================================================================
    struct PluginNode;
    struct SlotRuntime;
    struct EffectRuntime;
    struct MappingRuntime;
    struct ProgramRuntime;
    struct InputRuntime;
    struct ChainRun;
    struct Wave;
    struct OutputRuntime;
    static constexpr int maxMonitorOutputs = 16;
    /** The monitor mixes' levels, from the setup onto the runtimes. */
    void syncMonitorMix();
    /** The desk's levels, from the setup onto the runtimes. */
    void syncDesk();
    /* Audio thread: the channel being played's level, at the start and the end of this
       block (deskFrom, deskTo: what its sends and instruments on outputs of their own
       take), and its mute alone (deskPreFrom, deskPreTo: what the monitor mixes take). */
    float deskFrom = 1.0f, deskTo = 1.0f, deskPreFrom = 1.0f, deskPreTo = 1.0f;
    /* Audio thread: the same for the channel's own sends, by send effect: where each starts and
       ends this block, fader and all. An instrument on an output of its own goes there from these. */
    float chanSendFrom[Setup::maxSends] = {}, chanSendTo[Setup::maxSends] = {};
    std::atomic<float> clickGainNow { 1.0f };
    std::atomic<int> soloCount { 0 }, soloOut { -1 };        // how many channels are soloed, and the output they are listened to on (-1: in place)
    juce::AudioBuffer<float> houseMix;                       // audio thread: the first output as it left this block, for a monitor mix listening to it
    juce::AudioBuffer<float> soloMix;                        // audio thread: the soloed channels this block, for that output
    std::atomic<bool> findFeedback { false };
    Ringing heardRinging, ringCandidate;                     // message thread: what is shown, and what is being made sure of
    int ringSeen = 0, ringGone = 0;
    void feedbackTick();
    struct FeedbackTimer final : juce::Timer
    {
        explicit FeedbackTimer (Engine& e) : engine (e) {}
        void timerCallback() override { engine.feedbackTick(); }
        Engine& engine;
    } feedbackTimer { *this };
    /** The input's notches, from the setup onto its filters. Under the lock. */
    void syncNotches (int inputIndex);
    std::atomic<int> recordInputsFrom { -1 };                // the recorder's first input file, or -1: inputs are not being kept
    std::atomic<bool> anyMonitor { false };
    juce::AudioBuffer<float> tapMix;                         // audio thread: one input's sound, on its way to several outputs
    juce::AudioBuffer<float> trackSide;                      // audio thread: the backing track's audio this block, for sidechains (EffectDef::sidechainTrack)
    /** Audio thread: where an effect's sidechain comes from this block, or false for silence. */
    bool sidechainFor (int source, int numSamples, const float*& left, const float*& right) const;
    void renumberSidechains (int removedInput);
    bool tapping = false;                                    // audio thread: the input being played goes to the monitor mixes...
    float tapFrom[maxMonitorOutputs] = {}, tapTo[maxMonitorOutputs] = {};      // ...at these levels, this block
    float deskPanFrom[2] = { 1.0f, 1.0f }, deskPanTo[2] = { 1.0f, 1.0f };      // ...and its channel's pan
    /* Audio thread: the instruments of the input being played that go to an output of their own.
       They are past its fader's buffer, but a solo, its recorded file, its meter and a sidechain have them too. */
    juce::AudioBuffer<float> directMix;
    bool collectDirect = false, directUsed = false;
    bool clickHeard = false;                                // audio thread: it sounded in the block before
    juce::AudioBuffer<float> clickMix;                       // audio thread: the click and count-in, on their own
    /** A song's own mix and the setup's reach every channel and group there now is. */
    void fillMixes();
    int setGap = -1;                                         // where the song being played was, when it was taken out of the set list: Next goes on from there
    /** Parts made by hand have no times: a song that gets a track or a click has them set out along it. True if it did. */
    bool spreadParts (int songIndex);
    /** Recording while the inputs or outputs change: the take ends before and a new one begins after, as its files are by their number. */
    struct NewTake
    {
        explicit NewTake (Engine& e) : engine (e), was (e.isRecording()) { if (was) engine.stopRecording(); }
        ~NewTake() { if (was) { juce::String error; engine.startRecording (error); } }
        Engine& engine; const bool was;
    };
    std::atomic<bool> takeBroken { false };                  // the device came back at another rate: a new take, from the message thread

    /** The shared instruments' runtimes, one program of one slot each, in
        Setup::shared's order; same lock as runtimes. */
    std::vector<std::unique_ptr<ProgramRuntime>> sharedRuntimes;
    void buildShared();
    /** Input i's rack (InputDef::rack): its effects started and its mappings resolved. */
    void buildRack (int i);
    struct SendRuntime;
    std::vector<std::unique_ptr<SendRuntime>> sends;          // same lock as runtimes
    void buildSends();
    /** A program's send levels, from its definition, onto its runtime. */
    void applySendLevels (ProgramRuntime&, const ProgramDef&);
    /** A shared row's address becomes its shared instrument's (sharedAddress,
        k, 0), for what the row's buttons and colours are about: its window,
        Reload, loaded or not. Anything else is left as it is. */
    void followShared (int& inputIndex, int& program, int& slot, int effect) const;
    juce::String uniqueSharedName (const juce::String& base, int except = -1) const;
    void releaseSharedChannel (int shared, int channel);

    struct Event
    {
        enum Type { programChange, learn, touched, pluginDied, pluginLoaded, tapTempo, pedalLearn,
                    songStep, editorClosed, outputVolume, outputLearn, rigPanelCC, panelMoved, panelPressed,
                    transport, trackFinished, sectionPedal, sectionEntered, mappedSwitch,
                    linkTempo, linkStartStop, clockTempo, clockStartStop, surfaceKnob, surfaceButton, surfaceLearn, tunerPedal, partTrigger, partLearn, controlTeach, controlHeard };
        Type type; int input = 0, a = 0, b = 0, c = 0, d = 0;
    };

    /** Plugins load on a background thread (starting Kontakt takes ~10 s; a Wine stall
        can take far longer) so program changes and preloading never block the UI. */
    struct LoadJob
    {
        uint64_t nodeId;
        juce::PluginDescription desc;
        juce::MemoryBlock state;
        juce::String stateFormat;   // the format `state` was saved by when not desc's: converted after loading (convertPluginState)
        double sampleRate;
        int blockSize;
        bool bridged = false;    // Wine/yabridge plugin: limited concurrency (see takeJob)
        bool gm = false;         // the General MIDI player instead: reads the soundfont
        juce::File soundfont;
    };
    struct LoadResult
    {
        uint64_t nodeId;
        std::unique_ptr<RemotePlugin> plugin;
        std::unique_ptr<GmSynth> gm;
        juce::String error;
        double sampleRate;
        int blockSize;
        juce::MemoryBlock convertedState;   // the state as this version keeps it, when it was saved by another: goes into the definition
    };

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

    // MidiInputCallback
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    static bool acceptsProgramChangeOn (const InputRuntime&, int channel);
    /** `exact`: a MIDI 2.0 controller's, pressure's or pitch bend's full value (0..2^32-1), else -1. Caller holds lock. */
    void routeMidi (InputRuntime&, int inputIndex, const juce::MidiMessage&, juce::int64 exact = -1);
    /** What a keyboard sent, from either path: MIDI 1.0 (handleIncomingMidiMessage) or Midi2Inputs. */
    void receiveMidi (const juce::String& identifier, const juce::MidiMessage&, juce::int64 exact);

    // AsyncUpdater / Timer / ChangeListener
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void postEvent (const Event&);

    // runtime management (message thread)
    void rebuildRuntimes();
    /** `captureFirst` pulls state into the model before destroying plugins;
        false when the model is about to go too. `budgetMs` >= 0 bounds the
        whole teardown. */
    void teardownRuntimes (bool captureFirst = true, int budgetMs = -1);
    ProgramRuntime* ensureProgramLoaded (int inputIndex, int program);
    /** The programs named by "another input's sounds" slots in the programs
        that are current, as (input, program): kept loaded and rendered
        beside the inputs' own. */
    std::set<std::pair<int, int>> lentPrograms() const;
    void ensureLentLoaded();
    std::unique_ptr<ProgramRuntime> buildProgram (int inputIndex, int program);
    std::unique_ptr<SlotRuntime> buildSlot (int inputIndex, int program, int slotIndex, const SlotDef&);
    std::unique_ptr<EffectRuntime> buildEffect (int inputIndex, int program, int slotIndex, int effectIndex, const EffectDef&);
    void queueLoad (PluginNode&, const juce::PluginDescription&, const juce::MemoryBlock& state, const juce::String& stateFormat = {});
    void queueGmLoad (SlotRuntime&);
    void loaderThreadFunc();
    void attachLoaded (LoadResult&);
    void unloadProgram (InputRuntime&, int program);
    void destroyProgramPlugins (ProgramRuntime&, int patienceMs = 3000);
    void destroyNode (PluginNode*, int patienceMs = 3000);
    bool captureProgramState (int inputIndex, ProgramRuntime&, int timeoutMs = -1, bool onlyChanged = false);   // true if anything changed
    static thread_local std::vector<PluginNode*>* captureGather;                               // captureSetup's two passes: see there
    static thread_local std::unordered_map<PluginNode*, juce::MemoryBlock>* captureFetched;
    void resolveMappings (ProgramRuntime&, const ProgramDef&);
    void openMidiDevices (const juce::StringArray& reconnected = {});
    void housekeeping();
    std::vector<std::unique_ptr<EffectRuntime>>* runtimeChainFor (ProgramRuntime&, int slot) const;
    std::vector<EffectDef>* defChainFor (ProgramDef&, int slot) const;
    void renumberChain (std::vector<std::unique_ptr<EffectRuntime>>&);

    // audio thread
    void refreshNotesFrom();       // InputDef::notesFromName to the runtimes' indices, after inputs come, go or are renamed
    void warmIdleSounds (int numSamples);
    int warmSamples = 0, warmCursor = 0;            // audio thread
    void beginInput (InputRuntime&, const float* const* in, int numIn, int numSamples, bool panic);
    /* A block's plugins are played in rounds (runInputs), every input's side by side: started
       (startInput), then taken on step by step as each comes back (stepInput), and only then mixed,
       one input after another (processInput). The same for the sends' effects and the outputs'. */
    size_t runInputs (size_t first, const float* const* in, int numIn, int numSamples, bool panic, bool oneAtATime, bool& sharedToo);
    template <typename Step> void runWave (int numSamples, const timespec& deadline, Step&&);
    void startInput (InputRuntime&, const float* const* in, int numIn, int numSamples, bool panic);
    bool stepInput (InputRuntime&, Wave&);
    void processInput (InputRuntime&, float* const* out, int numOut, int numSamples, bool panic);
    static bool hearsInput (const ProgramRuntime&, int from, int to);
    static bool inputHearsInput (const InputRuntime&, int from, int to);
    bool panicThisBlock = false;
    /** `inL`/`inR` carry an audio input's signal into the program; null for a keyboard. */
    /** `fromTrack`: the input is the backing track, whose files' program
        changes are for the GM player only. */
    /** `received`: MIDI another input's "its sounds" instrument sent here
        this block, which is played but never passed on again (no echoes
        between two keyboards that each layer the other). May be null. */
    bool applyMappings (ProgramRuntime&, const juce::MidiMessage&);
    void beginProgram (ProgramRuntime&, const juce::MidiBuffer& in, const juce::MidiBuffer* received, int numSamples, bool panic, bool fromTrack);
    void sendToInput (SlotRuntime&);
    void sendToShared (SlotRuntime&);
    void startProgram (ProgramRuntime&, const juce::MidiBuffer& in, const juce::MidiBuffer* received, const float* inL, const float* inR,
                       int numSamples, bool panic, bool fromTrack);
    bool stepProgram (ProgramRuntime&, Wave&);
    bool stepSlot (SlotRuntime&, Wave&);
    void mixProgram (ProgramRuntime&, int numSamples);
    void finishProgram (ProgramRuntime&, float* const* out, int numOut, int numSamples);
    /** The GM player's view of a slot's MIDI: its mixer's choices over the file's. */
    void prepareGmMidi (SlotRuntime&, int numSamples);
    static void applyInputDef (InputRuntime&, const InputDef&);
    std::unique_ptr<InputRuntime> makeInputRuntime (const InputDef&);    // the one way, at load and when added while running
    /** The program definition an address names: a program's, or an output's master chain. */
    ProgramDef* defFor (int inputIndex, int program);
    const ProgramDef* defFor (int inputIndex, int program) const { return const_cast<Engine*> (this)->defFor (inputIndex, program); }
    void buildOutputs();
    bool stepChain (ChainRun&, Wave&);

    bool validInput (int i) const     { return i >= 0 && i < (int) setup.inputs.size(); }
    bool validProgram (int p) const   { return p >= 0 && p < InputDef::numPrograms; }
    ProgramRuntime* getLoaded (int inputIndex, int program) const;
    PluginNode* getNode (int inputIndex, int program, int slot, int effect) const;

    void noteParameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex);
    void notePluginDied (int inputIndex, int program, int slot, int effect);
    void noteEditorClosed (int inputIndex, int program);
    void notifyContent (int inputIndex, int program);

    //==============================================================================
    PluginHost& host;
    juce::PropertiesFile& settings;
    /** JUCE's device manager, with ALSA's inputs limited to real sound cards
        (see createAudioDeviceTypes in Engine.cpp). */
    struct DeviceManager : juce::AudioDeviceManager
    {
        void createAudioDeviceTypes (juce::OwnedArray<juce::AudioIODeviceType>&) override;
    };
    DeviceManager deviceManager;

    Setup setup;
    juce::File setupFile;             // see setSetupFile
    std::vector<std::unique_ptr<InputRuntime>> runtimes;
    std::vector<std::unique_ptr<OutputRuntime>> outputs;      // same lock as runtimes
    // The tuner's input, as the audio thread writes it: the newest samples of the input being tuned.
    static constexpr int tunerRingSize = 16384;
    std::vector<float> tunerRing = std::vector<float> ((size_t) tunerRingSize, 0.0f);
    std::atomic<uint32_t> tunerWritten { 0 };
    int tunerInput = -1;
    bool tunerMute = true;
    /* The controllers given to panel knobs on an output's or a send's effects:
       like an output's volume they belong to the rig, and are heard on any
       input and channel. The MIDI thread leaves the newest value of each and
       asks the message thread, once, to turn the knobs. */
    std::array<std::atomic<bool>, 128> rigPanelCC {}, rigPanelPending {}, rigPanelHigh {};
    std::array<std::atomic<int>, 128> rigPanelValue {}, rigPanelPresses {};    // the presses: for a switch that each one switches
    void refreshRigPanelCCs();
    /* A panel knob turned by its controller, on the audio thread: where it now
       stands is put in the setup, and the screen is told a moment later, once
       for a whole sweep. */
    std::set<std::pair<int, int>> panelMovedAt;
    bool panelNotifyQueued = false;
    std::shared_ptr<bool> stillHere = std::make_shared<bool> (true);
    bool matchSampled = true;
    LevelMatch matching;
    SlotRuntime* matchingNode() const;
    void matchSampledInstrument (int inputIndex, int program, int slot);
    juce::File instrumentLevelsFile() const;
    std::unique_ptr<juce::ThreadPool> matchPool;       // one thread, made when first wanted
    std::atomic<int> outputLearn { -1 };                        // which output is waiting for its volume controller
    juce::StringArray lastDeviceWarnings;
    pthread_t callbackThread {};
    bool callbackThreadKnown = false;              // audio thread only
    std::atomic<bool> promoteAudioThread { true }; // a device has started: its thread is to be made realtime
    std::atomic<bool> audioThreadRealtime { true };
    uint32_t realtimeRecheck = 0;      // audio thread only
    int bridgedRaiseTick = 0;          // message thread
    void watchAudioDevice();
    void noteDeviceXruns();
    /** Said on the status line in the player's language, and in the log in English. */
    void sayAudio (const juce::String& english, std::initializer_list<std::pair<const char*, juce::String>> places = {});
    bool audioWindowOpen = false;      // Audio... is open
    juce::uint32 audioTouchedAt = 0;   // last click there
    /** Audio... open and used within the last minute: the choice is being made there. */
    bool audioWindowBusy() const       { return audioWindowOpen && juce::Time::getMillisecondCounter() - audioTouchedAt < 60000; }
    juce::String awayInput;            // an input left out because it has gone; opened again when it is back
    int inputGoneTicks = 0, awayBackTicks = 0, awayLooks = 0;
    juce::uint32 soundSystemRestartedAt = 0;   // when StageRig last restarted a stalled sound system
    std::atomic<int> pluginDeaths { 0 };
    std::atomic<int> badBlocks { 0 }, lockWaitMaxUs { 0 };
    std::atomic<int> deviceXruns { 0 };   // blocks asked for late: counted on the audio thread
    double lastCallbackMs = 0.0;           // audio thread only
    int lastXruns = 0;
    juce::uint32 xrunsSaidAt = 0;
    juce::String lastDeviceError;
    std::atomic<juce::uint32> audioCallbacks { 0 };     // counted on the audio thread, for the stall watch
    std::atomic<juce::uint32> audioStartedAt { 0 };
    juce::uint32 stallTestFrom = 0;    // STAGERIG_TEST_STALL, for testing the stall watch
    juce::uint32 lastAudioCallbacks = 0, audioRetryAt = 0;
    int audioRetries = 0, audioPresentTicks = 0;
    bool audioSaidStuck = false;      // the sound system not answering has been said
    juce::String benchedInput;         // an input left out because it kept stalling the audio
    juce::uint32 keepChosenInputUntil = 0;   // after Reopen audio: until then an open setup without the chosen input is not saved
    double preparedRate = 0.0;
    int preparedBlock = 0;
    juce::uint32 lastAudioWatch = 0;
    int rateMismatchLooks = 0;      // watches in a row that found the device at another rate than the plugins
    juce::String audioGone;            // the audio device waited for, said once
    juce::String audioWhyNot;          // why it last did not open, said once

    /** Tap tempo. Only the recent taps count: a pause means the player has
        stopped tapping and started again, and averaging across that gap would
        give a tempo nobody asked for. */
    std::vector<double> tapTimes;      // milliseconds, message thread only
    // The rig's pedals (Pedal): the setup's controllers, copied for the MIDI and audio threads, and the one waiting to learn.
    std::array<std::atomic<int>, numPedals> pedalCC {};
    std::atomic<int> rigTakeover { 0 };        // Setup::knobTakeover, for the MIDI and audio threads
    std::atomic<int> pedalLearning { -1 };
    std::atomic<bool> partLearning { false };       // the next press goes to this part:
    int partLearnSong = -1, partLearnPart = -1;     // message thread
    /** Tells the MIDI thread which keys and controls are the parts' of the song in play (InputRuntime::partTaken). */
    void refreshPartTriggers();
    bool takePartTrigger (InputRuntime&, int inputIndex, const juce::MidiMessage&);     // MIDI thread: true when it was one
    /** When each pedal last acted (ms): one press reaches every keyboard on its device, and counts once. */
    std::array<std::atomic<double>, numPedals> pedalPressedAt {};
    int& pedalField (Pedal);                                    // the setup's field for a pedal
    void pedalPressed (int inputIndex, InputRuntime&, Pedal);    // MIDI thread: what a press does

    juce::CriticalSection lock;          // guards runtimes for audio + midi threads

    /* The MIDI monitor's record: written on the MIDI thread while the monitor is
       open, read by its window. Small fixed entries, so nothing is allocated there. */
    struct SeenRaw { double timeMs; int input; juce::uint8 bytes[3]; juce::uint8 size; juce::int8 movedTo, extra, what, wants; };
    static constexpr int seenSize = 1024;
    std::array<SeenRaw, seenSize> seen {};
    juce::uint64 seenCount = 0;                       // guarded by seenLock
    mutable juce::SpinLock seenLock;
    std::atomic<bool> monitorOn { false };
    void sawMidi (InputRuntime&, int inputIndex, const juce::MidiMessage& asSent, int movedTo, int extra);
    juce::CriticalSection eventLock;
    std::vector<Event> pendingEvents, handlingEvents;

    double sampleRate = 44100.0;
    int blockSize = 512;

    std::atomic<bool> learnArmed { false };
    std::atomic<int> catching { 0 };                // Catching
    bool catchControl (InputRuntime&, int input, const juce::MidiMessage&, Catching);
    std::atomic<int> surfaceLearnInput { -1 };
    std::atomic<bool> panicRequested { false };
    std::atomic<int> liveTranspose { 0 };
    /** The song last selected, whether from the set list or outside it: the one in play. -1 = none yet. */
    int songInPlay = -1;
    int songNumbering = 0;          // see getSongNumbering
    /* Instruments a part has switched to another of the plugin's presets
       (ActionDef::Kind::preset): {input, program, slot}. The sound keeps its
       own saved setting (captureProgramState leaves them be), and gets it
       back when a part or song without that change comes. */
    /* The backing track's parts a song section muted or brought back: track
       input, program, channel, and whether the part was muted before the
       song touched it. A section's mute is for the song as it plays -- the
       next start from the top, or another song, finds the parts as the sound
       has them, not as the last section left them. */
    std::vector<std::array<int, 4>> partMutesForSong;
    void restorePartMutes();
    void applyPartMute (int inputIndex, int program, int channel, bool muted);
    std::vector<std::array<int, 3>> presetsForPart;
    mutable juce::CriticalSection presetsLock;      // captureProgramState also runs off the message thread
    bool isPresetForPart (int inputIndex, int program, int slot) const;
    /** Gives back their own setting to the instruments that `upcoming` does not switch to a preset. */
    void restorePartPresets (const std::vector<ActionDef>& upcoming);
    juce::String saidNoInputsOn;         // the device last said to have no inputs, to say it once

    /** Every MIDI input there is, held open and read from the moment StageRig
        starts to the moment it is gone, whether or not an input uses it. A
        port nobody has open is a port the computer does not read, and some
        keyboards take that for a dead computer: a Studiologic SL restarts
        its USB connection every fifteen seconds until something reads it,
        and its sound card goes with it each time. What arrives here is
        thrown away; the inputs hear their keyboards through their own ports. */
    void keepMidiPortsRead();
    struct UnheardMidi : juce::MidiInputCallback { void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override {} };
    UnheardMidi unheardMidi;
    std::vector<std::unique_ptr<juce::MidiInput>> keptPorts;
    bool keepsMidiPortsRead = false;      // not in the tests, which run without the sound card or the keyboards
    int currentScene = -1;       // of the song in play, when it has scenes
    std::atomic<int> controlTeachInput { -1 };   // armControlTeach
    /** A controller as this input's setup knows it (InputDef::controlSwaps): MIDI thread. */
    juce::MidiMessage swappedControl (InputRuntime&, const juce::MidiMessage&) const;
    bool teachControl (int inputIndex, const juce::MidiMessage&);
    void fromDevice (InputRuntime&, int inputIndex, const juce::MidiMessage&, juce::int64 exact);
    std::atomic<int> lateBlocks { 0 };
    juce::uint32 callbackCount = 0;       // audio thread: counts the callbacks
    std::atomic<int> lastBlockSamples { 0 };
    std::atomic<juce::uint32> lastSoundMs { 0 };       // when a keyboard's sound or the backing track was last playing (getQuietMs); 0: never
    juce::uint32 lastHeldMs = 0;                       // audio thread: when a key or pedal was last down
    void noteSounding (const ProgramRuntime&, int numSamples);
    void markSounding();
    timespec blockDeadline {}, instrumentDeadline {}, inputsDeadline {}, sendsDeadline {};
    TouchedParam lastTouched;

    juce::ListenerList<Listener> listeners;

    // background loader: a pool of threads, each plugin is its own process anyway.
    // Wine-bridged plugins start one at a time until the first has come up (the
    // prefix's wineserver and services boot on that first start; concurrent Wine
    // start-ups stall), then at most kBridgedParallel at once.
    int bridgedParallel = 2;                      // settings "parallelBridgedLoads"

    // Backing tracks
    juce::AudioFormatManager trackFormats;

    // External instruments
    MidiOuts midiOuts;
    // Keyboards speaking MIDI 2.0, and the inputs (identifiers) heard through it.
    std::unique_ptr<Midi2Inputs> midi2;
    /** A MIDI device came or went: the inputs and outputs follow by themselves, and say so. */
    void midiDevicesChanged();
    void midiDevicesChanged (const juce::StringArray& reconnected);
    void watchUsbReconnects();
    juce::uint32 lastUsbWatch = 0;
    bool usbCardsKnown = false;
    juce::StringArray usbCards;               // "card N: usb path devnum", to see a device come back under its old number
    juce::MidiDeviceListConnection midiDeviceList;
    juce::StringArray knownMidiDevices;
    std::map<juce::String, juce::String> midiOpenedAs;      // MIDI 1.0 inputs open now: port number -> the device it was opened as
    juce::StringArray heardAsMidi2;           // message thread
    /** Every loaded Scale and Run that follows the song's key is told the key in play. */
    void applySongKey();
    DeskMix deskNow() const;
    void putDesk (const DeskMix&);
    void keepDesk();                    // a fader moved: the song whose mix is up keeps it
    void recallSongMix (int songIndex);
    Recorder recorder;
    std::unique_ptr<ableton::Link> link;
    std::atomic<int> linkPeers { 0 };
    std::atomic<double> linkTempoFromPeer { 0.0 };
    std::atomic<bool> linkPlayingFromPeer { false };
    /** Samples until the next shared bar line, less `countInBeats`, at the output; 0 when Link is off. */
    juce::int64 linkStartDelay (int countInBeats, int beatsPerBar) const;
    double chunkStartMs = 0.0;                    // audio thread: when this chunk will be heard, on Time's hi-res clock
    double outputLatencyMs = 0.0;
    const float* const* chunkIn = nullptr;        // audio thread: this chunk's device inputs
    int chunkNumIn = 0;
    void sendPatches (ProgramRuntime&, const ProgramDef&);
    /** A sound's own messages (SoundMessage, not the patch recalls): those sent as it is chosen, or as it is left. */
    void sendSoundMessages (ProgramRuntime&, const ProgramDef&, bool whenLeft);
    void sendSoundMessage (ProgramRuntime*, const ProgramDef&, const SoundMessage&);
    /** A message's port and channel: its own device's, or its own; port -1 when there is none. */
    std::pair<int, int> portAndChannelOf (ProgramRuntime*, const ProgramDef&, const SoundMessage&);
    /** Arms the song the set is on (not started), so Play works after a load. */
    void armCurrentSong();
    EffectDef* sendDefFor (int inputIndex, int program, int slot, int effect);
    EffectRuntime* sendRuntimeFor (int inputIndex, int program, int slot, int effect) const;
    /** Audio thread: every slot's MIDI chain, on the slot's MIDI for this block. */
    void runMidiChains (ProgramRuntime&, int numSamples, bool notesOffNow, bool panicNow);
    std::unique_ptr<SongPlayer> player;           // swapped under `lock`

    bool trackProblemsReported = true;            // message thread

    // MIDI clock out: the ports (resolved on the message thread), read by the audio thread
    std::atomic<int> clockPorts[MidiOuts::kMaxPorts] {};
    std::atomic<int> numClockPorts { 0 };
    std::atomic<double> tempoAtomic { 120.0 };

    // MIDI clock in: the followed device's own port, and the tempo read off its ticks.
    struct ClockIn : juce::MidiInputCallback
    {
        explicit ClockIn (Engine& e) : engine (e) {}
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        { engine.clockInMessage (m, juce::Time::getMillisecondCounterHiRes() * 0.001); }
        Engine& engine;
    };
    ClockIn clockIn { *this };
    std::unique_ptr<juce::MidiInput> clockInPort;
    ClockFollower clockFollower;                      // its port's thread only
    double clockPostedAt = 0.0;                       // likewise: when a tempo was last handed on
    std::atomic<double> clockInTempo { 0.0 };
    std::atomic<double> clockTickMs { 0.0 };
    void resolveClockIn();
    std::atomic<int> beatsPerBarAtomic { 4 };     // the song's bar, for the looper
    int linkStartBeats = 0, linkStartBpb = 4;     // a Play held for Link: its count-in and bar, for placing it when ready
    static double stretchOf (const SongDef&);     // the files' length over their own: 1 when they play as they are
    std::atomic<int> clockTicks { 0 };
    double clockSamplesToNext = 0.0;              // audio thread
    void resolveClockPorts();                     // message thread
    void sendClock (int numSamples, double chunkStartMs, bool trackStarted, bool trackStopped);   // audio thread
    void loopProcess (InputRuntime& in, int numSamples, bool panicNow);   // audio thread
    int trackSong = -1;                           // message thread
    int lastTrackSection = -1;                    // audio thread: to notice the track entering a section
    void resetPluginPositions();                  // audio thread, under lock

    int loaderThreadCount = 4;                    // settings "parallelLoads"
    /** Preloading starts no more loads while the system has less than this free
        (housekeeping); preloadHeldForMemory says it is holding back. */
    static constexpr int preloadReserveMB = 1536;
    bool preloadHeldForMemory = false;
    std::vector<std::thread> loaderThreads;
    std::mutex loaderMutex;
    mutable std::mutex chartKeyCacheLock;
    mutable std::map<juce::String, std::pair<juce::int64, int>> chartKeyCache;   // chart path -> (modified, its {key:} root or -1)
    std::condition_variable loaderCv;
    std::deque<LoadJob> loadQueue;
    std::vector<LoadResult> loadResults;
    std::vector<RemotePlugin*> loadsInProgress;   // guarded by loaderMutex
    int bridgedInFlight = 0;                      // guarded by loaderMutex
    bool bridgedWarm = false;                     // Wine is up: a wineserver was already running, or one bridged plugin has loaded
    static bool wineserverRunning();
    std::atomic<bool> loaderQuit { false };
    std::atomic<int> pendingLoads { 0 };
    std::atomic<int> loadsInFlight { 0 };
    bool takeJob (LoadJob&);                      // called with loaderMutex held
    std::map<uint64_t, PluginNode*> nodeRegistry;   // message thread only
    std::map<uint64_t, std::vector<juce::uint32>> restartTimes;   // message thread: each node's recent automatic restarts
    int autoRestarts = 0;                                           // message thread
    std::vector<std::pair<uint64_t, juce::uint32>> loadRetries;     // message thread: a restart that failed to load, and when to try again
    std::vector<std::pair<juce::uint32, int>> lateHistory;         // message thread: (time, late count) samples
    void watchForStalls();
    float guardGain[32];                                            // audio thread: the safety guard's gain per device channel
    std::atomic<int> guardLimited { 0 }, guardSilenced { 0 };
    void guardOutputs (float* const* out, int numOut, int numSamples);

    friend struct PluginNode;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};

} // namespace perf
