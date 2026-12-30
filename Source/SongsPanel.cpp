#include "SongsPanel.h"
#include "FitRow.h"
#include "I18n.h"
#include "OpenOutside.h"
#include "TimeText.h"
#include "Theme.h"
#include "LearnWindow.h"
#include "Confirm.h"
#include "Charts.h"
#include "Notation.h"
#include "MidiFx.h"
#include "GmSynth.h"
#include "GmMixer.h"
#include "MidiEditor.h"
#include "TrackTimeline.h"
#include "TempoDetect.h"
#include "ChartViewer.h"
#include "SectionActions.h"
#include <thread>
#include "PatchDialog.h"
#include "SongFileWindows.h"
#include <cmath>
#include <map>

namespace perf
{

using namespace juce;

namespace
{
    using perf::theme::accent; using perf::theme::accentDim; using perf::theme::amber; using perf::theme::amberDim; using perf::theme::textDim;
    const Colour bgPanel = perf::theme::bgPane, bgRow = perf::theme::bgPaneRow;   // set into the ground, not raised from it
}

//==============================================================================
SongsPanel::SongsPanel (Engine& e) : engine (e)
{
    for (auto* l : { &songsHeader, &setHeader })
    {
        addAndMakeVisible (l);
        l->setColour (Label::textColourId, textDim);
        l->setFont (FontOptions (11.0f));
    }

    /* Find a song by name, notes, or what it loads: a list of hundreds is no
       use to scroll on a stand. Escape clears it. */
    addAndMakeVisible (findBox);
    findBox.setTextToShowWhenEmpty (tr ("Find a song  (name, notes, sound)"), textDim);
    findBox.setFont (FontOptions (12.0f));
    findBox.setColour (TextEditor::backgroundColourId, bgRow);
    findBox.onTextChange = [this] { refresh(); };
    findBox.onEscapeKey = [this] { findBox.clear(); refresh(); };

    addAndMakeVisible (filesBtn);
    filesBtn.setTooltip (tr ("A song as a file of its own, its sounds and charts in it: save the selected one to give to another player, or open one you were given. "
                         "A song file can also be dropped on this list."));
    filesBtn.onClick = [this] { showFilesMenu(); };

    songsList.setModel (&songsModel);
    setList.setModel (&setModel);
    for (ListBox* b : { &songsList, static_cast<ListBox*> (&setList) })
    {
        addAndMakeVisible (b);
        b->setRowHeight (34);          // two lines: the name, and what it loads
        b->setColour (ListBox::backgroundColourId, bgRow);
    }

    addAndMakeVisible (addBtn);
    addBtn.setTooltip (tr ("A new song that stores what is loaded now"));
    addBtn.onClick = [this] { addSong(); };

    addAndMakeVisible (removeBtn);
    removeBtn.setTooltip (tr ("Delete the selected song, and take it out of every set list that used it"));
    removeBtn.onClick = [this] { removeSong(); };

    addAndMakeVisible (captureBtn);
    captureBtn.setColour (TextButton::buttonColourId, accentDim);
    captureBtn.setTooltip (tr ("Capture stores in this song what each keyboard is playing now, plus the tempo and transpose. "
                           "This is how you change which sounds a song loads: select it, change the sounds, then press this."));
    captureBtn.onClick = [this] { captureIntoSelectedSong(); };

    addAndMakeVisible (editBtn);
    editBtn.setTooltip (tr ("Name, stage notes and tempo for this song"));
    editBtn.onClick = [this] { editSelectedSong(); };

    addAndMakeVisible (chartBtn);
    chartBtn.setTooltip (tr ("The song's sheet music, for the stand: open one, write a chord chart, or attach a PDF, an image, "
                         "a text chart, a ChordPro file, written music as MusicXML or a Guitar Pro file (both drawn in the song's key). Or drop a file on the song."));
    chartBtn.onClick = [this] { showChartMenu(); };
    addAndMakeVisible (keyBtn);
    keyBtn.setTooltip (tr ("The song's key: the key it is written in, the key it is played in tonight, and whether that moves "
                       "the keyboards or the chord chart. The Scale and Run effects play in the key that sounds."));
    keyBtn.onClick = [this] { showKeyBox(); };
    addAndMakeVisible (songBtn);
    songBtn.setTooltip (tr ("This song's parts -- verse, chorus, solo -- and what every keyboard plays in each; and its backing track, "
                        "if it has one: audio and MIDI files, count-in, click and tempo, with the parts on a timeline. Or drop files on the song."));
    songBtn.onClick = [this] { if (selectedSong >= 0) showSongWindow (selectedSong); };

    addAndMakeVisible (loopBtn);
    loopBtn.setTooltip (tr ("Loop a passage on the selected keyboard: press to record, press again to play it round (whole bars at the rig's tempo), "
                        "press to stop, press to play again. Right-click clears. A pedal can do the same (Controls, Everywhere)."));
    loopBtn.onClick = [this]
    {
        const int input = selectedInputProvider ? selectedInputProvider() : 0;
        engine.loopPedal (input);
        refreshLoopButton();
    };
    addAndMakeVisible (playBtn);
    playBtn.setTooltip (tr ("Start or stop the backing track of the song in play, after its count-in. "
                        "A pedal can do the same (Controls, Everywhere)."));
    playBtn.onClick = [this] { engine.toggleTrack(); refreshTransport(); };
    addAndMakeVisible (nextBtn);
    nextBtn.setTooltip (tr ("Releases a vamp at the end of its pass, or goes to the next part: played by hand, at once; with a backing track, "
                        "at the end of the part, the next bar or the next beat, as the song's window sets. A pedal can do the same (Controls, Everywhere)."));
    nextBtn.onClick = [this] { engine.advanceTrack(); refreshTransport(); };
    addAndMakeVisible (trackLabel);
    trackLabel.setFont (FontOptions (12.0f));
    trackLabel.setColour (Label::textColourId, textDim);

    addAndMakeVisible (toSetBtn);
    toSetBtn.setTooltip (tr ("Put the selected song at the end of the set list"));
    toSetBtn.onClick = [this] { addToSet(); };

    addAndMakeVisible (fromSetBtn);
    fromSetBtn.setTooltip (tr ("Take this song out of the set list. The song itself is kept."));
    fromSetBtn.onClick = [this] { removeFromSet(); };

    addAndMakeVisible (songUpBtn);
    songUpBtn.setTooltip (tr ("Move this song up the list. Set lists keep their own order."));
    songUpBtn.onClick = [this] { moveSongInList (-1); };
    addAndMakeVisible (songDownBtn);
    songDownBtn.setTooltip (tr ("Move this song down the list"));
    songDownBtn.onClick = [this] { moveSongInList (1); };

    addAndMakeVisible (upBtn);
    upBtn.setTooltip (tr ("Move this song earlier in the set list"));
    upBtn.onClick = [this] { moveInSet (-1); };
    addAndMakeVisible (downBtn);
    downBtn.setTooltip (tr ("Move this song later in the set list"));
    downBtn.onClick = [this] { moveInSet (1); };

    addAndMakeVisible (setBtn);
    setBtn.setTooltip (tr ("Choose which set list you are playing, or make a new one"));
    setBtn.onClick = [this] { showSetMenu(); };

    addAndMakeVisible (footBtn);
    footBtn.setTooltip (tr ("Every pedal and button job in one list: the set list, the backing track, the tempo, the loop, the outputs' volume, each keyboard's sounds and pages"));
    footBtn.onClick = [this] { if (onShowPedals) onShowPedals(); };

    /* The set can move without anyone touching this panel -- a footswitch, the
       tablet, a program change. Polling rather than listening keeps this panel
       out of the Engine's listener list, which is already long, and ten times a
       second is plenty for a list of songs. */
    addAndMakeVisible (prevSongBtn);
    prevSongBtn.setTooltip (tr ("The song before this one in the set list"));
    prevSongBtn.onClick = [this] { if (! alreadyGoing (engine.currentSongIndex())) { engine.previousSong(); refresh(); } };
    addAndMakeVisible (nextSongBtn);
    nextSongBtn.setTooltip (tr ("The next song in the set list, as a pedal set to Next song does"));
    nextSongBtn.onClick = [this] { if (! alreadyGoing (engine.currentSongIndex())) { engine.nextSong(); refresh(); } };
    // Let go of, not pressed: a song picked up to be dragged is not played
    songsList.setRowSelectedOnMouseDown (false);
    setList.setRowSelectedOnMouseDown (false);

    startTimerHz (10);
    refresh();
}

SongsPanel::~SongsPanel()
{
    songsList.setModel (nullptr);
    setList.setModel (nullptr);
}

//==============================================================================
File SongsPanel::songFilesFolder() const
{
    if (settings != nullptr)
        if (const File f (settings->getValue ("songFilesFolder")); f.isDirectory()) return f;
    return File::getSpecialLocation (File::userHomeDirectory);
}

void SongsPanel::rememberSongFilesFolder (const Array<File>& picked)
{
    if (settings != nullptr && ! picked.isEmpty())
        settings->setValue ("songFilesFolder", picked.getFirst().getParentDirectory().getFullPathName());
}

void SongsPanel::paint (Graphics& g)
{
    g.setColour (bgPanel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
}

void SongsPanel::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (! scroll.wheel (w)) Component::mouseWheelMove (e, w);
}

void SongsPanel::resized()
{
    // Too short a window for all of it: the column scrolls, with three songs in the list and five in the set list
    auto r = scroll.area (554).reduced (6);

    auto top = r.removeFromTop (24);
    const int third = top.getWidth() / 3;
    setBtn.setBounds (top.removeFromLeft (third + 10).reduced (1, 0));
    footBtn.setBounds (top.removeFromLeft (third + 24).reduced (1, 0));
    loopBtn.setBounds (top.reduced (1, 0));
    fitRow ({ &setBtn, &footBtn, &loopBtn });
    r.removeFromTop (4);
    auto transport = r.removeFromTop (24);
    // Room for "Next part" on one line, and for longer words in another language.
    const auto wide = [] (TextButton& b, int least) { return jmax (least, b.getBestWidthForHeight (24) - 24 + 14); };
    playBtn.setBounds (transport.removeFromLeft (wide (playBtn, 46)).reduced (1, 0));
    // Measured as "Next part", the longer of what it says, so the row stays put when that changes.
    TextButton longest (tr ("Next part"));
    longest.setLookAndFeel (&getLookAndFeel());
    nextBtn.setBounds (transport.removeFromLeft (jmax (wide (nextBtn, 72), wide (longest, 72))).reduced (1, 0));
    longest.setLookAndFeel (nullptr);
    transport.removeFromLeft (4);
    /* The row under Play is always there, so the songs and the set list stay put when a
       song with parts comes up: its numbered part buttons, or, without any, the line that
       says where the song is, given the panel's whole width. */
    r.removeFromTop (3);
    auto strip = r.removeFromTop (22);
    if (! sceneButtons.empty())
    {
        // Numbered, so ten fit in the panel's width; the name is the tooltip and the label above.
        trackLabel.setBounds (transport);
        const int w = jmax (22, strip.getWidth() / (int) sceneButtons.size());
        for (auto& b : sceneButtons) b->setBounds (strip.removeFromLeft (w).reduced (1, 0));
    }
    else
        trackLabel.setBounds (strip);
    r.removeFromTop (6);

    // The set list is what you play from, so it gets the larger half.
    auto songsArea = r.removeFromTop (r.getHeight() * 45 / 100);
    r.removeFromTop (6);

    songsHeader.setBounds (songsArea.removeFromTop (14));
    auto findRow = songsArea.removeFromTop (22);
    filesBtn.setBounds (findRow.removeFromRight (wide (filesBtn, 64)));
    findRow.removeFromRight (4);
    findBox.setBounds (findRow);
    songsArea.removeFromTop (3);
    auto partsRow = songsArea.removeFromBottom (26);
    songsArea.removeFromBottom (2);
    auto songFiles = songsArea.removeFromBottom (26);
    songsArea.removeFromBottom (2);
    auto songButtons = songsArea.removeFromBottom (26);
    songsArea.removeFromBottom (4);
    auto songMoveCol = songsArea.removeFromRight (28);
    songUpBtn.setBounds (songMoveCol.removeFromTop (26).reduced (1));
    songMoveCol.removeFromTop (2);
    songDownBtn.setBounds (songMoveCol.removeFromTop (26).reduced (1));
    songsArea.removeFromRight (4);
    songsList.setBounds (songsArea);

    addBtn.setBounds (songButtons.removeFromLeft (songButtons.getWidth() * 40 / 100).reduced (1, 0));
    editBtn.setBounds (songButtons.removeFromLeft (songButtons.getWidth() / 2).reduced (1, 0));
    removeBtn.setBounds (songButtons.reduced (1, 0));
    fitRow ({ &addBtn, &editBtn, &removeBtn });
    captureBtn.setBounds (songFiles.removeFromLeft (songFiles.getWidth() * 40 / 100).reduced (1, 0));
    chartBtn.setBounds (songFiles.removeFromLeft (songFiles.getWidth() / 2).reduced (1, 0));
    keyBtn.setBounds (songFiles.reduced (1, 0));
    fitRow ({ &captureBtn, &chartBtn, &keyBtn });
    songBtn.setBounds (partsRow.reduced (1, 0));

    setHeader.setBounds (r.removeFromTop (14));
    auto stepRow = r.removeFromTop (26);
    prevSongBtn.setBounds (stepRow.removeFromLeft (stepRow.getWidth() / 2).reduced (1, 0));
    nextSongBtn.setBounds (stepRow.reduced (1, 0));
    fitRow ({ &prevSongBtn, &nextSongBtn });
    r.removeFromTop (3);
    auto setButtons = r.removeFromBottom (26);
    r.removeFromBottom (4);
    auto moveCol = r.removeFromRight (28);
    upBtn.setBounds (moveCol.removeFromTop (26).reduced (1));
    moveCol.removeFromTop (2);
    downBtn.setBounds (moveCol.removeFromTop (26).reduced (1));
    r.removeFromRight (4);
    setList.setBounds (r);

    toSetBtn.setBounds (setButtons.removeFromLeft (setButtons.getWidth() * 60 / 100).reduced (1, 0));
    fromSetBtn.setBounds (setButtons.reduced (1, 0));
    fitRow ({ &toSetBtn, &fromSetBtn });
    keepChosenInView();
}

//==============================================================================
void SongsPanel::refresh()
{
    const auto& songs = engine.getSongs();
    const auto& sets  = engine.getSets();
    const int set = engine.getCurrentSet();

    const auto query = findBox.getText().trim();
    shownSongs.clear();
    for (int i = 0; i < (int) songs.size(); ++i)
        if (songMatches (songs[(size_t) i], query)) shownSongs.push_back (i);
    songsHeader.setText (songs.empty() ? tr ("SONGS  (none yet: + New song stores what is playing)")
                       : query.isEmpty() ? tr ("SONGS  ({count})", { { "count", String ((int) songs.size()) } })
                                         : tr ("SONGS  ({count} of {total} match)", { { "count", String ((int) shownSongs.size()) }, { "total", String ((int) songs.size()) } }),
                         dontSendNotification);

    if (set >= 0 && set < (int) sets.size())
    {
        const auto& st = sets[(size_t) set];
        setHeader.setText (tr ("SET LIST: {name}  ({count})", { { "name", i18n::upper (st.name) }, { "count", String ((int) st.songs.size()) } }), dontSendNotification);
    }
    else
    {
        setHeader.setText (sets.empty() ? tr ("SET LIST  (none yet: Set list... > New set list...)") : tr ("SET LIST  (none chosen: pick one under Set list...)"), dontSendNotification);
    }

    /* The song that comes up -- at the start, from a footswitch, the tablet --
       is the chosen one too: its row is the lit one, and Edit..., Chart...
       and Capture beside it acted on another, or were dimmed. */
    if (const int up = engine.currentSongIndex(); up >= 0 && up < (int) songs.size()
                                                  && (up != songLastUp || selectedSong < 0 || selectedSong >= (int) songs.size()))
        selectedSong = up;
    songLastUp = engine.currentSongIndex();
    // Another set list is up, or this one got shorter: no row of it is chosen until one is.
    if (set != setShown || (set >= 0 && set < (int) sets.size() && selectedInSet >= (int) sets[(size_t) set].songs.size()))
    {
        setShown = set;
        selectedInSet = -1;
        setList.deselectAllRows();
    }
    // The show moved on -- a pedal, the tablet -- and the chosen row with it.
    if (const int at = engine.getCurrentSongInSet(); at != setPosLastUp)
    {
        setPosLastUp = at;
        if (at >= 0 && selectedInSet != at) { selectedInSet = at; }
    }
    const bool haveSong = selectedSong >= 0 && selectedSong < (int) songs.size();
    const bool haveSet  = set >= 0 && set < (int) sets.size();
    removeBtn.setEnabled (haveSong);
    captureBtn.setEnabled (haveSong);
    editBtn.setEnabled (haveSong);
    chartBtn.setEnabled (haveSong);
    keyBtn.setEnabled (haveSong);
    keyBtn.setButtonText (haveSong ? keyButtonText (songs[(size_t) selectedSong]) : String (tr ("Key...")));
    songBtn.setEnabled (haveSong);
    toSetBtn.setEnabled (haveSong && haveSet);
    toSetBtn.setTooltip (haveSet ? tr ("Put the selected song at the end of the set list") : tr ("Make or choose a set list first (Set list...)"));
    fromSetBtn.setEnabled (haveSet && selectedInSet >= 0);
    // Not while the list is a search's: the song it would trade places with may not be in it
    songUpBtn.setEnabled (haveSong && query.isEmpty() && selectedSong > 0);
    songDownBtn.setEnabled (haveSong && query.isEmpty() && selectedSong < (int) songs.size() - 1);
    prevSongBtn.setEnabled (haveSet && (engine.getCurrentSongInSet() > 0 || (engine.getCurrentSongInSet() < 0 && engine.nextInSet() > 0)));
    nextSongBtn.setEnabled (haveSet && engine.nextInSet() >= 0);
    captureBtn.setButtonText (partToCapture() >= 0 ? tr ("Capture part") : tr ("Capture"));
    upBtn.setEnabled (haveSet && selectedInSet > 0);
    downBtn.setEnabled (haveSet && selectedInSet >= 0
                        && selectedInSet < (int) sets[(size_t) set].songs.size() - 1);

    songsList.updateContent();
    setList.updateContent();
    // The selection follows the song, not the row, as the find box changes what the rows are.
    if (const int row = rowOfSong (selectedSong); row != songsList.getSelectedRow())
    {
        if (row >= 0) songsList.selectRow (row, true);
        else songsList.deselectAllRows();
    }
    /* The chosen song is kept in view: when another is chosen -- here, from a footswitch, from the tablet -- the
       list moves to it. Only then, so that scrolling the list to look for something is not undone. */
    if (selectedInSet != setList.getSelectedRow())
    {
        if (selectedInSet >= 0) setList.selectRow (selectedInSet, true);
        else setList.deselectAllRows();
    }
    keepChosenInView();
    songsList.repaint();
    setList.repaint();
}

void SongsPanel::keepChosenInView()
{
    /* Not before the lists have a size: a list with no height reckons the row to be below it and moves down a
       row, which at the start hid the first song. It is done when they are laid out (resized). */
    if (songsList.getHeight() > songsList.getRowHeight() && selectedSong != songLastInView)
    {
        songLastInView = selectedSong;
        if (const int row = rowOfSong (selectedSong); row >= 0) songsList.scrollToEnsureRowIsOnscreen (row);
    }
    const int set = engine.getCurrentSet(), pos = engine.getCurrentSongInSet();
    if (setList.getHeight() > setList.getRowHeight() && (pos != setPosLastInView || set != setLastInView))
    {
        setPosLastInView = pos; setLastInView = set;
        if (pos >= 0) setList.scrollToEnsureRowIsOnscreen (pos);
    }
}

int SongsPanel::rowOfSong (int songIndex) const
{
    for (int r = 0; r < (int) shownSongs.size(); ++r)
        if (shownSongs[(size_t) r] == songIndex) return r;
    return -1;
}

bool SongsPanel::songMatches (const SongDef& sg, const String& query) const
{
    if (query.isEmpty()) return true;
    if (sg.name.containsIgnoreCase (query) || sg.notes.containsIgnoreCase (query)) return true;
    // What it loads, too: "kontakt" or "002" is how you find a song you cannot name.
    const auto& inputs = engine.getSetup().inputs;
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        const int prog = sg.programFor (i);
        if (prog < 0 || prog >= (int) inputs[(size_t) i].programs.size()) continue;
        if (String (prog).paddedLeft ('0', 3).contains (query)) return true;
        const auto& p = inputs[(size_t) i].programs[(size_t) prog];
        if (p.name.containsIgnoreCase (query)) return true;
        // The plugins inside the sound: a song on "Grand Piano" is found by "kontakt".
        const auto pluginMatches = [&query] (const juce::PluginDescription& d)
        {
            return d.name.containsIgnoreCase (query) || d.manufacturerName.containsIgnoreCase (query);
        };
        for (const auto& s : p.slots)
        {
            if (s.kind == SlotDef::Kind::plugin && pluginMatches (s.plugin)) return true;
            if (s.soundName.containsIgnoreCase (query)) return true;
            for (const auto& e : s.effects)
                if (e.kind == EffectDef::Kind::plugin && pluginMatches (e.plugin)) return true;
        }
        for (const auto& e : p.effects)
            if (e.kind == EffectDef::Kind::plugin && pluginMatches (e.plugin)) return true;
    }
    return false;
}

