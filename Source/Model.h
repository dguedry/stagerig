#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>
#include "I18n.h"

namespace perf
{

//==============================================================================
/** A block in a chain: an effect plugin in an insert chain (per slot, or
    per program), or, in a slot's MIDI chain, a MIDI processor plugin or a
    MIDI send. */
struct EffectDef
{
    /** A plugin, or -- in a slot's MIDI chain only -- a send: the MIDI at
        that point also goes out of a port, to a hardware synth or another
        program, and carries on unchanged to the next block. */
    enum class Kind { plugin, midiSend, arpeggio, chord, scale, run, bigBand, humanize, phrase, voice, controller, falls };
    Kind kind = Kind::plugin;

    juce::PluginDescription plugin;
    juce::MemoryBlock state;
    juce::String stateFormat;         // the plugin format `state` was saved by, when not this plugin's (a sound made with the VST3, played by the LV2): converted on load
    juce::String soundName;           // the maker's sound it was given (Sounds...), for display; empty if none
    bool bypassed = false;
    /** What the plugin's sidechain input hears -- a compressor ducking the pads
        under the kick, a gate opened by the drums: nothing (sidechainNone), the
        backing track's audio files (sidechainTrack), or an input's whole sound
        as it leaves for its output (its index). A plugin without a sidechain
        input ignores it. */
    static constexpr int sidechainNone = -1, sidechainTrack = -2;
    int sidechain = sidechainNone;

    // A MIDI send ------------------------------------------------------------
    juce::String portIdentifier, portName;
    int channel = 0;                  // 0 = as it arrives, 1..16 = rechannelled for the port
    int bankMsb = -1, bankLsb = -1, patch = -1;   // patch recall, as an external instrument's

    // The built-in MIDI effects: an arpeggiator, a chord, a scale -------------
    int arpRate = 2;                  // index into MidiFx::arpRates: 1/4, 1/8, 1/16, 1/8 triplet, 1/32
    int arpMode = 0;                  // up, down, up and down, random, as played
    int arpOctaves = 1;               // 1..4
    int arpGate = 80;                 // percent of the step the note sounds for
    bool arpLatch = false;            // held notes keep going after they are let go
    int chordType = 0;                // index into MidiFx::chordTypes
    int scaleRoot = 0;                // 0 = C .. 11 = B           (scale and run)
    int scaleMode = 0;                // index into MidiFx::scaleModes
    int runNotes = 8;                 // how many notes the run has, the first included (8 = an octave, 15 = two)
    float runBeats = 1.0f;            // the run takes this long, in beats; the last note lands at the end of it
    int runDegree = 0;                // it starts this many scale degrees above the key (0 = on the key)
    int runDown = 0;                  // 0 = up, 1 = down
    int runToKey = 0;                 // 0 = starts on the key, 1 = lands on the key
    bool runHoldLast = true;          // the last note sounds for as long as the key is held
    bool followSongKey = true;        // scale, run and big band: in the song's key when the song has one, else their own
    /** Big band: the chord each key plays, one row per step above the key's
        root (I, bII, II ... VII, of the relative major), as semitones from
        the key pressed. An empty row: that key plays alone. */
    std::vector<std::vector<int>> bandChords = defaultBandChords();
    static std::vector<std::vector<int>> defaultBandChords();   // 6ths and 7ths on the scale, diminished 7ths between
    // Humanize: a player's unevenness put back on quantised or keyed notes.
    int humanTimingMs = 12;           // each note lands up to this late, at random (0 = on time)
    int humanVelocity = 10;           // each velocity moves by up to this, either way (0 = as played)
    // Phrase: a short MIDI file played from each key, moved to the key pressed.
    struct PhraseNote { float beat = 0.0f, length = 0.25f; int note = 60, velocity = 100; };
    std::vector<PhraseNote> phraseNotes;   // the file's notes, from beat 0, in order
    juce::String phraseName;          // the file it came from
    float phraseBeats = 0.0f;         // how long the phrase is, in whole beats
    int phraseRoot = -1;              // the file's note the key pressed stands for; -1 = the first note in the file; -2 = fixed (drums: every key plays it as written)
    bool phraseStop = false;          // letting go of the key stops the phrase (else a tap plays the whole of it)
    bool phraseLoop = false;          // repeats while the key is held
    // Voice: this instrument plays one note of what is held, so a chord is shared out among several.
    int voicePick = 1;                // 1..8: that note counted from the top; 0: the lowest
    int voiceShort = 0;               // fewer notes held than that: 0 = the lowest held, 1 = the top note an octave down, 2 = nothing
    int voiceGatherMs = 10;           // notes pressed within this long are one chord (0: only those that arrive together)
    int voiceLow = 0, voiceHigh = 127;   // the instrument's range: a note outside it is played the octave that is inside
    /** Lip trill: between its note and the next held below it, slurred: 0 never, 1 whenever there
        are two, 2 while the mod wheel is up, 3 while a key is pressed harder (aftertouch); 4 played
        by hand: a higher key tapped over what is held, the top horn going up to it and back. */
    int voiceTrill = 0;
    int voiceBend = 0;                // the trill is one note, bent: how many semitones the instrument's pitch wheel bends. 0: two slurred notes.
                                      // 100: bent by the instrument's own controls, CC 117 up and 118 down, ten steps a semitone (StageRig Sounds' Trumpet - Slurred)
    float voiceTrillRate = 6.0f;      // there and back, a second; the wheel and aftertouch go faster the further they are
    // Controller: one controller arrives as another -- the mod wheel as an instrument's vibrato control.
    int ctrlFrom = 1, ctrlTo = 11;    // CC numbers: what arrives, what the instrument gets in its place
    int ctrlLow = 0, ctrlHigh = 127;  // the values it gets with the control at rest and all the way up (low above high: turned round)
    // Falls and shakes: a horn player's, on the pitch wheel. Its range is voiceLow to voiceHigh, as Voice's is.
    int fallSteps = 8;                // how many semitones a fall runs down
    int shakeSemitones = 3;           // how far above its note a shake goes

    bool isSend() const               { return kind == Kind::midiSend; }
    bool isBuiltIn() const            { return kind == Kind::arpeggio || kind == Kind::chord || kind == Kind::scale || kind == Kind::run || kind == Kind::bigBand || kind == Kind::humanize || kind == Kind::phrase || kind == Kind::voice || kind == Kind::controller || kind == Kind::falls; }
    bool isPlugin() const             { return kind == Kind::plugin; }
    juce::String displayName() const
    {
        switch (kind)
        {
            case Kind::midiSend: return portName;
            case Kind::arpeggio: return tr ("Arpeggiator");
            case Kind::chord:    return tr ("Chord");
            case Kind::scale:    return tr ("Scale");
            case Kind::run:      return tr ("Run");
            case Kind::bigBand:  return tr ("Big band");
            case Kind::humanize: return tr ("Humanize");
            case Kind::phrase:   return tr ("Phrase");
            case Kind::voice:    return tr ("Voice");
            case Kind::controller: return tr ("Controller");
            case Kind::falls:    return tr ("Falls and shakes");
            default:             return plugin.name;
        }
    }

