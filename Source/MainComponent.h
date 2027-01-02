#pragma once

#include "Engine.h"
#include "KeyboardPanel.h"
#include "StagePanel.h"
#include "SongsPanel.h"
#include "RemoteServer.h"
#include "OscControl.h"
#include "Hotspot.h"
#include "HelpWindow.h"
#include "Library.h"
#include "PluginWatch.h"
#include "Surfaces.h"
#include "SoundsPacks.h"
#include "SoundIndex.h"
#include "PluginRatings.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <map>
#include <mutex>
#include "I18n.h"

namespace perf
{

/** Writes setup files, from the message thread or the autosave's own thread,
    one at a time, and never an older snapshot over a newer one: each write
    carries the number of its snapshot, and a file keeps the newest written. A
    slow autosave finishing after a Save leaves the Save's file as it is. */
struct SetupWriter
{
    std::uint64_t ticket() { return ++next; }
    /** `history`: the file as it was goes into its history first (Setup::keepHistory), every half hour at most. */
    juce::Result write (const juce::File& f, const juce::String& text, std::uint64_t snapshot, bool history)
    {
        const std::lock_guard<std::mutex> l (mutex);
        auto& newest = written[f.getFullPathName()];
        if (newest > snapshot) return juce::Result::ok();        // a newer one is there already
        if (history) Setup::keepHistory (f);
        const auto r = Setup::writeText (f, text);
        if (r.wasOk()) newest = snapshot;
        return r;
    }
private:
    std::mutex mutex;
    std::map<juce::String, std::uint64_t> written;
    std::atomic<std::uint64_t> next { 0 };
};

class InputsPanel;
class ProgramsPanel;
class SlotsPanel;
class MappingsPanel;
class ControlsPanel;

class MainComponent : public juce::Component,
                      private Engine::Listener,
                      private juce::Timer
{
public:
    /** @param initialSetup  a setup file to open instead of the last one (may be empty). */
    /** What one window leaves to the next when it is made again in another language: the open file and whether it is
        saved, the tablets' server, the keyboards' knobs. The setup itself is the engine's, and stays there. */
    struct HandOver;
    MainComponent (Engine&, juce::PropertiesFile& settings, const juce::File& initialSetup = {}, std::shared_ptr<HandOver> from = {});
    ~MainComponent() override;
    /** Takes those out of this one, which is then only good for deleting. */
    std::shared_ptr<HandOver> handOver();
    /** Something is under way that a new window would not hear the end of (StageRig's own update installing). */
    bool mustNotRebuild() const             { return updateInstalling; }
    /** Another language was chosen in Options, and is in the settings. */
    std::function<void()> onLanguageChosen;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Saves the current setup to its file (or the autosave file). Called on quit. */
    void saveOnQuit();

    int getSelectedInput() const            { return selectedInput; }
    int getEditedProgram() const;

    void openPluginEditor (int inputIndex, int program, int slot, int effect = -1);
    /** An input's own effects, and the pedals and knobs that work them. */
    void showInputEffects (int input);
    /** The effects of one of an input's sounds, or of one instrument in it (`slot`; -1: on the whole sound). */
    void showSoundEffects (int input, int program, int slot);
    /** An output's master effects alone, from its strip on the mixer. */
    void showOutputEffects (int output);
    void showSendEffects (int send);
    /** The send effects window; `select` picks one, or 0 with none makes the first. -1: as it is. */
    void showSends (int select);
    /** Asks which effect a send is for, and only then makes the send, named for it
        (`into` -1), or puts it on that empty one. `made` gets the send's number. */
    void pickSendEffect (juce::Component& under, int into, std::function<void (int send)> made);
    /** The same without asking: the send's number, or -1 with the reason in the status line. */
    int putOnSend (int into, const juce::String& wasNamed, const juce::PluginDescription&);
    int putOnSend (int into, const juce::String& wasNamed, const juce::String& title, const std::function<bool (int address)>& add);
    void showMixer();
    void showOutputs (int select = 0);
    /** A new input, as the + under the inputs list makes: a keyboard's, or an audio one. */
    void addInput (bool audio);
    void showMidiMonitor();
    /** The tuner, listening to an audio input. */
    void showTuner (int input);
    /** The mappings panel whose Learn was pressed last: a learned controller goes there. */
    void setLearner (MappingsPanel* p);

    void showStatus (const juce::String&);
    /** Does option `id` of the Options window (OptionsWindow.cpp lists them). */
    void runOption (int id);
    /** Offers, once an interface, to move the computer's volume for it into StageRig's outputs. */
    void checkSystemVolume();
    juce::String systemVolumeChecked;
    Engine& getEngine() { return engine; }
    /** A file chooser for one General MIDI player's own soundfont. */
    void chooseSlotSoundfont (int inputIndex, int program, int slot);
    /** A sample library's folder chosen (unpacked from somewhere, says `how`): added, and said in a box. */
    void sampleLibraryChosen (const juce::File& dir, const juce::String& how);
    /** A file chooser for an SFZ file or a Decent Sampler preset: the sampled instrument in it is added to the program. */
    void chooseSamplerFile (int inputIndex, int program);
    /** Ready sounds (SoundFiles.h): one opened into a program, replacing it
        (asked first unless it is empty); a file chosen; the program saved as one. */
    void openSound (int inputIndex, int program, const juce::File&);
    void chooseSoundFile (int inputIndex, int program);
    void saveProgramAsSound (int inputIndex, int program);
    /** Ready effects: keeps a chain's effects, as they are set and with the
        knobs on them, under a name (My effects); and adds a kept set to a chain.
        (address, program, slot) as the engine's effect calls take them. */
    void keepEffects (int address, int program, int slot);
    /** The window where a chain's own knobs and switches are made (PanelKnob), open at one of them. */
    void editPanel (int address, int program, int slot, int knob = 0);
    /** The Learn window (LearnWindow.h) for anything a control can work; `then` when something was changed. */
    void learn (Engine::ControlJob, std::function<void()> then = {}, MappingDef fresh = {});
    /** ... for one of those knobs, an instrument's level in a sound, and an output's volume. */
    void learnPanelKnob (int address, int program, int slot, int knob, std::function<void()> then = {});
    void learnSlotLevel (int input, int program, int slot);
    void learnOutputVolume (int output);
    /** Listens to an instrument as it is played and sets what brings it to the loudness of the others. Called again: stops. */
    void matchLevel (int input, int program, int slot);
    void followLevelMatch (const juce::String& name, int ticks);
    void addReadyEffects (int address, int program, int slot, const juce::File&);
    /** The community library's sets of effects, for that chain (LibraryWindow, Context::effects). */
    void showEffectsLibrary (int address, int program, int slot, bool shareNow = false);
    void showSongLibrary (bool shareNow);
    void openEffectsFile (int address, int program, int slot);
    /** Whether a controller already turns another output's or send's panel knob, or an output's volume. */
    bool rigControllerInUse (int cc, int exceptAddress) const;
    /** The community library, for that program (LibraryWindow). */
    void showLibrary (int inputIndex, int program);
    std::unique_ptr<Library> library;
    /** Plugins installed, bridged in by vstenv, or never scanned show up by themselves (PluginWatch). */
    std::unique_ptr<PluginWatch> pluginWatch;
    /** Marks the setup as changed so the periodic autosave picks it up. */
    void markDirty()                        { dirty = true; }
    /** A plugin has been put on a send: set it all wet when it has loaded,
        and have this sound (input -1 for none) send to it. */
    void setAllWetOnceLoaded (int send, int effect, int input, int program);
    /** After switching an instrument or effect, or setting a level: dirty, and in a song with
        parts, a word that the change is for the part being set up, not the sound itself. */
    void markSlotEdited (int inputIndex, int program);
    /** ARA-only plugins need an ARA host; they may show an empty editor and can hang. */
    static bool looksLikeAraPlugin (const juce::PluginDescription&);
    void selectInput (int);
    /** Loads a setup; a file that cannot be read falls back on the save before it (<name>.bak). False if neither loads. */
    bool loadSetupFile (const juce::File&);
    /** An instrument row was clicked: the on-screen keyboard plays that instrument. */
    void playInstrumentFromKeyboard (int slot);
    /** The controller setup of an instrument of the program being edited: its knobs, screen and lights. */
    void showKnobsFor (int slot);
    void showKnobsFor (int input, int program, int slot);
    /** Sounds...: an instrument's sounds, from wherever they can be found, to try and keep (SoundBrowser). */
    juce::PropertiesFile& getSettings() { return settings; }
    bool isOscOn() const { return osc != nullptr && osc->isRunning(); }
    juce::File settingsFolder() { return settings.getFile().getParentDirectory(); }
    void showSoundsFor (int slot);
    /** Find a sound (SoundFinder): every ready sound, sampled instrument and plugin sound in files, searched together. */
    void showSoundFinder();
    bool setupIsEmpty() const;        // no songs and nothing in any sound
    /** Find a plugin (PluginFinder): the effects, for that chain, or the instruments, for the sound being edited; typed to narrow, starred to keep at hand. */
    void showPluginFinder (bool instruments, int address, int program, int slot, std::function<void (const juce::PluginDescription&)> take = {});
    /** A sound from Find a sound into that program: a ready sound as Ready sound opens it, anything else as a new instrument playing it. */
    void addFoundSound (int input, int program, const struct FoundSound&);
    /** A General MIDI player with one of its sounds (an instrument or a kit) added to this sound. */
    void addGmSound (int input, int program, const struct GmSound&);
    /** Every sound StageRig can find for the plugin there: yours, its own programs, VST3 presets, the maker's. */
    /** Options > Sample libraries > Add a folder: a folder of SFZ instruments, read where it is. */
    void chooseSampleLibrary();
    /** The same, from the .zip file it was downloaded as: unpacked beside it, then added. */
    void chooseSampleZip();
    std::vector<struct SoundChoice> soundChoicesFor (int input, int program, int slot);
    /** Gives the plugin there that sound, and keeps it with the program. Says what went wrong, or nothing. */
    juce::String giveSound (int input, int program, int slot, const struct SoundChoice&, const juce::MemoryBlock& before, const juce::String& beforeName);
    /** Gives that sound to an instrument just added once its plugin is running (it loads in the background). */
    void giveWhenRunning (int input, int program, int slot, const juce::PluginDescription&, const struct SoundChoice&, int tries = 0);
    void showPedals();
    /** The Knobs window for the instrument the input's knobs are on, in the edited program. */
    void showKnobsForFocus();
    /** "Surge XT, page Front panel (automatic)": what the keyboard's eight knobs turn in the edited program, or empty. */
    juce::String keyboardKnobsSummary() const;

private:
    // Engine::Listener
    void setupChanged() override;
    void outputsChanged() override;
    void inputEffectsChanged (int input) override;
    void sendsChanged() override;
    struct AllWetWaiting { int send, effect, input, program; juce::uint32 since; juce::uint32 aliveSince = 0; };
    std::vector<AllWetWaiting> allWetWaiting;
    void setWaitingAllWet();
    void tunerPedal (int input) override;
    juce::Component::SafePointer<juce::DialogWindow> tunerWindow;
    juce::Component::SafePointer<juce::DialogWindow> mixerWindow;
    juce::Component::SafePointer<juce::DialogWindow> midiMonitorWindow;
    int shownClockTag = 0;                // 0 no clock followed, 1 arriving, 2 followed but silent: the readout's width goes by it
    bool shownClockArriving = false;      // what the tempo readout last said of the followed clock
    void programChanged (int inputIndex, int program) override;
    void programContentChanged (int inputIndex, int program) override;
    void slotLiveChanged (int inputIndex, int program, int slot) override;
    void pluginStateCaptured (int, int) override { markDirty(); }
    void learnReceived (int inputIndex, MappingDef::Source, int number) override;
    void learnedKeyboardKnob (int inputIndex, int knob) override;
    void tapTempoLearned (int cc) override;
    void parameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex) override;
    void statusMessage (const juce::String&) override;

