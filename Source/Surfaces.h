#pragma once

#include "ControlMaps.h"
#include "Engine.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace perf
{

/** What a keyboard shows for the program in play: the program, the
    instrument its knobs turn and the page they are on, the knobs' names and
    values, and a colour for every key. One view serves every keyboard: each
    shows what it can of it -- a screen the words, a light guide the keys. */
struct SurfaceView
{
    static constexpr int numKnobs = 8;
    juce::String inputName;
    int program = -1;
    juce::String programName;          // its name, or "Sound 007" when it has none
    juce::String instrument;           // the instrument the knobs turn ("Kontakt 8: Alicia's Keys"), empty for none
    juce::String pageName;
    int page = 0, pageCount = 0;
    std::array<juce::String, numKnobs> knobNames, knobValues;
    std::array<float, numKnobs> knobLevels;        // 0..1, or -1 for no parameter
    std::array<bool, numKnobs> knobSwitches {};     // a two-state parameter (a Leslie's slow/fast): shown as a switch, not a dial
    /** Where the keyboard's knob is, 0..1, while it waits to reach the value it
        turns (Pickup or Scale); -1 when it has it. knobValues then says which way. */
    std::array<float, numKnobs> knobHeld;
    /** The instrument's buttons (its layout's on/off controls), in order: their names and whether each is on. */
    juce::StringArray buttonNames;
    std::vector<bool> buttonOn;
    std::array<juce::uint32, 128> keyColours {};    // per note, 0xRRGGBB; 0 = dark

    /** The eight programs this one is among (bankFirst..bankFirst + 7), by
        name, empty for an empty program; whether there is a program with
        something in it before and after this one; and before and after
        these eight. */
    int bankFirst = 0;
    std::array<juce::String, numKnobs> bankNames;
    bool programBefore = false, programAfter = false, bankBefore = false, bankAfter = false;
    /** The program's plugins by name, and which of them the knobs turn (-1: none). */
    juce::StringArray pluginNames;
    int focusPlugin = -1;
    /** Every program with something in it, by number, named as programName is. */
    std::vector<std::pair<int, juce::String>> programs;
    int channel = 0;                                 // the input's: 0 for all
    /** The controller each knob is taught to send, or a spare one for a
        keyboard that is told which to send (SurfaceControls::autoKnobCC). */
    std::array<int, numKnobs> knobControllers {};

    SurfaceView()                                   { knobLevels.fill (-1.0f); knobHeld.fill (-1.0f); }

    bool sameText (const SurfaceView& o) const
    {
        return inputName == o.inputName && program == o.program && programName == o.programName && instrument == o.instrument
            && pageName == o.pageName && page == o.page && pageCount == o.pageCount && knobNames == o.knobNames && knobValues == o.knobValues
            && knobLevels == o.knobLevels && knobHeld == o.knobHeld && knobSwitches == o.knobSwitches && buttonNames == o.buttonNames && buttonOn == o.buttonOn && bankFirst == o.bankFirst && bankNames == o.bankNames && programBefore == o.programBefore
            && programAfter == o.programAfter && bankBefore == o.bankBefore && bankAfter == o.bankAfter && pluginNames == o.pluginNames && focusPlugin == o.focusPlugin
            && programs == o.programs && channel == o.channel && knobControllers == o.knobControllers;
    }
    bool operator== (const SurfaceView& o) const   { return sameText (o) && keyColours == o.keyColours; }
    bool operator!= (const SurfaceView& o) const   { return ! (*this == o); }
};

/** A keyboard StageRig talks to directly, beyond its notes: its knobs,
    buttons, screen and lights. Drivers are told what to show and hand over
    what was touched; the hub (below) decides what any of it means. All
    calls are on the message thread. */
class ControlSurface
{
public:
    virtual ~ControlSurface() = default;

    /** "Komplete Kontrol S88 MK1". */
    virtual juce::String getName() const = 0;
    /** Words a MIDI port's name has when it is this keyboard's keys: finds
        the input it belongs to. */
    virtual juce::String getKeysPortName() const = 0;
    virtual bool isConnected() const = 0;
    virtual bool hasScreen() const                 { return false; }
    /** Known to be there: false for one still waiting to hear whether a keyboard answers (MidiCiKeyboard). */
    virtual bool isFound() const                   { return true; }
    /** How StageRig talks to it, in words: "standard MIDI-CI", "Novation's published protocol". */
    virtual juce::String getLanguage() const = 0;
    /** What it has said and been told, in words, for a bug report. */
    virtual juce::String getReport() const         { return {}; }
    virtual bool hasLights() const                 { return false; }

    virtual void show (const SurfaceView&) = 0;
    /** Something wrong with it, in words, while it is plugged in ("stopped answering"); empty when all is well. */
    virtual juce::String getProblem() const        { return {}; }

    struct Touch
    {
        /* program: one of the eight around the one in play (SurfaceView::bankFirst + index);
           instrument: the program's plugins counted in order; action: a SurfaceControls::Action. */
        enum Type { knob, knobTouch, button, program, instrument, action } type = knob;
        int index = 0;            // the knob, program, instrument or action
        float amount = 0.0f;      // knob: how far it turned, as a fraction of a parameter's range
        bool down = false;        // knobTouch, button
        juce::String id;          // button: "kk:b12", "lk:104", "ni:16"
    };
    /** What was touched since the last call, in order. */
    virtual void takeTouches (std::vector<Touch>& out) = 0;
};

/** Ties keyboards to the program in play. Each input has an instrument the
    knobs turn -- the program's first plugin, or the next one after a press
    of Next instrument -- and a page of eight knobs on it, from the
    instrument's controller setup (ControlMaps.h) or, without one, the front
    panel's knobs and then the plugin's other parameters eight at a time.

    The knobs are a keyboard's own (a Launchkey's encoders, a Komplete
    Kontrol's) or MIDI controllers taught on the input (SurfaceControls).
    Buttons taught there step through programs, pages and instruments. A
    keyboard with a screen shows the program and the knobs; one with lights
    shows each instrument's keys in its colour, and a setup's keyswitches
    and ranges in theirs.

    It runs on a timer on the message thread: knob turns are gathered and
    sent to the plugin at most 30 times a second, and keyboards are looked
    for every two seconds, so one plugged in during the show comes up by
    itself. */
class SurfaceHub : private Engine::Listener,
                   private juce::Timer
{
public:
    SurfaceHub (Engine&, ControlMapLibrary&, juce::PropertiesFile& settings, bool lookForKeyboards = true);
    ~SurfaceHub() override;

    // What the knobs turn ---------------------------------------------------------
    struct Knob { int paramIndex = -1; juce::String name; bool isSwitch = false; };
    /** The layout in use by `input`'s instrument as one to change and keep: the player's
        own, or the automatic one under a new name. `change` works on it (page: the one
        showing) and says what is wrong, or nothing; then it is saved and takes effect. */
    juce::String changeLayout (int input, const std::function<juce::String (ControlMap&, int page)>& change);
    struct Page { juce::String name; std::array<Knob, SurfaceView::numKnobs> knobs; };
    struct Layout
    {
        std::optional<ControlMap> map;     // the user's layout in use, a copy; none for the maker's or the automatic pages
        std::vector<Knob> buttons;         // the layout's buttons, each found in the plugin (paramIndex -1 when it is not there)
        bool fromNks = false;              // the maker's pages, from its NKS presets
        std::vector<Page> pages;
    };
    /** The pages of one instrument, as they are now (the plugin must be running);
        `automatic`: as they would be with no layout of the user's. */
    Layout layoutFor (int input, int program, int slot, bool automatic = false) const;
    /** The instrument of the input's program the knobs turn (-1 for none), and their page. */
    int getFocusSlot (int input);
    int getFocusPage (int input);
    /** Gives the knobs to this instrument of the input's program (a plugin slot), on its first page:
        what a press of Next instrument does, from the Stage panel's buttons. The keyboard follows. */
    void setFocusSlot (int input, int slot);
    /** A plugin was given another sound (Sounds...): its knob pages may be other ones. */
    void soundChanged()                 { layouts.clear(); }
    /** The automatic pages for that instrument (the maker's, or StageRig's picks) as a
        layout that can be kept and changed; and a name for it no layout of the plugin has. */
    ControlMap automaticMapFor (int input, int program, int slot) const;
    juce::String newLayoutNameFor (int input, int program, int slot) const;
    /** One knob of the page the keyboard's knobs are on, for `input`: a button (on or
        off) or a knob (a range), wherever it is shown. An automatic layout becomes the
        player's own first, as with any change to it. Says what went wrong, or nothing. */
    juce::String setKnobIsSwitch (int input, int knob, bool isSwitch);
    /** The instrument's buttons, for `input` (the instrument the knobs are on). A press: */
    void setButton (int input, int button, bool on);
    /** ...and the list itself. Each makes an automatic layout the player's own first,
        and says what went wrong, or nothing.
        knobToButton: the knob on the page showing leaves its place and joins the buttons.
        addButton: that parameter of the plugin, on the end. moveButton: earlier (-1) or later (+1). */
    juce::String knobToButton (int input, int knob);
    juce::String addButton (int input, int paramIndex);
    juce::String removeButton (int input, int button);
    juce::String moveButton (int input, int button, int delta);
    juce::String renameButton (int input, int button, const juce::String& label);
    /** Whether that knob is a button because the plugin says so (nothing to choose). */
    bool knobIsSwitchByPlugin (int input, int knob);
    /** The instrument and page each input's knobs are on, as text to keep between runs, and back. The page
        waits for the plugin to load, since until then there are no pages to be on. */
    juce::String getFocusState() const;
    void restoreFocusState (const juce::String&);
    SurfaceView viewFor (int input);

    /** A colour for each instrument of a program, in order, for its keys. */
    static juce::uint32 instrumentColour (int slot);

    // What the controls do (the keyboards, and tests) ------------------------------
    /** Turns a knob of the page in play by a fraction of the parameter's range. */
    void turnKnob (int input, int knob, float delta);
    /** Puts a knob's parameter at a value, 0..1. */
    /** Knob `knob` of `input`'s page set to `value`. `turnedOnKeyboard`: by the
        keyboard's own knob, which takes the value over as the keyboard's
        TakeoverMode says; from the screen or the tablet it is set at once. */
    void setKnob (int input, int knob, float value, bool turnedOnKeyboard = false);
    /** One of SurfaceControls::Action. */
    void doAction (int input, int action);
    /** The knob last turned on the input, and when (Time::getMillisecondCounter()); knob -1 for none yet. */
    struct Turn { int knob = -1; juce::uint32 at = 0; };
    Turn getLastTurn (int input) const              { auto it = lastTurn.find (input); return it != lastTurn.end() ? it->second : Turn(); }

    // Teaching ---------------------------------------------------------------------
    /** Waits for a control on the input: what = 0..7 for a knob (a MIDI
        controller), or 100 + a SurfaceControls::Action for a button (a
        controller, or a button of a keyboard StageRig talks to). `done` gets
        what was taught, in words. */
    void learn (int input, int what, std::function<void (const juce::String&)> done);
    void cancelLearn();
    bool isLearning() const                         { return learning.input >= 0; }
    /** One control, one job: gives the input's knob or button (`what`, as learn takes it) this control --
        a controller, or for a button one of the keyboard's own, by its id -- and whatever else it did on
        this keyboard, it stops doing. False when a knob is given something that is not a controller. */
    bool give (int input, int what, const juce::String& id, int cc);
    /** While set, a keyboard StageRig talks to works nothing: a knob turned (0..7, else -1) or
        a button pressed (its id) on an input's keyboard is told here instead (the Learn window). */
    std::function<void (int input, int knob, const juce::String& button)> caught;
    /** Puts one of an instrument's settings on a physical knob, on the page the knobs are on, in every sound
        with the instrument: in its own layout, made from the automatic one when it has none. Empty when done. */
    juce::String putOnKnob (int input, int program, int slot, int knob, const ControlKnob&);
    /** "Controller 21", "Komplete Kontrol button 12", "Launchkey button 104". */
    static juce::String describeControl (const juce::String& id);

    // Keyboards -----------------------------------------------------------------------
    /* StageRig talks to a keyboard in the most standard way it answers to:
       MIDI-CI when it answers that, else its maker's protocol where StageRig
       knows it, else plain MIDI, which every keyboard is. Nothing is chosen
       but one thing, per keyboard: to be only a plain MIDI keyboard. */
    struct SurfaceInfo { juce::String name; int input = -1; bool screen = false, lights = false; };
    /** The keyboards StageRig talks to beyond MIDI. */
    std::vector<SurfaceInfo> getSurfaces() const;

    /** A keyboard an input plays from, or one StageRig talks to. */
    struct KeyboardInfo
    {
        juce::String name;              // "Komplete Kontrol S88 MK1", "KORG Keystage"
        juce::String port;              // its MIDI port's name: what setPlainMidi() takes
        int input = -1;                 // the input it plays, or -1
        std::vector<int> inputs;        // every input that plays from its port
        juce::String language;          // how StageRig talks to it: "standard MIDI-CI", "plain MIDI"
        bool screen = false, lights = false;
        bool knobsByThemselves = false; // its knobs work without teaching
        bool knobsSilent = false;       // its knobs never reach MIDI (a Komplete Kontrol MK1's speak only USB HID), so plain they cannot be taught
        bool plain = false;             // set to be a plain MIDI keyboard
        juce::String more;              // what else it could do, when plain ("its screens and lights, experimental")
    };
    std::vector<KeyboardInfo> getKeyboards() const;
    /** Makes the keyboard on this port only a plain MIDI keyboard, or lets StageRig talk to it again.
        A Komplete Kontrol MK1, which StageRig talks to in a way it worked out itself, starts plain. */
    void setPlainMidi (const juce::String& port, bool);
    /** Everything about the keyboards and MIDI ports, in words, to paste into a bug report. */
    juce::String getReport() const;
    /** Problems finding keyboards, in words (a device that could not be opened). */
    juce::StringArray getProblems() const;
    bool isKompleteKontrolEnabled() const;
    void setKompleteKontrolEnabled (bool);
    /** The input a keyboard works with: the one its keys play on, or the first keyboard input. */
    int inputFor (const ControlSurface&) const;

    /** The setups changed on disk: layouts are made again. */
    void libraryChanged()                           { layouts.clear(); }

    void addSurfaceForTesting (std::unique_ptr<ControlSurface>);
    /** What the timer does: gather the keyboards' touches, send the knobs' turns, update what they show. */
    void tick();

    /** A control was taught or a knob turned: the setup has changed. */
    std::function<void()> onEdited;
    /** A keyboard came or went. */
    std::function<void()> onSurfacesChanged;
    /** A keyboard that is plugged in went wrong, in words. */
    std::function<void (const juce::String&)> onSurfaceProblem;

private:
    void timerCallback() override                   { tick(); }
    void lookForKeyboards();
    bool isPlain (const ControlSurface&) const;
    bool isPlainKeys (const juce::String& keysPortName) const;
    juce::StringArray plainPorts() const;
    void handleTouch (ControlSurface&, const ControlSurface::Touch&);
    void taught (const juce::String& controlId, int cc);
    const Layout& currentLayout (int input);
    juce::uint32 dim (juce::uint32 colour, float amount) const;

    // Engine::Listener
    /** The setup changed somewhere -- an input, a tempo, a song. The layouts
        are worked out again; the instrument and page each keyboard is on are
        kept (getFocusSlot checks they still exist), so a tap of the tempo does
        not send the knobs back to the first instrument. */
    void setupChanged() override                                    { layouts.clear(); }
    void midiDevicesReconnected() override;
    void programChanged (int input, int) override                   { layouts.clear(); forgetHolds (input); }
    void programContentChanged (int, int) override                  { layouts.clear(); }
    void slotLiveChanged (int, int, int) override                   { layouts.clear(); }
    void surfaceKnob (int input, int knob, int value, bool relative, float exact) override;
    void surfaceButton (int input, int action) override             { doAction (input, action); }
    void surfaceLearned (int input, int cc, int value) override;

    struct Focus { int program = -1; int slot = -1; int page = 0; };
    struct Pending { float delta = 0.0f; float absolute = -1.0f; };
    struct LastSet { int paramIndex = -1; float value = 0.0f; juce::uint32 at = 0; };
    /** A keyboard knob's hold on the value it turns: what that is, and the takeover. */
    struct Hold { int program = -1, slot = -1, paramIndex = -1; perf::Takeover takeover; };
    void forgetHolds (int input)    { for (auto it = holds.begin(); it != holds.end();) it = it->first.first == input ? holds.erase (it) : std::next (it); }
    struct Learning { int input = -1; int what = -1; std::function<void (const juce::String&)> done; };

    Engine& engine;
    ControlMapLibrary& library;
    juce::PropertiesFile& settings;
    const bool searching;
    std::vector<std::unique_ptr<ControlSurface>> surfaces;
    std::map<ControlSurface*, SurfaceView> shown;
    std::map<int, Focus> focus;
    std::map<int, int> restoredPage;     // a page to go back to, once the plugin has loaded and it exists
    std::map<int, Layout> layouts;
    int nksGeneration = 0;                 // the library's, when the layouts were made
    std::map<std::pair<int, int>, Pending> pending;
    std::map<std::pair<int, int>, LastSet> lastSet;
    std::map<std::pair<int, int>, Hold> holds;
    Learning learning;
    std::map<int, Turn> lastTurn;
    juce::StringArray problems;
    std::map<ControlSurface*, juce::String> reportedProblems;
    juce::uint32 lastSearch = 0, lastLibraryLook = 0;
    bool editedSinceTick = false;
};

//==============================================================================
/** Novation Launchkey MK4 (25/37/49/61 and Mini), through its DAW port, from
    Novation's Programmer's Reference Guide: DAW mode on, the encoders
    relative, and the screen showing the program and each knob's name and
    value. Buttons and pads report as "lk:<controller>" and "lk:n<note>",
    to be taught. */
class LaunchkeyMk4 : public ControlSurface, private juce::MidiInputCallback
{
public:
    /** The keyboards of this kind that are plugged in, by their DAW ports. */
    struct Ports { juce::MidiDeviceInfo in, out; juce::String keysName; bool mini = false; };
    static std::vector<Ports> find();

    explicit LaunchkeyMk4 (const Ports&);
    ~LaunchkeyMk4() override;
    bool opened() const                             { return input != nullptr && output != nullptr; }
    const juce::String& getOutputIdentifier() const { return ports.out.identifier; }

    juce::String getName() const override           { return ports.mini ? "Launchkey Mini MK4" : "Launchkey MK4"; }
    juce::String getLanguage() const override       { return "Novation's published protocol"; }
    juce::String getKeysPortName() const override   { return ports.keysName; }
    bool isConnected() const override;
    bool hasScreen() const override                 { return true; }
    void show (const SurfaceView&) override;
    void takeTouches (std::vector<Touch>& out) override;

    /** The messages that bring the keyboard into DAW mode, and out of it. */
    static std::vector<juce::MidiMessage> openingMessages (bool mini);
    static std::vector<juce::MidiMessage> closingMessages();
    /** The SysEx that sets the screen to `now`, given it showed `before` (nullptr: nothing yet). */
    static std::vector<juce::MidiMessage> screenMessages (const SurfaceView& now, const SurfaceView* before, bool mini);
    /** What a message from the DAW port means, if anything. */
    static bool parse (const juce::MidiMessage&, Touch& out);

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const std::vector<juce::MidiMessage>&);

    Ports ports;
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    std::mutex touchMutex;
    std::vector<Touch> touches;
    SurfaceView last;
    bool shownOnce = false;
};