    juce::var toVar() const;
    static EffectDef fromVar (const juce::var&);
};

//==============================================================================
/** One instrument inside a program, with its own insert-effect chain. */
struct SlotDef
{
    /** What makes the sound: a hosted plugin; a MIDI device -- a hardware
        synth, a module, a lighting controller -- played through a MIDI output
        port; the built-in General MIDI player; or another input's sounds
        (the notes go to that keyboard's current program); or a shared
        instrument: one plugin loaded once for the whole setup (a Kontakt
        with an instrument on each channel), played here on one channel. */
    enum class Kind { plugin, external, gm, input, shared };
    Kind kind = Kind::plugin;

    juce::PluginDescription plugin;   // which plugin
    juce::MemoryBlock state;          // last saved plugin state
    juce::String stateFormat;         // the plugin format `state` was saved by, when not this plugin's (a sound made with the VST3, played by the LV2): converted on load
    juce::String soundName;           // the maker's sound it was given (Sounds...), for display; empty if none
    /** The maker's file that sound came from (an NKS preset), when it did: its
        knob pages are that sound's -- a Kontakt instrument's, not Kontakt's. */
    juce::String soundFile;
    bool enabled = true;
    float gainDb = 0.0f;
    float matchDb = 0.0f;             // what brings it to the loudness of other sounds (Loudness.h), under the level the player sets
    int transpose = 0;                // semitones
    int lowKey = 0, highKey = 127;    // key zone
    int lowVelocity = 1, highVelocity = 127;   // note-ons outside are dropped (velocity layers)
    float velocityCurve = 0.0f;       // -1..1: <0 softer, 0 linear, >0 louder for the same touch
    /** A velocity curve drawn by points instead: what each played velocity
        (in) comes out as (out), straight lines between them, the first and last
        holding beyond their ends. Two or more points, in order of `in`; empty
        means the curve above. "0,0;10,10;60,60;80,75;100,85;127,100" in the file. */
    struct VelocityPoint { int in = 0, out = 0; };
    std::vector<VelocityPoint> velocityPoints;
    /** Reads points from text: "in,out" pairs split by ';' or lines, a pair's
        two numbers by ',', a tab or spaces -- typed, or two columns pasted from
        a spreadsheet (a heading row is skipped). False, with a reason, when
        it makes no curve; an empty text is an empty list and true. */
    static bool parseVelocityPoints (const juce::String& text, std::vector<VelocityPoint>& out, juce::String* problem = nullptr);
    static juce::String velocityPointsText (const std::vector<VelocityPoint>&);
    /** What `velocity` (1..127) comes out as through the points: 1..127, never 0 (a note-on of 0 is a release). */
    static int velocityThrough (const std::vector<VelocityPoint>&, int velocity);
    float pan = 0.0f;                 // -1 (left) .. 1 (right); a balance on the stereo output, unity at centre
    int outChannel = 0;               // 0 = keep incoming channel, 1..16 = force
    /** Which of the setup's outputs this instrument plays on: -1, the
        keyboard's own, through the sound's and the keyboard's effects. One of
        its own takes it there straight after its own effects, level and pan
        (and its sends): the piano on 1-2 and the organ on 3-4 from one
        keyboard, for the desk to balance. */
    int output = -1;
    /** The plugin parameters on the Stage view's front panel for this
        instrument, by id, in order; empty means the ones a player reaches
        for are picked by name (cutoff, resonance, attack, release...). */
    std::vector<juce::String> panelParams;
    /** Which controller setup (ControlMaps.h) the keyboard's knobs, screen
        and lights use for this instrument: one of those made for its plugin,
        by name -- "Alicia's Keys" for a Kontakt that has that instrument
        loaded. Empty means the first one there is for the plugin, and the
        front panel's picks when there is none; "-" means none, even when
        there is one. */
    juce::String controlMap;
    /** Which incoming channels this slot listens to, one bit per channel
        (bit 0 = channel 1); all of them by default. With the input on Omni,
        one program can then give each channel its own sound -- a bass on 2
        and a pad on 1, from one keyboard or one MIDI file. Messages without
        a channel reach every slot. */
    static constexpr int kAllChannels = 0xffff;
    int listensTo = kAllChannels;
    bool hears (int channel) const    { return channel < 1 || channel > 16 || (listensTo & (1 << (channel - 1))) != 0; }
    bool hearsAll() const             { return (listensTo & kAllChannels) == kAllChannels; }
    void setHears (int channel, bool on)
    {
        if (channel < 1 || channel > 16) return;
        listensTo = on ? (listensTo | (1 << (channel - 1))) : (listensTo & ~(1 << (channel - 1)));
    }
    /** Whether the sustain pedal holds it. Off for one side of a split: the
        bass the left hand plays stays dry while the pedal holds the piano. */
    bool hearsPedal = true;
    /** "All channels", "Channel 5", "Channels 1, 2, 5". */
    juce::String listensToText() const;

    // Another input's sounds ------------------------------------------------------
    int targetInput = -1;                          // Kind::input: index into Setup::inputs
    juce::String targetInputName;                  // for display, kept up to date on rename
    /** Which of that input's programs plays the notes: one of them by
        number, or -1 for whatever the input is playing at the time. A
        program named here is kept loaded and sounding alongside the
        keyboard's own, so a MIDI file's part can play "Upper: Strings"
        while Upper itself is on the piano. */
    int targetProgram = -1;
    juce::String targetProgramName;                // for display, kept up to date on rename

    // A shared instrument -----------------------------------------------------------
    /** Which of Setup::shared plays the notes, on outChannel (1..16): the
        plugin is loaded once however many sounds play it, so a change of
        sound loads nothing. Its level, pan and effects are the shared
        instrument's own; what is here is which keys, how they are played,
        and the channel. */
    int sharedIndex = -1;
    juce::String sharedName;                       // for display, kept up to date

    // The General MIDI player ------------------------------------------------------
    /** Per channel, what the player's own mixer sets over what the file
        says: -1 = as the file has it. */
    struct GmChannel
    {
        int program = -1;             // the instrument (a kit, on channel 10)
        int volume = -1, pan = -1;    // CC 7, CC 10
        bool muted = false;
        bool isDefault() const { return program < 0 && volume < 0 && pan < 0 && ! muted; }
    };
    std::array<GmChannel, 16> gmChannels {};
    /** The soundfont this player reads, as a full path; empty for the rig's
        usual one (Options). A file that is not there falls back to that one. */
    juce::String gmSoundfont;

    // An external instrument ----------------------------------------------------
    juce::String midiOutIdentifier, midiOutName;   // the port it plays through
    /** Patch recall: sent to the instrument when the program is selected,
        on the channel it plays on. -1 = not sent. */
    int bankMsb = -1, bankLsb = -1, patch = -1;
    /** Its audio, back into the mix: the interface inputs it is plugged into
        (open device input channels, from 0), or -1 for none -- then it goes
        to the desk on its own and only its notes come from here. A right of
        -1 with a left set is mono. */
    int returnLeft = -1, returnRight = -1;