    void timerCallback() override;
    void toggleRecording();
    static juce::String formatElapsed (double seconds);

    void refreshAll();
    void refreshProgramView();

    // file handling
    void newSetup();
    void openSetup();
    /** A setup with something in it that has never been saved under a name: its only copy is the autosave, which the next setup's would replace. */
    bool unnamedWork() const;
    void saveSetup (bool forceAskForFile);
    bool writeSetupFile (const juce::File&, int captureBudgetMs = -1);
    bool saveSetupTo (const juce::File&);                      // Save As: the file, its charts beside it, and it becomes the open one
    juce::File setupsFolder() const;                           // where the open setup is, and so where the tablet saves and opens
    static juce::String setupNameOf (const juce::File&);
    void setCurrentFile (const juce::File&);
    juce::File getAutosaveFile() const;

    void showAudioSettings();
    void showShowCheck();
    void printProgramMap();
    void chooseGmSoundfont();
    std::unique_ptr<juce::FileChooser> gmChooser;
    void showTempoMenu();
    void updateTempoLabel();
    void showTablets();
    void refreshTablets();
    void setTabletControl (bool on);
    bool tabletControlOn() const;
    juce::Component::SafePointer<juce::Component> tabletsPanel;
    friend struct TabletsPanel;

    /** Starts the tablet-control server, without showing the dialog. Returns true
        when it is listening. Used at startup to restore the previous session's
        choice, where a dialog would be an unwanted interruption. */
    bool startRemote();
    void wireRemote();
    void chooseHotspotAdapter (std::function<void (bool)> done);
    void startHotspot();
    void showPluginManager();
    /* Ratings of plugins, 1 to 5, shared through the library (PluginRatings): shown in the
       Add menus and Find a plugin, given from the Plugins window and Find a plugin. */
    std::unique_ptr<PluginRatings> pluginRatings;
    void showRateMenu (const juce::PluginDescription&, juce::Component* target, std::function<void()> rated = {});