//==============================================================================
/** Native Instruments' keyboards that speak its DAW protocol -- Komplete
    Kontrol S MK2 and MK3, A- and M-series -- through their DAW port, as
    REAPER's ReaKontrol does. StageRig is the DAW, and a program is a track:
    the eight programs around the one in play are named across the screen,
    the track buttons step through them and pressing one plays it, and the
    knobs turn the instrument's knobs, named and valued in the plugin view.
    The MK3 has its DAW port itself; an MK2's, A's and M's is made by NI's
    Host Integration on Windows and macOS. Other buttons report as
    "ni:<command>", to be taught. */
class KompleteKontrolDaw : public ControlSurface, private juce::MidiInputCallback
{
public:
    struct Ports { juce::MidiDeviceInfo in, out; juce::String name, keysName; };
    static std::vector<Ports> find();
    /** "Komplete Kontrol S61 MK3" for a port's name, or empty when it is no DAW port of these. */
    static juce::String modelFor (const juce::String& portName, juce::String& keysName);

    explicit KompleteKontrolDaw (const Ports&);
    ~KompleteKontrolDaw() override;
    bool opened() const                             { return input != nullptr && output != nullptr; }
    const juce::String& getOutputIdentifier() const { return ports.out.identifier; }
    /** What the keyboard answered the hello with: 4 for an S MK3; 0 before it answers. */
    int getProtocolVersion() const                  { return version.load(); }
    bool areBanksForPrograms() const                { return banksForPrograms.load(); }