    bool isExternal() const           { return kind == Kind::external; }
    bool isPlugin() const             { return kind == Kind::plugin; }
    bool isGm() const                 { return kind == Kind::gm; }
    bool isInput() const              { return kind == Kind::input; }
    bool isShared() const             { return kind == Kind::shared; }
    /** What to call it: the plugin's name, the port's, the player's, the keyboard's. */
    juce::String displayName() const
    {
        switch (kind)
        {
            case Kind::external: return midiOutName + " (MIDI)";
            case Kind::gm:       return tr ("General MIDI player");
            case Kind::input:    return targetProgram >= 0 || targetProgramName.isNotEmpty() ? targetInputName + ": " + targetProgramName : tr ("{name}'s sounds", { { "name", targetInputName } });
            case Kind::shared:   return tr ("{name} (shared), channel {channel}", { { "name", sharedName }, { "channel", juce::String (juce::jmax (1, outChannel)) } });
            case Kind::plugin:   break;
        }
        return plugin.name;
    }

    /** The slot as a chain, in signal order:
            [MIDI chain] -> sound -> [effects]
        The MIDI chain works on the notes after the slot's own key range,
        transpose and channels, before the sound hears them: MIDI processor
        plugins (an arpeggiator, a chord generator) and MIDI sends, in order.
        The effects work on the sound, and hear the MIDI the sound heard. */
    std::vector<EffectDef> midiEffects;
    std::vector<EffectDef> effects;   // processed in order after the instrument

    juce::var toVar() const;
    static SlotDef fromVar (const juce::var&);
};

//==============================================================================
/** Maps a MIDI controller message to a plugin parameter. */
struct MappingDef
{
    enum class Source : int { CC = 0, PitchBend = 1, ChannelPressure = 2 };

    Source source = Source::CC;
    int number = 1;                   // CC number (ignored for other sources)
    int slot = 0;                     // index into ProgramDef::slots, or -1 for the program chain, or sendTarget (k)
    int effect = -1;                  // -1 = the instrument itself, else index into the effect chain
    juce::String paramId;             // HostedAudioProcessorParameter ID (or index as string)
    juce::String paramName;           // for display only
    float minValue = 0.0f, maxValue = 1.0f;
    bool passThrough = false;         // also forward the raw message to the plugins
    /* A pad or footswitch on a setting of the plugin: each press (the
       controller going past half way) flips it between minValue and maxValue,
       and the release does nothing. Not for the built-in on / off and level
       entries, which have a toggled one of their own. */
    bool toggle = false;

    juce::String sourceDescription() const;

    /** A mapping on the sound's send to Setup::sends[k] -- on, off or its
        level -- has this as its slot (and effect -1). */
    static constexpr int sendBase = -100;
    static int sendTarget (int k)         { return sendBase - k; }
    static int sendOf (int slot)          { return slot <= sendBase ? sendBase - slot : -1; }

    juce::var toVar() const;
    static MappingDef fromVar (const juce::var&);
};

/** A knob or a switch of a chain's own panel: one control, named by the
    player, that turns one or more settings of the chain's effects, and of the
    instruments before them, at once, each over its own range -- "Process" raising an EQ's high shelf and an
    exciter's amount together; "In/Out" switching both off. It is drawn under
    the chain, travels with the chain when it is kept as ready effects, and a
    keyboard's knob or pedal can be given to it. */
struct PanelKnob
{
    struct Target
    {
        int effect = 0;                   // index into the chain, or instrumentTarget (a slot): the instrument there
        juce::String paramId;             // the plugin's parameter; "#on" is the effect itself, on from half way up
        juce::String paramName;           // for display, and to find it when the id does not
        float minValue = 0.0f, maxValue = 1.0f;   // where the control's two ends put it (max below min turns it the other way)
        bool isOnOff() const { return paramId == "#on"; }
        static constexpr int instrumentBase = -1000;
        static int instrumentTarget (int slotIndex) { return instrumentBase - slotIndex; }
        /** The slot whose instrument it turns, or -1: one of the chain's effects. */
        int instrument() const { return effect <= instrumentBase ? instrumentBase - effect : -1; }
        float at (float v) const { return minValue + (maxValue - minValue) * juce::jlimit (0.0f, 1.0f, v); }
    };

    juce::String name;
    bool isSwitch = false;
    float value = 0.5f;                   // where it stands, 0..1
    int slot = -1;                        // the chain it belongs to, as ProgramDef addresses chains
    int cc = 0;                           // the controller that turns it too; 0 = none
    bool latch = false;                   // a switch: each press of that controller switches it, where it would be on only while held
    std::vector<Target> targets;

    juce::var toVar() const;
    static PanelKnob fromVar (const juce::var&);
};

/** How much of a sound goes to one of the setup's send effects. */
struct SendLevel
{
    static constexpr float offDb = -60.0f;
    static constexpr float startDb = -12.0f;   // where a sound's send starts when it is first switched on
    float gainDb = offDb;             // offDb and below: none
    bool on = true;                   // a pedal can switch it off and on, keeping the level
    bool isUsed() const { return gainDb > offDb; }
};

/** A MIDI message a sound sends as it is chosen or as it is left: a hardware
    synth's volume after its patch, a pedal board's effect switched on with the
    sound and off again after it. To one of the sound's own MIDI devices --
    `slot` (an external instrument), or with `effect` a send block in that
    instrument's MIDI chain -- on its port and channel, so it follows the
    instrument; or to any port, named, on a channel of its own.

    The bank and program an own device is switched to as the sound is chosen
    are that instrument's patch recall (SlotDef / EffectDef bankMsb, bankLsb,
    patch), which travels with it into ready sounds and the library;
    Engine::soundMessages shows both as one list. */
struct SoundMessage
{
    bool whenLeft = false;
    int slot = -1, effect = -1;                // slot >= 0: the sound's own device
    juce::String portIdentifier, portName;     // slot < 0: a port
    int channel = 1;                           // slot < 0: 1-16
    enum class Type { patch, controller, note };
    Type type = Type::controller;
    int bankMsb = -1, bankLsb = -1;            // patch: -1 = not sent
    int data1 = 0, data2 = 127;                // patch: the program (0-127, -1 banks alone); controller: number, value; note: number, velocity

    bool ownDevice() const { return slot >= 0; }
    juce::var toVar() const;
    static SoundMessage fromVar (const juce::var&);
};

//==============================================================================
struct ProgramDef
{
    juce::String name;

    /** Free-text category: "Organs", "Strings", "Brass". Purely a label for
        finding things -- a program's number is fixed by MIDI Program Change, so
        a group can never move or renumber it. Empty means ungrouped.

        Per input, like everything else about a program: 007 on Upper has nothing
        to do with 007 on Lower, and neither do their groups. */
    juce::String group;
    std::vector<SlotDef> slots;
    std::vector<EffectDef> effects;   // program-level chain, applied to the summed slots
    float inputGainDb = 0.0f;         // audio inputs: trim on the signal before the chain
    std::vector<MappingDef> mappings;
    /** The chains' own knobs and switches (PanelKnob), each on the chain its slot names. */
    std::vector<PanelKnob> panel;
    /** Whether those knobs are on the tablet too: -1 as its kind of chain goes
        (a sound's and an input's are, a send's is not), 0 never, 1 always.
        An output's never are. Saved as "panelOnTablet" only once chosen. */
    int panelOnTablet = -1;
    bool panelShownOnTablet (bool byDefault) const { return panelOnTablet < 0 ? byDefault : panelOnTablet > 0; }
    /** How much goes to each of the setup's send effects (Setup::sends), by
        index; missing ones send nothing. */
    std::vector<SendLevel> sends;
    SendLevel sendLevel (int k) const { return k >= 0 && k < (int) sends.size() ? sends[(size_t) k] : SendLevel(); }
    /** MIDI sent as it is chosen and as it is left (SoundMessage), in order;
        an own device's bank and program are its instrument's patch recall. */
    std::vector<SoundMessage> messages;

