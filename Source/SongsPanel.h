#pragma once

#include "ColumnScroll.h"
#include "Engine.h"
#include "I18n.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace perf
{

/** Building and playing set lists.

    Two lists side by side: every song this setup knows, and the running order
    of the chosen set. The gap this fills is that a song is otherwise only
    reachable by hand-editing the setup file -- the engine has known about songs
    and sets for a while, and the tablet plays them, but nothing here could make
    one.

    Built around Capture rather than a form. Getting a song right means picking
    the sound on each keyboard and settling on a tempo, which is exactly what
    the rest of the window is for; so you do that, then press Capture and the
    song remembers it. Typing program numbers into boxes would be the same work
    done twice, and wrong more often. */
class SongsPanel : public juce::DragAndDropContainer, public juce::Component,
                   public juce::FileDragAndDropTarget,
                   private juce::ListBoxModel,
                   private juce::Timer
{
public:
    static juce::String arrow (bool up)     { return juce::String (juce::CharPointer_UTF8 (up ? "\xe2\x96\xb2" : "\xe2\x96\xbc")); }       // for the buttons that move a row
    /** Which keyboard the Loop button works on: the main window says. */
    std::function<int()> selectedInputProvider;
    /* Narrow on purpose: song names and a tempo, nothing else. The panel
       shares a 1280-wide window with four others, and every pixel it takes
       comes out of the mappings table, which has real columns to fit. */
    static constexpr int preferredWidth = 230;
    static constexpr int minimumWidth   = 190;

    explicit SongsPanel (Engine&);
    /** Opens the window of every pedal and button job (MainComponent's). */
    std::function<void()> onShowPedals;
    std::function<void (const juce::String&)> onStatus;      // a line for the status bar
    /** The community library, for songs; with `shareNow`, straight to sharing the selected one. */
    std::function<void (bool shareNow)> onSongLibrary;
    int getSelectedSong() const { return selectedSong; }
    /** Asks who plays what of a song file, and adds it to the setup. */
    void openSongFile (const juce::File&);
    /** Where the songs' files (backing tracks, charts) were last picked from is
        kept here, so the next song's files are a click away. */
    juce::PropertiesFile* settings = nullptr;
    juce::File songFilesFolder() const;
    void rememberSongFilesFolder (const juce::Array<juce::File>& picked);
    ~SongsPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Called when the setup changes underneath us -- a song selected from the
        tablet, a footswitch step, a file opened. */
    void refresh();
    void keepChosenInView();          // moves the lists to show the chosen song, when another has been chosen

private:
    // ListBoxModel: one model serves both lists, told apart by which box asks.
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    void timerCallback() override;
    void refreshLoopButton();
    void showLoopMenu();

    /** Which list a click came from: the ListBox that currently has focus, or
        the one we are painting. JUCE hands a model no sense of "which box", so
        the two lists get their own thin models. */
    struct ListProxy : public juce::ListBoxModel
    {
        ListProxy (SongsPanel& o, bool set) : owner (o), isSet (set) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool sel) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        void returnKeyPressed (int row) override;
        void selectedRowsChanged (int last) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
        void play (int row);
        SongsPanel& owner;
        const bool isSet;
    };

    juce::String describeCurrent() const;
    void addSong();
    void removeSong();
    void captureIntoSelectedSong();
    /** What Capture stores into: the part that is up, in a song with parts made by hand that is being played; otherwise the song (-1). */
    int partToCapture() const;
    void showSongMenu (int songIndex, int setPosition);
    void duplicateSelectedSong();
    /** True, and says so, if that song is up with its backing track going: a stray click must not start it over. */
    bool alreadyGoing (int songIndex);
    int setPosLastUp = -2;
    int setShown = -2;                    // the set list the lists were last drawn for
    void editSelectedSong();
    void addToSet();
    void removeFromSet();
    void moveInSet (int delta);
    void moveSongInList (int delta);
    void newSet();
    void showSetMenu();

    /** The song a row of the set list refers to, or -1. */
    int songAtSetPosition (int position) const;
    /** The songs list shows the songs that match the find box: these, by row. */
    std::vector<int> shownSongs;
    int songAtRow (int row) const        { return row >= 0 && row < (int) shownSongs.size() ? shownSongs[(size_t) row] : -1; }
    int rowOfSong (int songIndex) const;
    bool songMatches (const SongDef&, const juce::String& query) const;
    juce::TextEditor findBox;
    /** Songs as files of their own: Share this song..., Open a song file... */
    juce::TextButton filesBtn { tr ("Share...") };
    void showFilesMenu();
    juce::File settingsFolder() const;
    /** A chart just put in the charts folder: its pages drawn now, ready for the stand. */
    void prepareChart (const juce::File&, int songIndex);

    ColumnScroll scroll { *this };
    Engine& engine;

    juce::Label songsHeader { {}, tr ("SONGS") }, setHeader { {}, tr ("SET LIST") };
    /** The set list takes songs dragged to it: its own, to another place, and the songs list's. */
    struct DropList : public juce::ListBox, public juce::DragAndDropTarget
    {
        explicit DropList (SongsPanel& p) : panel (p) {}
        bool isInterestedInDragSource (const SourceDetails& d) override;
        void itemDragMove (const SourceDetails& d) override;
        void itemDragExit (const SourceDetails&) override   { at = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override;
        void paintOverChildren (juce::Graphics&) override;
        SongsPanel& panel;
        int at = -1;                                         // the place a song let go of now would take
    };
    juce::ListBox songsList;
    DropList setList { *this };
    ListProxy songsModel { *this, false }, setModel { *this, true };

    juce::TextButton addBtn { tr ("+ New song") }, removeBtn { tr ("Delete...") },
                     captureBtn { tr ("Capture") }, editBtn { tr ("Edit...") }, chartBtn { tr ("Chart...") }, keyBtn { tr ("Key...") }, songBtn { tr ("Parts and backing track...") };
    juce::TextButton toSetBtn { tr ("Add to set list") }, fromSetBtn { tr ("Take out") },
                     upBtn { arrow (true) }, downBtn { arrow (false) };
    juce::TextButton songUpBtn { arrow (true) }, songDownBtn { arrow (false) };
    juce::TextButton prevSongBtn { tr ("Previous song") }, nextSongBtn { tr ("Next song") };
    juce::TextButton setBtn { tr ("Set list...") }, footBtn { tr ("Pedals...") };

    // The backing track of the song in play: start/stop, and where it is.
    /** The Loop button: a click is the pedal, a right-click offers Stop and Clear. */
    struct LoopButton : public juce::TextButton
    {
        LoopButton (SongsPanel& p) : juce::TextButton (tr ("Loop")), panel (p) {}
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) panel.showLoopMenu(); else juce::TextButton::mouseDown (e); }
        SongsPanel& panel;
    };
    juce::TextButton playBtn { tr ("Play") }, nextBtn { tr ("Next") };
    LoopButton loopBtn { *this };
    juce::Label trackLabel;
    /** The scenes of the song in play, a numbered button each, the one in play lit: a row under the transport, only when it has any. */
    std::vector<std::unique_ptr<juce::TextButton>> sceneButtons;
    int sceneStripSong = -1, sceneStripCount = 0;
    void refreshSceneStrip();
    void refreshTransport();
    void showSongWindow (int songIndex);
