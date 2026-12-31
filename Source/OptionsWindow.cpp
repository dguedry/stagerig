#include "UpdateCheck.h"
#include "Autostart.h"
#include "OptionsWindow.h"
#include "MainComponent.h"
#include "GmSynth.h"
#include "PluginInstall.h"
#include "SfzSynth.h"
#include "SoundsPacks.h"
#include "Theme.h"
#include <memory>
#include <vector>
#include "I18n.h"

namespace perf
{

using namespace juce;
using namespace perf::theme;

namespace
{
    /** One tab: rows of buttons and ticks, each with a line saying what it
        does, under headings. Built by a function from the state as it is, and
        built again when that state changes (a tick from elsewhere, a library
        added, Link finding someone). */
    class OptionsPage : public Component
    {
    public:
        OptionsPage (MainComponent& m, std::function<void (OptionsPage&)> b) : main (m), build (std::move (b)) {}

        void header (const String& text)
        {
            auto* l = keep (std::make_unique<Label> (String(), i18n::upper (text)));
            l->setColour (Label::textColourId, heading);
            l->setFont (FontOptions (13.0f, Font::bold));
            rows.push_back ({ l, nullptr, rows.empty() ? 22 : 34, true });
        }

        /** A button that does something, with what it does beside it. */
        void action (const String& button, const String& what, int id, bool enabled = true, bool accent = false)
        {
            auto* b = keep (std::make_unique<TextButton> (button));
            b->setEnabled (enabled);
            if (accent) b->setColour (TextButton::buttonColourId, accentDim);
            b->onClick = [this, id] { run (id); };
            rows.push_back ({ b, describe (what), 40, false });
        }

        /** A tick, on or off, with what it does under it. */
        void toggle (const String& label, const String& what, bool on, int id, bool enabled = true)
        {
            auto* t = keep (std::make_unique<ToggleButton> (label));
            t->setToggleState (on, dontSendNotification);
            t->setEnabled (enabled);
            t->onClick = [this, id] { run (id); };
            // A long line wraps to two.
            rows.push_back ({ t, what.isNotEmpty() ? describe (what) : nullptr, what.isEmpty() ? 28 : what.length() > 120 ? 62 : 46, false, true });
        }

        /** A choice of a few, in a menu, with what it does beside it. Choosing item i runs id + i. */
        void choice (const StringArray& items, int chosen, const String& what, int id)
        {
            auto* c = keep (std::make_unique<ComboBox>());
            c->addItemList (items, 1);
            c->setSelectedItemIndex (chosen, dontSendNotification);
            c->onChange = [this, c, id] { run (id + c->getSelectedItemIndex()); };
            rows.push_back ({ c, describe (what), what.length() > 120 ? 62 : 46, false });
        }

        void note (const String& text)
        {
            rows.push_back ({ describe (text), nullptr, 34, false });
        }

        void rebuild()
        {
            rows.clear();
            owned.clear();
            build (*this);
            layout();
        }

        void layout()
        {
            const int w = jmax (300, getWidth());
            int y = 8;
            for (auto& r : rows)
            {
                if (r.given == 0) r.given = r.height;
                r.height = jmax (r.given, heightNeeded (r, w));      // from what it was given: the width changes
                if (r.isHeader) { r.main->setBounds (12, y + r.height - 22, w - 24, 20); y += r.height; continue; }
                if (r.isToggle)
                {
                    r.main->setBounds (12, y, w - 24, 24);
                    if (r.what != nullptr) r.what->setBounds (40, y + 22, w - 52, r.height - 24);
                }
                else if (r.what != nullptr)
                {
                    r.main->setBounds (12, y + 4, 250, 28);
                    r.what->setBounds (274, y, w - 286, r.height);
                }
                else r.main->setBounds (12, y, w - 24, r.height);
                y += r.height + 2;
            }
            setSize (w, y + 12);
        }

    private:
        struct Row { Component* main; Label* what; int height; bool isHeader; bool isToggle = false; int given = 0; };