    bool isEmpty() const { return slots.empty() && effects.empty() && messages.empty(); }

    /** Chains are addressed by a slot number: -1 is the program's own chain,
        a slot's index its effects, and midiChainOf (slot) that slot's MIDI
        chain. One number keeps every (slot, effect) address -- mappings, the
        engine's add/move/remove, the editors -- working for all three. */
    static constexpr int midiChainBase = 1 << 16;
    static int  midiChainOf (int slot)        { return midiChainBase + slot; }
    static bool isMidiChain (int address)     { return address >= midiChainBase; }
    /** The slot a chain address belongs to (-1 for the program's chain). */
    static int  slotOfChain (int address)     { return isMidiChain (address) ? address - midiChainBase : address; }

    /** Returns the chain a mapping/effect index refers to, or nullptr. */
    const std::vector<EffectDef>* chainFor (int slot) const
    {
        if (slot < 0) return &effects;
        const int s = slotOfChain (slot);
        if (s >= (int) slots.size()) return nullptr;
        return isMidiChain (slot) ? &slots[(size_t) s].midiEffects : &slots[(size_t) s].effects;
    }

    juce::var toVar() const;
    static ProgramDef fromVar (const juce::var&);
};

//==============================================================================
/** An output: a pair of the device's channels, with a master chain and a
    volume on the way out. Every input lands on one. The default setup has a
    single "Main" on channels 1-2, which is the old behaviour exactly; a second
    one puts, say, the lower manual on 3-4 so the desk gets it on its own
    channel, or a click on the in-ear feed. Only the chain's effects are used
    of the ProgramDef inside -- it is a ProgramDef so the same chain code,
    addressed through Engine::outputAddress(), serves both. */
struct SendDef;
struct OutputDef
{
    juce::String name { "Main" };
    int left = 0, right = 1;          // device output channels, 0-based
    float gainDb = 0.0f;              // the master volume
    int volumeCC = 0;                 // controller that moves it, on any input and channel; 0 = none
    float pedalTopDb = 0.0f;          // the volume with that pedal all the way up, 0..+12 dB
    /* A monitor mix, for in-ears: besides what is sent here, it hears every
       input at a level of its own (InputDef::monitorDb), the backing track and
       the send effects. Never the first output, which is the house's. */
    bool monitor = false;
    float monitorTrackDb = 0.0f;      // the backing track and the shared instruments in this mix
    std::vector<float> monitorSendsDb;    // each send effect in this mix, ahead of its return's fader in the house (Setup::monitorSendDb)
    float monitorClickDb = -60.0f;    // the click and the count-in in this mix, besides the output a song sends them to; -60: none
    ProgramDef chain;

    bool isDefault() const { return name == "Main" && left == 0 && right == 1 && gainDb == 0.0f && volumeCC == 0 && pedalTopDb == 0.0f && ! monitor && chain.effects.empty(); }

    juce::var toVar() const;
    static OutputDef fromVar (const juce::var&);
};

//==============================================================================
/** A send effect: one reverb or delay the whole setup shares. Each sound
    says how much of itself goes there (ProgramDef::sends); the plugins load
    once, so changing sounds loads nothing and the tail rings on. What comes
    out lands on an output, ahead of its master effects. Only the chain's
    effects are used, as an output's. */
struct SendDef
{
    juce::String name { "Reverb" };
    int output = 0;
    float returnDb = 0.0f;            // the level of what comes back
    ProgramDef chain;

    juce::var toVar() const;
    static SendDef fromVar (const juce::var&);
    /** With no effect on it, a name that promises one is wrong: "Reverb" on
        the desk with no reverb anywhere. Such a name, or the one of the effect
        just taken off, becomes "Send 1" (by its place); the next effect names
        it again. A name the player chose stays. */
    void dropEffectName (int place, const juce::String& takenOff = {});
    /** Whether a name is an effect's own, or that numbered ("Calf Reverb 2"). */
    static bool isNamedAfter (const juce::String& name, const juce::String& effect);
};

//==============================================================================
/** What a keyboard's knobs and buttons do, beyond playing: eight knobs that
    turn the instrument's parameters, and buttons that step through programs,
    knob pages and instruments. Each control is taught by moving it. A knob
    here is a MIDI controller on the input; a button is either a controller
    ("cc:64") or a button of a keyboard StageRig talks to directly, such as
    "kk:b12" on a Komplete Kontrol or "lk:104" on a Launchkey (Surfaces.h).
    Kept with the input, since it belongs to the keyboard that is plugged in
    there. */
struct SurfaceControls
{
    static constexpr int numKnobs = 8;
    std::array<int, numKnobs> knobCC {};   // 0 = not taught (CC 0 is bank select: never a knob)
    /** Knobs left untaught on a keyboard that can be told what to send (MIDI-CI
        Property Exchange) are told these: 102 to 109, controllers MIDI leaves
        undefined, so no plugin takes them for something else. */
    static constexpr int autoKnobCC = 102;
    /** The controller each knob is heard on: the one it was taught, else --
        when the keyboard can be told what to send -- the first spare from
        autoKnobCC + k that no other knob has, else 0 (nothing). The one
        answer for the engine that hears it, the hub that tells the keyboard,
        and the mappings table that names it, so they can never disagree. */
    std::array<int, numKnobs> heardCC (bool autoKnobs) const
    {
        std::array<int, numKnobs> cc {};
        for (int k = 0; k < numKnobs; ++k) cc[(size_t) k] = knobCC[(size_t) k] > 0 ? knobCC[(size_t) k] : 0;
        if (! autoKnobs) return cc;
        auto taken = [&] (int c) { for (int j = 0; j < numKnobs; ++j) if (cc[(size_t) j] == c) return true; return false; };
        for (int k = 0; k < numKnobs; ++k)
            if (cc[(size_t) k] == 0)
                for (int c = autoKnobCC + k; c < 120; ++c)
                    if (! taken (c)) { cc[(size_t) k] = c; break; }
        return cc;
    }
    /** The knobs send steps around 64 (65 = one to the right, 63 = one to
        the left) rather than where they are: endless encoders. */
    bool knobsRelative = false;
    /** This keyboard's own TakeoverMode (0 pickup, 1 scale, 2 jump), or -1
        for the rig's (Setup::knobTakeover). */
    int takeover = -1;

    enum Action { programUp, programDown, pageUp, pageDown, instrumentNext, programBankUp, programBankDown, numActions };
    static juce::String actionName (int a)
    {
        static const auto names = trNames ("Next sound", "Previous sound", "Next knob page", "Previous knob page", "Next instrument", "Next 8 sounds", "Previous 8 sounds");
        return a >= 0 && a < numActions ? tr (names[a]) : juce::String();
    }
    std::array<juce::String, numActions> buttons;   // a control id, or empty