void SongsPanel::refreshLoopButton()
{
    const int input = selectedInputProvider ? selectedInputProvider() : 0;
    const auto st = engine.getLoopState (input);
    const int bars = engine.getLoopBars (input);
    loopBtn.setButtonText (st == Engine::LoopState::recording ? tr ("Rec...") : st == Engine::LoopState::playing ? String (bars) + (bars == 1 ? tr (" bar") : tr (" bars"))
                         : st == Engine::LoopState::stopped ? tr ("Loop >") : tr ("Loop"));
    loopBtn.setColour (TextButton::buttonColourId, st == Engine::LoopState::recording ? Colour (0xffa3282d)
                                                 : st == Engine::LoopState::playing ? amberDim : getLookAndFeel().findColour (TextButton::buttonColourId));
}

void SongsPanel::showLoopMenu()
{
    const int input = selectedInputProvider ? selectedInputProvider() : 0;
    PopupMenu m;
    m.addItem (1, tr ("Stop the loop"), engine.getLoopState (input) == Engine::LoopState::playing);
    m.addItem (2, tr ("Clear the loop"), engine.getLoopState (input) != Engine::LoopState::empty);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (loopBtn), [this, input] (int r)
    {
        if (r == 1) engine.loopStop (input);
        else if (r == 2) engine.loopClear (input);
        refreshLoopButton();
    });
}

void SongsPanel::timerCallback()
{
    refreshLoopButton();
    offerChartFromCopiedChords();
    /* Follow the set moving under us. Only the highlight and the headers can
       change without a click here, so this is cheap. */
    static int lastSet = -2, lastPos = -2, lastSongs = -1, lastSets = -1, lastPlaying = -2;
    const int set = engine.getCurrentSet(), pos = engine.getCurrentSongInSet(), playing = engine.currentSongIndex();
    const int nSongs = (int) engine.getSongs().size(), nSets = (int) engine.getSets().size();
    if (set != lastSet || pos != lastPos || nSongs != lastSongs || nSets != lastSets || playing != lastPlaying)
    {
        lastSet = set; lastPos = pos; lastSongs = nSongs; lastSets = nSets; lastPlaying = playing;
        refresh();
    }
    refreshTransport();
}

void SongsPanel::refreshSceneStrip()
{
    /* A button per part: a song played by hand changes part at once; one
       with a backing track goes there as the song says (the end of the part,
       the next bar or beat), and while stopped, there is where Play starts. */
    const auto& songs = engine.getSongs();
    const bool track = engine.hasTrack();
    const int song = track ? engine.getTrackSong() : engine.currentSongIndex();
    const int count = track ? engine.getTrackSectionCount() : engine.getSceneCount();
    const bool show = count > (track ? 1 : 0) && song >= 0 && song < (int) songs.size();
    if ((show ? song : -1) != sceneStripSong || (show ? count : 0) != sceneStripCount)
    {
        sceneStripSong = show ? song : -1;
        sceneStripCount = show ? count : 0;
        sceneButtons.clear();
        for (int i = 0; i < sceneStripCount; ++i)
        {
            auto b = std::make_unique<TextButton> (String (i + 1));
            b->onClick = [this, i] { if (engine.hasTrack()) engine.queueTrackSection (i); else engine.selectScene (i); refreshTransport(); };
            addAndMakeVisible (*b);
            sceneButtons.push_back (std::move (b));
        }
        resized();
    }
    if (! show) return;
    const int current = track ? engine.getTrackSection() : engine.getScene();
    const int queued = track ? engine.getQueuedTrackSection() : -1;
    for (int i = 0; i < (int) sceneButtons.size(); ++i)
    {
        auto& b = *sceneButtons[(size_t) i];
        String name;
        if (track) name = engine.getTrackSectionName (i) + (engine.isTrackSectionVamp (i) ? tr ("  (vamp: repeats until Next part)") : String());
        else if (const auto& markers = songs[(size_t) song].markers; i < (int) markers.size()) name = markers[(size_t) i].name;
        const int part = track ? engine.getTrackSectionMarker (i) : i;
        const auto& marks = songs[(size_t) song].markers;
        const auto key = part >= 0 && part < (int) marks.size() ? engine.describeTrigger (marks[(size_t) part].trigger) : String();
        b.setTooltip ((name.isNotEmpty() ? name : tr ("Part {number}", { { "number", String (i + 1) } })) + (key.isNotEmpty() ? "  (" + key + ")" : String()));
        const auto colour = i == current ? amberDim : i == queued ? perf::theme::gold.darker (0.45f) : getLookAndFeel().findColour (TextButton::buttonColourId);
        b.setColour (TextButton::buttonColourId, colour);
        b.setColour (TextButton::textColourOffId, i == current || i == queued ? Colours::white : getLookAndFeel().findColour (TextButton::textColourOffId));
    }
}

void SongsPanel::refreshTransport()
{
    refreshSceneStrip();
    auto mmss = [] (double s) { return clockText (s); };
    const int song = engine.getTrackSong();
    const auto& songs = engine.getSongs();
    const bool has = engine.hasTrack() && song >= 0 && song < (int) songs.size();
    const int sceneSong = engine.currentSongIndex();
    const bool scenes = ! has && engine.getSceneCount() > 0 && sceneSong >= 0 && sceneSong < (int) songs.size();

    playBtn.setEnabled (has);
    playBtn.setButtonText (engine.isTrackRunning() ? tr ("Stop") : tr ("Play"));
    const bool vamping = engine.isTrackVamping();
    nextBtn.setEnabled ((has && engine.getTrackSectionCount() > 1) || (scenes && engine.getScene() + 1 < engine.getSceneCount()));
    nextBtn.setButtonText (vamping ? tr ("End vamp") : tr ("Next part"));
    nextBtn.setColour (TextButton::buttonColourId, vamping ? perf::theme::gold.darker (0.45f) : getLookAndFeel().findColour (TextButton::buttonColourId));
    playBtn.setColour (TextButton::buttonColourId, engine.isTrackRunning() ? amberDim : getLookAndFeel().findColour (TextButton::buttonColourId));

    String text;
    if (scenes)
        text = (engine.getScene() >= 0 && engine.getScene() < engine.getSceneCount()
                  ? tr ("Part {part}/{parts}: {name}", { { "part", String (engine.getScene() + 1) }, { "parts", String (engine.getSceneCount()) }, { "name", songs[(size_t) sceneSong].markers[(size_t) engine.getScene()].name } })
                  : tr ("{parts} parts: Next part starts them", { { "parts", String (engine.getSceneCount()) } }));
    else if (! has)
        text = sceneSong >= 0 && sceneSong < (int) songs.size() ? tr ("No parts yet (Parts and backing track...)") : tr ("No song in play");
    else if (! engine.isTrackReady())
        text = tr ("{name}  -- loading {percent}%", { { "name", songs[(size_t) song].name }, { "percent", String (roundToInt (engine.getTrackLoadProgress() * 100.0f)) } });
    else if (engine.isTrackCountingIn())
        text = tr ("{name}  -- counting in", { { "name", songs[(size_t) song].name } });
    else
    {
        // A metronome with no files has no length worth showing.
        text = songs[(size_t) song].stems.empty() ? tr ("click  {time}", { { "time", mmss (engine.getTrackPosition()) } })
                                                   : mmss (engine.getTrackPosition()) + " / " + mmss (engine.getTrackLength());
        if (engine.getTrackSectionCount() > 1)
        {
            // Beside the part buttons there is room for the part and the time in it, not the length too.
            text = engine.getTrackSectionName (engine.getTrackSection()) + (vamping ? tr (" (vamp)") : "") + "  " + mmss (engine.getTrackPosition());
            if (const int q = engine.getQueuedTrackSection(); q >= 0)
                text << "  > " << engine.getTrackSectionName (q);
        }
        else
            text = songs[(size_t) song].name + "  " + text;
    }
    if (trackLabel.getText() != text) trackLabel.setText (text, dontSendNotification);
}

//==============================================================================
int SongsPanel::getNumRows() { return 0; }
void SongsPanel::paintListBoxItem (int, Graphics&, int, int, bool) {}
void SongsPanel::listBoxItemClicked (int, const MouseEvent&) {}
void SongsPanel::listBoxItemDoubleClicked (int, const MouseEvent&) {}

int SongsPanel::ListProxy::getNumRows()
{
    if (! isSet) return (int) owner.shownSongs.size();
    const int set = owner.engine.getCurrentSet();
    const auto& sets = owner.engine.getSets();
    return set >= 0 && set < (int) sets.size() ? (int) sets[(size_t) set].songs.size() : 0;
}

void SongsPanel::ListProxy::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    const auto& songs = owner.engine.getSongs();

    int songIndex = -1;
    bool playing = false;
    String prefix;

    if (! isSet)
    {
        songIndex = owner.songAtRow (row);
        playing = songIndex >= 0 && songIndex == owner.engine.currentSongIndex();
    }
    else
    {
        songIndex = owner.songAtSetPosition (row);
        playing = row == owner.engine.getCurrentSongInSet() && songIndex == owner.engine.currentSongIndex();
        prefix = String (row + 1) + ".  ";
    }
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto& sg = songs[(size_t) songIndex];

    // The song being played is the one that has to be findable at a glance.
    g.fillAll (playing ? amberDim : (selected ? perf::theme::border : bgRow));
    // The chosen one, when it is not the one playing: the song Edit..., Chart... and Capture act on.
    if (selected && ! playing) { g.setColour (amber); g.fillRect (0, 0, 3, h); }
    /* Where Next goes, while a song from outside the set list is being played: without it the list
       looks as if it had lost its place. */
    bool nextUp = false;
    if (isSet && ! playing && row == owner.engine.nextInSet()
        && owner.songAtSetPosition (owner.engine.getCurrentSongInSet()) != owner.engine.currentSongIndex() && owner.engine.currentSongIndex() >= 0)
    {
        nextUp = true;
    }

    auto r = Rectangle<int> (0, 0, w, h).reduced (6, 0);


    /* Two lines: the name, and which program each keyboard plays. The second
       line is the answer to "what is in this song" -- without it the panel
       looks like a list of labels rather than a list of rigs. */
    auto nameRow = r.removeFromTop (r.getHeight() / 2 + 1);

    /* The tempo sits beside the name, not beside the programs: the second line
       needs the whole width, and a truncated "001 ..." tells you nothing. */
    if (sg.tempoBpm > 0.0)
    {
        g.setColour (playing ? Colours::white.withAlpha (0.85f) : textDim);
        g.setFont (FontOptions (11.0f));
        g.drawText (tr ("{tempo} bpm", { { "tempo", String (roundToInt (sg.tempoBpm)) } }),
                    nameRow.removeFromRight (52), Justification::centredRight);
    }

    g.setColour (playing ? Colours::white : Colours::white.withAlpha (0.92f));
    g.setFont (FontOptions (13.0f, playing ? Font::bold : Font::plain));
    g.drawText (prefix + (sg.name.isNotEmpty() ? sg.name : tr ("(unnamed)")),
                nameRow, Justification::centredLeft, true);

    const auto& inputs = owner.engine.getSetup().inputs;
    StringArray parts;
    bool anySound = false;
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        const int prog = sg.programFor (i);
        if (prog < 0 || inputs[(size_t) i].isTrack()) continue;     // this song leaves that keyboard alone; the track's program is the song itself
        const auto& pd = inputs[(size_t) i].programs[(size_t) prog];
        anySound = true;
        if (pd.name.isEmpty() && pd.slots.empty()) continue;        // a microphone's empty sound: its number says nothing
        parts.add (String (prog).paddedLeft ('0', 3)
                     + (pd.name.isNotEmpty() ? " " + pd.name : ""));
    }
    if (! sg.charts.empty())
        parts.add (String (CharPointer_UTF8 ("\xe2\x99\xaa")) + (sg.charts.size() > 1 ? tr (" charts") : tr (" chart")));
    g.setColour (playing ? Colours::white.withAlpha (0.8f) : textDim);
    if (nextUp)
    {
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText (tr ("NEXT"), r.removeFromRight (GlyphArrangement::getStringWidthInt (g.getCurrentFont(), tr ("NEXT")) + 6), Justification::centredRight);
    }
    g.setFont (FontOptions (10.5f));
    g.drawText (parts.isEmpty() && anySound ? tr ("(empty)") : parts.isEmpty() ? tr ("(no sounds stored yet: press Capture)") : parts.joinIntoString ("   "),
                r, Justification::centredLeft, true);
}

void SongsPanel::ListProxy::selectedRowsChanged (int last)
{
    // The arrow keys move the lit row: the buttons act on that one, and nothing is loaded by it.
    if (isSet)
    {
        if (last == owner.selectedInSet) return;
        owner.selectedInSet = last;
        if (const int s = owner.songAtSetPosition (last); s >= 0) owner.selectedSong = s;
    }
    else
    {
        const int s = owner.songAtRow (last);
        if (s < 0 || s == owner.selectedSong) return;
        owner.selectedSong = s;
    }
    owner.refresh();
}

var SongsPanel::ListProxy::getDragSourceDescription (const SparseSet<int>& rows)
{
    if (rows.isEmpty()) return {};
    return isSet ? "set:" + String (rows[0]) : "song:" + String (owner.songAtRow (rows[0]));
}

bool SongsPanel::DropList::isInterestedInDragSource (const SourceDetails& d)
{
    const auto what = d.description.toString();
    return panel.engine.getCurrentSet() >= 0 && (what.startsWith ("set:") || what.startsWith ("song:"));
}

void SongsPanel::DropList::itemDragMove (const SourceDetails& d)
{
    const int was = at;
    at = getInsertionIndexForPosition (d.localPosition.x, d.localPosition.y);
    if (at < 0) at = getListBoxModel() != nullptr ? getListBoxModel()->getNumRows() : 0;
    if (at != was) repaint();
}

void SongsPanel::DropList::itemDropped (const SourceDetails& d)
{
    itemDragMove (d);
    const int to = at, set = panel.engine.getCurrentSet();
    at = -1;
    const auto what = d.description.toString();
    const int n = what.fromFirstOccurrenceOf (":", false, false).getIntValue();
    int landed = to;
    if (what.startsWith ("set:"))
    {
        landed = to > n ? to - 1 : to;                       // the row itself is lifted out first
        panel.engine.placeInSet (set, n, landed);
    }
    else
    {
        panel.engine.addSongToSet (set, n);
        panel.engine.placeInSet (set, (int) panel.engine.getSets()[(size_t) set].songs.size() - 1, to);
    }
    panel.selectedInSet = landed;
    panel.refresh();
    selectRow (landed);
    repaint();
    // The picture of the row that was dragged is done with, now that the row itself is here
    MessageManager::callAsync ([] { Desktop::getInstance().getAnimator().cancelAllAnimations (false); });
}

void SongsPanel::DropList::paintOverChildren (Graphics& g)
{
    if (at < 0) return;
    const int y = jlimit (1, getHeight() - 2, at * getRowHeight() - getViewport()->getViewPositionY());
    g.setColour (amber);
    g.fillRect (0, y - 1, getWidth(), 3);
}

bool SongsPanel::alreadyGoing (int songIndex)
{
    if (songIndex < 0 || songIndex != engine.currentSongIndex() || ! engine.isTrackRunning()) return false;
    if (onStatus) onStatus (tr ("{name} is playing already. Press Stop first to start it over.", { { "name", engine.getSongs()[(size_t) songIndex].name } }));
    return true;
}