        template <typename C>
        C* keep (std::unique_ptr<C> c)
        {
            addAndMakeVisible (*c);
            auto* p = c.get();
            owned.push_back (std::move (c));
            return p;
        }

        Label* describe (const String& text)
        {
            auto* l = keep (std::make_unique<Label> (String(), text));
            l->setColour (Label::textColourId, textDim);
            l->setFont (FontOptions (12.5f));
            l->setJustificationType (Justification::centredLeft);
            l->setMinimumHorizontalScale (1.0f);
            return l;
        }

        /** A line that needs more room than its row was given, as a longer language's can, gets it. */
        static int heightNeeded (const Row& r, int w)
        {
            if (r.isHeader) return 0;
            auto* l = r.what != nullptr ? r.what : dynamic_cast<Label*> (r.main);
            if (l == nullptr) return 0;
            const int width = (r.isToggle ? w - 52 : r.what != nullptr ? w - 286 : w - 24) - l->getBorderSize().getLeftAndRight();
            AttributedString words;
            words.append (l->getText(), l->getFont());
            TextLayout lines;
            lines.createLayout (words, (float) jmax (50, width - 2));
            return roundToInt (std::ceil (lines.getHeight())) + (r.isToggle ? 28 : 6);
        }

        void run (int id)
        {
            main.runOption (id);
            // What it changed shows at once; the window's timer catches what changes later.
            if (auto* p = findParentComponentOfClass<TabbedComponent>()) p->repaint();
            MessageManager::callAsync ([self = SafePointer<OptionsPage> (this)] { if (self != nullptr) self->rebuild(); });
        }

        MainComponent& main;
        std::function<void (OptionsPage&)> build;
        std::vector<Row> rows;
        std::vector<std::unique_ptr<Component>> owned;
    };

    /** A tab's page in a viewport, so a long one scrolls. */
    class ScrollingPage : public Viewport
    {
    public:
        ScrollingPage (MainComponent& m, std::function<void (OptionsPage&)> b) : page (m, std::move (b))
        {
            setViewedComponent (&page, false);
            setScrollBarsShown (true, false);
        }
        void resized() override
        {
            Viewport::resized();
            page.setSize (getMaximumVisibleWidth(), page.getHeight());
            page.layout();
        }
        OptionsPage page;
    };