    bool isEmpty() const
    {
        for (int cc : knobCC) if (cc > 0) return false;
        for (const auto& b : buttons) if (b.isNotEmpty()) return false;
        return ! knobsRelative && takeover < 0;
    }
    /** The controller a button is, or 0 when it is not one ("cc:<n>"). */
    static int ccOf (const juce::String& id)   { return id.startsWith ("cc:") ? juce::jlimit (0, 127, id.substring (3).getIntValue()) : 0; }

    juce::var toVar() const;
    static SurfaceControls fromVar (const juce::var&);
};

//==============================================================================
/** A MIDI source such as "Upper" or "Lower" keyboard, or an audio input. */
struct InputDef
{
    static constexpr int numPrograms = 128;

    juce::String name { "Input" };

    /** What arrives on this input. A keyboard sends notes to the instruments
        in a program's slots. An audio input -- a microphone, a guitar, a
        hardware synth -- is the sound itself, so its programs are effect
        chains and nothing else. Both take program changes and controllers
        from the MIDI device below. The backing track is an input too: the
        songs' MIDI files play into it, all channels, and each song selects
        its program there -- so a file's parts reach instruments exactly as
        a keyboard's notes do, by what each one listens to. There is at most
        one, made when the first MIDI file is added. */
    enum class Kind { midi, audio, track };
    Kind kind = Kind::midi;
    bool isAudio() const { return kind == Kind::audio; }
    bool isTrack() const { return kind == Kind::track; }
    static constexpr const char* trackName = "Backing track";
    /** An audio input's device channels, counted from 0 among the channels
        open in Audio settings. audioRight = -1 is mono: the one channel feeds
        both sides. */
    int audioLeft = 0, audioRight = 1;
    /** Which of the setup's outputs this input lands on. */
    int output = 0;
    /** An audio input's: the input whose keys it hears, by name -- so a
        microphone's Harmony or Vocoder plays the chords of a keyboard. Empty:
        it hears only its own MIDI device. */
    juce::String notesFromName;

    juce::String midiDeviceIdentifier;
    juce::String midiDeviceName;      // used to re-find a device if identifiers change
    /** Other MIDI devices that count as part of this keyboard: a pad box, a
        knob box, a footswitch. Everything they send arrives here as if the
        keyboard had sent it, on its channel, so mappings, Learn, the knobs and
        the pedals work from them. Known by name, like the keyboard. */
    juce::StringArray extraDeviceNames;
    int channel = 0;                  // 0 = omni
    bool respondToProgramChange = true;
    /** Left out of the Stage and Perform views and the tablet: an input that
        only passes something on (program changes to a pedal board) and has
        nothing to read or turn there. It works as before. */
    bool hiddenOnStage = false;
    /** A keyboard's: its notes are not played -- for when the keyboard's own
        sounds are in use and StageRig's are not wanted. Its pedals, knobs and
        program changes go on working. */
    bool notesMuted = false;
    /* How loud this input is in each monitor mix (OutputDef::monitor), by the
       output's number; one not listed is at 0 dB, as loud as in the house. */
    std::vector<float> monitorDb;
    /* The channel, as on a mixing desk: this input's level in the house whatever
       sound it is on, its mute, where it sits left to right, and the groups it is
       in (Setup::mixGroups, a bit each). The level also sets what goes to the send
       effects; the monitor mixes hear the input ahead of both the level and the mute. */
    float levelDb = 0.0f;             // -60 (off) to +12
    bool muted = false;
    float pan = 0.0f;                 // -1 left .. 1 right
    int groups = 0;
    /* An audio input's notches: a narrow cut each, at a frequency that rings
       (feedback), ahead of everything else the input goes through. */
    struct Notch { float hz = 1000.0f; float db = -12.0f; };
    static constexpr int maxNotches = 6;
    std::vector<Notch> notches;
    /* The channel's own sends, a level for each of the setup's send effects, by its number:
       the input goes there whatever sound it is on, besides what the sound itself sends
       (ProgramDef::sends). After the fader, as an effect's send on a desk is, so the reverb
       goes down with the singer; or ahead of it (pre). A mute silences both. */
    struct ChannelSend { float db = -60.0f; bool pre = false; bool isUsed() const { return db > -59.95f; } bool isPlain() const { return ! isUsed() && ! pre; } };
    std::vector<ChannelSend> channelSends;
    ChannelSend channelSend (int k) const { return k >= 0 && k < (int) channelSends.size() ? channelSends[(size_t) k] : ChannelSend(); }
    bool sendsArePlain() const { for (const auto& s : channelSends) if (! s.isPlain()) return false; return true; }
    bool channelIsPlain() const { return levelDb == 0.0f && ! muted && pan == 0.0f && groups == 0 && notches.empty(); }
    /** A keyboard that speaks MIDI 2.0 is heard as MIDI 2.0, its controllers
        at full resolution (Midi2Inputs.h); this hears it as MIDI 1.0 instead,
        for one that misbehaves. */
    bool midi1Only = false;
    /** Which channel carries Program Change for this input. Keyboards differ: most
        send it on the channel they play on, but a workstation may use a global
        channel (a Roland Jupiter-50 sends registrations on 16 while playing on
        1/3/4), and some send it on a channel you cannot change. -1 = the same
        channel as the notes (the default, and what every keyboard that does the
        usual thing wants), 0 = any channel on this input's MIDI port, 1..16 = that
        channel only. */
    static constexpr int pcChannelSameAsNotes = -1;
    static constexpr int pcChannelAny = 0;
    int programChangeChannel = pcChannelSameAsNotes;
    int currentProgram = 0;
    std::vector<ProgramDef> programs { (size_t) numPrograms };
    /** The keyboard's knobs and buttons: see SurfaceControls. */
    SurfaceControls controls;
    /** Controllers this keyboard sends under other numbers than the setup was
        made with: the number that arrives, and the one the setup knows it by.
        A new keyboard whose pedal sends 4 where the old one sent 11 is taught
        once (Controls...), and every sound's mappings, the pedal jobs and the
        knobs work as before. Applied as a message arrives, before anything
        else hears it. */
    std::map<int, int> controlSwaps;
    /** The player's names for the setup's controllers on this input, by
        number: 11 "Expression pedal", 64 "Sustain". Shown wherever a number is. */
    std::map<int, juce::String> controlNames;
    /** A controller's name, or "CC <n>". */
    juce::String controlName (int cc) const
    {
        if (const auto it = controlNames.find (cc); it != controlNames.end() && it->second.isNotEmpty()) return it->second;
        return "CC " + juce::String (cc);
    }
    /** The input's own effects, whatever sound it is on: a program change
        never touches them. An audio input's come first, before the sound's
        (a gate before the amp); a keyboard's come after its sounds. Only
        `effects` and `mappings` are used; the mappings work them from this
        input's pedals and knobs. */
    ProgramDef rack;

