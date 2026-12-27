#include "SongFileWindows.h"
#include "FitRow.h"
#include "I18n.h"
#include "Theme.h"

namespace perf
{
using namespace juce;
using namespace perf::theme;

namespace
{
    void heading (Label& l, const String& text)
    {
        l.setText (text, dontSendNotification);
        l.setFont (FontOptions (12.0f, Font::bold));
        l.setColour (Label::textColourId, theme::heading);
    }

    void plain (Label& l, bool dim = false)
    {
        l.setFont (FontOptions (13.5f));
        l.setColour (Label::textColourId, dim ? textDim : theme::text);
        l.setJustificationType (Justification::centredLeft);
        l.setMinimumHorizontalScale (0.75f);
    }

    /** "Upper: Stage Rhodes". */
    String partName (const SongFiles::Keyboard& k)
    {
        const auto sound = k.soundName();
        return sound.isNotEmpty() ? k.name + ": " + sound : k.name;
    }

    void closeWindowOf (Component& c)
    {
        if (auto* w = c.findParentComponentOfClass<DialogWindow>()) w->exitModalState (0);
    }

    //==============================================================================
    struct ShareBox : public Component
    {
        ShareBox (SongFiles::Song s, const StringArray& notes, const File& folder, std::function<void (const File&)> cb)
            : song (std::move (s)), startIn (folder), done (std::move (cb))
        {
            heading (aboutHead, tr ("SAY SOMETHING ABOUT IT"));
            about.setMultiLine (true, true);
            about.setReturnKeyStartsNewLine (true);
            about.setTextToShowWhenEmpty (tr ("who plays what, where the solo is, what to watch for"), textDim);
            about.setInputRestrictions (600);
            heading (mainHead, tr ("THE PART THAT CARRIES THE SONG"));
            for (int k = 0; k < (int) song.keyboards.size(); ++k) main.addItem (partName (song.keyboards[(size_t) k]), k + 1);
            main.setSelectedId (song.main + 1, dontSendNotification);
            plain (mainHint, true);
            mainHint.setText (tr ("What a player with a single keyboard is offered first."), dontSendNotification);

            StringArray in;
            for (const auto& k : song.keyboards)
            {
                StringArray names;
                for (const auto& p : k.sounds) names.add (p.name.isNotEmpty() ? p.name : tr ("a sound with no name"));
                in.add (k.name + ": " + names.joinIntoString (", "));
            }
            if (! song.song.markers.empty()) in.add (trn ((int) song.song.markers.size(), "{n} part", "{n} parts"));
            for (const auto& c : song.song.charts) in.add (tr ("Chart: {name}", { { "name", c.displayName() } }));
            String text = tr ("In the file") + "\n";
            for (const auto& line : in) text << "  " << line << "\n";
            if (! notes.isEmpty()) text << "\n" << tr ("Good to know") << "\n";
            for (const auto& line : notes) text << "  " << line << "\n";
            text << "\n" << tr ("Whoever opens it needs the same plugins; StageRig says which are missing, and uses a stand-in where it can.");
            what.setMultiLine (true, true);
            what.setReadOnly (true);
            what.setCaretVisible (false);
            what.setFont (FontOptions (13.0f));
            what.setColour (TextEditor::backgroundColourId, bgRow);
            what.setText (text, false);

            save.setColour (TextButton::buttonColourId, accentDim);
            save.onClick = [this] { choose(); };
            cancel.onClick = [this] { closeWindowOf (*this); };
            for (auto* c : std::initializer_list<Component*> { &aboutHead, &about, &what, &save, &cancel }) addAndMakeVisible (c);
            if (song.keyboards.size() > 1) for (auto* c : std::initializer_list<Component*> { &mainHead, &main, &mainHint }) addAndMakeVisible (c);
            setSize (520, song.keyboards.size() > 1 ? 480 : 410);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto buttons = r.removeFromBottom (30);
            save.setBounds (buttons.removeFromRight (roomFor (save, 150, 30)));
            buttons.removeFromRight (8);
            cancel.setBounds (buttons.removeFromRight (90));
            r.removeFromBottom (12);
            aboutHead.setBounds (r.removeFromTop (18));
            about.setBounds (r.removeFromTop (62));
            r.removeFromTop (10);
            if (main.isVisible())
            {
                mainHead.setBounds (r.removeFromTop (18));
                main.setBounds (r.removeFromTop (26));
                mainHint.setBounds (r.removeFromTop (20));
                r.removeFromTop (8);
            }
            what.setBounds (r);
        }