    //==============================================================================
    void soundsTab (MainComponent& main, OptionsPage& p)
    {
        auto& settings = main.getSettings();
        const auto folder = settings.getFile().getParentDirectory();

        p.header (tr ("Get sounds and plugins"));
        p.action (tr ("Download sounds and plugins..."),
                  tr ("StageRig's own free sounds: sampled pianos, keys, a band, drums and an orchestra, and free synths and effects "
                  "(Surge XT, Dexed, setBfree and more). Also where their updates come from."), 16, true, true);
        p.action (tr ("Windows plugins..."),
                  PluginInstall::vstenvInstalled()
                      ? tr ("Opens VST Environment, which installs Windows plugins (Kontakt, Pianoteq, Arturia...) from their makers' own installers. "
                            "They then appear in StageRig by themselves.")
                      : tr ("Installs VST Environment, a free app that installs Windows plugins (Kontakt, Pianoteq, Arturia...) from their "
                                "makers' own installers. They then appear in StageRig by themselves."),
                  6000, true, true);
        const bool demo = SoundsPacks::demoFile() != File();
        p.action (tr ("Open the demo"),
                  demo ? tr ("A set list of songs made with the free sounds, to play and take apart. What you have open is saved first.")
                       : tr ("Comes with the free plugins: Download sounds and plugins... first."),
                  18, demo);
        p.toggle (tr ("Tell me when StageRig Sounds has new sounds"),
                  tr ("A button down at the bottom says when there are new or updated packs. It only reads the release's list of packs; it sends nothing."),
                  settings.getValue ("soundsNews") != "0", 17);

        p.header (tr ("Your own sample libraries"));
        p.action (tr ("Add a .zip file..."), tr ("A sample library you downloaded as a zip (SFZ instruments): StageRig unpacks it and lists its instruments."), 5001);
        p.action (tr ("Add a folder..."), tr ("A folder of SFZ instruments already on this computer, read where it is."), 5000);
        const auto libs = SfzSynth::libraries (folder);
        const auto found = SfzSynth::installedInstruments (folder);
        for (int i = 0; i < libs.size(); ++i)
        {
            StringArray families;      // instruments, not files: a recorder in four styles is one
            for (const auto& f : found) if (f.file.isAChildOf (libs[i])) families.addIfNotAlreadyThere (f.category + "/" + f.family);
            const int n = families.size();
            const auto path = libs[i].getFullPathName();
            p.action (tr ("Remove {name}", { { "name", libs[i].getFileName() } }),
                      libs[i].isDirectory()
                          ? trn (n, "{path}  --  {n} instrument. Removing takes it off StageRig's list; the folder stays.",
                                    "{path}  --  {n} instruments. Removing takes it off StageRig's list; the folder stays.", { { "path", path } })
                          : tr ("{path}  --  not found. Removing takes it off StageRig's list; the folder stays.", { { "path", path } }),
                      5100 + i);
        }

        p.header (tr ("Plugins on this computer"));
        p.action (tr ("Plugins..."), tr ("Every plugin StageRig has found -- Linux, Windows (through VST Environment) -- to look again, switch one off, or see why one would not load. "
                                "Also Plugins... in the toolbar."), 6002);

        p.header (tr ("General MIDI"));
        const auto sf = GmSynth::findSoundfont (main.getEngine().getGmSoundfont());
        p.action (tr ("Choose a soundfont..."),
                  sf != File() ? tr ("The sounds of the General MIDI player, which plays MIDI files and the GM sounds: {file}.", { { "file", sf.getFileName() } })
                               : tr ("The sounds of the General MIDI player, which plays MIDI files and the GM sounds: none found yet."),
                  7);
    }

    void keyboardsTab (MainComponent& main, OptionsPage& p)
    {
        const auto& setup = main.getEngine().getSetup();
        p.header (tr ("What is plugged in"));
        p.action (tr ("Your keyboards..."), tr ("Every keyboard connected, and how StageRig talks to each: its screens, lights, knobs and buttons."), 12, true, true);
        p.action (tr ("Pedals and buttons..."), tr ("The Controls panel: teach a pedal or button its job -- next song, next part, start the track, tap tempo, loop."), 13);
        p.action (tr ("MIDI monitor..."), tr ("Every message your inputs hear, as it arrives: which input and device, the channel, what it was and what became of it. For finding out what a pad, a pedal or a knob really sends."), 21);
        p.action (tr ("Rescan MIDI devices"), tr ("Looks again for keyboards and MIDI devices. StageRig notices most by itself."), 3);

        p.header (tr ("How sounds change"));
        p.toggle (tr ("Let held notes ring through a program change"),
                  tr ("Keys you hold and the sustain pedal keep the old sound until you let go, so a change never cuts a note."),
                  setup.holdAcrossChange, 2);
        p.choice ({ tr ("Program changes pick a sound"), tr ("Program changes pick the part"), tr ("Program changes pick the song") },
                  (int) setup.programChangesPick,
                  tr ("What a program change picks, from any input -- a keyboard's patch buttons, a MIDI foot controller. A sound: the sound "
                  "of that number, 000-127, on the input it came in on. The part: the part of the song in play, 1 the first, on every "
                  "input. The song: the song in the set list, 1 the first. The status line says what each one did."),
                  7000);
        p.toggle (tr ("Free up memory"),
                  tr ("Unload a sound's plugins after changing away from it. Saves memory on a small computer, but changing back waits for them to load."),
                  ! setup.preloadAllPrograms, 1);
    }

