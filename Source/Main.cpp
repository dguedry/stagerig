#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginHost.h"
#include "Engine.h"
#include "TempoDetect.h"
#include "MainComponent.h"
#include "SongsPanel.h"
#include "ChartViewer.h"
#include "MidiEditor.h"
#include "HelpWindow.h"
#include "SoundsDownload.h"
#include "LibraryWindow.h"
#include "OptionsWindow.h"
#include "LowLatency.h"
#include "Theme.h"
#include "BarLook.h"
#include "I18n.h"
#include "Liveness.h"
#include "BinaryData.h"
#include <cstdio>
#include <csignal>
#include <atomic>
#if JUCE_LINUX || JUCE_BSD
 #include <sys/wait.h>
 #include <sys/prctl.h>
 #include <unistd.h>
 #include <ctime>
 #include <cerrno>
 #include <cstring>
 #include <algorithm>
 #include <string>
 #include <vector>
 #include <sys/mman.h>
 #include <new>
 #include <fcntl.h>
 #include <thread>
 #include <sys/stat.h>
#endif

namespace
{
    /* A termination signal becomes an ordinary quit. Without this, SIGTERM
       ends the process without running shutdown(), so the save that happens
       on quit never does -- and anything a plugin was told since the last
       autosave is gone. Only a flag is set here, because a signal handler may
       do almost nothing; the message thread notices it and quits properly. */
    std::atomic<bool> quitSignalled { false };
    void onQuitSignal (int) { quitSignalled.store (true); }
}