    juce::String getName() const override           { return ports.name; }
    juce::String getLanguage() const override       { return "Native Instruments' DAW protocol"; }
    juce::String getKeysPortName() const override   { return ports.keysName; }
    bool isConnected() const override;
    bool hasScreen() const override                 { return true; }
    void show (const SurfaceView&) override;
    void takeTouches (std::vector<Touch>& out) override;

    static juce::MidiMessage hello();
    static juce::MidiMessage goodbye();
    /** What the keyboard has told StageRig about itself: which version of the
        protocol it speaks (4 for an S MK3; 0 before it answers the hello), and
        what its bank arrows are for, from the view on its screen -- the
        programs eight at a time in the mixer view, as tracks are in a DAW,
        and the knob pages in the plugin view. */
    struct Heard { int version = 0; bool banksForPrograms = true; };

    /** What the keyboard is told once it has answered the hello, before the
        screen: that the tracks run across (the 4D encoder's left and right
        step through them), and, from version 4, to send the knobs' turns at
        high resolution. */
    static std::vector<juce::MidiMessage> connectedMessages (int protocolVersion);
    /** What tells the keyboard the screen is `now`, given it showed `before` (nullptr: nothing yet). */
    static std::vector<juce::MidiMessage> screenMessages (const SurfaceView& now, const SurfaceView* before, const Heard&);
    /** What a message from the DAW port means. The hello's answer and the view's change set `heard` and are no touch. */
    static bool parse (const juce::MidiMessage&, Touch& out, Heard& heard);

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const std::vector<juce::MidiMessage>&);

    Ports ports;
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    std::atomic<int> version { 0 };
    std::atomic<bool> banksForPrograms { true };
    std::atomic<bool> greeted { false };   // the hello was answered since the screen was last sent whole
    Heard shownFor;
    juce::uint32 helloAt = 0;              // when the hello was last sent, for saying it again unanswered
    int hellos = 0;
    std::mutex touchMutex;
    std::vector<Touch> touches;
    SurfaceView last;
    bool haveView = false, shownOnce = false;
};