void SongsPanel::ListProxy::listBoxItemClicked (int row, const MouseEvent& e)
{
    /* One click loads it. That is what a tap does on the tablet and what a
       click does in the programs list, and a set list whose songs need
       double-clicking would be the odd one out -- on stage, twice is a miss.

       It also selects, so Capture, Rename and Add to set act on what you just
       clicked without a second step. */
    if (isSet)
    {
        owner.selectedInSet = row;
        const auto& sets = owner.engine.getSets();
        const int set = owner.engine.getCurrentSet();
        if (set >= 0 && set < (int) sets.size() && row >= 0 && row < (int) sets[(size_t) set].songs.size())
            owner.selectedSong = sets[(size_t) set].songs[(size_t) row];
    }
    else owner.selectedSong = owner.songAtRow (row);
    if (e.mods.isPopupMenu())          // the menu works on a song without playing it
    {
        owner.refresh();
        owner.showSongMenu (owner.selectedSong, isSet ? row : -1);
        return;
    }
    play (row);
}

void SongsPanel::ListProxy::play (int row)
{
    /* In the set that means "start here", which also moves the position a
       footswitch will step from; in the song list it is just "load this",
       without touching the set. */
    if (owner.alreadyGoing (isSet ? owner.songAtSetPosition (row) : owner.songAtRow (row))) { owner.refresh(); return; }
    if (isSet) owner.engine.selectSongInSet (row);
    else       owner.engine.selectSong (owner.songAtRow (row));
    owner.refresh();
}

void SongsPanel::ListProxy::listBoxItemDoubleClicked (int, const MouseEvent&)    {}      // its first click has loaded it
void SongsPanel::ListProxy::returnKeyPressed (int row)                            { play (row); }

int SongsPanel::songAtSetPosition (int position) const
{
    const int set = engine.getCurrentSet();
    const auto& sets = engine.getSets();
    if (set < 0 || set >= (int) sets.size()) return -1;
    const auto& v = sets[(size_t) set].songs;
    return position >= 0 && position < (int) v.size() ? v[(size_t) position] : -1;
}

//==============================================================================
String SongsPanel::describeCurrent() const
{
    /* What is loaded right now, in the same words the song row will use. Shown
       while naming so it is obvious what is about to be stored -- the answer to
       "what is a song?" is easier to see than to read. */
    const auto& inputs = engine.getSetup().inputs;
    StringArray parts;
    for (const auto& in : inputs)
    {
        if (in.isTrack()) continue;
        const auto& prog = in.programs[(size_t) in.currentProgram];
        parts.add (in.name + "  " + String (in.currentProgram).paddedLeft ('0', 3)
                     + "  " + (prog.name.isNotEmpty() ? prog.name : tr ("(empty)")));
    }
    parts.add (tr ("Tempo  {tempo} bpm", { { "tempo", String (engine.getTempoBpm(), 1) } }));
    return parts.joinIntoString ("\n");
}

void SongsPanel::addSong()
{
    /* Ask for the name when the song is made. It used to be named silently
       after whatever Upper was playing -- so every song was called "B3" until
       you found the Rename button, which is not a thing anyone should have to
       find. */
    String suggested;
    const auto& inputs = engine.getSetup().inputs;
    if (! inputs.empty())
    {
        const auto& prog = inputs[0].programs[(size_t) inputs[0].currentProgram];
        if (prog.name.isNotEmpty()) suggested = prog.name;
    }

    auto* w = new AlertWindow (tr ("New song"),
                               tr ("The song will remember what is loaded now:\n\n{what}\n\nChanging a sound later changes every song that uses it.", { { "what", describeCurrent() } }),
                               MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", suggested);
    w->getTextEditor ("name")->setTextToShowWhenEmpty (tr ("song name"), textDim);
    w->addTextEditor ("notes", {});
    w->getTextEditor ("notes")->setTextToShowWhenEmpty (tr ("stage notes: key, count-in, a reminder"), textDim);
    perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
    w->addButton (tr ("Create"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r == 0) return;

        auto name = w->getTextEditorContents ("name").trim();
        if (name.isEmpty()) name = tr ("Song {number}", { { "number", String ((int) engine.getSongs().size() + 1) } });

        const bool changed = engine.partChangedLive();      // on or off, or a level, for the part that is up only
        selectedSong = engine.addSong (name);
        engine.captureSong (selectedSong);      // a new song remembers what is up now
        if (changed) engine.addScene (selectedSong, {});        // ...those too, in a part of its own: a sound's number alone would not bring them back
        const auto notes = w->getTextEditorContents ("notes").trim();
        if (notes.isNotEmpty()) engine.setSongNotes (selectedSong, notes);
        engine.selectSong (selectedSong);       // and is the song in play: it is what is playing already
        findBox.clear();                        // the new song is shown whatever was being looked for
        refresh();
    }), false);
}

void SongsPanel::removeSong()
{
    const auto& songs = engine.getSongs();
    if (selectedSong < 0 || selectedSong >= (int) songs.size()) return;

    const auto name = songs[(size_t) selectedSong].name;
    int inSets = 0;
    for (const auto& st : engine.getSets()) if (std::find (st.songs.begin(), st.songs.end(), selectedSong) != st.songs.end()) ++inSets;
    auto* w = new AlertWindow (tr ("Delete song"),
                               tr ("Delete \"{name}\"?", { { "name", name } }) + "\n\n"
                               + (inSets > 0 ? trn (inSets, "It will also be taken out of {n} set list.", "It will also be taken out of {n} set lists.") + " " : String())
                               + tr ("This cannot be undone."),
                              MessageBoxIconType::QuestionIcon);
    w->addButton (tr ("Delete"), 1);                   // Return does not delete a song
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, idx = selectedSong] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r == 0) return;
        engine.removeSong (idx);
        selectedSong = -1;
        selectedInSet = -1;
        refresh();
    }), false);
}

int SongsPanel::partToCapture() const
{
    if (selectedSong < 0 || selectedSong != engine.currentSongIndex() || ! engine.songHasScenes (selectedSong)) return -1;
    const int part = engine.getScene();
    return part >= 0 && part < (int) engine.getSongs()[(size_t) selectedSong].markers.size() ? part : -1;
}

void SongsPanel::captureIntoSelectedSong()
{
    if (selectedSong < 0 || selectedSong >= (int) engine.getSongs().size()) return;
    const auto name = engine.getSongs()[(size_t) selectedSong].name;
    const auto say = [this] (const String& s) { if (onStatus) onStatus (s); };
    /* A song with parts plays what its parts hold: stored in the song itself, it would never be
       heard. So it is the part that is up that takes it. */
    if (const int part = partToCapture(); part >= 0)
    {
        engine.captureScene (selectedSong, part);
        say (tr ("Captured in {song}, part {part}: {what}", { { "song", name }, { "part", engine.getSongs()[(size_t) selectedSong].markers[(size_t) part].name }, { "what", describeCurrent().replace ("\n", ", ") } }));
        refresh();
        return;
    }
    auto store = [this, say, name, idx = selectedSong]
    {
        if (idx >= (int) engine.getSongs().size()) return;
        engine.captureSong (idx, true);    // a keyboard the song leaves alone stays left alone
        say (tr ("Captured in {song}: {what}", { { "song", name }, { "what", describeCurrent().replace ("\n", ", ") } }));
        refresh();
    };
    if (selectedSong != engine.currentSongIndex())
        perf::confirm (tr ("Capture"), tr ("\"{name}\" is not the song being played. Replace its sounds with what is playing now?", { { "name", name } }), tr ("Capture"), store);
    else store();
}

void SongsPanel::duplicateSelectedSong()
{
    const int copy = engine.duplicateSong (selectedSong);
    if (copy < 0) return;
    selectedSong = copy;
    findBox.clear();
    refresh();
}

void SongsPanel::showSongMenu (int songIndex, int setPosition)
{
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const int set = engine.getCurrentSet();
    const int count = set >= 0 ? (int) engine.getSets()[(size_t) set].songs.size() : 0;
    PopupMenu m;
    m.addSectionHeader (songs[(size_t) songIndex].name);
    m.addItem (1, tr ("Edit..."));
    m.addItem (2, tr ("Duplicate song"));
    if (setPosition >= 0)
    {
        m.addSeparator();
        m.addItem (3, tr ("Move to the top of the set list"), setPosition > 0);
        m.addItem (4, tr ("Move to the end of the set list"), setPosition < count - 1);
        m.addItem (5, tr ("Take out of the set list"));
    }
    else m.addItem (6, tr ("Add to set list"), set >= 0);
    m.addSeparator();
    m.addItem (7, tr ("Delete song..."));
    m.showMenuAsync (PopupMenu::Options(), [self = SafePointer<SongsPanel> (this), set, setPosition, count] (int r)
    {
        if (self == nullptr) return;
        if (r == 1) self->editSelectedSong();
        if (r == 2) self->duplicateSelectedSong();
        if (r == 3 || r == 4)
        {
            const int to = r == 3 ? 0 : count - 1;
            self->engine.placeInSet (set, setPosition, to);
            self->selectedInSet = to;
            self->refresh();
        }
        if (r == 5) { self->selectedInSet = setPosition; self->removeFromSet(); }
        if (r == 6) self->addToSet();
        if (r == 7) self->removeSong();
    });
}

void SongsPanel::editSelectedSong()
{
    const auto& songs = engine.getSongs();
    if (selectedSong < 0 || selectedSong >= (int) songs.size()) return;
    const auto& sg = songs[(size_t) selectedSong];

    /* What this song currently loads, so the dialog is not a dead end for
       someone who opened it looking for the sounds. They are not editable
       here on purpose: a song stores whatever the rig is set to, so the way
       to change them is to set the rig up and press Capture, and a second way
       of saying it would be a second thing to keep in step. */
    const auto& inputs = engine.getSetup().inputs;
    StringArray loads;
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        const int prog = sg.programFor (i);
        const auto& in = inputs[(size_t) i];
        if (in.isTrack()) continue;
        if (prog < 0 || prog >= (int) in.programs.size())
        {
            loads.add (tr ("{name}: left alone", { { "name", in.name } }));
            continue;
        }
        const auto& pd = in.programs[(size_t) prog];
        loads.add (in.name + ": " + String (prog).paddedLeft ('0', 3)
                     + (pd.name.isNotEmpty() ? " " + pd.name : ""));
    }

    const String whatItLoads =
        loads.isEmpty() ? String (tr ("This song has no sounds stored yet."))
                        : (tr ("Loads {sounds}.", { { "sounds", loads.joinIntoString (", ") } }));

    auto* w = new AlertWindow (tr ("Edit song"),
                               tr ("{what}\n\nTo change those, close this, set each keyboard to the sound you want and press Capture. Below, a keyboard can be left alone instead.\n\nThe name, and stage notes: anything you want to read on the stand.", { { "what", whatItLoads } }),
                               MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", sg.name, tr ("Name"));
    w->addTextEditor ("notes", sg.notes, tr ("Stage notes"));
    w->addTextEditor ("tempo", sg.tempoBpm > 0.0 ? String (sg.tempoBpm, 1) : String(), tr ("Tempo (bpm; blank keeps whatever the tempo is)"));
    w->addTextEditor ("transpose", sg.transpose != 0 ? String (sg.transpose) : String(), tr ("Play it this many semitones from the written key (blank or 0: as written)"));
    w->getTextEditor ("name")->setTextToShowWhenEmpty (tr ("song name"), textDim);
    w->getTextEditor ("notes")->setTextToShowWhenEmpty (tr ("key, count-in, a reminder"), textDim);
    w->getTextEditor ("tempo")->setTextToShowWhenEmpty (tr ("blank = leave the tempo alone"), textDim);
    w->getTextEditor ("transpose")->setTextToShowWhenEmpty ("0", textDim);
    StringArray roots { tr ("None  (each Scale and Run keeps its own key)") }, scales;
    for (int i = 0; i < 12; ++i) roots.add (MidiFx::noteNames[i]);
    for (int i = 0; i < MidiFx::numScaleModes(); ++i) scales.add (MidiFx::scaleName (i));
    w->addComboBox ("key", roots, tr ("Written in (the chord chart's key; the Scale and Run effects follow it)"));
    w->addComboBox ("scale", scales, tr ("Scale (for the MIDI effects that follow the song's key: Scale, Run, Big band)"));
    w->addComboBox ("moves", { tr ("The keyboards (the chart stays as written)"), tr ("The chart (needs a key, and a chord chart with a {key:} line)") }, tr ("The transpose moves"));
    w->getComboBoxComponent ("moves")->setSelectedItemIndex (sg.transposeMovesChart ? 1 : 0, dontSendNotification);
    w->getComboBoxComponent ("key")->setSelectedItemIndex (jlimit (0, 12, sg.keyRoot + 1), dontSendNotification);
    w->getComboBoxComponent ("scale")->setSelectedItemIndex (jlimit (0, MidiFx::numScaleModes() - 1, sg.keyMode), dontSendNotification);
    /* Each keyboard: the sound the song puts it on, or left alone -- a keyboard that keeps
       whatever it is on when the song comes up (a pad you change by hand, a keyboard another
       player looks after). */
    {
        const auto& inputs = engine.getSetup().inputs;
        for (int i = 0; i < (int) inputs.size(); ++i)
        {
            const auto& in = inputs[(size_t) i];
            if (in.isTrack()) continue;
            const int prog = sg.programFor (i);
            const int shown = prog >= 0 ? prog : in.currentProgram;
            const auto& pd = in.programs[(size_t) jlimit (0, InputDef::numPrograms - 1, shown)];
            w->addComboBox ("keyboard" + String (i),
                            { String (shown).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " " + pd.name : String()) + (prog >= 0 ? String() : tr ("  (what it is on now)")),
                              tr ("Leave it alone: keep whatever it is on") },
                            in.name);
            w->getComboBoxComponent ("keyboard" + String (i))->setSelectedItemIndex (prog >= 0 ? 0 : 1, dontSendNotification);
        }
    }
    perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
    w->addButton (tr ("Save"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, idx = selectedSong] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r == 0) return;
        if (idx < 0 || idx >= (int) engine.getSongs().size()) return;      // the song went while this was open (a setup opened from the tablet)
        engine.setSongName (idx, w->getTextEditorContents ("name"));
        engine.setSongNotes (idx, w->getTextEditorContents ("notes"));

        // Blank means "leave the tempo alone", which is not the same as 0 bpm.
        const auto typed = w->getTextEditorContents ("tempo").trim();
        engine.setSongTempo (idx, typed.isEmpty() ? 0.0 : typed.getDoubleValue());
        engine.setSongKey (idx, w->getComboBoxComponent ("key")->getSelectedItemIndex() - 1, w->getComboBoxComponent ("scale")->getSelectedItemIndex());
        engine.setSongShift (idx, w->getTextEditorContents ("transpose").trim().getIntValue(), w->getComboBoxComponent ("moves")->getSelectedItemIndex() == 1);
        const auto& inputs = engine.getSetup().inputs;
        for (int i = 0; i < (int) inputs.size(); ++i)
            if (auto* box = w->getComboBoxComponent ("keyboard" + String (i)))
            {
                const int was = engine.getSongs()[(size_t) idx].programFor (i);
                if (box->getSelectedItemIndex() == 1) engine.setSongProgram (idx, i, -1);
                else if (was < 0) engine.setSongProgram (idx, i, inputs[(size_t) i].currentProgram);
            }
        refresh();
    }), false);
}

//==============================================================================
/* The song's key, the way the tablet's key sheet has it: the key it is written
   in, the key it is played in tonight (or, with no key, a number of semitones),
   and what the shift moves -- the keyboards, or a chord chart that names its
   key. Every change is made at once; the box follows changes made elsewhere. */
namespace
{
struct SongKeyBox : public Component, private Engine::Listener
{
    SongKeyBox (Engine& e, int index) : engine (e), songIndex (index)
    {
        written.addItem (tr ("None"), 1);
        for (int i = 0; i < 12; ++i) written.addItem (MidiFx::noteNames[i], i + 2);
        for (int i = 0; i < MidiFx::numScaleModes(); ++i) scale.addItem (MidiFx::scaleName (i), i + 1);
        for (int i = 0; i < 12; ++i) play.addItem (MidiFx::noteNames[i], i + 1);
        moves.addItem (tr ("The keyboards (the chart stays as written)"), 1);
        moves.addItem (tr ("The chart (shown in the key played; the keyboards as they are)"), 2);
        for (auto* l : { &writtenLabel, &playLabel, &movesLabel })
        {
            l->setFont (FontOptions (12.0f, Font::bold));
            l->setColour (Label::textColourId, perf::theme::textDim);
            addAndMakeVisible (*l);
        }
        scaleNote.setFont (FontOptions (11.5f));
        scaleNote.setColour (Label::textColourId, perf::theme::textDim);
        addAndMakeVisible (scaleNote);
        hint.setFont (FontOptions (13.0f));
        hint.setColour (Label::textColourId, perf::theme::textDim);
        hint.setJustificationType (Justification::topLeft);
        amount.setJustificationType (Justification::centred);
        amount.setFont (FontOptions (15.0f, Font::bold));
        for (auto* c : std::initializer_list<Component*> { &written, &scale, &play, &down, &amount, &up, &backBtn, &moves, &hint })
            addAndMakeVisible (c);

        written.onChange = [this] { engine.setSongKey (songIndex, written.getSelectedId() - 2, jmax (0, scale.getSelectedId() - 1)); };
        scale.onChange   = [this] { if (const auto* sg = song()) engine.setSongKey (songIndex, sg->keyRoot, scale.getSelectedId() - 1); };
        play.onChange    = [this]
        {
            if (const auto* sg = song(); sg != nullptr && sg->hasKey())
                engine.setSongShift (songIndex, (((play.getSelectedId() - 1 - sg->keyRoot) % 12 + 18) % 12) - 6, sg->transposeMovesChart);
        };
        down.onClick    = [this] { if (const auto* sg = song()) engine.setSongShift (songIndex, sg->transpose - 1, sg->transposeMovesChart); };
        up.onClick      = [this] { if (const auto* sg = song()) engine.setSongShift (songIndex, sg->transpose + 1, sg->transposeMovesChart); };
        backBtn.onClick = [this] { if (const auto* sg = song()) engine.setSongShift (songIndex, 0, sg->transposeMovesChart); };
        moves.onChange  = [this] { if (const auto* sg = song()) engine.setSongShift (songIndex, sg->transpose, moves.getSelectedId() == 2); };

        engine.addListener (this);
        load();
        setSize (380, 250);
    }
    ~SongKeyBox() override { engine.removeListener (this); }

    const SongDef* song() const
    {
        const auto& songs = engine.getSongs();
        return songIndex >= 0 && songIndex < (int) songs.size() ? &songs[(size_t) songIndex] : nullptr;
    }

    void setupChanged() override { load(); }