class StageRigApplication : public juce::JUCEApplication,
                             private juce::Timer
{
public:
    const juce::String getApplicationName() override       { return "StageRig"; }
    const juce::String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    /* One copy at a time: two would fight over the MIDI devices and the
       setup. A copy with its own settings folder (STAGERIG_SETTINGS_DIR) is
       a separate rig -- a demo, a review copy -- and may run beside it. */
    bool moreThanOneInstanceAllowed() override             { return std::getenv ("STAGERIG_SETTINGS_DIR") != nullptr; }

    void initialise (const juce::String& commandLine) override
    {
        /* A tablet that drops its connection while a reply is still being
           written would otherwise end the whole program: JUCE's socket write
           is a plain send(), and SIGPIPE's default is to terminate, silently,
           with no core. Treat it as the write error it is. */
        std::signal (SIGPIPE, SIG_IGN);

        juce::LookAndFeel::setDefaultLookAndFeel (&barLook);     // before any window: every bar's double-click resets it (BarLook.h)

        // StageRig's own colours for everything JUCE draws by itself (Theme.h).
        if (auto* look = dynamic_cast<juce::LookAndFeel_V4*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
            look->setColourScheme (perf::theme::colourScheme());

        // `StageRig --tempo song.mp3 ...` prints what the tempo detector hears in each file, then quits.
        if (commandLine.contains ("--tempo"))
        {
            juce::ArgumentList tempoArgs ("StageRig", commandLine);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (int i = 0; i < tempoArgs.size(); ++i)
            {
                if (tempoArgs[i].isLongOption()) continue;
                const auto f = tempoArgs[i].resolveAsFile();
                std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
                if (reader == nullptr) { std::printf ("%s: could not be read\n", f.getFileName().toRawUTF8()); continue; }
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                const auto est = perf::detectTempo (*reader, 4);
                if (est.ok)
                    std::printf ("%s: %.2f bpm, first beat at %.3f s, confidence %.2f  (%.0f ms)\n",
                                 f.getFileName().toRawUTF8(), est.bpm, est.firstBeat, est.confidence, juce::Time::getMillisecondCounterHiRes() - t0);
                else
                    std::printf ("%s: %s\n", f.getFileName().toRawUTF8(), est.problem.toRawUTF8());
            }
            quit();
            return;
        }

        juce::PropertiesFile::Options opts;
        opts.applicationName = "StageRig";
        opts.filenameSuffix = "settings";
       #if JUCE_LINUX || JUCE_BSD
        opts.folderName = ".config/StageRig";      // JUCE would otherwise use ~/StageRig
        migrateOldSettingsFolder (opts);
        migrateFromPerformer (opts);
       #else
        opts.folderName = "StageRig";
       #endif
        opts.osxLibrarySubFolder = "Application Support";
        if (const char* dir = std::getenv ("STAGERIG_SETTINGS_DIR"); dir != nullptr && *dir != 0)
            opts.folderName = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (dir)).getFullPathName();
        opts.storageFormat = juce::PropertiesFile::storeAsXML;
        /* A settings file that is there and cannot be read (cut short by a
           power cut, a full disk) would be started over empty and written
           back so at the first change -- the audio interface, the last setup,
           the plugin list gone, and no copy. Put aside first, so it can be
           looked at or put back. */
        if (const auto f = opts.getDefaultFile(); f.existsAsFile() && f.getSize() > 0 && juce::parseXML (f) == nullptr)
        {
            const auto aside = f.getSiblingFile (f.getFileName() + ".unreadable-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"));
            f.copyFileTo (aside);
            std::fprintf (stderr, "[settings] %s could not be read; kept as %s, and StageRig starts with fresh settings\n",
                          f.getFullPathName().toRawUTF8(), aside.getFileName().toRawUTF8());
        }
        settings = std::make_unique<juce::PropertiesFile> (opts);

        useChosenLanguage();        // before any window is made: a window's words are read as it is made

        // The look the player chose (Options), before any window is made.
        perf::theme::applyLook (perf::theme::findLook (settings->getFile().getParentDirectory(), settings->getValue ("look")));
        if (auto* look = dynamic_cast<juce::LookAndFeel_V4*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
            look->setColourScheme (perf::theme::colourScheme());

        // Optional: `StageRig path/to/setup.stagerig.json` opens that setup instead of the last one.
        juce::File initialSetup;
        juce::ArgumentList args ("StageRig", commandLine);
        for (int i = 0; i < args.size(); ++i)
        {
            auto f = args[i].resolveAsFile();
            if (f.existsAsFile()) { initialSetup = f; break; }
        }

        // Low latency: PipeWire through its JACK API, at the quantum the user chose.
        const bool pwJack = perf::LowLatency::preloadPipeWireJack();
        const int quantum = settings->getIntValue ("pipewireQuantum", 128);
        perf::LowLatency::setRequestedQuantum (quantum, 48000);
        const bool takeover = settings->getBoolValue ("pipewireTakeover", true);
        if (takeover)
        {
            /* The clock as it was before StageRig pinned it, kept in the
               settings until a clean quit puts it back. A copy started after
               a crash finds it still there and keeps it: reading the clock
               now would read StageRig's own setting, and the quit would then
               "restore" the pin for good. */
            if (settings->getBoolValue ("clockSaved", false))
                previousClock = { settings->getValue ("clockForceQuantum"), settings->getValue ("clockForceRate"),
                                  settings->getValue ("clockQuantum"), settings->getValue ("clockRate") };
            else
            {
                previousClock = perf::LowLatency::readClock();
                settings->setValue ("clockForceQuantum", previousClock.forceQuantum);
                settings->setValue ("clockForceRate", previousClock.forceRate);
                settings->setValue ("clockQuantum", previousClock.quantum);
                settings->setValue ("clockRate", previousClock.rate);
                settings->setValue ("clockSaved", true);
                settings->saveIfNeeded();
            }
            clockTakenOver = perf::LowLatency::forceClock (quantum, 48000);
        }
        if (settings->getBoolValue ("performanceMode", true))
            std::fprintf (stderr, "[audio] performance power mode %s\n",
                          perf::LowLatency::holdPerformanceMode (true) ? "held while StageRig runs" : "not available");
        else
            std::fprintf (stderr, "[audio] performance power mode is OFF (Audio... > Keep the processor at full speed): the processor may slow down and answer late\n");
        std::fprintf (stderr, "[audio] processor %s\n", perf::LowLatency::processorHeldAwake() ? "kept out of deep sleep while StageRig runs"
                                                                                                : "may go into deep sleep between buffers");
        std::fprintf (stderr, "[audio] pipewire-jack %s, requested quantum %d @ 48 kHz, clock takeover %s%s\n",
                      pwJack ? "loaded" : "not found", quantum, takeover ? (clockTakenOver ? "applied" : "FAILED") : "off",
                      takeover ? (" (was force-quantum '" + previousClock.forceQuantum + "')").toRawUTF8() : "");

        host   = std::make_unique<perf::PluginHost> (*settings);
        engine = std::make_unique<perf::Engine> (*host, *settings);
        // The size the player chose for everything on screen, never more than this screen has room for.
        perf::theme::applyUiSize (juce::jmin (settings->getIntValue ("uiSize", 100), perf::theme::largestUiSizeThatFits()));
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), *engine, *settings, initialSetup, [this] { languageChosen(); });
        if (! settings->getBoolValue ("performanceMode", true))
            mainWindow->say (tr ("Performance power mode is off: the processor may answer late and the sound crackle. Turn it on in Audio...: Keep the processor at full speed."));

        std::signal (SIGTERM, onQuitSignal);
        std::signal (SIGINT,  onQuitSignal);
        std::signal (SIGHUP,  onQuitSignal);
        startTimer (250);
    }

    void timerCallback() override
    {
        if (quitSignalled.exchange (false))
            quitNow();          // the system is closing us (log-out, shutdown, a kill): no question can be waited for
    }

    /** The program was called Performer until October 2026 and kept its
        settings in ~/.config/Performer. The first run under the new name
        copies them -- settings, autosave, mapping templates, crash list,
        icon cache -- so nothing is set up twice. Copied rather than moved,
        so an older build still finds its own. */
    static void migrateFromPerformer (const juce::PropertiesFile::Options& opts)
    {
        auto newFile = opts.getDefaultFile();
        auto oldDir  = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".config/Performer");
        if (newFile.existsAsFile() || ! oldDir.isDirectory())
            return;

        auto newDir = newFile.getParentDirectory();
        newDir.createDirectory();
        const std::pair<const char*, juce::String> renamed[] = {
            { "Performer.settings",      newFile.getFileName() },
            { "autosave.performer.json", "autosave.stagerig.json" },
        };
        for (auto& [from, to] : renamed)
            if (auto src = oldDir.getChildFile (from); src.existsAsFile())
                src.copyFileTo (newDir.getChildFile (to));
        for (auto& name : { "mapping-templates.json", "RecentlyCrashedPluginsList" })
            if (auto src = oldDir.getChildFile (name); src.existsAsFile())
                src.copyFileTo (newDir.getChildFile (name));
        if (auto icons = oldDir.getChildFile ("icons"); icons.isDirectory())
            icons.copyDirectoryTo (newDir.getChildFile ("icons"));
    }

    /** Early builds stored settings in ~/StageRig; move them to ~/.config/StageRig once. */
    static void migrateOldSettingsFolder (const juce::PropertiesFile::Options& opts)
    {
        auto newFile = opts.getDefaultFile();
        auto oldDir  = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("StageRig");
        auto oldFile = oldDir.getChildFile (newFile.getFileName());
        if (newFile.existsAsFile() || ! oldFile.existsAsFile())
            return;

        newFile.getParentDirectory().createDirectory();
        for (auto& name : { newFile.getFileName(), juce::String ("autosave.stagerig.json"), juce::String ("RecentlyCrashedPluginsList") })
        {
            auto src = oldDir.getChildFile (name);
            if (src.existsAsFile())
                src.moveFileTo (newFile.getSiblingFile (name));
        }
        if (oldDir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
            oldDir.deleteFile();
    }

    void shutdown() override
    {
        if (auto* l = perf::liveness) l->quitting.store (1);
        stopTimer();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        perf::stopSoundsDownload();  // nor a download of sounds: its installer would carry on alone
        perf::HelpWindow::close();   // a help window must not outlive the app
        perf::LibraryWindow::close();
        /* Nor may any dialog still open (Audio..., Options): left to JUCE's own tidying-up
           it went after the engine it looks at, and quitting with one open ended in a crash. */
        {
            std::vector<juce::Component::SafePointer<juce::Component>> others;
            auto& desktop = juce::Desktop::getInstance();
            for (int k = 0; k < desktop.getNumComponents(); ++k)
                if (auto* w = dynamic_cast<juce::TopLevelWindow*> (desktop.getComponent (k)); w != nullptr && w != mainWindow.get() && w->isVisible())     // a hidden one is already on its way out
                    others.push_back (w);
            for (auto& w : others) if (w != nullptr) delete w.getComponent();
        }
        mainWindow.reset();     // closes plugin editors and autosaves
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        engine.reset();
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        closing.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        host.reset();
        std::fprintf (stderr, "[quit] saving and closing the window %.1f s, stopping the plugins %.1f s\n", (t1 - t0) / 1000.0, (t2 - t1) / 1000.0);
        /* Put back whatever is held now: taken at start, or ticked in the Audio window
           since (which saved the clock as it was); unticked there, it is back already. */
        if (settings != nullptr && settings->getBoolValue ("clockSaved", false))
            perf::LowLatency::restoreClock ({ settings->getValue ("clockForceQuantum"), settings->getValue ("clockForceRate"),
                                              settings->getValue ("clockQuantum"), settings->getValue ("clockRate") });
        else if (settings == nullptr && clockTakenOver)
            perf::LowLatency::restoreClock (previousClock);
        if (settings != nullptr)
        {
            settings->removeValue ("clockSaved");
            settings->saveIfNeeded();
        }
        settings.reset();
    }

    /* The window's close button, or Quit. The setup saves itself; a chart
       being typed in and a backing track's notes being edited do not, and
       closing used to throw them away without a word. */
    void systemRequestedQuit() override
    {
        if (askingAboutEdits) return;
        juce::StringArray names;
        perf::unsavedChartEdits (names);
        perf::unsavedNoteEdits (names);
        if (names.isEmpty()) { quitNow(); return; }
        askingAboutEdits = true;
        juce::AlertWindow::showYesNoCancelBox (juce::MessageBoxIconType::QuestionIcon, tr ("Save changes?"),
                                               tr ("Not saved yet: {names}.\nSave before StageRig closes?", { { "names", names.joinIntoString (", ") } }),
                                               tr ("Save"), tr ("Discard"), tr ("Cancel"), nullptr,
                                               juce::ModalCallbackFunction::create ([this] (int r)
                                               {
                                                   askingAboutEdits = false;
                                                   if (r == 1)
                                                   {
                                                       const bool charts = perf::saveChartEdits(), notes = perf::saveNoteEdits();
                                                       if (! charts || ! notes) return;        // one could not be written: its window says so, and we stay
                                                   }
                                                   if (r == 1 || r == 2) quitNow();
                                               }));
    }

    /** The language chosen in Options, or the computer's. */
    void useChosenLanguage()
    {
        const auto language = perf::i18n::resolve (settings->getValue ("language"));
        int size = 0;
        const char* data = BinaryData::getNamedResource ((language + "_txt").toRawUTF8(), size);
        perf::i18n::use (language, data != nullptr ? juce::String::fromUTF8 (data, size) : juce::String());
    }

    /** Another language chosen in Options: everything on screen is made again in it, while the engine plays on.
        A chart or notes being typed are in a window that closes, so they are asked about first, as on quitting. */
    void languageChosen()
    {
        if (askingAboutEdits || mainWindow == nullptr || perf::i18n::resolve (settings->getValue ("language")) == perf::i18n::current()) return;
        if (mainWindow->mustNotRebuild()) { mainWindow->say (tr ("The new language takes over the next time StageRig starts.")); return; }
        juce::StringArray names;
        perf::unsavedChartEdits (names);
        perf::unsavedNoteEdits (names);
        if (names.isEmpty()) { changeLanguage(); return; }
        askingAboutEdits = true;
        juce::AlertWindow::showYesNoCancelBox (juce::MessageBoxIconType::QuestionIcon, tr ("Save changes?"),
                                               tr ("Not saved yet: {names}.\nSave before the language changes? Its windows close.", { { "names", names.joinIntoString (", ") } }),
                                               tr ("Save"), tr ("Discard"), tr ("Cancel"), nullptr,
                                               juce::ModalCallbackFunction::create ([this] (int r)
                                               {
                                                   askingAboutEdits = false;
                                                   if (r == 1)
                                                   {
                                                       const bool charts = perf::saveChartEdits(), notes = perf::saveNoteEdits();
                                                       if (! charts || ! notes) r = 0;        // one could not be written: its window says so, and stays
                                                   }
                                                   if (r == 1 || r == 2) juce::MessageManager::callAsync ([this] { changeLanguage(); });
                                                   else if (mainWindow != nullptr) mainWindow->say (tr ("The new language takes over the next time StageRig starts."));
                                               }));
    }

    void changeLanguage()
    {
        if (mainWindow == nullptr) return;
        mainWindow->rebuild ([this] { useChosenLanguage(); });
    }

    /** Closing saves the setup and stops every plugin, a few seconds on a big rig, with the
        window standing still: that looked like a hang and invited a second click. This says
        what is happening from the moment of the click. It is drawn once, before the work
        starts (nothing is drawn while it goes on), and stays until the last plugin has left. */
    class ClosingPanel : public juce::Component
    {
    public:
        explicit ClosingPanel (juce::Rectangle<int> over)
        {
            setOpaque (true);
            setAlwaysOnTop (true);
            setSize (440, 120);
            setCentrePosition (over.getCentre());
            addToDesktop (0);
            setVisible (true);
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (perf::theme::bgPanel);
            g.setColour (perf::theme::accent);
            g.drawRect (getLocalBounds(), 2);
            auto r = getLocalBounds().reduced (20, 18);
            g.setColour (perf::theme::heading);
            g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
            g.drawText ("StageRig", r.removeFromTop (34), juce::Justification::centred);
            g.setColour (perf::theme::text);
            g.setFont (juce::FontOptions (16.0f));
            g.drawFittedText (tr ("Saving your setup and closing..."), r, juce::Justification::centred, 2);
        }
    };

    void quitNow()
    {
        if (auto* l = perf::liveness) l->quitting.store (1);
        if (closing != nullptr) return;         // asked twice: the first is on its way
        if (mainWindow == nullptr) { quit(); return; }
        closing = std::make_unique<ClosingPanel> (mainWindow->isVisible() && ! mainWindow->isMinimised()
                                                      ? mainWindow->getScreenBounds()
                                                      : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea);
        juce::Timer::callAfterDelay (120, [this] { quit(); });       // time for it to be on the screen and drawn
    }
    std::unique_ptr<ClosingPanel> closing;
    bool askingAboutEdits = false;

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, perf::Engine& e, juce::PropertiesFile& settings, const juce::File& initialSetup, std::function<void()> languageChosen)
            : DocumentWindow (perf::theme::windowTitle (name), perf::theme::bgDark, DocumentWindow::allButtons), appSettings (settings), engine (e),
              onLanguageChosen (std::move (languageChosen))
        {
            setUsingNativeTitleBar (true);
            content = new perf::MainComponent (engine, settings, initialSetup);
            content->onLanguageChosen = onLanguageChosen;
            setContentOwned (content, true);
            setResizable (true, false);
            setResizeLimits (960, 600, 10000, 10000);
            // Where it was left, or the middle of the screen the first time.
            if (const auto state = settings.getValue ("windowState"); state.isEmpty() || ! restoreWindowStateFromString (state))
                centreWithSize (getWidth(), getHeight());
            // Left bigger than this screen, or drawn bigger since (Options > StageRig > Size): inside the screen.
            if (! isFullScreen())
                if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
                    setBounds (getBounds().constrainedWithin (d->userArea.reduced (0, 16)));

            /* The X11 window icon (_NET_WM_ICON, what the panel shows) has to be
               on the window BEFORE it is mapped. Cinnamon's window list reads
               a window's icon when the window appears and does not look again;
               set afterwards, as it was, the panel kept the generic gear it had
               found at map time. Adding to the desktop while still invisible
               creates the X window unmapped, so the icon goes on first and the
               map comes with it. DocumentWindow::setIcon only feeds JUCE's own
               title bar, so both are set. */
            const auto icon = juce::ImageCache::getFromMemory (BinaryData::stagerig256_png, BinaryData::stagerig256_pngSize);
            setIcon (icon);
            addToDesktop (getDesktopWindowStyleFlags());
            if (auto* peer = getPeer()) peer->setIcon (icon);
            setVisible (true);
            addMouseListener (&songWindowsForward, true);
        }

        void activeWindowStatusChanged() override
        {
            DocumentWindow::activeWindowStatusChanged();
            if (isActiveWindow()) songWindowsForward.later();
        }

        ~MainWindow() override
        {
            removeMouseListener (&songWindowsForward);
            appSettings.setValue ("windowState", getWindowStateAsString());
            appSettings.saveIfNeeded();
            if (content != nullptr) content->saveOnQuit();
        }

        void say (const juce::String& s)         { if (content != nullptr) content->showStatus (s); }
        bool mustNotRebuild() const              { return content == nullptr || content->mustNotRebuild(); }

        /** Everything in the window made again, `between` run while there is nothing in it: for another language. The engine
            and its plugins, the tablets and the keyboards' knobs carry on; the other windows close, and Options opens again. */
        void rebuild (const std::function<void()>& between)
        {
            perf::HelpWindow::close();
            perf::LibraryWindow::close();
            std::vector<juce::Component::SafePointer<juce::Component>> others;
            auto& desktop = juce::Desktop::getInstance();
            for (int k = 0; k < desktop.getNumComponents(); ++k)
                if (auto* w = dynamic_cast<juce::TopLevelWindow*> (desktop.getComponent (k)); w != nullptr && w != this && w->isVisible())     // a hidden one is already on its way out
                    others.push_back (w);
            for (auto& w : others) if (w != nullptr) delete w.getComponent();

            auto kept = content->handOver();
            content = nullptr;
            clearContentComponent();
            between();
            setName (perf::theme::windowTitle (juce::JUCEApplication::getInstance()->getApplicationName()));
            content = new perf::MainComponent (engine, appSettings, {}, std::move (kept));
            content->onLanguageChosen = onLanguageChosen;
            setContentOwned (content, false);
            perf::showOptionsWindow (*content);
        }

        void closeButtonPressed() override
        {
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        /* A song's window floats over this one while it is open: the window
           manager raises the main window on every click in it, so each click
           puts the song windows back on top afterwards (later, once the raise
           is done), keyboard focus staying where the click put it. */
        struct SongWindowsForward : juce::MouseListener
        {
            void later() { juce::MessageManager::callAsync ([] { perf::SongsPanel::bringSongWindowsForward(); }); }
            void mouseDown (const juce::MouseEvent&) override { later(); }
        } songWindowsForward;
        juce::PropertiesFile& appSettings;
        perf::Engine& engine;
        std::function<void()> onLanguageChosen;
        perf::MainComponent* content = nullptr;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    perf::BarLook barLook;          // declared first: it outlives every window
    std::unique_ptr<juce::PropertiesFile> settings;
    perf::LowLatency::ClockState previousClock;
    bool clockTakenOver = false;
    std::unique_ptr<perf::PluginHost> host;
    std::unique_ptr<perf::Engine> engine;
    std::unique_ptr<MainWindow> mainWindow;
};