    juce::var toVar() const;
    static InputDef fromVar (const juce::var&);
};

//==============================================================================
/** One song in a set: what every keyboard plays, and at what tempo.

    A program is a sound; a song is the moment the band starts playing. On
    stage you do not want to pick Upper 004 and Lower 001 and then set 116 bpm
    -- you want to say "Oye Como Va" and have the rig be ready.

    Programs are stored per input and numbered 0..127 each, so a song holds one
    number per input rather than a single program. -1 means "leave that
    keyboard alone", which is what you want for an input you are not using in
    this song, or a pad you keep set up between numbers. */
/** A chart for a song: a lead sheet, a scan, a typed chord chart. The file
    lives in the setup's charts folder (see chartsFolderFor) and is referred to
    by name only, so a setup and its folder can be moved together. */
struct ChartRef
{
    juce::String file;     // file name within the charts folder
    juce::String title;    // what the tablet calls it; the file name if empty
    /** The key a Guitar Pro tab is written in, as the major key with its signature (0 = C .. 11 = B), or -1:
        then the file's own key signature is believed, and a file with none is shown as written. Tab files
        often name no key, and a chart moved from the wrong one lands in the wrong one. */
    int writtenIn = -1;
    /** A Guitar Pro tab going up to the song's key: false, its frets stay and a capo is marked; true, the fret
        numbers themselves go up and there is no capo. (Going down, the frets come down either way.) */
    bool moveFrets = false;
    /** Whose chart this is: the stand it is for ("Cello", "Trumpet"), or empty for everyone. A tablet that has
        said which stand it is opens that stand's chart, on its Chart button and as the set moves on. */
    juce::String stand;
    /** For a file that holds several parts (a Guitar Pro tab): the stand each part is for, by part number;
        empty where none is said, and the part's own name is gone by. */
    juce::StringArray partStands;

    juce::String displayName() const { return title.isNotEmpty() ? title : file; }

    juce::var toVar() const;
    static ChartRef fromVar (const juce::var&);
};

/** The sidecar folder for a setup file: MySetup.stagerig.json keeps its
    charts in MySetup.stagerig.charts/, beside it. */
juce::File chartsFolderFor (const juce::File& setupFile);

struct SongDef;
/** Every stand the songs' charts are given to, each once, in the order they first appear. */
juce::StringArray chartStands (const std::vector<SongDef>& songs);

/** How MIDI files were routed before the backing track became an input:
    read from older setups, turned into a track program by
    Setup::migrateMidiFiles(), then dropped. */
struct LegacyMidiRoute
{
    enum class Kind { gm, keys, slot, mute };
    Kind kind = Kind::gm;
    int input = 0, program = -1, slot = -1;
};

/** One audio file of a song's backing track: a stem (drums, bass, pads), a
    full mix, or a click and cue track for the in-ears. Kept in the folder
    beside the setup, like charts, so the two travel together. */
struct StemDef
{
    juce::String file;            // name of the file in the setup's folder
    juce::String name;            // shown in the list; the file name when empty
    int output = 0;               // which of the setup's outputs it plays on
    float gainDb = 0.0f;
    /** With the song's "Shift the files too", this file moves with the key; off
        for one that must stay as it is (drums not on channel 10, an audio drum
        loop, a part already in the new key). A MIDI file's channel 10 never moves. */
    bool followsKey = true;
    /** A MIDI file (.mid) plays into the backing-track input, every channel
        as it is in the file; the song's program there decides what each part
        plays. Nothing else to set: `output` and `gainDb` are an audio stem's. */

    // Older setups only; see LegacyMidiRoute.
    std::array<LegacyMidiRoute, 16> legacyRoutes {};
    bool hasLegacyRoutes = false;

    bool isMidi() const { return juce::File (file).hasFileExtension ("mid;midi;smf"); }
    juce::String displayName() const { return name.isNotEmpty() ? name : juce::File (file).getFileNameWithoutExtension(); }
    juce::var toVar() const;
    static StemDef fromVar (const juce::var&);
};

/** Something a section does the moment the track enters it: put a keyboard
    on a program, mute or unmute a part of the MIDI files, bypass or enable
    an effect, turn an instrument of a program on or off at a level, or send
    a MIDI message to a device -- a lighting desk's cue. The stage manager's
    cue sheet, kept with the song.

    An instrument or effect action is live only, like a variation in other
    hosts: the program as saved is not changed, and picking the program any
    other way plays it as saved again. A scene's capture records every
    instrument and effect of each program it puts a keyboard on, after that
    program action. */
struct ActionDef
{
    enum class Kind { program, part, effect, midi, instrument, tempo, preset };
    Kind kind = Kind::program;
    int input = 0;                   // program, effect: which input
    int program = 0;                 // program: which of the input's programs; effect: the program the effect lives in (-1 = whichever is current)
    int channel = 1;                 // part: the part's channel (1-16); midi: the channel
    bool on = true;                  // part: plays (not muted); effect: on (not bypassed)
    int chain = -1, effect = 0;      // effect: a ProgramDef chain address and an index in it
    juce::String portIdentifier, portName;   // midi: the device
    enum class MidiType { programChange, controller, noteOn };
    MidiType midiType = MidiType::programChange;
    int data1 = 0, data2 = 127;      // midi: the program, or the controller and its value, or the note and its velocity
    int slot = 0;                    // instrument: which of the program's instruments (`on` says whether it plays)
    float gainDb = 0.0f;             // instrument: its level
    double bpm = 120.0;              // tempo: the new tempo
    juce::String presetName;         // preset: the name of the plugin's program `data1`, for showing (slot says which instrument)

    juce::var toVar() const;
    static ActionDef fromVar (const juce::var&);
};

/** A named point in a song's backing track, where a section starts: the
    intro, the verse, the chorus. A vamp section repeats until released --
    the band keeps the intro going until the singer is ready. */
struct MarkerDef
{
    juce::String name;
    double seconds = 0.0;
    bool vamp = false;
    /** How long this part's instrument levels take to get where its actions
        put them: one switched on fades in, one switched off fades out. 0: at once. */
    double fadeSeconds = 0.0;
    std::vector<ActionDef> actions;
    /** What goes straight to this part while its song is up: a key, a pad, a
        button or a pedal of one of the inputs. It does only that then -- a key
        given to a part makes no sound -- and is itself again in any other song. */
    struct Trigger
    {
        enum class Kind { none, key, controller, program };
        Kind kind = Kind::none;
        int input = 0, number = 0;
        bool operator== (const Trigger& o) const { return kind == o.kind && (kind == Kind::none || (input == o.input && number == o.number)); }
        /** "C2", "CC 64", "PC 3"; empty for none. */
        juce::String text() const;
    } trigger;

    juce::var toVar() const;
    static MarkerDef fromVar (const juce::var&);
};

/** The house faders and mutes of the mixing desk, as one song (or the setup,
    for every song without its own) keeps them: an entry per input and per
    group, by index. Shorter than the lists when an input or a group came
    later; what is missing stays as it is. */
struct DeskMix
{
    struct Chan { float levelDb = 0.0f; bool muted = false; };
    std::vector<Chan> inputs, groups;
    juce::var toVar() const;
    static DeskMix fromVar (const juce::var&);
};

struct SongDef
{
    juce::String name;

    /** This song has a mix of its own: choosing the song puts the desk's
        house faders and mutes where `mix` has them, and moving one while the
        song is up changes `mix`. Off, the song plays on the setup's mix. */
    bool ownMix = false;
    DeskMix mix;