        void choose()
        {
            song.about = about.getText().trim();
            song.main = jmax (0, main.getSelectedId() - 1);
            chooser = std::make_unique<FileChooser> (tr ("Share this song"),
                startIn.getChildFile (File::createLegalFileName (song.song.name.isNotEmpty() ? song.song.name : tr ("Song")) + SongFiles::extension),
                "*" + String (SongFiles::extension));
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                                  [self = SafePointer<ShareBox> (this)] (const FileChooser& fc)
            {
                auto f = fc.getResult();
                if (self == nullptr || f == File()) return;
                if (! f.hasFileExtension (SongFiles::extension)) f = f.getSiblingFile (f.getFileName() + SongFiles::extension);
                String error;
                if (! SongFiles::write (f, self->song, error))
                {
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Share this song"), error);
                    return;
                }
                auto cb = self->done;
                closeWindowOf (*self);
                if (cb) cb (f);
            });
        }

        SongFiles::Song song;
        File startIn;
        std::function<void (const File&)> done;
        Label aboutHead, mainHead, mainHint;
        TextEditor about, what;
        ComboBox main;
        TextButton save { tr ("Save the file...") }, cancel { tr ("Cancel") };
        std::unique_ptr<FileChooser> chooser;
    };

    //==============================================================================
    struct OpenBox : public Component
    {
        OpenBox (Engine& e, SongFiles::Song s, const StringArray& left, const StringArray& standIns, std::function<void (int)> cb)
            : engine (e), song (std::move (s)), added (std::move (cb))
        {
            const auto& inputs = engine.getSetup().inputs;
            const auto suggested = SongFiles::suggest (song, inputs);

            title.setText (song.song.name, dontSendNotification);
            title.setFont (FontOptions (20.0f, Font::bold));
            addAndMakeVisible (title);

            StringArray facts;
            if (song.song.tempoBpm > 0.0) facts.add (tr ("{tempo} BPM", { { "tempo", String (roundToInt (song.song.tempoBpm)) } }));
            if (! song.song.markers.empty()) facts.add (trn ((int) song.song.markers.size(), "{n} part", "{n} parts"));
            for (const auto& c : song.song.charts) facts.add (tr ("Chart: {name}", { { "name", c.displayName() } }));
            String said = facts.joinIntoString ("   ");
            if (song.about.isNotEmpty()) said = song.about + (said.isNotEmpty() ? "\n\n" + said : String());
            if (! left.isEmpty()) said << "\n\n" << tr ("Not on this computer, so it will not play:") << "\n  " << left.joinIntoString ("\n  ");
            if (! standIns.isEmpty()) said << "\n\n" << standIns.joinIntoString ("\n");
            said = said.trimStart();
            about.setMultiLine (true, true);
            about.setReadOnly (true);
            about.setCaretVisible (false);
            about.setFont (FontOptions (13.0f));
            about.setColour (TextEditor::backgroundColourId, bgRow);
            about.setText (said, false);
            if (said.isNotEmpty()) addAndMakeVisible (about);
            aboutLines = jlimit (1, 9, StringArray::fromLines (said).size() + said.length() / 160);

            heading (whereHead, tr ("WHO PLAYS WHAT"));
            addAndMakeVisible (whereHead);
            for (int k = 0; k < (int) song.keyboards.size(); ++k)
            {
                auto* row = rows.add (new Row());
                plain (row->label);
                row->label.setText (partName (song.keyboards[(size_t) k]), dontSendNotification);
                for (int i = 0; i < (int) inputs.size(); ++i)
                    if (inputs[(size_t) i].kind == InputDef::Kind::midi) row->to.addItem (tr ("On {name}", { { "name", inputs[(size_t) i].name } }), i + 2);
                row->to.addItem (tr ("Leave it out"), 1);
                row->to.setSelectedId (suggested.to[(size_t) k] + 2, dontSendNotification);
                row->to.onChange = [this] { update(); };
                addAndMakeVisible (row->label);
                addAndMakeVisible (row->to);
            }

            heading (shareHead, tr ("ONE KEYBOARD FOR TWO PARTS"));
            how.addItem (tr ("Split the keyboard: one part under each hand"), 1);
            how.addItem (tr ("Play one part, leave the other out"), 2);
            how.addItem (tr ("Take turns: step from one part to the other"), 3);
            how.setSelectedId (1, dontSendNotification);
            how.onChange = [this] { update(); };
            plain (hint, true);
            hint.setJustificationType (Justification::topLeft);

            for (auto* l : { &keepLabel, &leftLabel, &splitLabel, &lowOctLabel, &highOctLabel, &pedalLabel }) plain (*l);
            for (int n = 24; n <= 96; ++n) 
            {
                const auto note = MidiMessage::getMidiNoteName (n, true, true, 4);
                split.addItem (n == 60 ? tr ("{note} (middle C)", { { "note", note } }) : note, n + 1);
            }
            split.setSelectedId (61, dontSendNotification);
            for (auto* c : { &lowOct, &highOct })
            {
                for (int o = 2; o >= -2; --o)
                    c->addItem (o == 0 ? tr ("As played") : o > 0 ? trn (o, "{n} octave up", "{n} octaves up") : trn (-o, "{n} octave down", "{n} octaves down"), o + 10);
                c->setSelectedId (10, dontSendNotification);
            }
            pedal.addItem (tr ("Both sides"), 1);
            pedal.addItem (tr ("The left side only"), 2);
            pedal.addItem (tr ("The right side only"), 3);
            pedal.setSelectedId (1, dontSendNotification);
            for (auto* c : { &keep, &leftPart, &split, &lowOct, &highOct, &pedal }) c->onChange = [this] { update(); };

            for (auto* c : std::initializer_list<Component*> { &shareHead, &how, &hint, &keepLabel, &keep, &leftLabel, &leftPart, &splitLabel, &split,
                                                                &lowOctLabel, &lowOct, &highOctLabel, &highOct, &pedalLabel, &pedal }) addChildComponent (c);
            problem.setFont (FontOptions (13.0f));
            problem.setColour (Label::textColourId, amber);
            addAndMakeVisible (problem);
            add.setColour (TextButton::buttonColourId, accentDim);
            add.onClick = [this] { place(); };
            cancel.onClick = [this] { closeWindowOf (*this); };
            addAndMakeVisible (add);
            addAndMakeVisible (cancel);
            update();
        }