#if JUCE_LINUX || JUCE_BSD
namespace
{
    /* The watchman. StageRig runs as a child of this small process, which
       does nothing but wait; if the child dies -- a crash, the kernel's
       out-of-memory killer, anything but a quit -- it is started again at
       once, and it comes back on the song, scene and programs it was on
       (MainComponent reads STAGERIG_RECOVERED). Every plugin already runs
       in its own process, so this is the one part left that could take the
       show down, and now it cannot take it down for long.

       Forked before JUCE starts, while the process has one thread; the child
       then starts the program afresh from disk. A quit
       -- the window closed, Ctrl+C, a SIGTERM from the desktop -- ends the
       child normally and the watchman with it. Five crashes inside two
       minutes is a rig that cannot start; it stops trying and says so. */
    volatile pid_t watchedChild = -1;
    volatile sig_atomic_t watchQuit = 0;

    void forwardToChild (int sig)
    {
        watchQuit = 1;
        if (watchedChild > 0) ::kill (watchedChild, sig);
    }

    /** Everything StageRig and its plugins print also goes to stagerig.log in the
        settings folder, so what happened at a show can be read afterwards, however
        it was started (from the menu, nothing else keeps it). The watchman reads
        it from a pipe and copies it to the file and to wherever its own output
        goes. The copying never waits: the terminal is written without blocking
        (a line can be lost there, never in the file), so a stalled terminal
        cannot hold up a plugin that prints. The file starts afresh past 10 MB,
        the last one kept beside it. */
    int logReadEnd = -1;     // the watchman's; closed in StageRig, so a lost watchman means lost lines, never blocked ones