    /** One program per input, by index into Setup::inputs. Shorter than the
        input list if a song predates an input being added; missing entries are
        treated as -1. */
    std::vector<int> programs;

    /** Tempo for this song, or 0 to keep whatever the tempo already is. Zero
        rather than a default, so a song that does not care about tempo does not
        silently reset one you tapped. */
    double tempoBpm = 0.0;

    /** Semitones the keyboards are shifted for this song -- down a step for
        the singer -- applied to their notes on the way in. 0 for most songs. */
    int transpose = 0;

    /** Free text: a key, a count-in, "capo 2", whatever helps on stage. Shown
        on the tablet under the song name. */
    juce::String notes;

    /** Sheet music for the stand. Empty for most songs; the tablet shows a
        Chart button only when there is something to show. */
    std::vector<ChartRef> charts;

    /** The backing track: any number of stems, played together from the start
        when the transport is started, each on its own output. Empty for a
        song played entirely by hand. */
    std::vector<StemDef> stems;
    /** Clicks before the track starts, at the song's tempo; 0 for none. They
        play on `countInOutput`, which is usually the in-ear pair. */
    int countInBeats = 0;
    int countInOutput = 0;
    /** A click through the whole track, on `countInOutput`, at the song's
        tempo -- the metronome in the drummer's ears. Beat 1 of bar 1 falls
        `firstBeat` seconds into the files (0 unless the recording has a
        lead-in), and the click is accented every `beatsPerBar` beats. A
        song with no files and a click is a plain metronome. */
    bool click = false;
    /** No audio and no click: the song is played by hand, and its markers are scenes rather than sections of a track. */
    bool isPlayedByHand() const { return stems.empty() && ! click; }
    int beatsPerBar = 4;
    double firstBeat = 0.0;
    /** Where Play from the top begins (seconds into the files), for a file
        with a lead-in you do not want to hear -- a quiet count-in, a breath.
        0 means at the first sound: silence at the head of a file is skipped
        anyway. Sections before it can still be gone to. */
    double startSeconds = 0.0;
    /** The tempo the audio files were made at, when known (found by Find the
        tempo, or typed). With the song's own tempo set to something else,
        the files are stretched to play at the song's tempo; 0 = unknown, so
        they play as they are. */
    double trackBpm = 0.0;
    /** The song's transpose also moves the files' pitch (and the MIDI files'
        notes, drums aside), so one setting takes the whole band down a step. */
    bool transposeTrack = false;
    /** With a backing track, when asking for another part -- Next part, Go,
        a part on the tablet, a program change -- takes effect: at the end of
        the part in play (the band finishes the phrase), at the next bar, or
        at the next beat. On the song's own beat grid (its tempo, first beat
        and beats per bar). A song played by hand changes part at once. */
    enum class JumpAt { endOfPart = 0, nextBar = 1, nextBeat = 2 };
    JumpAt jumpAt = JumpAt::endOfPart;
    /** The song's key: its root (0 = C .. 11 = B, or -1 for none) and its
        scale (an index into MidiFx::scaleModes). The Scale and Run effects
        that follow the song's key play in it, moved with the transpose as
        the notes they hear are; a chord chart that names its own key is
        shown in it. */
    int keyRoot = -1;
    int keyMode = 0;
    bool hasKey() const { return keyRoot >= 0; }

    /* The key above is the one the song is written in; `transpose` is how far
       from it the band plays tonight -- C written, D# played, +3 -- and this is
       what that moves. The keyboards (false, as every song before this did):
       the chart stays as written and the player's hands play it, sounding
       higher. The chart (true): it is shown in the key played, and the keyboards
       play as they are. Only a song with a key can move its chart; one without
       always moves the keyboards, by semitones. Either way the Scale and Run
       effects play in the key that sounds, and a backing track set to follow
       the transpose moves by it. */
    bool transposeMovesChart = false;
    bool movesChart() const    { return transposeMovesChart && hasKey(); }
    /** The key the band plays in: the written key moved by the transpose. -1 without a key. */
    int playRoot() const       { return hasKey() ? ((keyRoot + transpose) % 12 + 12) % 12 : -1; }
    /** The key a chord chart is shown in. -1 without a key: as the chart is written. */
    int chartRoot() const      { return hasKey() ? (movesChart() ? playRoot() : keyRoot) : -1; }
    /** How far the keyboards' notes are moved on the way in. */
    int keyboardShift() const  { return movesChart() ? 0 : transpose; }
    /** Sections of the backing track, by where each starts. */
    std::vector<MarkerDef> markers;

    int programFor (int inputIndex) const
    {
        return inputIndex >= 0 && inputIndex < (int) programs.size()
                 ? programs[(size_t) inputIndex] : -1;
    }

    juce::var toVar() const;
    static SongDef fromVar (const juce::var&);
};

//==============================================================================
/** An ordered list of songs: one gig, one rehearsal, one support slot.

    Sets hold song indices rather than copies, so the same song can appear in
    several sets and fixing its tempo once fixes it everywhere. */
struct SetDef
{
    juce::String name;
    std::vector<int> songs;          // indices into Setup::songs

    juce::var toVar() const;
    static SetDef fromVar (const juce::var&);
};

//==============================================================================
struct Setup
{
    /** The file format this StageRig writes. 2: built-in Big band, Humanize and
        Phrase effects, scenes, front-panel knobs. 3: shared instruments. 4: input
        and send effects. 5: the built-in Voice effect. 6: the built-in Controller effect.
        7: Falls and shakes. 8: the mixing desk (channel levels, groups, the click's level). A
        file with a higher number was made by a newer StageRig and may hold
        things this one drops. */
    static constexpr int formatVersion = 9;
    /** The oldest format that holds what this setup uses: 2 for the basics,
        3 with shared instruments, 4 with input effects or send effects. */
    int neededFormatVersion() const;
    int loadedFormatVersion = formatVersion;   // what the file said, when loaded

    std::vector<InputDef> inputs;
    /** Where the sound goes: at least one, "Main" on channels 1-2 by default. */
    std::vector<OutputDef> outputs = std::vector<OutputDef> (1);