        SongFiles::Fit fit() const
        {
            SongFiles::Fit f;
            for (auto* r : rows) f.to.push_back (r->to.getSelectedId() - 2);
            f.share = how.getSelectedId() == 2 ? SongFiles::Share::onePart : how.getSelectedId() == 3 ? SongFiles::Share::turns : SongFiles::Share::split;
            f.keep = jmax (0, keep.getSelectedId() - 1);
            f.lower = leftPart.getSelectedId() - 1;
            f.splitKey = split.getSelectedId() - 1;
            f.lowerOctave = lowOct.getSelectedId() - 10;
            f.upperOctave = highOct.getSelectedId() - 10;
            f.pedal = pedal.getSelectedId() == 2 ? SongFiles::Fit::Pedal::lower : pedal.getSelectedId() == 3 ? SongFiles::Fit::Pedal::upper : SongFiles::Fit::Pedal::both;
            return f;
        }

        void update()
        {
            auto f = fit();
            const auto two = SongFiles::sharing (f);
            const bool shared = two.first >= 0;
            if (two != asked)
            {
                asked = two;
                keep.clear (dontSendNotification);
                leftPart.clear (dontSendNotification);
                if (shared)
                {
                    const int input = f.to[(size_t) two.first];
                    for (int k = 0; k < (int) f.to.size(); ++k)
                        if (f.to[(size_t) k] == input) keep.addItem (partName (song.keyboards[(size_t) k]), k + 1);
                    for (int k : { two.first, two.second }) leftPart.addItem (partName (song.keyboards[(size_t) k]), k + 1);
                    keep.setSelectedId (song.main + 1, dontSendNotification);
                    if (keep.getSelectedId() == 0) keep.setSelectedItemIndex (0, dontSendNotification);
                    leftPart.setSelectedId (SongFiles::lowerOf (song, two.first, two.second) + 1, dontSendNotification);
                }
                f = fit();
            }
            const bool onePart = shared && f.share == SongFiles::Share::onePart, splitting = shared && f.share == SongFiles::Share::split;
            for (auto* c : std::initializer_list<Component*> { &shareHead, &how, &hint }) c->setVisible (shared);
            for (auto* c : std::initializer_list<Component*> { &keepLabel, &keep }) c->setVisible (onePart);
            for (auto* c : std::initializer_list<Component*> { &leftLabel, &leftPart, &splitLabel, &split, &lowOctLabel, &lowOct, &highOctLabel, &highOct, &pedalLabel, &pedal }) c->setVisible (splitting);
            hint.setText (splitting ? tr ("Both sound at once. If a side sits too low or too high to reach, move it by octaves.")
                          : onePart ? tr ("The song has that part alone. The other can be added later by opening the file again.")
                                    : tr ("Every part of the song becomes two, one for each sound, and Next part (a button or a footswitch) goes from one to the other."),
                          dontSendNotification);

            String error;
            SongFiles::Fitted fitted;
            const bool ok = SongFiles::fit (song, f, fitted, error);
            problem.setText (ok ? String() : error, dontSendNotification);
            add.setEnabled (ok);

            const int wanted = 14 + 28 + (about.isVisible() ? aboutLines * 17 + 14 + 10 : 0) + 20 + rows.size() * 32
                             + (shared ? 10 + 20 + 28 + 36 + (splitting ? 5 * 32 : onePart ? 32 : 0) : 0) + 24 + 30 + 14;
            if (getWidth() != 560 || getHeight() != wanted) setSize (560, wanted); else resized();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto buttons = r.removeFromBottom (30);
            add.setBounds (buttons.removeFromRight (roomFor (add, 150, 30)));
            buttons.removeFromRight (8);
            cancel.setBounds (buttons.removeFromRight (90));
            problem.setBounds (r.removeFromBottom (22));
            title.setBounds (r.removeFromTop (28));
            if (about.isVisible()) { about.setBounds (r.removeFromTop (aboutLines * 17 + 14)); r.removeFromTop (10); }
            whereHead.setBounds (r.removeFromTop (20));
            auto line = [&r] (Label& l, ComboBox& c)
            {
                auto row = r.removeFromTop (32).reduced (0, 3);
                c.setBounds (row.removeFromRight (row.getWidth() * 48 / 100));
                l.setBounds (row);
            };
            for (auto* row : rows) line (row->label, row->to);
            if (! how.isVisible()) return;
            r.removeFromTop (10);
            shareHead.setBounds (r.removeFromTop (20));
            how.setBounds (r.removeFromTop (28));
            hint.setBounds (r.removeFromTop (36));
            if (keep.isVisible()) line (keepLabel, keep);
            if (split.isVisible())
            {
                line (leftLabel, leftPart);
                line (splitLabel, split);
                line (lowOctLabel, lowOct);
                line (highOctLabel, highOct);
                line (pedalLabel, pedal);
            }
        }