//==============================================================================
/** Native Instruments Komplete Kontrol S-series MK1 (S25/49/61/88), over its
    USB HID interface (Linux): the light guide, the nine small screens, and
    the eight knobs and the buttons, which report as "kk:b<n>" to be taught.
    Its keys are ordinary MIDI and need none of this. Worked out from the
    device and from shaduzlabs' cabl library, not from a published
    protocol, so it is off until turned on. */
class KompleteKontrolMk1 : public ControlSurface
{
public:
    struct Model { int productId; const char* name; int keys; int lowestNote; };
    static const Model* modelFor (int productId);
    struct Device { juce::String path; const Model* model = nullptr; };
    static std::vector<Device> find();

    /** `error` gets the reason when it cannot be opened. */
    KompleteKontrolMk1 (const Device&, juce::String& error);
    ~KompleteKontrolMk1() override;
    bool opened() const                             { return fd >= 0; }
    const juce::String& getPath() const             { return device.path; }

    juce::String getName() const override           { return juce::String ("Komplete Kontrol ") + device.model->name + " MK1"; }
    juce::String getLanguage() const override       { return "its USB connection, as StageRig worked it out (experimental)"; }
    juce::String getKeysPortName() const override   { return juce::String ("KOMPLETE KONTROL ") + device.model->name; }
    bool isConnected() const override               { return fd >= 0 && ! gone.load(); }
    bool hasLights() const override                 { return true; }
    bool hasScreen() const override                 { return true; }
    void show (const SurfaceView&) override;
    void takeTouches (std::vector<Touch>& out) override;
    juce::String getProblem() const override;