    /** Shared instruments: plugins loaded once for the whole setup and
        played from any sound, each on a channel of its own -- one Kontakt
        with a piano on 1 and strings on 2 serves every sound that uses
        either, and switching between them loads nothing. Each is a
        ProgramDef with one slot (the plugin, its level, pan and effects),
        so the engine runs it as it runs any sound's instrument; `name` is
        what the sounds' rows call it. They play on the first output. */
    std::vector<ProgramDef> shared;
    /** The send effects (SendDef), at most maxSends. */
    static constexpr int maxSends = 8;
    /** How loud a send effect is in a monitor mix. One that comes back on that very
        output has its return's level there; one not set yet is as loud as in the house. */
    float monitorSendDb (int output, int send) const;
    /** The inputs a send effect hears as things are now: by the channel's own send, or by the sound it is on. */
    juce::StringArray feeding (int send) const;
    std::vector<SendDef> sends;
    /** The other outputs that play on any of this one's interface channels: they are heard together there. */
    std::vector<int> outputsSharing (int output) const;
    /** The mixing desk's groups: several inputs under one fader and one mute
        (the vocals, the drums, everything but the vocals). An input may be in
        several (InputDef::groups); a group whose fader is never moved is a
        mute group. At most maxMixGroups. */
    struct MixGroup { juce::String name { "Group" }; float levelDb = 0.0f; bool muted = false; };
    static constexpr int maxMixGroups = 8;
    std::vector<MixGroup> mixGroups;
    /** Where a soloed channel is listened to: an output (the engineer's
        headphones), which then plays the soloed channels alone, as they are
        ahead of their faders, while the house goes on as it was; or -1, in
        place: the other channels go quiet in the house. */
    int soloOutput = -1;
    /** The song whose own mix is on the faders now (SongDef::ownMix), or -1:
        the faders are the setup's. While it is a song, `baseMix` holds the
        setup's own, to come back to at a song without a mix. */
    int mixSong = -1;
    DeskMix baseMix;
    /** The click's and the count-in's level, -60 (off) to +12 dB. */
    float clickDb = 0.0f;
    /** A recording also keeps every input on its own, ahead of its fader: a multitrack of the night. */
    bool recordInputs = false;
    /** How many instrument rows, in all the sounds, play shared instrument `k`. */
    int sharedUses (int k) const;
    /** A sound to keep outside this setup (a file, the library): each
        shared instrument it plays becomes its own copy of the plugin, on
        the same channel. */
    ProgramDef standalone (const ProgramDef&) const;

    /** Every song this setup knows, in no particular order: the sets decide
        the order they are played in. */
    std::vector<SongDef> songs;
    std::vector<SetDef> sets;

    /** Which set is being played, and how far into it, so picking up where you
        left off survives a restart. -1 = no set chosen. */
    int currentSet = -1;
    int currentSongInSet = -1;

    /** The backing-track input's index, or -1 while there is none. */
    int trackInput() const;
    /** Turns MIDI files routed the old way (through a keyboard, by channel,
        or by the short-lived per-channel table) into a program on the
        backing-track input, making that input if need be. Called on load. */
    void migrateMidiFiles();

    /** Controller that steps to the next song, and to the previous one, or 0
        for none. Global like the tap tempo controller, and for the same reason:
        a footswitch has to work whatever is loaded. */
    int nextSongCC = 0;
    int prevSongCC = 0;
    /** Controller that starts and stops the song's backing track; 0 for none.
        Global, like the song footswitches. */
    int transportCC = 0;
    /** Controller that releases a vamp, or else queues the next section. */
    int sectionCC = 0;
    /** What a knob that reports where it is does when the value it turns is
        somewhere else (TakeoverMode: 0 pickup, 1 scale, 2 jump), for every
        keyboard that does not say otherwise (SurfaceControls::takeover). */
    int knobTakeover = 0;
    /** The looper's pedals: one that records, plays and stops a loop on the
        keyboard it is pressed on, and one that clears it. 0 for none. */
    int looperCC = 0;
    int looperClearCC = 0;
    /** Opens and closes the tuner, on the audio input it is pressed on (or the first). */
    int tunerCC = 0;

    /** Every used program's plugins loaded at start and kept (instant changes),
        unless the player chose to free up memory: then a program loads when
        chosen and is unloaded once it is changed away from. Saved as
        "unloadAfterChange"; a setup from before that is preloaded, as its
        old "preloadAllPrograms": false was only ever the default. */
    bool preloadAllPrograms = true;
    double releaseTailSeconds = 4.0;  // how long the outgoing program keeps sounding
    bool holdAcrossChange = true;     // a program change leaves held notes and the pedal to the player
    /** What a Program Change from a keyboard picks, for the whole setup.
        sound: that keyboard's own sound, 000-127, as a synth does.
        part:  the part of the song in play (1 the first) on every keyboard -- Gig
               Performer's setlist mode; with no song with parts up, the sound.
        song:  the song (1 the first) in the set list being played, or in the
               song list when no set list is; with no songs at all, the sound.
        A number past the last part or song does nothing, so a stray press cannot
        knock the show off where it is. */
    enum class PcPicks { sound, part, song };
    PcPicks programChangesPick = PcPicks::sound;

    /** Tempo handed to every plugin, for tempo-synced delays and arpeggiators.
        One tempo for the whole rig rather than one per program: a band plays a
        song at a tempo, not an instrument. */
    double tempoBpm = 120.0;

    /** Controller number that taps the tempo, or 0 for none. Global for the same
        reason the tempo is: a footswitch should work whatever is loaded. */
    int tapTempoCC = 0;

    /** MIDI devices that are sent MIDI clock at the rig's tempo -- a drum
        machine, a hardware synth's arpeggiator, a pedal -- with Start and
        Stop when the backing track starts and stops. Empty for none. */
    struct MidiPortRef { juce::String identifier, name; };
    std::vector<MidiPortRef> clockOut;

    /** The MIDI device whose clock sets the rig's tempo -- a drum machine, a
        sequencer, a looper that is the band's time -- or none (empty). With
        clockInStartStop its Start and Stop start and stop the backing track. */
    MidiPortRef clockIn;
    bool clockInStartStop = false;

    /** Web pages a tablet opens with one tap, over StageRig, with one tap back:
        the mixer's page where each player sets their own monitor mix, mid-song.
        With the setup, so every tablet the band uses has them. `ownTab`: opened
        in a tab of its own, for a page that will not be shown inside another. */
    struct Bookmark { juce::String name, url; bool ownTab = false; };
    static constexpr int maxBookmarks = 12;
    std::vector<Bookmark> bookmarks;
    /** The address as a tablet should open it: "http://" put in front of a bare
        address (10.10.1.1, mixer.local/mix), anything but an http or https page
        refused (empty) -- a tablet opens it, so never javascript: or a file. */
    static juce::String cleanBookmarkUrl (const juce::String&);

    juce::var toVar() const;
    static Setup fromVar (const juce::var&);

    juce::Result saveToFile (const juce::File&) const;
    /** The file's text, made once for writing to several files (the autosave
        writes two), and written the way saveToFile writes: beside the file,
        checked, then in its place, the one before kept as the backup. Safe on
        any thread: neither touches anything but the text and the file. */
    juce::String toText() const;
    static juce::Result writeText (const juce::File&, const juce::String& text);
    /** Where the save before the last is kept: <name>.bak, beside the file. */
    static juce::File backupOf (const juce::File&);
    /** Earlier versions of a setup: <name>.history/, beside the file, one
        dated copy each. The autosave writes the file every minute, so the
        .bak beside it is a minute old; a mistake noticed an hour later needs
        one of these. */
    static juce::File historyFolderOf (const juce::File&);
    /** Before `f` is written over: copies it into its history, unless a copy
        was put there less than `minutesApart` ago, and lets the oldest go:
        the newest `keep` stay, and no more than `maxBytes` of them (a setup
        with sampled sounds in it runs to tens of megabytes), the new copy
        always. Nothing happens for a file that is not there or will not read
        as a setup. True when a copy was made. Any thread. */
    static bool keepHistory (const juce::File& f, int keep = 30, int minutesApart = 30, juce::int64 maxBytes = 500000000);
    static juce::Result loadFromFile (const juce::File&, Setup& out);

    static Setup makeDefault();
};

} // namespace perf