public:
    /** Puts every open song window (its parts and backing track, and its charts) back above the
        main window, without taking the keyboard: the window says to set the
        keyboards up in the main window and press + Add part, and a click there
        must not bury it. Called on every click in the main window. */
    static void bringSongWindowsForward();
    /** Copies an audio file beside the setup and adds it to the song as a stem. */
    void addTrackFile (const juce::File&, int songIndex);
private:

    int selectedSong = -1;        // index into engine.getSongs()
    int songLastInView = -2, setPosLastInView = -2, setLastInView = -2;   // what the lists were last moved to show
    int songLastUp = -2;          // the song in play when the list was last drawn: a new one is chosen too
    int selectedInSet = -1;       // position within the current set

    std::unique_ptr<juce::FileChooser> chooser;

    // Sheet music: a file copied into the setup's charts folder and listed on the song.
    void showChartMenu();
    /** The selected song's key: written, played tonight, and what the shift moves. */
    void showKeyBox();
    static juce::String keyButtonText (const SongDef&);
    void attachChartFile (const juce::File&, int songIndex);
    void newChordChart (int songIndex);
    void newChordChartFromClipboard (int songIndex);
    void findChordsOnTheWeb (int songIndex);
    void offerChartFromCopiedChords();

    /* After "Find chords on the web...": which song the search was for, what was
       on the clipboard then, and until when coming back with chords copied is
       taken as the answer. */
    int chordSearchSong = -1;
    juce::String chordSearchName, chordSearchClipboard;
    juce::int64 chordSearchUntilMs = 0;
    bool chordSearchAway = false;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongsPanel)
};

} // namespace perf