    void load()
    {
        const auto* sg = song();
        if (sg == nullptr) return;
        const bool key = sg->hasKey();
        written.setSelectedId (sg->keyRoot + 2, dontSendNotification);
        scale.setSelectedId (sg->keyMode + 1, dontSendNotification);
        scale.setEnabled (key);
        play.setVisible (key);
        if (key) play.setSelectedId (sg->playRoot() + 1, dontSendNotification);
        const int st = sg->transpose;
        amount.setText (st == 0 ? String (tr ("As written")) : (st > 0 ? "+" : "-") + String (std::abs (st)) + (std::abs (st) == 1 ? tr (" semitone") : tr (" semitones")), dontSendNotification);
        down.setEnabled (st > -24);
        up.setEnabled (st < 24);
        backBtn.setEnabled (st != 0);
        backBtn.setButtonText (key ? tr ("Back to written") : tr ("No shift"));
        const bool canMove = key && (sg->transposeMovesChart || engine.songChartCanMove (songIndex));
        moves.setEnabled (canMove);
        moves.setSelectedId (sg->movesChart() ? 2 : 1, dontSendNotification);
        hint.setText (! key ? tr ("With no written key the keyboards sound this many semitones away from what is played. Set the key to pick the key to play in by name.")
                      : sg->movesChart() ? tr ("The chart is shown in the key played; the keyboards play as they are.")
                      : canMove ? tr ("The chart stays as written; the keyboards sound in the key played.")
                                : tr ("The keyboards sound in the key played. A chord chart with a {key:} line can move instead."),
                      dontSendNotification);
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        writtenLabel.setBounds (r.removeFromTop (16));
        auto row = r.removeFromTop (26);
        written.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6);
        scale.setBounds (row);
        scaleNote.setBounds (r.removeFromTop (16));
        r.removeFromTop (4);
        playLabel.setBounds (r.removeFromTop (16));
        row = r.removeFromTop (26);
        if (play.isVisible()) { play.setBounds (row.removeFromLeft (70)); row.removeFromLeft (6); }
        down.setBounds (row.removeFromLeft (30));
        backBtn.setBounds (row.removeFromRight (112)); row.removeFromRight (6);
        up.setBounds (row.removeFromRight (30));
        amount.setBounds (row);
        r.removeFromTop (8);
        movesLabel.setBounds (r.removeFromTop (16));
        moves.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        hint.setBounds (r);
    }

    Engine& engine;
    const int songIndex;
    Label scaleNote { {}, tr ("The scale is for the MIDI effects: Scale, Run and Big band.") };
    Label writtenLabel { {}, tr ("WRITTEN IN") }, playLabel { {}, tr ("PLAY IN") }, movesLabel { {}, tr ("THE SHIFT MOVES") }, amount, hint;
    ComboBox written, scale, play, moves;
    TextButton down { "-" }, up { "+" }, backBtn { tr ("Back to written") };
};
}

void SongsPanel::showKeyBox()
{
    if (selectedSong < 0 || selectedSong >= (int) engine.getSongs().size()) return;
    CallOutBox::launchAsynchronously (std::make_unique<SongKeyBox> (engine, selectedSong), keyBtn.getScreenBounds(), nullptr);
}

String SongsPanel::keyButtonText (const SongDef& sg)
{
    if (! sg.hasKey()) return sg.transpose == 0 ? String (tr ("Key...")) : tr ("Key: {transpose}{transpose2}", { { "transpose", String (sg.transpose > 0 ? "+" : "") }, { "transpose2", String (sg.transpose) } });
    // Short, to fit the button: "Key: Eb (C +3)", "Key: Fm (Dm +3)"; the box itself says the scale in full.
    const auto shortName = [&sg] (int root) { return String (MidiFx::noteNames[jlimit (0, 11, root)]) + (MidiFx::keyIsMinor (sg.keyMode) ? "m" : ""); };
    const auto written = shortName (sg.keyRoot);
    if (sg.transpose == 0) return tr ("Key: {written}", { { "written", written } });
    return tr ("Key: {playRoot} ({written}{transpose}{transpose2})", { { "playRoot", shortName (sg.playRoot()) }, { "written", written }, { "transpose", (sg.transpose > 0 ? " +" : " ") }, { "transpose2", String (sg.transpose) } });
}

//==============================================================================
void SongsPanel::addToSet()
{
    const int set = engine.getCurrentSet();
    const auto& sets = engine.getSets();
    if (set < 0 || set >= (int) sets.size()) return;
    if (selectedSong < 0 || selectedSong >= (int) engine.getSongs().size()) return;

    // The engine's own edits, the same the tablet makes: they keep the song in play in its place.
    engine.addSongToSet (set, selectedSong);
    selectedInSet = (int) engine.getSets()[(size_t) set].songs.size() - 1;
    refresh();
    setList.selectRow (selectedInSet);
}

void SongsPanel::removeFromSet()
{
    const int set = engine.getCurrentSet();
    const auto& sets = engine.getSets();
    if (set < 0 || set >= (int) sets.size()) return;
    if (selectedInSet < 0 || selectedInSet >= (int) sets[(size_t) set].songs.size()) return;

    engine.removeFromSet (set, selectedInSet);
    selectedInSet = jmin (selectedInSet, (int) engine.getSets()[(size_t) set].songs.size() - 1);
    refresh();
}

void SongsPanel::moveSongInList (int delta)
{
    if (selectedSong < 0 || selectedSong >= (int) engine.getSongs().size()) return;
    selectedSong = engine.moveSong (selectedSong, delta);
    refresh();
}

void SongsPanel::moveInSet (int delta)
{
    const int set = engine.getCurrentSet();
    const auto& sets = engine.getSets();
    if (set < 0 || set >= (int) sets.size()) return;

    const int to = selectedInSet + delta;
    if (selectedInSet < 0 || to < 0 || to >= (int) sets[(size_t) set].songs.size()) return;

    engine.moveInSet (set, selectedInSet, delta);
    selectedInSet = to;
    refresh();
    setList.selectRow (to);
}

//==============================================================================
void SongsPanel::newSet()
{
    auto* w = new AlertWindow (tr ("New set list"), tr ("Name for this set list:"), MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", tr ("Set list {n}", { { "n", String ((int) engine.getSets().size() + 1) } }));
    perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
    w->addButton (tr ("Create"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r == 0) return;
        const int idx = engine.addSet (w->getTextEditorContents ("name"));
        engine.selectSet (idx);          // a set you just made is the one you are working on
        selectedInSet = -1;
        refresh();
    }), false);
}

void SongsPanel::showSetMenu()
{
    PopupMenu m;
    const auto& sets = engine.getSets();
    const int current = engine.getCurrentSet();

    if (! sets.empty())
    {
        m.addSectionHeader (tr ("Set lists"));
        for (int i = 0; i < (int) sets.size(); ++i)
            m.addItem (100 + i, sets[(size_t) i].name, true, i == current);
        m.addSeparator();
    }
    m.addItem (1, tr ("New set list..."));
    if (current >= 0)
    {
        m.addItem (2, tr ("Rename this set list..."));
        m.addItem (6, tr ("Duplicate this set list"));
        m.addItem (4, tr ("Move this set list up"),   current > 0);
        m.addItem (5, tr ("Move this set list down"), current < (int) sets.size() - 1);
        m.addItem (3, tr ("Delete this set list..."));
    }

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (setBtn), [this] (int choice)
    {
        if (choice == 0) return;
        if (choice >= 100)
        {
            engine.selectSet (choice - 100);
            selectedInSet = -1;
            refresh();
            return;
        }
        if (choice == 1) { newSet(); return; }

        const int set = engine.getCurrentSet();
        if (set < 0) return;

        if (choice == 2)
        {
            auto* w = new AlertWindow (tr ("Rename set list"), tr ("New name:"), MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", engine.getSets()[(size_t) set].name);
            perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
            w->addButton (tr ("OK"), 1, KeyPress (KeyPress::returnKey));
            w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([this, w, set] (int r)
            {
                std::unique_ptr<AlertWindow> owned (w);
                if (r == 0) return;
                engine.setSetName (set, w->getTextEditorContents ("name"));
                refresh();
            }), false);
        }
        else if (choice == 3)
        {
            const auto& sets = engine.getSets();
            const String name = set >= 0 && set < (int) sets.size() ? sets[(size_t) set].name : String();
            confirm (tr ("Delete set list"), tr ("Delete the set list \"{name}\"?\n\nThe songs themselves are kept.", { { "name", name } }), tr ("Delete"), [this, set]
            {
                engine.removeSet (set);
                selectedInSet = -1;
                refresh();
            });
        }
        else if (choice == 6)
        {
            engine.selectSet (engine.duplicateSet (set, {}));
            refresh();
        }
        else if (choice == 4 || choice == 5)
        {
            engine.moveSet (set, choice == 4 ? -1 : 1);
            refresh();
        }
    });
}

//==============================================================================
void SongsPanel::showChartMenu()
{
    const auto& songs = engine.getSongs();
    if (selectedSong < 0 || selectedSong >= (int) songs.size()) return;
    const auto& sg = songs[(size_t) selectedSong];

    PopupMenu m;
    for (int i = 0; i < (int) sg.charts.size(); ++i)
        m.addItem (200 + i, tr ("Open {file}...", { { "file", sg.charts[(size_t) i].displayName() } }));
    if (! sg.charts.empty()) m.addSeparator();
    m.addItem (3, tr ("New chord chart..."));
    m.addItem (4, tr ("New chord chart from copied text  (chords above the words)"));
    m.addItem (5, tr ("Find chords on the web..."));
    m.addItem (1, tr ("Attach a file...  (PDF, image, text, ChordPro, MusicXML, Guitar Pro)"));
    if (! sg.charts.empty())
    {
        m.addSeparator();
        for (int i = 0; i < (int) sg.charts.size(); ++i)
            m.addItem (100 + i, tr ("Remove {file}", { { "file", sg.charts[(size_t) i].displayName() } }));
    }

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (chartBtn), [this, idx = selectedSong] (int r)
    {
        if (r == 1)
        {
            chooser = std::make_unique<FileChooser> (tr ("Attach a chart"), songFilesFolder(), chartFilePatterns());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles
                                    | FileBrowserComponent::canSelectMultipleItems,
                                  [this, idx] (const FileChooser& fc)
            {
                rememberSongFilesFolder (fc.getResults());
                for (const auto& f : fc.getResults()) attachChartFile (f, idx);
            });
        }
        else if (r == 3)
        {
            newChordChart (idx);
        }
        else if (r == 4)
        {
            newChordChartFromClipboard (idx);
        }
        else if (r == 5)
        {
            findChordsOnTheWeb (idx);
        }
        else if (r >= 200)
        {
            showChartViewer (engine, idx, r - 200);
        }
        else if (r >= 100)
        {
            /* The entry goes; the file stays in the folder. Another song may
               use it, and a chart is the kind of thing you want back. */
            engine.removeSongChart (idx, r - 100);
            refresh();
        }
    });
}

void SongsPanel::newChordChart (int songIndex)
{
    /* A typed chart starts from a few lines that show the ChordPro way, in
       the setup's own folder so it travels with the setup; the viewer opens
       on it with the editor beside the page. */
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto folder = engine.getChartsFolder();
    if (folder == File()) return;
    folder.createDirectory();
    const auto& sg = songs[(size_t) songIndex];
    const File dest = folder.getNonexistentChildFile (File::createLegalFileName (sg.name.isNotEmpty() ? sg.name : "Chart"), ".cho", false);
    // Its key, so the chart can follow the song's: a chart that names no key is shown as written.
    const int root = sg.hasKey() ? sg.keyRoot : 0;
    const bool minor = sg.hasKey() && MidiFx::keyIsMinor (sg.keyMode);
    const bool flats = sg.hasKey() && MidiFx::keyPrefersFlats (sg.keyRoot, sg.keyMode);
    const String key = noteNameFor (root, flats) + (minor ? "m" : "");
    // The example chords are in that key too -- I V vi IV, or i VI III VII in a minor key --
    // so the chart is right as it stands and the player types on in the same key.
    const auto chord = [&] (int semitones, bool isMinor) { return noteNameFor ((root + semitones) % 12, flats) + (isMinor ? "m" : ""); };
    const String c1 = chord (0, minor), c2 = minor ? chord (8, false) : chord (7, false),
                 c3 = minor ? chord (3, false) : chord (9, true), c4 = minor ? chord (10, false) : chord (5, false);
    const auto in = [] (const String& c) { return "[" + c + "]"; };
    const String text = "{title: " + sg.name + "}\n{key: " + key + "}\n{subtitle: " + tr ("tempo, who starts") + "}\n\n"
                        "{comment: " + tr ("Intro") + "}\n[" + c1 + "]    [" + c2 + "]    [" + c3 + "]    [" + c4 + "]\n\n"
                        "{comment: " + tr ("Verse") + "}\n"
                        + tr ("{c1}Chords go in square {c2}brackets,\n{c3}before the syllable they {c4}fall on.\nA line without brackets is just words.",
                              { { "c1", in (c1) }, { "c2", in (c2) }, { "c3", in (c3) }, { "c4", in (c4) } }) + "\n";
    if (! dest.replaceWithText (text)) return;
    engine.addSongChart (songIndex, { dest.getFileName(), {} });
    refresh();
    showChartViewer (engine, songIndex, (int) engine.getSongs()[(size_t) songIndex].charts.size() - 1);
}

void SongsPanel::findChordsOnTheWeb (int songIndex)
{
    /* The browser opens on a search for the song's chords. Which version is
       right is the player's call, so nothing is fetched from here: they copy
       the one they trust, and on coming back StageRig offers to make the chart
       of it (offerChartFromCopiedChords). */
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto name = songs[(size_t) songIndex].name.trim();
    if (name.isEmpty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("Find chords on the web"), tr ("Give the song a name first: that is what is searched for."));
        return;
    }
    chordSearchSong = songIndex;
    chordSearchName = songs[(size_t) songIndex].name;
    chordSearchClipboard = SystemClipboard::getTextFromClipboard();
    chordSearchUntilMs = Time::currentTimeMillis() + 20 * 60 * 1000;
    chordSearchAway = false;
    OpenOutside::web ("https://www.google.com/search?q=" + URL::addEscapeChars (tr ("{name} chords", { { "name", name } }), true));
}

void SongsPanel::offerChartFromCopiedChords()
{
    if (chordSearchSong < 0) return;
    if (Time::currentTimeMillis() > chordSearchUntilMs) { chordSearchSong = -1; return; }
    // Looked at once each time the player comes back from the browser, not while they are away.
    if (! Process::isForegroundProcess()) { chordSearchAway = true; return; }
    if (! chordSearchAway) return;
    chordSearchAway = false;

    const auto copied = SystemClipboard::getTextFromClipboard();
    if (copied == chordSearchClipboard || ! hasChordsOverWords (copied)) return;      // nothing new, or not a chart: they may go back for another
    const int song = chordSearchSong;
    const auto name = chordSearchName;
    chordSearchSong = -1;
    const auto& songs = engine.getSongs();
    if (song >= (int) songs.size() || songs[(size_t) song].name != name) return;       // the song list changed meanwhile
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, tr ("Chords copied"),
                                  tr ("Make a chord chart for \"{name}\" from what you copied?", { { "name", name } }),
                                  tr ("Make the chart"), tr ("Not now"), this,
                                  ModalCallbackFunction::create ([safe = Component::SafePointer<SongsPanel> (this), song, name] (int ok)
    {
        if (ok == 0 || safe == nullptr) return;
        const auto& now = safe->engine.getSongs();
        if (song < (int) now.size() && now[(size_t) song].name == name) safe->newChordChartFromClipboard (song);
    }));
}

void SongsPanel::newChordChartFromClipboard (int songIndex)
{
    /* Charts on the web are typed with the chords on a line above the words.
       Copied from there, they become a ChordPro chart here: the chords go into
       the words, so the chart can follow the song's key like any other. The
       key it is written in is a guess from its chords, shown in its {key:}
       line at the top of the editor to be put right if it is wrong. */
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto copied = SystemClipboard::getTextFromClipboard();
    if (! hasChordsOverWords (copied))
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("New chord chart from copied text"),
                                          tr ("Nothing copied looks like a chord chart.\n\n"
                                          "Select the chords and words where you found them -- chords on a line of their own, "
                                          "above the words -- copy them, and choose this again."));
        return;
    }
    const auto folder = engine.getChartsFolder();
    if (folder == File()) return;
    folder.createDirectory();
    const auto& sg = songs[(size_t) songIndex];
    const File dest = folder.getNonexistentChildFile (File::createLegalFileName (sg.name.isNotEmpty() ? sg.name : "Chart"), ".cho", false);
    if (! dest.replaceWithText (chordProFromChordsOverWords (copied, sg.name, guessKeyOfChordsOverWords (copied)))) return;
    engine.addSongChart (songIndex, { dest.getFileName(), {} });
    refresh();
    showChartViewer (engine, songIndex, (int) engine.getSongs()[(size_t) songIndex].charts.size() - 1);
}

void SongsPanel::attachChartFile (const File& f, int songIndex)
{
    if (songIndex < 0 || songIndex >= (int) engine.getSongs().size()) return;
    if (! f.existsAsFile() || ! isChartFile (f)) return;

    const auto folder = engine.getChartsFolder();
    if (folder == File()) return;
    folder.createDirectory();

    /* Copied in rather than referred to, so the setup and its charts travel
       together. A name already in use gets a number -- unless it is the same
       file again, which just gets listed. */
    File dest = folder.getChildFile (f.getFileName());
    if (dest.existsAsFile() && ! dest.hasIdenticalContentTo (f))
        dest = folder.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension(), true);
    if (! dest.existsAsFile() && ! f.copyFileTo (dest)) return;

    engine.addSongChart (songIndex, { dest.getFileName(), {} });
    prepareChart (dest, songIndex);
    refresh();
}

void SongsPanel::prepareChart (const File& dest, int songIndex)
{
    if (chartKindFor (dest) == "pdf")
        prerenderPdfPagesAsync (dest);      // pages appear on the tablet as they are made
    if (chartKindFor (dest) == "musicxml")
        if (const auto& songs = engine.getSongs(); songIndex >= 0 && songIndex < (int) songs.size())      // written music: its pages are drawn now, in the song's key, ready for the stand
            makeNotationPagesAsync (dest, notationKeyFor (songs[(size_t) songIndex].hasKey() ? songs[(size_t) songIndex].chartRoot() : -1,
                                                          MidiFx::keyIsMinor (songs[(size_t) songIndex].keyMode)));
    if (chartKindFor (dest) == "guitarpro")
        if (const auto& songs = engine.getSongs(); songIndex >= 0 && songIndex < (int) songs.size())      // a tab: every part's pages, the same way
            makeTabPagesAsync (dest, notationKeyFor (songs[(size_t) songIndex].hasKey() ? songs[(size_t) songIndex].chartRoot() : -1,
                                                     MidiFx::keyIsMinor (songs[(size_t) songIndex].keyMode)), -1);
}