    void audioTab (MainComponent& main, OptionsPage& p)
    {
        auto& engine = main.getEngine();
        const auto& setup = engine.getSetup();
        p.header (tr ("Outputs"));
        p.action (tr ("Audio interface..."), tr ("Which interface StageRig plays through, its buffer size (lower: less delay, more work) and sample rate. Also Audio... in the toolbar."), 6001, true, true);
        p.action (tr ("Outputs and master effects..."), tr ("Where the sound goes: each pair of your interface's outputs, its volume and its master effects."), 5);
        p.action (tr ("Mixer..."), tr ("The rig as a mixer, in a window: a fader, mute and pan for every input, groups, the click, the shared effects and the outputs."), 20);
        p.toggle (tr ("Show the output's level in the toolbar"),
                  tr ("The Out bar beside the tempo: what is going out of the first output, and a mark when it clips."),
                  main.getSettings().getBoolValue ("showOutputMeter", true), 6003);
        p.action (tr ("Shared effects..."), tr ("A reverb or a delay the whole setup shares: each sound takes as much of it as it wants, and changing sounds loads nothing."), 19);

        p.header (tr ("MIDI clock to hardware"));
        const auto devices = engine.midiOutputDevices();
        if (devices.isEmpty()) p.note (tr ("No MIDI devices found. A drum machine, a synth's arpeggiator or a delay pedal plugged in shows here."));
        for (int i = 0; i < devices.size(); ++i)
            p.toggle (devices[i].name, String(), engine.sendsClockTo (devices[i].identifier), 100 + i);
        if (! devices.isEmpty())
            p.note (tr ("A ticked device keeps time with the rig's tempo, and starts and stops with the backing track."));
        (void) setup;

        p.header (tr ("Follow a MIDI clock"));
        {
            const auto sources = Engine::midiClockSources();
            const auto& from = engine.getClockFrom();
            bool listed = false;
            for (int i = 0; i < sources.size(); ++i)
            {
                const bool on = sources[i].name == from.name && from.name.isNotEmpty();
                listed = listed || on;
                p.toggle (sources[i].name, on ? tr ("Followed. The tempo readout says Clock while its clock runs, and No clock while it does not.") : String(),
                          on, 3000 + i);
            }
            if (from.name.isNotEmpty() && ! listed)
                p.toggle (tr ("{name}  (not plugged in)", { { "name", from.name } }), tr ("Followed again when it is back. Untick to stop following it."), true, 3999);
            if (sources.isEmpty() && from.name.isEmpty())
                p.note (tr ("No MIDI devices found. A drum machine or a sequencer plugged in shows here."));
            else
            {
                p.note (tr ("Tick the one device that keeps the band's time: the rig's tempo follows its clock, and so do the plugins, the arpeggiators and the clock sent to other hardware. "
                        "It follows the speed, not the bar lines."));
                p.toggle (tr ("Its Start and Stop also start and stop the backing track"), String(), engine.isClockStartStop(), 23, from.name.isNotEmpty());
            }
        }

        p.header (tr ("Ableton Link"));
        const int peers = engine.getLinkPeers();
        p.toggle (tr ("Share the tempo and the beat over the network"),
                  ! engine.isLinkEnabled() ? tr ("With Ableton Live, a drum app or another StageRig on the same network.")
                      : peers == 0          ? tr ("With Ableton Live, a drum app or another StageRig on the same network. No one else is there yet.")
                                            : trn (peers, "With Ableton Live, a drum app or another StageRig on the same network. {n} other is joined.",
                                                          "With Ableton Live, a drum app or another StageRig on the same network. {n} others are joined."),
                  engine.isLinkEnabled(), 9);
        p.toggle (tr ("Link also starts and stops the others"), tr ("Play and Stop here start and stop them too, on the shared bar."),
                  engine.isLinkStartStopSync(), 10, engine.isLinkEnabled());

        p.header (tr ("OSC"));
        p.toggle (tr ("Take orders from OSC"),
                  tr ("TouchOSC, Open Stage Control, a lighting desk or a show controller can choose songs, parts and sounds, turn knobs and start the backing track, "
                  "and is told what is playing."),
                  main.isOscOn(), 6010);
        p.action (tr ("Ports and addresses..."), tr ("Which port StageRig listens on, where it sends what is playing, and every address it takes."), 6011);
    }