    // Updates: a quiet button in the status bar when a newer StageRig is out (UpdateCheck).
    void checkForUpdates();
    void showUpdateButton();
    juce::TextButton updateBtn;
    /* StageRig Sounds: the release looked at once a run and daily after, while
       any pack is here (on unless turned off under Options; it reads one public
       file and sends nothing). New or updated packs put a button in the status
       bar, said once per release (settings "soundsNewsSeen"). */
    void checkForSounds();
    /** Plugins never read (installed, updated, or from before) are read for their own sounds, in the background. */
    void readNewPluginSounds();
    SoundIndex::SoundReader& getSoundReader();
    std::unique_ptr<SoundIndex::SoundReader> soundReader;
    juce::int64 pluginsReadFor = 0;           // the plugin list the reader last looked through
    juce::uint32 pluginsCheckAt = 0;
    void showSoundsButton();
    /** The demo (in the free-plugins pack): a fresh copy beside the settings opened,
        its keyboard input given the keyboard plugged in. What was open is kept. */
    void openDemo (bool welcome = false);
    /** The first download just finished: the demo opens once the new plugins are looked at (or after a while regardless). */
    double demoAfterScanSince = 0.0;
    juce::TextButton soundsBtn;
    /** Where the show is, in one line under the toolbar: set list > song > part >
        what each keyboard plays. How songs, parts and sounds nest, said by showing it. */
    juce::Label whereLabel;
    juce::String whereText() const;
    SoundsPacks::News soundsNews;
    bool soundsChecking = false;
    double lastSoundsCheck = -1.0e12;
    const double startedAt = juce::Time::getMillisecondCounterHiRes();
    bool updateChecking = false;
    bool updateInstalling = false, updateInstalled = false;     // the package manager is at it; the new version is on disk, waiting for a restart
    void updatePressed();
    double lastUpdateAttempt = -1.0e12;