//==============================================================================
File SongsPanel::settingsFolder() const
{
    return settings != nullptr ? settings->getFile().getParentDirectory() : File();
}

void SongsPanel::showFilesMenu()
{
    const auto& songs = engine.getSongs();
    const bool have = selectedSong >= 0 && selectedSong < (int) songs.size();
    PopupMenu m;
    const auto name = have ? "\"" + songs[(size_t) selectedSong].name + "\"" : String (tr ("a song  (select one first)"));
    m.addItem (3, tr ("Find songs in the community library..."));
    m.addItem (4, have ? tr ("Share {name} in the community library...", { { "name", name } }) : tr ("Share {name}", { { "name", name } }), have);
    m.addSeparator();
    m.addItem (2, tr ("Open a song file..."));
    m.addItem (1, have ? tr ("Save {name} as a file to send...", { { "name", name } }) : tr ("Save {name}", { { "name", name } }), have);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (filesBtn), [self = SafePointer<SongsPanel> (this), idx = selectedSong] (int r)
    {
        if (self == nullptr) return;
        if ((r == 3 || r == 4) && self->onSongLibrary) self->onSongLibrary (r == 4);
        if (r == 1)
            SongFileWindows::share (self->engine, idx, self->settingsFolder(), self->songFilesFolder(), [self] (const File& f)
            {
                if (self != nullptr) self->rememberSongFilesFolder ({ f });
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("Song saved"),
                                                  tr ("{file}\n\nSend that file to another player: they open it with Share... > Open a song file..., in the songs panel.", { { "file", f.getFullPathName() } }));
            });
        else if (r == 2)
        {
            self->chooser = std::make_unique<FileChooser> (tr ("Open a song file"), self->songFilesFolder(), "*" + String (SongFiles::extension));
            self->chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [self] (const FileChooser& fc)
            {
                if (self == nullptr || fc.getResult() == File()) return;
                self->rememberSongFilesFolder (fc.getResults());
                self->openSongFile (fc.getResult());
            });
        }
    });
}

void SongsPanel::openSongFile (const File& f)
{
    SongFileWindows::open (engine, f, settingsFolder(), [self = SafePointer<SongsPanel> (this)] (int song)
    {
        if (self == nullptr) return;
        const auto& songs = self->engine.getSongs();
        if (song < 0 || song >= (int) songs.size()) return;
        std::vector<String> charts;
        for (const auto& c : songs[(size_t) song].charts) charts.push_back (c.file);
        for (const auto& c : charts) self->prepareChart (self->engine.getChartsFolder().getChildFile (c), song);
        self->findBox.clear();
        self->selectedSong = song;       // shown, not played: what is sounding now goes on
        self->refresh();
    });
}

bool SongsPanel::isInterestedInFileDrag (const StringArray& files)
{
    for (const auto& p : files)
        if (isChartFile (File (p)) || isTrackFile (File (p)) || File (p).hasFileExtension (SongFiles::extension)) return true;
    return false;
}

void SongsPanel::filesDropped (const StringArray& files, int x, int y)
{
    // A song file is a song of its own, wherever it is dropped.
    for (const auto& p : files)
        if (File (p).hasFileExtension (SongFiles::extension)) { openSongFile (File (p)); return; }

    /* Dropped on a song: that song. Dropped on the set: the song at that
       position. Anywhere else: the selected song. */
    const auto& songs = engine.getSongs();
    int song = -1;
    if (songsList.getBounds().contains (x, y))
        song = songAtRow (songsList.getRowContainingPosition (x - songsList.getX(), y - songsList.getY()));
    else if (setList.getBounds().contains (x, y))
    {
        const int pos = setList.getRowContainingPosition (x - setList.getX(), y - setList.getY());
        const int set = engine.getCurrentSet();
        const auto& sets = engine.getSets();
        if (set >= 0 && set < (int) sets.size() && pos >= 0 && pos < (int) sets[(size_t) set].songs.size())
            song = sets[(size_t) set].songs[(size_t) pos];
    }
    if (song < 0 || song >= (int) songs.size()) song = selectedSong;
    if (song < 0 || song >= (int) songs.size()) return;

    for (const auto& p : files)
    {
        const File f (p);
        if (isTrackFile (f)) addTrackFile (f, song);
        else                 attachChartFile (f, song);
    }
}

//==============================================================================
void SongsPanel::addTrackFile (const File& f, int songIndex)
{
    if (songIndex < 0 || songIndex >= (int) engine.getSongs().size()) return;
    if (! f.existsAsFile() || ! isTrackFile (f)) return;
    const auto folder = engine.getChartsFolder();
    if (folder == File()) return;
    folder.createDirectory();

    // Copied beside the setup, like a chart, so the two travel together.
    File dest = folder.getChildFile (f.getFileName());
    if (dest.existsAsFile() && ! dest.hasIdenticalContentTo (f))
        dest = folder.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension(), true);
    if (! dest.existsAsFile() && ! f.copyFileTo (dest)) return;

    StemDef d;
    d.file = dest.getFileName();
    engine.addSongStem (songIndex, d);
    // The song you are building is the one Play should play.
    if (engine.getTrackSong() != songIndex) engine.selectSong (songIndex);
    refresh();
}

/** A song's backing track: its stems, each with an output and a level, and
    the count-in. A window of its own, because it is set up once per song. */
class TracksComponent : public Component,
                        private Timer
{
public:
    TracksComponent (Engine& e, SongsPanel& p, int song) : engine (e), panel (p), songIndex (song)
    {
        addAndMakeVisible (addBtn);
        addBtn.setTooltip (tr ("Audio files (click, cue, stems) play on an output; a MIDI file plays parts on your instruments"));
        addBtn.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> (tr ("Add audio or MIDI files to the backing track"),
                                                     panel.songFilesFolder(), trackFilePatterns());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles
                                    | FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const FileChooser& fc)
            {
                panel.rememberSongFilesFolder (fc.getResults());
                for (const auto& f : fc.getResults()) panel.addTrackFile (f, songIndex);
                rebuild();
            });
        };

        addAndMakeVisible (tempoLabel);
        tempoLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (tempoText);
        tempoText.setTooltip (tr ("The tempo the click, the count-in and the bar lines use. Edit... on the song sets it by hand."));
        addAndMakeVisible (findTempoBtn);
        findTempoBtn.setTooltip (tr ("Listens to the song's longest audio file and finds its tempo and where its first beat falls. "
                                 "For a recording with a steady beat; a track that speeds up or slows down gets the tempo it mostly keeps."));
        findTempoBtn.onClick = [this] { findTempo(); };
        addAndMakeVisible (fileBpmLabel);
        fileBpmLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (fileBpmText);
        fileBpmText.setEditable (true);
        fileBpmText.setJustificationType (Justification::centredRight);
        fileBpmText.setTooltip (tr ("The tempo the audio files were made at (Find the tempo fills it in). With the song's own tempo set to "
                                "something else, the files are stretched to play at the song's tempo. Blank: unknown, so they play as they are."));
        fileBpmText.onTextChange = [this]
        {
            engine.setSongTrackBpm (songIndex, fileBpmText.getText().trim().getDoubleValue());
            refreshTempoRow();
        };
        addAndMakeVisible (transposeTrackBtn);
        transposeTrackBtn.setTooltip (tr ("A song can be transposed, up or down a number of semitones (Edit... on the song), to suit a singer. "
                                      "Ticked, these files move by the same amount: the audio's pitch, and the MIDI files' notes (channel 10, the drums, aside). "
                                      "A file with Moves with the key unticked stays as it is. "
                                      "Nothing needs to know what key the files are in. With the song not transposed, this does nothing."));
        transposeTrackBtn.onClick = [this] { engine.setSongTransposeTrack (songIndex, transposeTrackBtn.getToggleState()); refreshTempoRow(); };
        addAndMakeVisible (halfBtn);
        addAndMakeVisible (doubleBtn);
        halfBtn.setTooltip (tr ("Half the tempo: when the band counts it slower than the detector did"));
        doubleBtn.setTooltip (tr ("Double the tempo: when the band counts it faster than the detector did"));
        halfBtn.onClick = [this] { scaleTempo (0.5); };
        doubleBtn.onClick = [this] { scaleTempo (2.0); };
        addAndMakeVisible (firstBeatLabel);
        firstBeatLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (firstBeatText);
        firstBeatText.setEditable (true);
        firstBeatText.setJustificationType (Justification::centredRight);
        firstBeatText.setTooltip (tr ("Where beat 1 of a bar first falls in the files (minutes:seconds). 0:00.00 when the recording starts on the beat. "
                                  "The click, the count-in and the bar lines line up with it."));
        firstBeatText.onTextChange = [this]
        {
            engine.setSongFirstBeat (songIndex, PartRow::parseTime (firstBeatText.getText()));
            refreshTempoRow();
        };
        addAndMakeVisible (beatBackBtn);
        addAndMakeVisible (beatFwdBtn);
        beatBackBtn.setTooltip (tr ("Move the first beat one beat earlier: when the accent falls on the wrong beat of the bar"));
        beatFwdBtn.setTooltip (tr ("Move the first beat one beat later: when the accent falls on the wrong beat of the bar"));
        beatBackBtn.onClick = [this] { nudgeFirstBeat (-1); };
        beatFwdBtn.onClick = [this] { nudgeFirstBeat (1); };

        addAndMakeVisible (countInLabel);
        countInLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (countInBox);
        countInBox.addItem (tr ("No count-in"), 1);
        for (int b = 1; b <= 8; ++b) countInBox.addItem (String (b) + (b == 1 ? tr (" beat") : tr (" beats")), b + 1);
        countInBox.setTooltip (tr ("Clicks before the track starts, at the song's tempo"));
        countInBox.onChange = [this] { applyCountIn(); };
        addAndMakeVisible (clickLabel);
        clickLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (clickBox);
        clickBox.addItem (tr ("No click"), 1);
        clickBox.addItem (tr ("Click through the song"), 2);
        clickBox.setTooltip (tr ("A metronome through the whole track at the song's tempo, on the same output as the count-in. "
                             "With no files, Play is a plain metronome."));
        clickBox.onChange = [this] { applyCountIn(); };
        addAndMakeVisible (barBox);
        for (int b = 2; b <= 7; ++b) barBox.addItem (tr ("{count} beats per bar", { { "count", String (b) } }), b);
        barBox.setTooltip (tr ("The click is accented on beat 1 of every bar"));
        barBox.onChange = [this] { applyCountIn(); };
        addAndMakeVisible (startLabel);
        startLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (startText);
        startText.setEditable (true);
        startText.setJustificationType (Justification::centredRight);
        startText.setTooltip (tr ("Where Play from the top begins (minutes:seconds). Blank: at the first sound, skipping silence at the head of the files. "
                              "Set it past a lead-in you do not want to hear, such as a count-in recorded in the file; or right-click the timeline there."));
        startText.onTextChange = [this]
        {
            engine.setSongStart (songIndex, startText.getText().trim().isEmpty() ? 0.0 : PartRow::parseTime (startText.getText()));
            refreshTempoRow();
        };
        addAndMakeVisible (countInOutLabel);
        countInOutLabel.setColour (Label::textColourId, textDim);
        addAndMakeVisible (countInOutBox);
        countInOutBox.setTooltip (tr ("Which output hears the count-in and the click (your in-ears)"));
        countInOutBox.onChange = [this] { applyCountIn(); };

        for (auto* h : { &partsHeader, &trackHeader })
        {
            addAndMakeVisible (*h);
            h->setColour (Label::textColourId, perf::theme::heading);
            h->setFont (FontOptions (13.0f, Font::bold));
        }
        addAndMakeVisible (partsIntro);
        partsIntro.setColour (Label::textColourId, textDim);
        partsIntro.setFont (FontOptions (12.0f));
        partsIntro.setJustificationType (Justification::topLeft);
        partsIntro.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (partsView);
        partsView.setViewedComponent (&partsList, false);
        partsView.setScrollBarsShown (true, false);
        addAndMakeVisible (noParts);
        noParts.setColour (Label::textColourId, textDim);
        noParts.setJustificationType (Justification::centredLeft);
        addAndMakeVisible (addPartBtn);
        addPartBtn.setColour (TextButton::buttonColourId, accentDim);
        addPartBtn.onClick = [this]
        {
            if (byHand) engine.addScene (songIndex, {});
            else timeline->markHere();
            tell();
            later();
        };
        addAndMakeVisible (pcPicks);
        pcPicks.addItemList ({ tr ("Program changes pick a sound"), tr ("Program changes pick the part"), tr ("Program changes pick the song") }, 1);
        pcPicks.setTooltip (tr ("What a program change picks, in every song, from any input -- a keyboard's patch buttons, a MIDI foot controller. "
                            "A sound: the sound of that number, 000-127, on that input, as a synth does. The part: this song's parts, 1 the "
                            "first, on every input -- the same buttons work in every song. The song: the song in the set list, 1 the first. "
                            "The same choice is under Options > Inputs."));
        pcPicks.setSelectedItemIndex ((int) engine.getSetup().programChangesPick, dontSendNotification);
        pcPicks.onChange = [this] { engine.setProgramChangesPick ((Setup::PcPicks) pcPicks.getSelectedItemIndex()); tell(); };
        addAndMakeVisible (jumpLabel);
        jumpLabel.setColour (Label::textColourId, textDim);
        jumpLabel.setJustificationType (Justification::centredRight);
        addAndMakeVisible (jumpBox);
        jumpBox.addItem (tr ("at the end of the part"), 1);
        jumpBox.addItem (tr ("on the next bar"), 2);
        jumpBox.addItem (tr ("on the next beat"), 3);
        jumpBox.setTooltip (tr ("While the backing track plays, when Next part, Go, a part tapped on the tablet or a program change takes effect. "
                            "At the end of the part: the band finishes the part it is in, and a vamp plays out its pass (Next part lets it go). "
                            "On the next bar or beat: straight away, on the song's own beat (its tempo and First beat below), vamp or not. "
                            "The track always moves on into the next part by itself at the end of each part."));
        jumpBox.onChange = [this]
        {
            const int id = jumpBox.getSelectedId();
            engine.setSongJumpAt (songIndex, id == 2 ? SongDef::JumpAt::nextBar : id == 3 ? SongDef::JumpAt::nextBeat : SongDef::JumpAt::endOfPart);
            tell();
        };
        addAndMakeVisible (noTrack);
        noTrack.setColour (Label::textColourId, textDim);
        noTrack.setFont (FontOptions (12.0f));
        noTrack.setJustificationType (Justification::topLeft);
        noTrack.setText (tr ("None: this song is played by hand. Add audio or MIDI files, or turn on the click, and its parts get a timeline "
                         "and play in time with the track."), dontSendNotification);

        timeline = std::make_unique<TrackTimeline> (engine, songIndex);
        addAndMakeVisible (*timeline);
        timeline->onMarkersChanged = [this] { tell(); rebuild(); };
        timeline->onEditActions = [this] (int marker) { editActions (marker); };
        timeline->onHint = [this] (const String& t) { timelineHint.setText (t.isNotEmpty() ? t : kTimelineHint, dontSendNotification); };
        addAndMakeVisible (timelineHint);
        timelineHint.setText (kTimelineHint, dontSendNotification);
        timelineHint.setColour (Label::textColourId, textDim);
        timelineHint.setFont (FontOptions (11.5f));
        timelineHint.setMinimumHorizontalScale (0.8f);

        addAndMakeVisible (playBtn);
        playBtn.setTooltip (tr ("Play the backing track from the green cue (click the timeline to move it). Space does the same."));
        playBtn.onClick = [this] { timeline->togglePlay(); };
        addAndMakeVisible (zoomOutBtn);
        addAndMakeVisible (zoomInBtn);
        addAndMakeVisible (fitBtn);
        zoomOutBtn.setTooltip (tr ("Zoom out (or Ctrl+wheel on the timeline)"));
        zoomInBtn.setTooltip (tr ("Zoom in (or Ctrl+wheel on the timeline)"));
        fitBtn.setTooltip (tr ("Show the whole song"));
        zoomOutBtn.onClick = [this] { timeline->zoomBy (1.0f / 1.5f); };
        zoomInBtn.onClick = [this] { timeline->zoomBy (1.5f); };
        fitBtn.onClick = [this] { timeline->zoomToFit(); };

        addAndMakeVisible (hint);
        hint.setColour (Label::textColourId, textDim);
        hint.setFont (FontOptions (12.0f));
        hint.setJustificationType (Justification::topLeft);
        hint.setText (tr ("Audio files play on an output; put a click or cue file on your in-ear output. "
                      "A MIDI file plays parts: click a part's sound to choose what plays it. "
                      "Play (songs panel, tablet or footswitch) starts everything together, after the count-in; "
                      "the click is a metronome through the song for the in-ears."), dontSendNotification);

        rebuild();
        startTimerHz (5);
    }

    int getSongIndex() const { return songIndex; }

    /** The height that shows everything without squeezing: the timeline at its least, every
        file's row, and the tempo, click and transpose rows under them. */
    int neededHeight() const
    {
        const int stemsHeight = [this] { int h = 0; for (auto& row : rows) h += row->preferredHeight(); return h; }();
        const int trackBelow = 12 + 20 + stemsHeight + 6 + 26 + (byHand ? 6 + 24 + 6 + 34 : 12 + 24 + 6 + 24 + 6 + 24 + 10 + 60);
        const int partsHeight = partRows.empty() ? 30 : (int) partRows.size() * 32;
        int h = 10 + 20 + 46 + 4;
        if (! byHand && timeline != nullptr) h += timeline->preferredHeight() + 4 + 26 + 6;
        return h + (byHand ? 30 : jmin (partsHeight, 6 * 32)) + 6 + 26 + trackBelow + 10;
    }

    ~TracksComponent() override
    {
        if (detectStop != nullptr) detectStop->store (true);
        if (detectThread.joinable()) detectThread.join();
    }

    void rebuild()
    {
        rows.clear();
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size()) return;
        const auto& sg = songs[(size_t) songIndex];

        for (int i = 0; i < (int) sg.stems.size(); ++i)
        {
            auto row = std::make_unique<Row> (*this, i, sg.stems[(size_t) i]);
            addAndMakeVisible (row.get());
            rows.push_back (std::move (row));
        }

        /* One list of parts for every song. Played by hand (no files, no
           click), the parts come in order from Next part and the songs
           panel's buttons; with a backing track, each starts at a time on
           the timeline and the track enters it as it plays. */
        const bool wasByHand = byHand;
        byHand = sg.isPlayedByHand();
        if (wasByHand && ! byHand && timeline != nullptr && isShowing())
        {
            // It has just got a track: make room for the timeline and the tempo rows, and show the whole song.
            if (auto* w = findParentComponentOfClass<DocumentWindow>(); w != nullptr && w->getHeight() < 800)
            {
                const auto screen = w->getParentMonitorArea().reduced (0, 20);
                w->setBounds (w->getBounds().withHeight (jmin (840, screen.getHeight() - 40)).constrainedWithin (screen));
            }
            MessageManager::callAsync ([self = SafePointer<TracksComponent> (this)] { if (self != nullptr && self->timeline != nullptr) self->timeline->zoomToFit(); });
        }
        for (auto* c : std::initializer_list<Component*> { timeline.get(), &playBtn, &zoomOutBtn, &zoomInBtn, &fitBtn, &timelineHint,
                                                           &tempoLabel, &tempoText, &findTempoBtn, &halfBtn, &doubleBtn, &fileBpmLabel, &fileBpmText,
                                                           &firstBeatLabel, &firstBeatText, &beatBackBtn, &beatFwdBtn, &countInOutLabel, &countInOutBox,
                                                           &startLabel, &startText, &transposeTrackBtn, &hint })
            c->setVisible (! byHand);
        /* Finding the tempo, the files' own tempo and their first beat are about
           audio: a MIDI file brings its own, so with no audio they would only ask
           a question there is nothing to answer ("Files at ?"). */
        const bool audio = std::any_of (sg.stems.begin(), sg.stems.end(), [] (const auto& st) { return ! st.isMidi(); });
        for (auto* c : std::initializer_list<Component*> { &findTempoBtn, &halfBtn, &doubleBtn, &fileBpmLabel, &fileBpmText,
                                                           &firstBeatLabel, &firstBeatText, &beatBackBtn, &beatFwdBtn })
            c->setVisible (! byHand && audio);
        noTrack.setVisible (byHand);
        jumpLabel.setVisible (! byHand);
        jumpBox.setVisible (! byHand);
        jumpBox.setSelectedId (sg.jumpAt == SongDef::JumpAt::nextBar ? 2 : sg.jumpAt == SongDef::JumpAt::nextBeat ? 3 : 1, dontSendNotification);
        if (timeline != nullptr && ! byHand) timeline->refresh();
        partsIntro.setText (byHand
            ? String (tr ("A part is a stretch of the song -- intro, verse, chorus, solo -- and what every keyboard plays in it: its sound, each instrument "
                      "on or off and at its level, plus anything under Actions. Set the keyboards up for the first part and press + Add part; "
                      "set them for the next and add another. Next part (songs panel, footswitch, tablet) steps through them; Go jumps to one, and Learn gives it a key, pad or pedal that does."))
            : String (tr ("The track plays from part to part by itself, each starting where its flag is on the timeline: double-click the timeline to start "
                      "one, or press + Add part while it plays. Next part and Go jump, landing as \"A part asked for starts\" says below. "
                      "A vamp part repeats until Next part. Capture makes a part what every keyboard plays now.")),
            dontSendNotification);
        noParts.setText (byHand ? tr ("No parts yet: the whole song is one. Set every keyboard for the first part, then press + Add part.")
                                : tr ("No parts yet: the whole song is one. Double-click the timeline where the next part starts."),
                         dontSendNotification);
        addPartBtn.setTooltip (byHand ? tr ("A new part at the end: what every keyboard plays right now -- its sound, each instrument on or off and at its level")
                                      : tr ("A new part where the track is playing now, or at the green cue while it is stopped"));
        partRows.clear();
        current = currentPart();
        for (int i = 0; i < (int) sg.markers.size(); ++i)
        {
            auto row = std::make_unique<PartRow> (*this, i, sg.markers[(size_t) i], byHand, i == current);
            partsList.addAndMakeVisible (row.get());
            partRows.push_back (std::move (row));
        }
        noParts.setVisible (partRows.empty());

        refreshTempoRow();
        fillOutputs (countInOutBox, sg.countInOutput);
        countInBox.setSelectedId (sg.countInBeats + 1, dontSendNotification);
        clickBox.setSelectedId (sg.click ? 2 : 1, dontSendNotification);
        barBox.setSelectedId (jlimit (2, 7, sg.beatsPerBar), dontSendNotification);
        barBox.setEnabled (sg.click);
        countInOutBox.setEnabled (sg.countInBeats > 0 || sg.click);
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        const int stemsHeight = [this] { int h = 0; for (auto& row : rows) h += row->preferredHeight(); return h; }();
        // Below the parts: the track's files, then its tempo and click rows (one row when played by hand).
        const int trackBelow = 12 + 20 + stemsHeight + 6 + 26 + (byHand ? 6 + 24 + 6 + 34 : 12 + 24 + 6 + 24 + 6 + 24 + 10 + 60);
        const int partsHeight = partRows.empty() ? 30 : (int) partRows.size() * 32;

        partsHeader.setBounds (r.removeFromTop (20));
        partsIntro.setBounds (r.removeFromTop (46));
        r.removeFromTop (4);
        if (! byHand && timeline != nullptr)
        {
            // The timeline takes whatever height the rest leaves: a bigger window shows more of the music.
            const int rest = 26 + 6 + jmin (partsHeight, 6 * 32) + 6 + 26 + trackBelow;
            timeline->setBounds (r.removeFromTop (jmax (timeline->preferredHeight(), r.getHeight() - rest)));
            r.removeFromTop (4);
            auto b = r.removeFromTop (26);
            playBtn.setBounds (b.removeFromLeft (70));          b.removeFromLeft (14);
            zoomOutBtn.setBounds (b.removeFromLeft (30));       b.removeFromLeft (4);
            zoomInBtn.setBounds (b.removeFromLeft (30));        b.removeFromLeft (4);
            fitBtn.setBounds (b.removeFromLeft (i18n::current() == "en" ? 40 : roomFor (fitBtn, 40, b.getHeight())));          b.removeFromLeft (10);
            timelineHint.setBounds (b);
            r.removeFromTop (6);
        }
        const int listH = byHand ? jmax (30, r.getHeight() - 6 - 26 - trackBelow) : jmin (partsHeight, 6 * 32);
        auto listArea = r.removeFromTop (listH);
        noParts.setBounds (listArea.withHeight (30));
        partsView.setBounds (listArea);
        const int w = partsView.getMaximumVisibleWidth();
        partsList.setSize (jmax (1, w), jmax (1, (int) partRows.size() * 32));
        int y = 0;
        for (auto& row : partRows) { row->setBounds (0, y, w, 30); y += 32; }
        r.removeFromTop (6);
        auto addRow = r.removeFromTop (26);
        addPartBtn.setBounds (addRow.removeFromLeft (130));
        addRow.removeFromLeft (16);
        pcPicks.setBounds (addRow.removeFromLeft (jmin (addRow.getWidth(), 250)));
        if (! byHand)
        {
            jumpBox.setBounds (addRow.removeFromRight (jmin (addRow.getWidth() / 2, 190)));
            jumpLabel.setBounds (addRow);
        }

        r.removeFromTop (12);
        trackHeader.setBounds (r.removeFromTop (20));
        for (auto& row : rows) row->setBounds (r.removeFromTop (row->preferredHeight()));
        r.removeFromTop (6);
        addBtn.setBounds (r.removeFromTop (26).removeFromLeft (180));
        if (byHand)
        {
            r.removeFromTop (6);
            auto c = r.removeFromTop (24);
            countInLabel.setBounds (c.removeFromLeft (70));
            countInBox.setBounds (c.removeFromLeft (130));
            c.removeFromLeft (16);
            clickLabel.setBounds (c.removeFromLeft (40));
            clickBox.setBounds (c.removeFromLeft (190));
            c.removeFromLeft (8);
            barBox.setBounds (c.removeFromLeft (150));
            r.removeFromTop (6);
            noTrack.setBounds (r.removeFromTop (34));
            return;
        }
        r.removeFromTop (12);
        auto c = r.removeFromTop (24);
        tempoLabel.setBounds (c.removeFromLeft (50));
        tempoText.setBounds (c.removeFromLeft (190));
        findTempoBtn.setBounds (c.removeFromLeft (170));   c.removeFromLeft (4);
        halfBtn.setBounds (c.removeFromLeft (30));          c.removeFromLeft (4);
        doubleBtn.setBounds (c.removeFromLeft (30));        c.removeFromLeft (10);
        fileBpmLabel.setBounds (c.removeFromLeft (50));
        fileBpmText.setBounds (c.removeFromLeft (52));      c.removeFromLeft (10);
        firstBeatLabel.setBounds (c.removeFromLeft (60));
        firstBeatText.setBounds (c.removeFromLeft (64));   c.removeFromLeft (4);
        beatBackBtn.setBounds (c.removeFromLeft (50));     c.removeFromLeft (4);
        beatFwdBtn.setBounds (c.removeFromLeft (50));
        r.removeFromTop (6);
        c = r.removeFromTop (24);
        countInLabel.setBounds (c.removeFromLeft (70));
        countInBox.setBounds (c.removeFromLeft (130));
        c.removeFromLeft (16);
        clickLabel.setBounds (c.removeFromLeft (40));
        clickBox.setBounds (c.removeFromLeft (190));
        c.removeFromLeft (8);
        barBox.setBounds (c.removeFromLeft (150));
        r.removeFromTop (6);
        c = r.removeFromTop (24);
        countInOutLabel.setBounds (c.removeFromLeft (70));
        countInOutBox.setBounds (c.removeFromLeft (240));
        c.removeFromLeft (16);
        startLabel.setBounds (c.removeFromLeft (66));
        startText.setBounds (c.removeFromLeft (90));
        c.removeFromLeft (16);
        transposeTrackBtn.setBounds (c.removeFromLeft (jmin (c.getWidth(), 380)));
        r.removeFromTop (10);
        hint.setBounds (r.removeFromTop (60));
    }