    /** The light guide's report for these key colours. */
    static std::vector<juce::uint8> lightReport (const std::array<juce::uint32, 128>& keyColours, const Model&);

    /** The nine small screens, one report a line across all nine: line 0
        a row of nine bars, lines 1 and 2 eight letters each. The first
        screen names the program, and the eight over the knobs each knob,
        its value and, in bars, how far up it is. */
    static constexpr int numScreens = 9, screenLetters = 8, numScreenLines = 3;
    static std::array<std::vector<juce::uint8>, numScreenLines> screenReports (const SurfaceView&);
    /** Words made to fit `letters` letters: inner vowels go first, then spaces. */
    static juce::String fitWords (const juce::String&, int letters);
    /** What changed between two of the keyboard's control reports (report id 1, without the id). */
    static void compareReports (const juce::uint8* before, const juce::uint8* now, int size, std::vector<Touch>& out);

private:
    void read();
    void write();

    Device device;
    int fd = -1;
    std::atomic<bool> gone { false }, stopping { false };
    /** A write failed: the keyboard is plugged in but its control part no
        longer answers. Nothing more is sent until it is plugged in again. */
    std::atomic<bool> stalled { false };
    std::thread reader, writer;
    std::mutex touchMutex;
    std::vector<Touch> touches;

    /* Writing waits for the keyboard (the kernel gives up after five
       seconds), so it is done on a thread of its own, never the message
       thread: only the newest light report and screen lines are kept, and
       one the keyboard has not taken yet is replaced. */
    std::mutex writeMutex;
    std::condition_variable writeWake;
    std::vector<juce::uint8> nextLights;
    bool lightsWaiting = false;
    std::array<std::vector<juce::uint8>, numScreenLines> nextLines, shownLines;
    std::array<bool, numScreenLines> lineWaiting {};
    std::array<juce::uint32, 128> lit {};
    bool litOnce = false;
};

} // namespace perf
