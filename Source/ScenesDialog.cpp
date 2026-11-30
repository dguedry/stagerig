#include "ScenesDialog.h"
#include "SectionActions.h"
#include "Theme.h"
#include "TimeText.h"
#include <memory>
#include <vector>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;

    class ScenesComponent : public Component,
                            private Timer
    {
    public:
        ScenesComponent (Engine& e, int song, std::function<void()> ch)
            : engine (e), songIndex (song), changed (std::move (ch))
        {
            addAndMakeVisible (intro);
            intro.setColour (Label::textColourId, textDim);
            intro.setFont (FontOptions (12.5f));
            intro.setJustificationType (Justification::topLeft);
            intro.setMinimumHorizontalScale (1.0f);

            addAndMakeVisible (viewport);
            viewport.setViewedComponent (&list, false);
            viewport.setScrollBarsShown (true, false);

            addAndMakeVisible (addBtn);
            addBtn.setColour (TextButton::buttonColourId, accentDim);
            addBtn.setTooltip ("A new part at the end: what every keyboard plays right now -- its sound, each instrument on or off and at its level");
            addBtn.onClick = [this]
            {
                engine.addScene (songIndex, {});
                tell();
                MessageManager::callAsync ([self = SafePointer<ScenesComponent> (this)] { if (self != nullptr) self->rebuild(); });
            };

            addAndMakeVisible (empty);
            empty.setColour (Label::textColourId, textDim);
            empty.setJustificationType (Justification::centred);

            addAndMakeVisible (pcPicks);
            pcPicks.setTooltip ("On: while a song with parts is in play, a keyboard's patch buttons go to its parts -- 1 the first, 2 the second -- "
                                "whatever song is up, and the same buttons work in every song (Gig Performer's setlist mode). "
                                "Off: a program change picks the keyboard's own sound, as a synth does. The same switch is under Options.");
            pcPicks.setToggleState (engine.getSetup().programChangesPickScenes, dontSendNotification);
            pcPicks.onClick = [this] { engine.setProgramChangesPickScenes (pcPicks.getToggleState()); tell(); };

            rebuild();
            startTimerHz (4);
        }

        void rebuild()
        {
            rows.clear();
            const auto* sg = song();
            if (sg == nullptr) return;
            byHand = sg->isPlayedByHand();
            const int current = engine.currentSongIndex() == songIndex ? (byHand ? engine.getScene() : -1) : -1;
            for (int i = 0; i < (int) sg->markers.size(); ++i)
            {
                auto row = std::make_unique<Row> (*this, i, sg->markers[(size_t) i], byHand, i == current);
                list.addAndMakeVisible (row.get());
                rows.push_back (std::move (row));
            }
            intro.setText (byHand
                ? String ("A part is a section of the song -- intro, verse, chorus, solo -- and what every keyboard plays in it: "
                          "its sound, each instrument on or off and at its level, plus a backing-track part muted, an effect, or a cue you add under Actions. "
                          "Set the sounds up for the first part and press + Add part; set them for the next part and add another. "
                          "Entering the song enters the first part. Next part on the songs panel, a footswitch and the tablet step through them; Go goes straight to one.")
                : String ("This song has a backing track, so its parts are the track's sections, and the track enters them as it plays: "
                          "Next, a footswitch or the tablet goes to the next one when the current one ends. "
                          "Mark where each starts on the timeline under Backing track...; here you name them and say what happens in each."),
                dontSendNotification);
            empty.setText (byHand ? "No parts yet. Set every keyboard's sound for the first part of the song, then press + Add part."
                                  : "No sections yet. Under Backing track..., double-click the timeline where each part of the song starts.",
                           dontSendNotification);
            empty.setVisible (rows.empty());
            addBtn.setVisible (byHand);
            lastCount = (int) sg->markers.size();
            lastCurrent = current;
            resized();
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            intro.setBounds (r.removeFromTop (74));
            r.removeFromTop (6);
            auto bottom = r.removeFromBottom (28);
            r.removeFromBottom (8);
            addBtn.setBounds (bottom.removeFromLeft (130));
            bottom.removeFromLeft (16);
            pcPicks.setBounds (bottom);
            if (rows.empty())
            {
                empty.setBounds (r.removeFromTop (60));
                viewport.setBounds (r);
                list.setSize (jmax (1, viewport.getMaximumVisibleWidth()), 1);
                return;
            }
            viewport.setBounds (r);
            const int w = viewport.getMaximumVisibleWidth();
            list.setSize (jmax (1, w), (int) rows.size() * 34);
            int y = 0;
            for (auto& row : rows) { row->setBounds (0, y, w, 30); y += 34; }
        }

    private:
        struct Row : public Component
        {
            Row (ScenesComponent& o, int i, const MarkerDef& m, bool hand, bool current) : owner (o), index (i), byHand (hand), isCurrent (current)
            {
                addAndMakeVisible (num);
                num.setText (String (i + 1) + ".", dontSendNotification);
                num.setColour (Label::textColourId, current ? Colours::white : textDim);
                addAndMakeVisible (name);
                name.setText (m.name, dontSendNotification);
                name.setEditable (true);
                name.setTooltip ("Click to rename");
                name.setFont (FontOptions (14.0f, current ? Font::bold : Font::plain));
                name.onTextChange = [this] { owner.update (index, [this] (MarkerDef& d) { d.name = name.getText().trim(); }); };

                addAndMakeVisible (go);
                go.setTooltip (byHand ? "Go to this part now" : "Go here when the current section ends (while the track plays), or start Play here");
                go.onClick = [this] { owner.go (index); };
                addAndMakeVisible (actions);
                actions.setButtonText (m.actions.empty() ? "Actions..." : String ((int) m.actions.size()) + (m.actions.size() == 1 ? " action..." : " actions..."));
                actions.setTooltip ("What happens on going here: each keyboard's sound and instruments, a backing-track part muted, an effect bypassed, a cue to the lights");
                actions.onClick = [this] { owner.editActions (index); };
                addAndMakeVisible (remove);
                remove.setTooltip (byHand ? "Remove this part" : "Remove this section (the music is untouched)");
                remove.onClick = [this] { owner.removeAt (index); };
                if (byHand)
                {
                    addAndMakeVisible (capture);
                    capture.setTooltip ("This part becomes what every keyboard plays right now: its sound, each instrument on or off and at its level. Its other actions stay.");
                    capture.onClick = [this] { owner.capture (index); };
                    addAndMakeVisible (up);
                    up.setTooltip ("Move this part up");
                    up.setEnabled (index > 0);
                    up.onClick = [this] { owner.move (index, index - 1); };
                }
                else
                {
                    addAndMakeVisible (time);
                    time.setText (clockText (m.seconds, 1), dontSendNotification);
                    time.setColour (Label::textColourId, textDim);
                    time.setJustificationType (Justification::centredRight);
                    time.setTooltip ("Where it starts in the track; move it on the timeline under Backing track...");
                    if (m.vamp) time.setText (time.getText() + "  vamp", dontSendNotification);
                }
            }
            void paint (Graphics& g) override
            {
                g.setColour (isCurrent ? amberDim : bgRow);
                g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (6, 2);
                num.setBounds (r.removeFromLeft (28));
                remove.setBounds (r.removeFromRight (28));   r.removeFromRight (6);
                go.setBounds (r.removeFromRight (44));       r.removeFromRight (6);
                actions.setBounds (r.removeFromRight (96));  r.removeFromRight (6);
                if (byHand)
                {
                    capture.setBounds (r.removeFromRight (76));  r.removeFromRight (6);
                    up.setBounds (r.removeFromRight (28));       r.removeFromRight (6);
                }
                else
                {
                    time.setBounds (r.removeFromRight (100));    r.removeFromRight (6);
                }
                name.setBounds (r);
            }
            ScenesComponent& owner;
            int index;
            bool byHand, isCurrent;
            Label num, name, time;
            TextButton go { "Go" }, actions, remove { "X" }, capture { "Capture" }, up { "^" };
        };

        const SongDef* song() const
        {
            const auto& songs = engine.getSongs();
            return songIndex >= 0 && songIndex < (int) songs.size() ? &songs[(size_t) songIndex] : nullptr;
        }

        void tell() { if (changed) changed(); }
        void later() { MessageManager::callAsync ([self = SafePointer<ScenesComponent> (this)] { if (self != nullptr) self->rebuild(); }); }

        void update (int index, std::function<void (MarkerDef&)> change)
        {
            const auto* sg = song();
            if (sg == nullptr || index < 0 || index >= (int) sg->markers.size()) return;
            auto m = sg->markers;
            change (m[(size_t) index]);
            engine.setSongMarkers (songIndex, m);
            tell();
        }

        void removeAt (int index)
        {
            const auto* sg = song();
            if (sg == nullptr || index < 0 || index >= (int) sg->markers.size()) return;
            auto m = sg->markers;
            m.erase (m.begin() + index);
            engine.setSongMarkers (songIndex, m);
            tell();
            later();
        }

        void capture (int index) { engine.captureScene (songIndex, index); tell(); later(); }
        void move (int from, int to) { engine.moveScene (songIndex, from, to); tell(); later(); }

        void go (int index)
        {
            if (byHand)
            {
                if (engine.currentSongIndex() != songIndex) engine.selectSong (songIndex, index);   // straight to that scene
                else engine.selectScene (index);
                later();
                return;
            }
            if (engine.getTrackSong() != songIndex) return;
            const auto* sg = song();
            if (sg == nullptr || index < 0 || index >= (int) sg->markers.size()) return;
            // The player's sections may begin with an implicit one before the first marker: find it by time.
            for (int s = 0; s < engine.getTrackSectionCount(); ++s)
                if (std::abs (engine.getTrackSectionStart (s) - sg->markers[(size_t) index].seconds) < 0.001)
                    { engine.queueTrackSection (s); return; }
        }

        void editActions (int index)
        {
            SafePointer<ScenesComponent> self (this);
            showSectionActions (engine, songIndex, index, [self] { if (self != nullptr) { self->tell(); self->rebuild(); } });
        }

        // Changed elsewhere -- the tablet added one, a footswitch stepped: the list follows.
        void timerCallback() override
        {
            const auto* sg = song();
            if (sg == nullptr) return;
            const int current = engine.currentSongIndex() == songIndex && sg->isPlayedByHand() ? engine.getScene() : -1;
            if ((int) sg->markers.size() != lastCount || current != lastCurrent || sg->isPlayedByHand() != byHand) rebuild();
            pcPicks.setToggleState (engine.getSetup().programChangesPickScenes, dontSendNotification);     // Options may have switched it
        }

        Engine& engine;
        const int songIndex;
        std::function<void()> changed;
        bool byHand = true;
        int lastCount = -1, lastCurrent = -2;
        Label intro, empty;
        Viewport viewport;
        Component list;
        TextButton addBtn { "+ Add part" };
        ToggleButton pcPicks { "The keyboards' program changes pick the part" };
        std::vector<std::unique_ptr<Row>> rows;
    };
}

namespace
{
    /** Not modal: the point is to set the keyboards up in the main window and
        press + Add scene here, over and over. Escape closes it. */
    class ScenesWindow : public DocumentWindow
    {
    public:
        ScenesWindow (const String& title, Component* content, int w, int h)
            : DocumentWindow (windowTitle (title), bgPanel, DocumentWindow::allButtons)
        {
            content->setSize (w, h);
            setContentOwned (content, true);
            setUsingNativeTitleBar (true);
            setResizable (true, true);
            setResizeLimits (520, 260, 10000, 10000);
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
}

void showScenesDialog (Engine& engine, int songIndex, std::function<void()> changed)
{
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto& sg = songs[(size_t) songIndex];
    auto* content = new ScenesComponent (engine, songIndex, std::move (changed));
    const int height = 12 + 74 + 6 + jmax (60, (int) sg.markers.size() * 34) + 8 + 28 + 12;
    new ScenesWindow ("Parts: " + (sg.name.isNotEmpty() ? sg.name : String ("this song")), content, 680, jlimit (300, 720, height + 40));   // deletes itself when closed
}

} // namespace perf