        void place()
        {
            String error;
            SongFiles::Fitted fitted;
            int index = -1;
            if (SongFiles::fit (song, fit(), fitted, error)) index = SongFiles::place (engine, song, fitted, error);
            if (index < 0) { problem.setText (error, dontSendNotification); return; }
            auto cb = added;
            closeWindowOf (*this);
            if (cb) cb (index);
        }

        struct Row { Label label; ComboBox to; };
        Engine& engine;
        SongFiles::Song song;
        std::function<void (int)> added;
        std::pair<int, int> asked { -2, -2 };
        int aboutLines = 1;
        Label title, whereHead, shareHead, hint, problem;
        Label keepLabel { {}, tr ("The part to play") }, leftLabel { {}, tr ("Under the left hand") }, splitLabel { {}, tr ("The right side starts at") },
              lowOctLabel { {}, tr ("The left side sounds") }, highOctLabel { {}, tr ("The right side sounds") }, pedalLabel { {}, tr ("The sustain pedal holds") };
        TextEditor about;
        OwnedArray<Row> rows;
        ComboBox how, keep, leftPart, split, lowOct, highOct, pedal;
        TextButton add { tr ("Add the song") }, cancel { tr ("Cancel") };
    };
}

void SongFileWindows::share (Engine& engine, int songIndex, const File& settingsFolder, const File& startIn, std::function<void (const File&)> done)
{
    SongFiles::Song song;
    StringArray notes;
    String error;
    if (! SongFiles::take (engine, songIndex, settingsFolder, song, notes, error))
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("Share this song"), error);
        return;
    }
    const auto name = song.song.name;
    launchDialog (new ShareBox (std::move (song), notes, startIn, std::move (done)), tr ("Share \"{name}\"", { { "name", name } }), 0, 0, false);
}

std::unique_ptr<Component> SongFileWindows::openContent (Engine& engine, const SongFiles::Song& song, const StringArray& left, const StringArray& standIns, std::function<void (int)> added)
{
    return std::make_unique<OpenBox> (engine, song, left, standIns, std::move (added));
}

void SongFileWindows::open (Engine& engine, const File& file, const File& settingsFolder, std::function<void (int)> added)
{
    SongFiles::Song song;
    StringArray left, standIns;
    String error;
    if (! SongFiles::read (file, settingsFolder, engine.getPluginHost(), song, left, error, &standIns))
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Open a song file"), error);
        return;
    }
    launchDialog (openContent (engine, song, left, standIns, std::move (added)).release(), tr ("Add a song"), 0, 0, false);
}

} // namespace perf