    void startLog()
    {
        const char* dirEnv = std::getenv ("STAGERIG_SETTINGS_DIR");
        const char* home = std::getenv ("HOME");
        std::string dir = dirEnv != nullptr && *dirEnv != 0 ? std::string (dirEnv)
                        : std::string (home != nullptr ? home : ".") + "/.config/StageRig";
        ::mkdir (dir.c_str(), 0755);
        const std::string path = dir + "/stagerig.log";
        struct stat st {};
        if (::stat (path.c_str(), &st) == 0 && st.st_size > 10 * 1024 * 1024)
            ::rename (path.c_str(), (path + ".1").c_str());
        const int file = ::open (path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (file < 0) return;

        int fds[2];
        if (::pipe2 (fds, O_CLOEXEC) != 0) { ::close (file); return; }
        const int terminal = ::fcntl (2, F_DUPFD_CLOEXEC, 3);
        if (terminal >= 0) ::fcntl (terminal, F_SETFL, ::fcntl (terminal, F_GETFL) | O_NONBLOCK);

        const auto now = std::time (nullptr);
        char stamp[64];
        std::strftime (stamp, sizeof (stamp), "%Y-%m-%d %H:%M:%S", std::localtime (&now));
        const std::string head = std::string ("\n=== StageRig started ") + stamp + " ===\n";
        (void) ! ::write (file, head.data(), head.size());

        logReadEnd = fds[0];
        std::thread ([in = fds[0], file, terminal]
        {
            char buf[8192];
            for (;;)
            {
                const ssize_t n = ::read (in, buf, sizeof (buf));
                if (n == 0) break;
                if (n < 0) { if (errno == EINTR) continue; break; }
                (void) ! ::write (file, buf, (size_t) n);
                if (terminal >= 0) (void) ! ::write (terminal, buf, (size_t) n);
            }
        }).detach();

        // StageRig, its plugin hosts and the watchman itself all print into the pipe from here.
        ::dup2 (fds[1], 1);
        ::dup2 (fds[1], 2);
        ::close (fds[1]);
    }

    /** -1 in the process that goes on to be StageRig; otherwise the exit code
        the watchman finishes with. */
    /** Said in a window, by whatever the desktop has for it: the watchman has
        no screen of its own, and started from the menu, no terminal either. */
    void tellUser (const char* text)
    {
        if (::fork() != 0) return;
        ::execlp ("zenity", "zenity", "--error", "--title=StageRig", "--no-wrap", (std::string ("--text=") + text).c_str(), (char*) nullptr);
        ::execlp ("kdialog", "kdialog", "--title", "StageRig", "--error", text, (char*) nullptr);
        ::execlp ("notify-send", "notify-send", "-u", "critical", "StageRig", text, (char*) nullptr);
        ::_exit (0);
    }

    int superviseLaunch (int argc, char* argv[])
    {
        if (const char* off = std::getenv ("STAGERIG_NO_SUPERVISOR"); off != nullptr && *off != 0 && *off != '0') return -1;

        /* Started by a watchman: the liveness page is the open file it names. */
        if (const char* fdText = std::getenv ("STAGERIG_WATCHED"); fdText != nullptr && *fdText != 0)
        {
            const int fd = std::atoi (fdText);
            ::unsetenv ("STAGERIG_WATCHED");     // not for the plugin hosts
            if (void* page = ::mmap (nullptr, sizeof (perf::Liveness), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); page != MAP_FAILED)
                perf::liveness = static_cast<perf::Liveness*> (page);
            ::close (fd);
            return -1;
        }
        for (int i = 1; i < argc; ++i)
            if (std::strcmp (argv[i], "--tempo") == 0) return -1;      // a one-shot command, not a show

        std::signal (SIGTERM, forwardToChild);
        std::signal (SIGINT,  forwardToChild);
        std::signal (SIGHUP,  forwardToChild);
        std::signal (SIGPIPE, SIG_IGN);

        // StageRig's own colours for everything JUCE draws by itself (Theme.h).
        if (auto* look = dynamic_cast<juce::LookAndFeel_V4*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
            look->setColourScheme (perf::theme::colourScheme());
        startLog();

        /* The page StageRig says it is alive on: a memory file, so it is shared
           with a StageRig that is a fresh program (see below), not only a fork. */
        const int livenessFd = ::memfd_create ("stagerig-liveness", 0);
        if (livenessFd >= 0 && ::ftruncate (livenessFd, sizeof (perf::Liveness)) == 0)
            if (void* page = ::mmap (nullptr, sizeof (perf::Liveness), PROT_READ | PROT_WRITE, MAP_SHARED, livenessFd, 0); page != MAP_FAILED)
                perf::liveness = new (page) perf::Liveness();

        /* Each StageRig is the program on disk, started afresh -- not a copy of
           the watchman's memory -- so one started again after a crash or a hang
           is the version installed now, not the one there when the show began. */
        char self[4096] = {};
        const ssize_t selfLen = ::readlink ("/proc/self/exe", self, sizeof (self) - 1);
        const std::string program = selfLen > 0 ? std::string (self, (size_t) selfLen) : std::string();

        std::vector<std::time_t> crashes;
        int shortRuns = 0;
        for (;;)
        {
            const pid_t pid = ::fork();
            if (pid < 0) return -1;                      // cannot watch: just be StageRig
            if (pid == 0)
            {
                ::prctl (PR_SET_NAME, "StageRig", 0, 0, 0);    // not the watchman's name, after a restart
                if (logReadEnd >= 0) ::close (logReadEnd);
                std::signal (SIGTERM, SIG_DFL);
                std::signal (SIGINT,  SIG_DFL);
                std::signal (SIGHUP,  SIG_DFL);
                if (! program.empty() && perf::liveness != nullptr)
                {
                    ::setenv ("STAGERIG_WATCHED", std::to_string (livenessFd).c_str(), 1);
                    ::execv (program.c_str(), argv);
                    ::unsetenv ("STAGERIG_WATCHED");      // could not: go on as this copy
                }
                return -1;
            }
            watchedChild = pid;
            ::prctl (PR_SET_NAME, "stagerig-watch", 0, 0, 0);

            /* Waited on, and looked at twice a second. A StageRig whose screen and
               sound have both stood still for twenty seconds is hung, which no crash
               watch would see: it is ended and started again like a crash. One whose
               screen is stuck but whose sound plays on is left alone (the show goes
               on); a quit under way is never taken for a hang. The first minute is
               the start, with plugins loading. */
            int status = 0;
            const auto started = perf::livenessNowMs();
            if (auto* l = perf::liveness) { l->heartbeatMs.store (0); l->quitting.store (0); }
            uint32_t lastCalls = 0;
            int64_t callsMovedAt = started;
            int64_t quitSeenAt = 0;
            for (;;)
            {
                const pid_t r = ::waitpid (pid, &status, WNOHANG);
                if (r == pid || (r < 0 && errno != EINTR)) break;
                ::usleep (500000);
                auto* l = perf::liveness;
                const auto now = perf::livenessNowMs();
                /* A quit is given thirty seconds, as plugins can be slow to close;
                   one that hangs (the window closed on a stuck rig) is finished
                   off, or nothing could close it. */
                if (watchQuit || (l != nullptr && l->quitting.load() != 0))
                {
                    if (quitSeenAt == 0) quitSeenAt = now;
                    else if (now - quitSeenAt > 30000)
                    {
                        std::fprintf (stderr, "[watch] StageRig did not finish quitting in thirty seconds; ending it.\n");
                        ::kill (pid, SIGKILL);
                        while (::waitpid (pid, &status, 0) < 0 && errno == EINTR) {}
                        return 0;
                    }
                    continue;
                }
                if (l == nullptr) continue;
                if (const auto calls = l->audioCalls.load(); calls != lastCalls) { lastCalls = calls; callsMovedAt = now; }
                const auto beat = l->heartbeatMs.load();
                const bool screenStill = now - (beat > 0 ? beat : started) > 20000;
                const bool soundStill  = now - callsMovedAt > 20000;
                if (now - started > 60000 && screenStill && soundStill)
                {
                    std::fprintf (stderr, "[watch] StageRig has stopped responding: no screen and no sound for twenty seconds. Starting it again.\n");
                    ::kill (pid, SIGKILL);
                    while (::waitpid (pid, &status, 0) < 0 && errno == EINTR) {}
                    break;
                }
            }
            watchedChild = -1;

            /* Quit to come back (an update was installed): the program on disk now is started, and it is no crash. */
            if (! watchQuit && perf::liveness != nullptr && perf::liveness->restart.exchange (0) != 0)
            {
                std::fprintf (stderr, "[watch] StageRig asked to be started again.\n");
                continue;
            }

            if (watchQuit) return WIFEXITED (status) ? WEXITSTATUS (status) : 0;
            /* It was quitting: closed is closed, even if it fell over on the
               way out (it used to come back, a closed rig reappearing). */
            if (quitSeenAt != 0 || (perf::liveness != nullptr && perf::liveness->quitting.load() != 0)) return 0;
            /* It left by itself and cleanly: so do we. Leaving with an error
               and never having said it was quitting is not a quit (the display
               connection lost, an exit from inside a library): started again. */
            if (WIFEXITED (status) && WEXITSTATUS (status) == 0) return 0;

            const int sig = WIFSIGNALED (status) ? WTERMSIG (status) : 0;
            const std::string how = sig != 0 ? std::string (strsignal (sig)) : "exit code " + std::to_string (WIFEXITED (status) ? WEXITSTATUS (status) : -1);
            const auto now = std::time (nullptr);
            crashes.erase (std::remove_if (crashes.begin(), crashes.end(), [now] (std::time_t t) { return now - t > 120; }), crashes.end());
            crashes.push_back (now);
            /* Five in two minutes, or five runs running that each lasted under
               three minutes (a crash when one plugin finishes loading, a hang
               at every start: each takes over a minute, and never made five in
               two): given up on, and said where it is seen -- from the menu
               there is no terminal to read. */
            shortRuns = perf::livenessNowMs() - started < 180000 ? shortRuns + 1 : 0;
            if (crashes.size() >= 5 || shortRuns >= 5)
            {
                std::fprintf (stderr, "[watch] StageRig has stopped %d times running (last: %s); not starting it again.\n",
                              (int) std::max ((int) crashes.size(), shortRuns), how.c_str());
                tellUser ("StageRig keeps stopping as it starts, so it has not been started again.\n\n"
                          "A plugin that fails as it loads is the usual cause. The log says what happened last: "
                          "stagerig.log in the StageRig settings folder.");
                return 1;
            }
            std::fprintf (stderr, "[watch] StageRig stopped (%s); starting it again where it was.\n", how.c_str());
            ::setenv ("STAGERIG_RECOVERED", std::to_string (crashes.size()).c_str(), 1);
        }
    }
}

JUCE_CREATE_APPLICATION_DEFINE (StageRigApplication)

int main (int argc, char* argv[])
{
    if (const int code = superviseLaunch (argc, argv); code >= 0) return code;
    juce::JUCEApplicationBase::createInstance = &juce_CreateApplication;
    return juce::JUCEApplicationBase::main (argc, (const char**) argv);
}
#else
START_JUCE_APPLICATION (StageRigApplication)
#endif