    Engine& engine;
    juce::PropertiesFile& settings;
    juce::File currentFile;
    int selectedInput = 0;

    // toolbar
    juce::TextButton newBtn { tr ("New") }, openBtn { tr ("Open...") }, saveBtn { tr ("Save") }, saveAsBtn { tr ("Save As...") },
                     audioBtn { tr ("Audio...") }, pluginsBtn { tr ("Plugins...") },
                     panicBtn { tr ("PANIC") };
    juce::TextButton optionsBtn { tr ("Options") };
    juce::TextButton keyboardBtn { tr ("Keys") };
    juce::TextButton mixerBtn { tr ("Mixer") };
    std::unique_ptr<juce::Component> mixerPane;           // the mixer along the bottom (showMixerPane)
    void showMixerPane (bool show);
    juce::TextButton stageBtn { tr ("Stage") };
    juce::TextButton performBtn { tr ("Perform") };
    juce::String lastLivePosition;                        // what the settings last heard of where the show is
    bool newerFile = false, overwriteWarned = false;     // the open file was saved by a newer StageRig
    /** A setup was there at start and could not be read: the autosave on disk
        is put aside before anything is written over it. */
    bool autosaveToKeep = false;
    void keepAutosaveAside();
    juce::String livePositionOwner() const;
    juce::TextButton songsBtn { tr ("Songs") };
    juce::TextButton remoteBtn { tr ("Tablet") };
    juce::TextButton helpBtn { tr ("Help") };
    std::unique_ptr<KeyboardPanel> keyboardPanel;
    std::unique_ptr<StagePanel> stagePanel;
    std::unique_ptr<SongsPanel> songsPanel;