    void showTab (MainComponent& main, OptionsPage& p)
    {
        auto& engine = main.getEngine();
        p.header (tr ("Before the show"));
        p.action (tr ("Pre-show check..."), tr ("Everything that can go wrong, checked before the first song: the interface, missing files, plugins, memory."), 11, true, true);
        p.action (tr ("Print the sound list..."), tr ("Every keyboard's sounds by number, and the set list, on a page for the stand."), 4);
        p.header (tr ("During the show"));
        p.action (engine.isRecording() ? tr ("Stop recording the gig") : tr ("Record the gig"),
                  engine.isRecording() ? tr ("Recording now: every output to WAV, the keyboards to MIDI. Press to stop and keep it.")
                                       : tr ("Every output to WAV and the keyboards to MIDI, from now until you stop it, into a folder beside the setup."),
                  8);
    }

    void stageRigTab (MainComponent& main, OptionsPage& p)
    {
        auto& settings = main.getSettings();
        const auto folder = settings.getFile().getParentDirectory();
        p.header (tr ("Starting"));
        p.toggle (tr ("Start StageRig when the computer starts"),
                  tr ("StageRig opens by itself as soon as you are logged in, with the setup you had open. For a computer that needs no password either, "
                  "switch on automatic login in the system's own settings, under Users: then switching it on is all there is to do."),
                  perf::Autostart::isOn(), 24);

        p.header (tr ("Size"));
        {
            const int chosen = roundToInt (Desktop::getInstance().getGlobalScaleFactor() * 100.0f), most = largestUiSizeThatFits();
            StringArray sizes;
            int index = 0;
            for (const int s : uiSizes)
                if (s <= most) { if (s <= chosen) index = sizes.size(); sizes.add (s == 100 ? tr ("{percent}%  (normal)", { { "percent", String (s) } }) : String (s) + "%"); }
            p.choice (sizes, index, tr ("How big everything in StageRig is drawn: words, buttons, lists. Bigger for a small screen, or one that is far away. "
                                    "Only the sizes this screen has room for are offered. Plugins' own windows keep their size."), 7100);
        }

        p.header (tr ("Language"));
        {
            // Automatic, each language by its own name, and the test language for finding words not yet translated.
            const auto chosen = settings.getValue ("language");
            const auto automatic = perf::i18n::resolve ({});
            String automaticName = "English";
            for (const auto& l : perf::i18n::languages) if (automatic == l.code) automaticName = String::fromUTF8 (l.name);
            StringArray items { tr ("Automatic: the computer's ({language})", { { "language", automaticName } }) };
            int index = 0;
            for (const auto& l : perf::i18n::languages)
            {
                if (chosen == l.code) index = items.size();
                items.add (String::fromUTF8 (l.name));
            }
            if (chosen == perf::i18n::testLanguage) index = items.size();
            items.add (tr ("Test language: shows the words not yet translated"));
            p.choice (items, index, tr ("The language StageRig's windows and the tablets speak. It changes at once, and what is sounding plays on. "
                                        "Words not translated yet stay in English."), 7200);
        }

        p.header (tr ("Colours"));
        const auto now = findLook (folder, settings.getValue ("look")).name;
        int id = 200;
        for (const auto& l : allLooks (folder))
            p.toggle (lookName (l), String(), l.name == now, id++);

        p.header (tr ("Updates"));
        p.toggle (tr ("Check for updates once a day"),
                  tr ("A button down at the bottom says when a newer StageRig is out. Sends the version, your distribution's name, which StageRig sound packs are installed and a random number, nothing else. Untick to stop."),
                  UpdateCheck::isOn (settings), 14);
    }