private:
    struct Row : public Component
    {
        Row (TracksComponent& o, int i, const StemDef& d) : owner (o), index (i), def (d)
        {
            addAndMakeVisible (name);
            addChildComponent (partsCap);
            partsCap.setText (tr ("Each part of the file: what plays it, its level (0 dB = as the file has it), and M to mute it"), dontSendNotification);
            partsCap.setFont (FontOptions (11.0f));
            partsCap.setColour (Label::textColourId, textDim);
            name.setText (d.displayName(), dontSendNotification);
            name.setEditable (true);
            name.setTooltip (d.file);
            name.onTextChange = [this] { def.name = name.getText().trim(); owner.engine.setSongStem (owner.songIndex, index, def); };

            if (d.isMidi())
            {
                /* A MIDI file is another player in the band: it plays parts,
                   and each part plays on an instrument. The parts are listed
                   here with what plays them; the notes have a window of their own. */
                addAndMakeVisible (notes);
                notes.setTooltip (tr ("The notes: a piano roll to move, add and delete them, and change velocities"));
                notes.onClick = [this] { owner.showChannelRoutes (index); };
                String err;
                if (doc.load (owner.engine.getChartsFolder().getChildFile (d.file), err))
                    for (int ch = 1; ch <= 16; ++ch)
                        if (doc.channelUsed (ch)) addPart (ch);
                if (parts.empty())
                {
                    addAndMakeVisible (empty);
                    empty.setColour (Label::textColourId, err.isNotEmpty() ? Colours::orange : textDim);
                    empty.setText (err.isNotEmpty() ? err : String (tr ("No notes in this file")), dontSendNotification);
                }
                else if (const auto why = GmSynth::unavailableReason (owner.engine.getGmSoundfont()); why.isNotEmpty())
                {
                    addAndMakeVisible (empty);
                    empty.setColour (Label::textColourId, Colours::orange);
                    empty.setText (tr ("No General MIDI sounds: {reason}. Give each part one of your own instruments.", { { "reason", why } }), dontSendNotification);
                }
                refreshParts();
            }
            else
            {
                addAndMakeVisible (output);
                output.setTooltip (tr ("Which output this file plays on"));
                owner.fillOutputs (output, d.output);
                output.onChange = [this] { def.output = output.getSelectedId() - 1; owner.engine.setSongStem (owner.songIndex, index, def); };

                addAndMakeVisible (gain);
                gain.setRange (-60.0, 12.0, 0.5);
                gain.setScrollWheelEnabled (false);
                gain.setSliderStyle (Slider::LinearBar);
                gain.setTextValueSuffix (tr (" dB"));
                gain.setDoubleClickReturnValue (true, 0.0);
                gain.setTooltip (tr ("This file's level. Double-click for 0 dB"));
                gain.setValue (d.gainDb, dontSendNotification);
                gain.onValueChange = [this] { def.gainDb = (float) gain.getValue(); owner.engine.setSongStem (owner.songIndex, index, def); };
            }
            addAndMakeVisible (followsKey);
            followsKey.setToggleState (d.followsKey, dontSendNotification);
            followsKey.setTooltip (String (tr ("With \"Shift the files too\" ticked, this file moves with the song's transpose. "))
                                   + (d.isMidi() ? tr ("Channel 10, the drums, never moves. Untick it for drums on another channel, or a part already in the key you want.")
                                                 : tr ("Untick it for a drum loop, a sound effect, or a part already in the key you want: it plays as it is.")));
            followsKey.onClick = [this] { def.followsKey = followsKey.getToggleState(); owner.engine.setSongStem (owner.songIndex, index, def); };
            addAndMakeVisible (remove);
            remove.setTooltip (tr ("Take this file off the song. It stays in the setup's folder."));
            remove.onClick = [this] { owner.engine.removeSongStem (owner.songIndex, index); MessageManager::callAsync ([o = SafePointer<TracksComponent> (&owner)] { if (o != nullptr) o->rebuild(); }); };
        }

        int preferredHeight() const { return 30 + (parts.empty() ? 0 : 18) + (int) parts.size() * 28 + (def.isMidi() && empty.isVisible() ? 24 : 0); }

        void resized() override
        {
            auto all = getLocalBounds();
            auto r = all.removeFromTop (30).reduced (0, 2);
            remove.setBounds (r.removeFromRight (28));     r.removeFromRight (6);
            followsKey.setBounds (r.removeFromRight (150)); r.removeFromRight (6);
            if (def.isMidi())
                notes.setBounds (r.removeFromRight (100));
            else
            {
                gain.setBounds (r.removeFromRight (110));
                r.removeFromRight (6);
                output.setBounds (r.removeFromRight (180));
            }
            r.removeFromRight (6);
            name.setBounds (r);
            if (parts.empty() && empty.isVisible()) empty.setBounds (all.removeFromTop (24).withTrimmedLeft (24));
            partsCap.setVisible (! parts.empty());
            if (! parts.empty()) partsCap.setBounds (all.removeFromTop (18).withTrimmedLeft (24));
            for (auto& p : parts)
            {
                auto line = all.removeFromTop (28).reduced (0, 3);
                line.removeFromLeft (24);
                p->mute.setBounds (line.removeFromRight (28));  line.removeFromRight (6);
                p->level.setBounds (line.removeFromRight (100)); line.removeFromRight (6);
                p->open.setBounds (line.removeFromRight (64));  line.removeFromRight (6);
                p->plays.setBounds (line.removeFromRight (jmin (300, line.getWidth() / 2))); line.removeFromRight (6);
                p->label.setBounds (line);
            }
            if (! parts.empty() && empty.isVisible()) empty.setBounds (all.removeFromTop (24).withTrimmedLeft (24));
        }

        void paint (Graphics& g) override
        {
            if (parts.empty()) return;
            g.setColour (textDim.withAlpha (0.35f));
            g.drawVerticalLine (12, 30.0f, (float) getHeight() - 4.0f);
        }

        // --- the parts -----------------------------------------------------------
        struct Part
        {
            int channel = 1;
            Label label;
            TextButton plays, mute { "M" }, open;     // open: the plugin's window, or a MIDI device's patch
            Slider level;
        };

        void addPart (int ch)
        {
            auto p = std::make_unique<Part>();
            p->channel = ch;
            const auto partName = doc.partName (ch);
            p->label.setText (tr ("Ch {channel}   {input}", { { "channel", String (ch) }, { "input", (partName.isNotEmpty() ? partName : (ch == 10 ? String (tr ("Drums")) : String (GmSynth::programName (doc.firstProgram (ch))))) } }), dontSendNotification);
            p->label.setFont (FontOptions (13.0f));
            p->plays.setTooltip (tr ("What plays this part"));
            p->plays.onClick = [this, ch] { choosePlays (ch); };
            p->level.setSliderStyle (Slider::LinearBar);
            p->level.setRange (-60.0, 12.0, 0.5);
            p->level.setScrollWheelEnabled (false);
            p->level.setTextValueSuffix (tr (" dB"));
            p->level.setTooltip (tr ("This part's level. 0 dB is as the file has it; double-click to go back there"));
            p->level.onValueChange = [this, ch] { setLevel (ch, (float) partFor (ch)->level.getValue()); };
            p->mute.setClickingTogglesState (true);
            p->mute.setColour (TextButton::buttonOnColourId, Colours::orangered);
            p->mute.setTooltip (tr ("Mute this part"));
            p->mute.onClick = [this, ch] { setMuted (ch, partFor (ch)->mute.getToggleState()); };
            p->open.onClick = [this, ch] { openPart (ch); };
            for (auto* c : std::initializer_list<Component*> { &p->label, &p->plays, &p->level, &p->mute })
                addAndMakeVisible (c);
            addChildComponent (p->open);
            parts.push_back (std::move (p));
        }

        Part* partFor (int ch) { for (auto& p : parts) if (p->channel == ch) return p.get(); return nullptr; }

        int track() const      { return owner.engine.getTrackInput(); }
        int program() const    { const auto& songs = owner.engine.getSongs(); return owner.songIndex < (int) songs.size() ? songs[(size_t) owner.songIndex].programFor (track()) : -1; }
        const ProgramDef* programDef() const
        {
            const auto& inputs = owner.engine.getSetup().inputs;
            const int t = track(), p = program();
            return t >= 0 && t < (int) inputs.size() && p >= 0 ? &inputs[(size_t) t].programs[(size_t) p] : nullptr;
        }
        const SlotDef* instrumentFor (int ch, int* indexOut = nullptr) const
        {
            auto* pd = programDef();
            if (pd == nullptr) return nullptr;
            const int sl = owner.engine.partInstrument (track(), program(), ch);
            if (indexOut != nullptr) *indexOut = sl;
            return sl >= 0 ? &pd->slots[(size_t) sl] : nullptr;
        }

        /** A GM part's level is relative to what the file asks for: 0 dB is
            the file's own CC 7 (100 when it sets none), by a fader's law. */
        int fileCc (int ch) const      { const int v = doc.firstController (ch, 7); return v > 0 ? v : 100; }
        static float ccToDb (int cc, int base) { return cc <= 0 ? -60.0f : jmax (-60.0f, 40.0f * std::log10 ((float) cc / (float) base)); }
        static int   dbToCc (float dB, int base) { return jlimit (0, 127, (int) std::lround ((float) base * std::pow (10.0f, dB / 40.0f))); }

        void refreshParts()
        {
            for (auto& p : parts)
            {
                const auto* sd = instrumentFor (p->channel);
                p->plays.setButtonText (partInstrumentName (owner.engine, track(), program(), p->channel, doc.firstProgram (p->channel)));
                const bool loading = sd != nullptr && ! sd->isGm() && owner.engine.isPluginLoading (track(), program(), owner.engine.partInstrument (track(), program(), p->channel));
                p->plays.setColour (TextButton::textColourOffId, sd == nullptr || loading ? textDim : Colours::white);
                p->level.setEnabled (sd != nullptr);
                p->mute.setEnabled (sd != nullptr);
                // A plugin has a window to open; a MIDI device has a patch to send.
                p->open.setVisible (sd != nullptr && (sd->isPlugin() || sd->isExternal()));
                if (sd != nullptr && sd->isPlugin()) { p->open.setButtonText (loading ? tr ("Loading") : tr ("Window")); p->open.setEnabled (! loading); }
                if (sd != nullptr && sd->isExternal()) { p->open.setButtonText (tr ("Patch recall...")); p->open.setEnabled (true); }
                if (sd == nullptr) { p->mute.setToggleState (false, dontSendNotification); continue; }
                if (sd->isGm())
                {
                    const auto& gc = sd->gmChannels[(size_t) p->channel - 1];
                    p->level.setDoubleClickReturnValue (true, 0.0);
                    p->level.setValue (gc.volume >= 0 ? ccToDb (gc.volume, fileCc (p->channel)) : 0.0f, dontSendNotification);
                    p->mute.setToggleState (owner.engine.isPartMuted (track(), program(), p->channel), dontSendNotification);
                }
                else
                {
                    p->level.setDoubleClickReturnValue (true, 0.0);
                    p->level.setValue (sd->gainDb, dontSendNotification);
                    p->mute.setToggleState (owner.engine.isPartMuted (track(), program(), p->channel), dontSendNotification);
                }
            }
        }

        void setLevel (int ch, float dB)
        {
            int sl = -1;
            const auto* sd = instrumentFor (ch, &sl);
            if (sd == nullptr) return;
            if (sd->isGm())
            {
                auto gc = sd->gmChannels[(size_t) ch - 1];
                gc.volume = std::abs (dB) < 0.01f ? -1 : dbToCc (dB, fileCc (ch));      // at 0 dB the file has it
                owner.engine.setGmChannel (track(), program(), sl, ch, gc);
            }
            else
                owner.engine.setSlotGainDbInSound (track(), program(), sl, dB);
        }

        void setMuted (int ch, bool muted)   { owner.engine.setPartMuted (track(), program(), ch, muted); }

        void openPart (int ch)
        {
            int sl = -1;
            const auto* sd = instrumentFor (ch, &sl);
            if (sd == nullptr) return;
            auto& engine = owner.engine;
            if (sd->isPlugin())
            {
                // The one opener: the same title and the same word when it fails, wherever a window is asked for.
                if (const auto problem = engine.openPluginWindow (track(), program(), sl, -1); problem.isNotEmpty())
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, sd->displayName(), problem);
            }
            else if (sd->isExternal())
            {
                const int t = track(), p = program();
                Component::SafePointer<Row> self (this);
                showPatchRecallDialog (sd->midiOutName, sd->bankMsb, sd->bankLsb, sd->patch, [self, &engine, t, p, sl] (int msb, int lsb, int patch)
                {
                    engine.setSlotPatch (t, p, sl, msb, lsb, patch);
                    if (self != nullptr) self->refreshParts();
                });
            }
        }

        /** What plays this part: a General MIDI instrument, one of your
            programs (by keyboard, then by name), a MIDI device straight from
            its port, something already in the song's program, or nothing.
            Your programs are where your sounds are -- plugins, hardware,
            splits and layers, all set up -- so the menu offers those rather
            than a plugin from scratch; a device is offered for the things
            that are not a program, lights above all. */
        void choosePlays (int ch)
        {
            auto& engine = owner.engine;
            const int p = engine.ensureTrackProgram (owner.songIndex);
            const int t = engine.getTrackInput();
            if (p < 0 || t < 0) return;
            const auto& prog = engine.getSetup().inputs[(size_t) t].programs[(size_t) p];
            const int current = engine.partInstrument (t, p, ch);
            const auto* cur = current >= 0 ? &prog.slots[(size_t) current] : nullptr;
            const int fileProgram = doc.firstProgram (ch);

            PopupMenu m;
            const bool gmNow = cur != nullptr && cur->isGm();
            const int gmChoice = gmNow ? cur->gmChannels[(size_t) ch - 1].program : -2;
            m.addItem (2, tr ("{sound}   (what the file asks for, General MIDI)", { { "sound", (ch == 10 ? gmKitName (fileProgram) : String (GmSynth::programName (fileProgram))) } }),
                       GmSynth::isAvailable(), gmChoice == -1);
            {
                PopupMenu gm;
                if (ch == 10) { addGmKitsToMenu (gm, 1000, gmChoice); gm.addSeparator(); }
                addGmInstrumentsToMenu (gm, 200000, gmChoice);      // above every other id here
                m.addSubMenu (ch == 10 ? tr ("Another General MIDI kit or instrument") : tr ("Another General MIDI instrument"), gm, GmSynth::isAvailable(), nullptr, gmChoice >= 0);
            }
            m.addSeparator();
            /* Each keyboard's programs, as its program pages have them
               (grouped when they are), then whatever it happens to be playing. */
            const auto& inputs = engine.getSetup().inputs;
            const bool keysNow = cur != nullptr && cur->isInput();
            for (int i = 0; i < (int) inputs.size(); ++i)
            {
                const auto& in = inputs[(size_t) i];
                if (in.isAudio() || in.isTrack()) continue;
                PopupMenu programs;
                String group;
                bool any = false;
                for (int k = 0; k < (int) in.programs.size(); ++k)
                {
                    const auto& pd = in.programs[(size_t) k];
                    if (pd.isEmpty() && pd.name.isEmpty()) continue;
                    if (pd.group.isNotEmpty() && pd.group != group) { programs.addSectionHeader (pd.group); group = pd.group; }
                    programs.addItem (10000 + i * 128 + k, String (k).paddedLeft ('0', 3) + "  " + (pd.name.isNotEmpty() ? pd.name : String (tr ("(unnamed)"))),
                                      true, keysNow && cur->targetInput == i && cur->targetProgram == k);
                    any = true;
                }
                if (! any) programs.addItem (9999, tr ("No sounds yet: select that keyboard under INPUTS and name a sound in the Sounds list"), false);
                programs.addSeparator();
                programs.addItem (2000 + i, tr ("Whatever {name} is playing", { { "name", in.name } }), true, keysNow && cur->targetInput == i && cur->targetProgram < 0);
                m.addSubMenu (tr ("{name}'s sounds", { { "name", in.name } }), programs, true, nullptr, keysNow && cur->targetInput == i);
            }
            /* A microphone: the part makes no sound of its own, the Harmony or
               Vocoder on that input sings its notes. */
            for (int i = 0; i < (int) inputs.size(); ++i)
                if (inputs[(size_t) i].isAudio())
                    m.addItem (2000 + i, tr ("The Harmony or Vocoder on {name}   (the voice sings these notes)", { { "name", inputs[(size_t) i].name } }), true,
                               keysNow && cur->targetInput == i);
            // A MIDI device straight from the port: a hardware synth or module, a lighting controller.
            Array<MidiDeviceInfo> ports;
            ports = Engine::midiOutputDevices();
            {
                PopupMenu devices;
                for (int k = 0; k < ports.size(); ++k) devices.addItem (4000 + k, ports[k].name);
                if (ports.isEmpty()) devices.addItem (3999, tr ("No MIDI interface connected"), false);
                m.addSubMenu (tr ("A MIDI device (hardware synth, lights)"), devices);
            }
            bool header = false;
            for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
            {
                const auto& sd = prog.slots[(size_t) sl];
                if (sd.isGm() || sd.isInput()) continue;
                if (! header) { m.addSectionHeader (tr ("Already in this song")); header = true; }
                m.addItem (100 + sl, sd.displayName(), true, sl == current);
            }
            m.addSeparator();
            m.addItem (1, tr ("Nothing"), true, cur == nullptr);

            Component::SafePointer<Row> self (this);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (partFor (ch)->plays), [self, ch, t, p, ports] (int r)
            {
                if (self == nullptr || r < 1) return;
                auto* thisRow = self.getComponent();
                auto& e = thisRow->owner.engine;
                auto slotsNow = [&] { return (int) e.getSetup().inputs[(size_t) t].programs[(size_t) p].slots.size(); };
                auto gmSlot = [&]
                {
                    const auto& slots = e.getSetup().inputs[(size_t) t].programs[(size_t) p].slots;
                    for (int sl = 0; sl < (int) slots.size(); ++sl) if (slots[(size_t) sl].isGm()) return sl;
                    e.addGmSlot (t, p);
                    return slotsNow() - 1;
                };
                if (r == 1) e.assignPart (t, p, ch, -1);
                else if (r == 2 || (r >= 1000 && r < 1128) || r >= 200000)
                {
                    const int g = gmSlot();
                    e.assignPart (t, p, ch, g);
                    auto gc = e.getSetup().inputs[(size_t) t].programs[(size_t) p].slots[(size_t) g].gmChannels[(size_t) ch - 1];
                    gc.program = r == 2 ? -1 : r >= 200000 ? r - 200000 : r - 1000;
                    e.setGmChannel (t, p, g, ch, gc);
                }
                else if (r >= 100 && r < 1000) e.assignPart (t, p, ch, r - 100);
                else if ((r >= 2000 && r < 3000) || r >= 10000)
                {
                    // A keyboard's program, or whatever it is playing: one slot per choice, shared by the parts that make it.
                    const int target = r >= 10000 ? (r - 10000) / 128 : r - 2000;
                    const int targetProgram = r >= 10000 ? (r - 10000) % 128 : -1;
                    const auto& slots = e.getSetup().inputs[(size_t) t].programs[(size_t) p].slots;
                    int sl = -1;
                    for (int k = 0; k < (int) slots.size(); ++k)
                        if (slots[(size_t) k].isInput() && slots[(size_t) k].targetInput == target && slots[(size_t) k].targetProgram == targetProgram) sl = k;
                    if (sl < 0 && e.addInputSlot (t, p, target, targetProgram)) sl = slotsNow() - 1;
                    if (sl >= 0) e.assignPart (t, p, ch, sl);
                }
                else if (r >= 4000 && r < 4000 + ports.size())
                {
                    if (e.addExternalSlot (t, p, ports[r - 4000])) e.assignPart (t, p, ch, slotsNow() - 1);
                }
                thisRow->refreshParts();
            });
        }

        TracksComponent& owner;
        int index;
        StemDef def;
        MidiDoc doc;
        Label name, empty, partsCap;
        ComboBox output;
        TextButton notes { tr ("Edit notes...") };
        Slider gain;
        TextButton remove { "X" };
        ToggleButton followsKey { tr ("Moves with the key") };
        std::vector<std::unique_ptr<Part>> parts;
    };

    /** One part of the song: its number and name; with a backing track,
        where it starts and whether it vamps; Capture, Actions, Go, remove. */
    struct PartRow : public Component
    {
        PartRow (TracksComponent& o, int i, const MarkerDef& m, bool hand, bool isNow) : owner (o), index (i), byHand (hand), isCurrent (isNow)
        {
            addAndMakeVisible (num);
            num.setText (String (i + 1) + ".", dontSendNotification);
            num.setColour (Label::textColourId, isNow ? Colours::white : textDim);
            addAndMakeVisible (name);
            name.setText (m.name, dontSendNotification);
            name.setEditable (true);
            name.setTooltip (tr ("Click to rename"));
            name.setFont (FontOptions (14.0f, isNow ? Font::bold : Font::plain));
            name.onTextChange = [this] { owner.updateMarker (index, [this] (MarkerDef& d) { d.name = name.getText().trim(); }); };

            if (! byHand)
            {
                addAndMakeVisible (time);
                time.setText (formatTime (m.seconds), dontSendNotification);
                time.setEditable (true);
                time.setJustificationType (Justification::centredRight);
                time.setTooltip (tr ("Where the part starts in the track: seconds, or minutes:seconds. Or drag its flag on the timeline."));
                time.onTextChange = [this]
                {
                    const double secs = parseTime (time.getText());
                    owner.updateMarker (index, [secs] (MarkerDef& d) { d.seconds = secs; });
                    time.setText (formatTime (secs), dontSendNotification);
                };
                addAndMakeVisible (vamp);
                vamp.setToggleState (m.vamp, dontSendNotification);
                vamp.setTooltip (tr ("Repeat this part until Next part (or the footswitch, or the tablet) lets it go on"));
                vamp.onClick = [this] { const bool v = vamp.getToggleState(); owner.updateMarker (index, [v] (MarkerDef& d) { d.vamp = v; }); };
            }
            else
            {
                addAndMakeVisible (up);
                up.setTooltip (tr ("Move this part up"));
                up.setEnabled (index > 0);
                up.onClick = [this] { owner.moveScene (index, index - 1); };
            }
            addAndMakeVisible (fade);
            fade.addItem (tr ("No fade"), 1);
            for (int i = 0; i < 5; ++i) fade.addItem (tr ("Fade {seconds} s", { { "seconds", String (fadeTimes[i]) } }), i + 2);
            {
                int pick = 1;
                for (int i = 0; i < 5; ++i) if (m.fadeSeconds >= fadeTimes[i] - 0.25) pick = i + 2;
                fade.setSelectedId (pick, dontSendNotification);
            }
            fade.setTooltip (tr ("How long this part's instruments take to reach their levels: one the part switches on fades in, one it switches off fades out"));
            fade.onChange = [this]
            {
                const int id = fade.getSelectedId();
                const double secs = id >= 2 ? (double) fadeTimes[id - 2] : 0.0;
                owner.updateMarker (index, [secs] (MarkerDef& d) { d.fadeSeconds = secs; });
            };
            addAndMakeVisible (capture);
            capture.setTooltip (tr ("This part becomes what every keyboard plays right now: its sound, each instrument on or off and at its level. Its other actions stay."));
            capture.onClick = [this] { owner.captureScene (index); };
            if (owner.beforeCapture == index)
            {
                capture.setButtonText (tr ("Undo"));
                capture.setTooltip (tr ("Put back what this part held before the Capture just now"));
            }
            addAndMakeVisible (actions);
            actions.setButtonText (m.actions.empty() ? tr ("Actions...") : String ((int) m.actions.size()) + (m.actions.size() == 1 ? tr (" action...") : tr (" actions...")));
            actions.setTooltip (tr ("What happens on going to this part: each keyboard's sound and instruments, a backing-track part muted, an effect bypassed, a cue to the lights"));
            actions.onClick = [this] { owner.editActions (index); };
            addAndMakeVisible (learn);
            learn.onClick = [this] { owner.learnTrigger (index); };
            refreshTrigger();
            addAndMakeVisible (go);
            go.setTooltip (byHand ? tr ("Go to this part now") : tr ("Go here when the current part ends (while the track plays), or start Play here"));
            go.onClick = [this] { owner.goToMarker (index); };
            addAndMakeVisible (remove);
            remove.setTooltip (byHand ? tr ("Remove this part") : tr ("Remove this part (the music is untouched)"));
            remove.onClick = [this] { owner.removeMarker (index); };
        }
        /** The Learn button: what goes to this part. */
        void refreshTrigger()
        {
            const auto m = owner.markers();
            if (index >= (int) m.size()) return;
            const auto& t = m[(size_t) index].trigger;
            const bool none = t.kind == MarkerDef::Trigger::Kind::none;
            learn.setButtonText (none ? tr ("Learn...") : t.text());
            learn.setColour (TextButton::buttonColourId, none ? getLookAndFeel().findColour (TextButton::buttonColourId) : accentDim);
            learn.setTooltip (none ? String (tr ("Go straight to this part from a keyboard: a key you do not play in this song, or a pad, button or pedal. "
                                                 "It does only that while this song is up (a key makes no sound), and is itself again in every other song."))
                                   : tr ("{trigger} goes to this part while this song is up. Click to change or forget it.", { { "trigger", owner.engine.describeTrigger (t) } }));
        }
        static String formatTime (double s)       { return clockText (s, 1); }
        static double parseTime (const String& t) { return parseClock (t); }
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
            learn.setBounds (r.removeFromRight (70));    r.removeFromRight (6);
            actions.setBounds (r.removeFromRight (96));  r.removeFromRight (6);
            capture.setBounds (r.removeFromRight (76));  r.removeFromRight (6);
            fade.setBounds (r.removeFromRight (i18n::current() == "en" ? 92 : 112));     r.removeFromRight (6);
            if (byHand)
            {
                up.setBounds (r.removeFromRight (28));       r.removeFromRight (6);
            }
            else
            {
                vamp.setBounds (r.removeFromRight (70));     r.removeFromRight (6);
                time.setBounds (r.removeFromRight (90));     r.removeFromRight (6);
            }
            name.setBounds (r);
        }
        TracksComponent& owner;
        int index;
        bool byHand, isCurrent;
        Label num, name, time;
        ToggleButton vamp { tr ("Vamp") };
        ComboBox fade;
        static constexpr int fadeTimes[5] = { 1, 2, 4, 8, 16 };
        TextButton learn, go { tr ("Go") }, actions, remove { "X" }, capture { tr ("Capture") }, up { SongsPanel::arrow (true) };
    };

    void tell() { panel.refresh(); }
    void later() { MessageManager::callAsync ([self = SafePointer<TracksComponent> (this)] { if (self != nullptr) self->rebuild(); }); }

    /** The part in play, when this song is: by hand the scene, with a track the section it is in. */
    int currentPart() const
    {
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size() || engine.currentSongIndex() != songIndex) return -1;
        const auto& sg = songs[(size_t) songIndex];
        if (sg.isPlayedByHand()) return engine.getScene();
        if (engine.getTrackSong() != songIndex) return -1;
        const int sec = engine.getTrackSection();
        if (sec < 0) return -1;
        const double at = engine.getTrackSectionStart (sec);
        for (int i = 0; i < (int) sg.markers.size(); ++i)
            if (std::abs (sg.markers[(size_t) i].seconds - at) < 0.001) return i;
        return -1;
    }

    void editActions (int markerIndex)
    {
        SafePointer<TracksComponent> self (this);
        showSectionActions (engine, songIndex, markerIndex, [self] { if (self != nullptr) { self->tell(); self->rebuild(); } });
    }

    std::vector<MarkerDef> markers() const
    {
        const auto& songs = engine.getSongs();
        return songIndex >= 0 && songIndex < (int) songs.size() ? songs[(size_t) songIndex].markers : std::vector<MarkerDef>();
    }

    void learnTrigger (int index)
    {
        const auto m = markers();
        if (index >= (int) m.size()) return;
        Engine::ControlJob job;
        job.kind = Engine::ControlJob::Kind::songPart;
        job.a = songIndex; job.b = index;
        job.what = tr ("Go to {part}", { { "part", m[(size_t) index].name } });
        showLearn (engine, std::move (job), [self = SafePointer<TracksComponent> (this)] (const String&) { if (self != nullptr) self->refreshTriggers(); });
    }
    void refreshTriggers() { for (auto& row : partRows) row->refreshTrigger(); }

    void updateMarker (int index, std::function<void (MarkerDef&)> change)
    {
        auto m = markers();
        if (index < 0 || index >= (int) m.size()) return;
        change (m[(size_t) index]);
        engine.setSongMarkers (songIndex, m);
        tell();
        if (timeline != nullptr) timeline->refresh();
    }

    void removeMarker (int index, bool sure = false)
    {
        auto m = markers();
        if (index < 0 || index >= (int) m.size()) return;
        if (! sure && ! m[(size_t) index].actions.empty())
        {
            confirm (tr ("Remove part"), tr ("Remove the part \"{name}\", and the sounds and actions it holds?", { { "name", m[(size_t) index].name } }), tr ("Remove"),
                     [self = SafePointer<TracksComponent> (this), index] { if (self != nullptr) self->removeMarker (index, true); });
            return;
        }
        beforeCapture = -1;
        m.erase (m.begin() + index);
        engine.setSongMarkers (songIndex, m);
        tell();
        later();
    }

    /** Stores what is playing in the part; pressed again at once, while the button says Undo, it puts back what the part held. */
    void captureScene (int index)
    {
        auto m = markers();
        if (index < 0 || index >= (int) m.size()) return;
        if (beforeCapture == index)
        {
            m[(size_t) index].actions = capturedOver;
            engine.setSongMarkers (songIndex, m);
            beforeCapture = -1;
        }
        else
        {
            capturedOver = m[(size_t) index].actions;
            beforeCapture = index;
            engine.captureScene (songIndex, index);
        }
        tell(); later();
    }
    int beforeCapture = -1;                    // the part whose Capture can be undone, and what it held
    std::vector<ActionDef> capturedOver;
    void moveScene (int from, int to) { beforeCapture = -1; engine.moveScene (songIndex, from, to); tell(); later(); }

    void goToMarker (int index)
    {
        if (byHand)
        {
            if (engine.currentSongIndex() != songIndex) engine.selectSong (songIndex, index);   // straight to that part
            else engine.selectScene (index);
            later();
            return;
        }
        if (engine.getTrackSong() != songIndex) return;
        const auto m = markers();
        if (index < 0 || index >= (int) m.size()) return;
        // The player's sections may begin with an implicit one before the first marker: find it by time.
        for (int s = 0; s < engine.getTrackSectionCount(); ++s)
            if (std::abs (engine.getTrackSectionStart (s) - m[(size_t) index].seconds) < 0.001)
                { engine.queueTrackSection (s); return; }
    }

    void showChannelRoutes (int stemIndex)
    {
        SafePointer<TracksComponent> self (this);
        showMidiEditor (engine, songIndex, stemIndex, [self] { if (self != nullptr) self->rebuild(); });
    }

    void fillOutputs (ComboBox& box, int selected)
    {
        box.clear (dontSendNotification);
        const auto& outs = engine.getSetup().outputs;
        for (int o = 0; o < (int) outs.size(); ++o)
            box.addItem (outs[(size_t) o].name + "  (" + String (outs[(size_t) o].left + 1)
                           + (outs[(size_t) o].right >= 0 ? "+" + String (outs[(size_t) o].right + 1) : String()) + ")", o + 1);
        box.setSelectedId (jlimit (0, jmax (0, (int) outs.size() - 1), selected) + 1, dontSendNotification);
    }

    void applyCountIn()
    {
        const int beats = jmax (0, countInBox.getSelectedId() - 1);
        const bool click = clickBox.getSelectedId() == 2;
        engine.setSongCountIn (songIndex, beats, jmax (0, countInOutBox.getSelectedId() - 1));
        engine.setSongClick (songIndex, click, jmax (2, barBox.getSelectedId()));
        barBox.setEnabled (click);
        countInOutBox.setEnabled (beats > 0 || click);
    }

    double songBeatSeconds() const
    {
        const auto& songs = engine.getSongs();
        const double bpm = songIndex < (int) songs.size() && songs[(size_t) songIndex].tempoBpm > 0.0 ? songs[(size_t) songIndex].tempoBpm
                                                                                                     : engine.getTempoBpm();
        return 60.0 / jmax (20.0, bpm);
    }

    void refreshTempoRow()
    {
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size()) return;
        const auto& sg = songs[(size_t) songIndex];
        const bool stretched = sg.trackBpm > 0.0 && sg.tempoBpm > 0.0 && std::abs (sg.trackBpm - sg.tempoBpm) > 0.005;
        tempoText.setText (sg.tempoBpm > 0.0 ? tr ("{tempo} bpm, the song's own{track}", { { "tempo", String (sg.tempoBpm, 1) }, { "track", (stretched ? tr ("  (files stretched {percent}%)", { { "percent", String (roundToInt ((sg.tempoBpm / sg.trackBpm - 1.0) * 100.0)) } }) : String()) } })
                                             : tr ("{tempo} bpm now (the song sets none)", { { "tempo", String (engine.getTempoBpm(), 1) } }), dontSendNotification);
        tempoText.setColour (Label::textColourId, sg.tempoBpm > 0.0 ? Colours::white : textDim);
        tempoText.setTooltip (stretched ? tr ("The files were made at {tempo} bpm and are stretched to play at the song's {songTempo}. Edit... on the song sets its tempo; Files at sets theirs.", { { "tempo", String (sg.trackBpm, 1) }, { "songTempo", String (sg.tempoBpm, 1) } })
                                        : tr ("The tempo the click, the count-in and the bar lines use. Edit... on the song sets it by hand."));
        fileBpmText.setText (sg.trackBpm > 0.0 ? String (sg.trackBpm, 1) : String ("?"), dontSendNotification);
        fileBpmText.setColour (Label::textColourId, sg.trackBpm > 0.0 ? Colours::white : textDim);
        /* It moves the files by the song's own transpose, which is a number
           of semitones and nothing to do with what key the files are in:
           say the number, and say so when there is none to move them by. */
        const auto steps = String (sg.transpose > 0 ? "+" : "") + String (sg.transpose) + (std::abs (sg.transpose) == 1 ? tr (" semitone") : tr (" semitones"));
        transposeTrackBtn.setToggleState (sg.transposeTrack, dontSendNotification);
        transposeTrackBtn.setEnabled (sg.transpose != 0 || sg.transposeTrack);
        transposeTrackBtn.setButtonText (sg.transpose != 0 ? tr ("Shift the files too, by the song's transpose ({steps})", { { "steps", steps } })
                                                           : tr ("Shift the files too (the song is not transposed)"));
        const int m = (int) (sg.firstBeat / 60.0);
        firstBeatText.setText (String (m) + ":" + String (sg.firstBeat - m * 60.0, 2).paddedLeft ('0', 5), dontSendNotification);
        if (sg.startSeconds > 0.0)
        {
            const int sm = (int) (sg.startSeconds / 60.0);
            startText.setText (String (sm) + ":" + String (sg.startSeconds - sm * 60.0, 2).paddedLeft ('0', 5), dontSendNotification);
            startText.setColour (Label::textColourId, Colours::white);
        }
        else
        {
            startText.setText (tr ("first sound"), dontSendNotification);
            startText.setColour (Label::textColourId, textDim);
        }
        if (timeline != nullptr) timeline->repaint();
    }

    void scaleTempo (double factor)
    {
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size()) return;
        const double bpm = songs[(size_t) songIndex].tempoBpm > 0.0 ? songs[(size_t) songIndex].tempoBpm : engine.getTempoBpm();
        // Both numbers: the detector heard the octave wrong, not the stretch.
        const auto& sg = songs[(size_t) songIndex];
        engine.setSongTempoAndFiles (songIndex, std::round (bpm * factor * 100.0) / 100.0,
                                     sg.trackBpm > 0.0 ? std::round (sg.trackBpm * factor * 100.0) / 100.0 : 0.0, sg.firstBeat);
        refreshTempoRow();
    }

    void nudgeFirstBeat (int beats)
    {
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size()) return;
        const auto& sg = songs[(size_t) songIndex];
        const double beat = songBeatSeconds();
        double fb = sg.firstBeat + beats * beat;
        if (fb < 0.0) fb += jmax (1, sg.beatsPerBar) * beat;      // the same downbeat, a bar later
        engine.setSongFirstBeat (songIndex, jmax (0.0, fb));
        refreshTempoRow();
    }

    void findTempo()
    {
        const auto& songs = engine.getSongs();
        if (songIndex < 0 || songIndex >= (int) songs.size()) return;
        const auto& sg = songs[(size_t) songIndex];
        // The longest in time, read off each file's header: by size on disk a short WAV beats a whole song in MP3.
        File best;
        double bestSeconds = -1.0;
        {
            AudioFormatManager fm;
            fm.registerBasicFormats();
            for (const auto& st : sg.stems)
                if (! st.isMidi())
                {
                    const File f = engine.getChartsFolder().getChildFile (st.file);
                    if (! f.existsAsFile()) continue;
                    double seconds = 0.0;
                    if (std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f)); r != nullptr && r->sampleRate > 0.0)
                        seconds = (double) r->lengthInSamples / r->sampleRate;
                    if (seconds > bestSeconds) { bestSeconds = seconds; best = f; }
                }
        }
        if (best == File())
        {
            tempoText.setText (tr ("Add an audio file first; MIDI files bring their own tempo."), dontSendNotification);
            return;
        }
        if (detectThread.joinable()) return;
        findTempoBtn.setEnabled (false);
        tempoText.setText (tr ("Listening to {fileName}...", { { "fileName", best.getFileName() } }), dontSendNotification);
        detectStop = std::make_shared<std::atomic<bool>> (false);
        SafePointer<TracksComponent> self (this);
        detectThread = std::thread ([self, best, bpb = sg.beatsPerBar, stop = detectStop]
        {
            AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (best));
            TempoEstimate est;
            if (reader == nullptr) est.problem = tr ("{fileName} could not be read.", { { "fileName", best.getFileName() } });
            else est = detectTempo (*reader, bpb, [stop] { return stop->load(); });
            MessageManager::callAsync ([self, est, name = best.getFileName()] { if (self != nullptr) self->tempoFound (est, name); });
        });
    }

    void tempoFound (const TempoEstimate& est, const String& fileName)
    {
        if (detectThread.joinable()) detectThread.join();
        findTempoBtn.setEnabled (true);
        if (! est.ok) { tempoText.setText (est.problem, dontSendNotification); return; }
        const double bpm = std::round (est.bpm * 100.0) / 100.0;     // two decimals: a tenth of a bpm drifts a beat over a long song
        const int m = (int) (est.firstBeat / 60.0);
        const String at = String (m) + ":" + String (est.firstBeat - m * 60.0, 2).paddedLeft ('0', 5);
        const String how = est.confidence > 0.6 ? tr ("a clear, steady beat") : est.confidence > 0.3 ? tr ("a fair guess: check it against the click") : tr ("a faint beat: check it against the click");
        refreshTempoRow();
        SafePointer<TracksComponent> self (this);
        perf::confirm (tr ("Tempo found"),
                       tr ("{fileName} is at {bpm} bpm ({how}), with the first beat of a bar at {time}.\n\nUse it for this song? Its tempo, click, count-in and the bar lines on the timeline will follow it. If the band counts it twice or half as fast, press x2 or /2 afterwards; if the accent lands on the wrong beat, move the first beat a beat with the buttons beside it.", { { "fileName", fileName }, { "bpm", String (bpm, 1) }, { "how", how }, { "time", at } }),
                       tr ("Use it"), [self, bpm, fb = est.firstBeat]
        {
            if (self == nullptr) return;
            self->engine.setSongTempoAndFiles (self->songIndex, bpm, bpm, fb);
            self->refreshTempoRow();
        });
    }

    void timerCallback() override
    {
        /* The songs were renumbered under this window (one deleted or moved,
           another setup opened): its number may be another song's now, and
           a level moved here would be written to that one. It closes. */
        if (numbering != engine.getSongNumbering())
        {
            stopTimer();
            if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent())) w->closeButtonPressed();
            return;
        }
        // Rows follow the song if it was changed elsewhere -- a stem dropped on it in the songs panel.
        const auto& songs = engine.getSongs();
        if (songIndex >= 0 && songIndex < (int) songs.size()
            && (songs[(size_t) songIndex].stems.size() != rows.size() || songs[(size_t) songIndex].markers.size() != partRows.size()
                || songs[(size_t) songIndex].isPlayedByHand() != byHand || currentPart() != current))
            rebuild();
        else
            for (auto& row : rows) if (row->def.isMidi()) row->refreshParts();     // a plugin finished loading, a part was changed elsewhere
        refreshTriggers();
        playBtn.setButtonText (timeline != nullptr && timeline->isPlaying() ? tr ("Stop") : tr ("Play"));
        pcPicks.setSelectedItemIndex ((int) engine.getSetup().programChangesPick, dontSendNotification);     // Options may have switched it
    }

    Engine& engine;
    SongsPanel& panel;
    const int songIndex;
    const int numbering = engine.getSongNumbering();      // as the songs were numbered when this opened
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<std::unique_ptr<PartRow>> partRows;
    Label partsHeader { {}, tr ("PARTS") }, trackHeader { {}, tr ("BACKING TRACK") }, partsIntro, noParts, noTrack;
    Viewport partsView;
    Component partsList;
    TextButton addPartBtn { tr ("+ Add part") };
    ComboBox pcPicks;
    Label jumpLabel { {}, tr ("A part asked for starts") };
    ComboBox jumpBox;
    bool byHand = true;
    int current = -1;
    std::unique_ptr<TrackTimeline> timeline;
    Label timelineHint;
    const String kTimelineHint = tr ("Click the timeline to set where Play starts. Double-click to start a part there; drag a flag to move it; right-click it for more.");
    TextButton playBtn { tr ("Play") }, zoomOutBtn { "-" }, zoomInBtn { "+" }, fitBtn { tr ("Fit") };
    TextButton addBtn { tr ("+ Add audio or MIDI...") };
    Label countInLabel { {}, tr ("Count-in") }, clickLabel { {}, tr ("Click") }, countInOutLabel { {}, tr ("Heard on") }, hint;
    ComboBox countInBox, clickBox, barBox, countInOutBox;
    Label tempoLabel { {}, tr ("Tempo") }, tempoText, fileBpmLabel { {}, tr ("Files at") }, fileBpmText, firstBeatLabel { {}, tr ("First beat") }, firstBeatText,
          startLabel { {}, tr ("Starts at") }, startText;
    ToggleButton transposeTrackBtn { tr ("Shift the files too, by the song's transpose") };
    TextButton findTempoBtn { tr ("Find the tempo in the audio...") }, halfBtn { "/2" }, doubleBtn { "x2" }, beatBackBtn { tr ("< beat") }, beatFwdBtn { tr ("beat >") };
    std::thread detectThread;
    std::shared_ptr<std::atomic<bool>> detectStop;
    std::unique_ptr<FileChooser> chooser;
};