    /** A thin bar between two panes; dragging it resizes the pane on its left.
        The widths it sets are kept in the settings, so the window comes back
        the way it was left. */
    class PaneDivider : public juce::Component
    {
    public:
        std::function<void()> onBegin;
        std::function<void (int deltaX)> onDrag;
        std::function<void()> onRelease;
        PaneDivider() { setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); setRepaintsOnMouseActivity (true); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override { lastX = e.getScreenX(); if (onBegin != nullptr) onBegin(); }
        void mouseDrag (const juce::MouseEvent& e) override { const int x = e.getScreenX(); if (onDrag != nullptr && x != lastX) onDrag (x - lastX); lastX = x; }
        void mouseUp (const juce::MouseEvent&) override { if (onRelease != nullptr) onRelease(); }
    private:
        int lastX = 0;
    };
    PaneDivider songsDivider, inputsDivider, programsDivider;
    int songsWidth = 230, inputsWidth = 260, programsWidth = 260;
    void savePaneWidths();
    std::unique_ptr<RemoteServer> remote;
    /** OSC control (Options, Audio and sync): on when "oscOn" is set. */
    std::unique_ptr<OscControl> osc;
    juce::String startOsc();
    void showOscSettings();
public:
    /** An input's Controls... window: names for its controllers, and a new keyboard taught. */
    void showKeyboardControls (int inputIndex);
private:
    friend class OscSettingsPanel;
    friend class KeyboardControlsPanel;
    // Keyboards' knobs, screens and lights, and the setups that say what they do.
    std::unique_ptr<ControlMapLibrary> controlMaps;
    std::unique_ptr<SurfaceHub> surfaceHub;
    std::vector<juce::Component::SafePointer<juce::Component>> controllerWindows;   // closed before the hub goes
    bool raiseWindow (const juce::String& title);                                   // brings an open one of these to the front
    void showControllers();
    juce::Label tailLabel { {}, tr ("Tail") };
    juce::Label outLabel { {}, tr ("Out") };
    std::unique_ptr<juce::Component> outMeter;       // the first output's level, in every view (LevelMeter)
    juce::Slider tailSlider;

    // Tempo: a readout you can tap, because a tap tempo you cannot see is one
    // you cannot trust.
    /** Shows or hides the songs and set list panel; under Options, and a
        drag of its divider all the way left hides it too. */
    void setSongsPanelShown (bool show, bool byDrag = false);
    juce::TextButton tapButton { tr ("Tap") };
    juce::Label tempoLabel;
    juce::Label statusLabel, cpuLabel, fileLabel;

    std::unique_ptr<InputsPanel> inputsPanel;
    std::unique_ptr<ProgramsPanel> programsPanel;
    std::unique_ptr<SlotsPanel> slotsPanel;
    std::unique_ptr<ControlsPanel> controlsPanel;     // the one table of what every control does
    MappingsPanel* mappingsPanel = nullptr;           // its This program tab, owned by it
    juce::Component::SafePointer<juce::Component> learner;   // the MappingsPanel learning, when it is not that one

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::String statusText;
    double statusTime = 0;
    bool dirty = false;
    /* The autosave reads a plugin's state only when nothing has been playing
       for this long. `statesWaiting`: one was passed over, and the autosave
       runs again as soon as it is quiet. Until then the setup is not wholly
       saved, whatever `dirty` says. */
    static constexpr int autosaveQuietMs = 2000;
    bool statesWaiting = false;
    bool unsavedChanges() const { return dirty || statesWaiting; }
    bool openAnyway = false;        // Open, after the question about a setup never saved under a name
    juce::String lastViewState;      // the input chosen and the knobs' place, as last kept
    double lastAutosaveTime = 0;
    static constexpr double autosaveIntervalMs = 60000.0;

    /* The autosave's writing, off the message thread: a setup with a big
       plugin state (a sampler's, tens of MB) took over a second to turn into
       text and write, twice, and the window stood still meanwhile. Last, so it
       goes first and nothing it runs outlives what it uses. */
    std::shared_ptr<SetupWriter> setupWriter = std::make_shared<SetupWriter>();
    std::unique_ptr<juce::ThreadPool> autosaver;
    void finishAutosaves();       // waits for one being written (quitting, closing)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace perf