    //==============================================================================
    class OptionsComponent : public Component,
                             private Timer
    {
    public:
        explicit OptionsComponent (MainComponent& m) : main (m)
        {
            tabs.setTabBarDepth (34);
            tabs.setOutline (0);
            addTab (tr ("Sounds and plugins"), soundsTab);
            addTab (tr ("Inputs"),             keyboardsTab);
            addTab (tr ("Audio and sync"),     audioTab);
            addTab (tr ("The show"),           showTab);
            addTab (tr ("StageRig"),           stageRigTab);
            tabs.setCurrentTabIndex (lastTab, false);
            addAndMakeVisible (tabs);
            last = signature();
            startTimer (1000);
        }
        ~OptionsComponent() override { lastTab = tabs.getCurrentTabIndex(); }

        void resized() override { tabs.setBounds (getLocalBounds()); }
        void paint (Graphics& g) override { g.fillAll (bgPanel); }

    private:
        void addTab (const String& name, void (*fill) (MainComponent&, OptionsPage&))
        {
            auto* page = new ScrollingPage (main, [this, fill] (OptionsPage& p) { fill (main, p); });
            pages.push_back (page);
            tabs.addTab (name, bgPanel, page, true);
            page->page.rebuild();
        }

        /* What the pages show that can change from elsewhere: when it does, they are built again. */
        String signature() const
        {
            auto& engine = main.getEngine();
            auto& settings = main.getSettings();
            const auto& setup = engine.getSetup();
            const auto folder = settings.getFile().getParentDirectory();
            String s;
            s << (int) setup.holdAcrossChange << (int) setup.programChangesPick << (int) setup.preloadAllPrograms
              << (int) engine.isLinkEnabled() << (int) engine.isLinkStartStopSync() << engine.getLinkPeers()
              << (int) engine.isRecording() << settings.getValue ("soundsNews") << settings.getValue ("updateCheck") << settings.getValue ("look")
              << (int) PluginInstall::vstenvInstalled() << (int) (SoundsPacks::demoFile() != File())
              << SfzSynth::libraries (folder).size() << engine.getGmSoundfont().getFullPathName();
            for (const auto& d : engine.midiOutputDevices()) s << d.identifier << (int) engine.sendsClockTo (d.identifier);
            return s;
        }

        void timerCallback() override
        {
            const auto now = signature();
            if (now == last) return;
            last = now;
            for (auto* p : pages) p->page.rebuild();
        }

        MainComponent& main;
        TabbedComponent tabs { TabbedButtonBar::TabsAtTop };
        std::vector<ScrollingPage*> pages;      // owned by the tabs
        String last;
        static inline int lastTab = 0;
    };

    class OptionsWindow : public DocumentWindow
    {
    public:
        explicit OptionsWindow (MainComponent& m)
            : DocumentWindow (windowTitle (tr ("Options")), bgPanel, DocumentWindow::closeButton)
        {
            auto* c = new OptionsComponent (m);
            c->setSize (860, 600);
            setContentOwned (c, true);
            setUsingNativeTitleBar (true);
            setResizable (true, true);
            setResizeLimits (640, 380, 10000, 10000);
            centreWithSize (jmin (getWidth(), getParentMonitorArea().getWidth() - 80), jmin (getHeight(), getParentMonitorArea().getHeight() - 80));
            setVisible (true);
            toFront (true);
        }
        void closeButtonPressed() override
        {
            setVisible (false);
            MessageManager::callAsync ([w = this] { delete w; });
        }
        bool keyPressed (const KeyPress& k) override
        {
            if (k == KeyPress::escapeKey) { closeButtonPressed(); return true; }
            return DocumentWindow::keyPressed (k);
        }
    };

    Component::SafePointer<OptionsWindow> openWindow;
}

void showOptionsWindow (MainComponent& main)
{
    if (openWindow != nullptr && openWindow->isVisible()) { openWindow->toFront (true); return; }
    openWindow = new OptionsWindow (main);      // deletes itself when closed
}

} // namespace perf