namespace
{
    /** The song's window (its parts and its backing track): a document window with the usual title-bar
        buttons, so it can be maximised to work on a long song. Escape closes it. */
    class TracksWindow : public DocumentWindow
    {
    public:
        TracksWindow (const String& title, TracksComponent* content)
            : DocumentWindow (title, bgPanel, DocumentWindow::allButtons)
        {
            setContentOwned (content, true);
            setUsingNativeTitleBar (true);
            setResizable (true, true);
            setResizeLimits (800, 420, 10000, 10000);
            centreWithSize (jmin (getWidth(), getParentMonitorArea().getWidth() - 80), jmin (getHeight(), getParentMonitorArea().getHeight() - 80));
            getProperties().set ("keepInFront", true);      // see bringSongWindowsForward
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

void SongsPanel::bringSongWindowsForward()
{
    for (int i = Desktop::getInstance().getNumComponents(); --i >= 0;)
        if (auto* w = dynamic_cast<DocumentWindow*> (Desktop::getInstance().getComponent (i)))
            if (w->getProperties()["keepInFront"] && w->isVisible() && ! w->isMinimised())
                w->toFront (false);
}

void SongsPanel::showSongWindow (int songIndex)
{
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    // One window a song: asking again brings it forward.
    for (int i = Desktop::getInstance().getNumComponents(); --i >= 0;)
        if (auto* w = dynamic_cast<TracksWindow*> (Desktop::getInstance().getComponent (i)))
            if (auto* c = dynamic_cast<TracksComponent*> (w->getContentComponent()); c != nullptr && c->getSongIndex() == songIndex && w->isVisible())
                { w->toFront (true); return; }
    auto* content = new TracksComponent (engine, *this, songIndex);
    // Tall enough for all of it (a song with several files needs more), within the screen.
    const int screenH = Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                          ? Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea.getHeight() : 1000;
    const int wanted = jmax (songs[(size_t) songIndex].isPlayedByHand() ? 560 : 800, content->neededHeight());
    content->setSize (900, jmin (wanted, screenH - 60));
    new TracksWindow (tr ("Song: {name}", { { "name", (songs[(size_t) songIndex].name.isNotEmpty() ? songs[(size_t) songIndex].name : String (tr ("this song"))) } }), content);  // deletes itself when closed
}

} // namespace perf
