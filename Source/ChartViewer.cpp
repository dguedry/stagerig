#include "ChartViewer.h"
#include "I18n.h"
#include "OpenOutside.h"
#include "Theme.h"
#include "FitRow.h"
#include "Charts.h"
#include "Notation.h"
#include "NotationPaint.h"
#include "MidiFx.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>
#include <vector>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;
    const Colour paper     { 0xfff4f1e8 };
    const Colour ink       { 0xff1a1a1a };
    const Colour chordInk  { 0xff1b56a8 };

    Font monoFont (float size, bool bold = false)
    {
        return Font (FontOptions (Font::getDefaultMonospacedFontName(), size, bold ? Font::bold : Font::plain));
    }
}

//==============================================================================
// ChartTextView
//==============================================================================
void ChartTextView::setText (const String& given, bool chordPro, int keyRoot, bool flats, int keyMinor)
{
    lines.clear();
    String text = given;
    if (chordPro && keyRoot >= 0)
        if (const int from = chordProKeyRootAs (given, keyMinor); from >= 0 && from != keyRoot)     // (a chart in F#m is where a song in A is)
        {
            text = transposeChordPro (given, keyRoot, flats, keyMinor);
            lines.push_back ({ Line::comment, tr ("(chords in {key}; written in {written})", { { "key", noteNameFor (keyRoot, flats) }, { "written", noteNameFor (from, flats) } }) });
        }
    for (auto raw : StringArray::fromLines (text))
    {
        const String line = raw.trimEnd();
        if (chordPro)
        {
            if (line.startsWith ("{") && line.endsWith ("}"))
            {
                const String inner = line.substring (1, line.length() - 1).trim();
                const String key = inner.upToFirstOccurrenceOf (":", false, false).trim().toLowerCase();
                const String value = inner.containsChar (':') ? inner.fromFirstOccurrenceOf (":", false, false).trim() : String();
                if (key == "title" || key == "t")                                             lines.push_back ({ Line::title, value });
                else if (key == "subtitle" || key == "st" || key == "artist")                 lines.push_back ({ Line::subtitle, value });
                else if (key == "comment" || key == "c" || key == "ci" || key == "cb")        lines.push_back ({ Line::comment, "(" + value + ")" });
                continue;                                                                      // other directives are not shown
            }
            if (line.containsChar ('['))
            {
                String chords, words;
                int pos = 0;
                while (pos < line.length())
                {
                    const int open = line.indexOfChar (pos, '[');
                    if (open < 0) { words += line.substring (pos); break; }
                    const int close = line.indexOfChar (open, ']');
                    if (close < 0) { words += line.substring (pos); break; }
                    words += line.substring (pos, open);
                    while (chords.length() < words.length()) chords += " ";
                    chords += line.substring (open + 1, close) + " ";
                    pos = close + 1;
                }
                lines.push_back ({ Line::chords, chords.trimEnd() });
                lines.push_back ({ Line::words, words });
                continue;
            }
        }
        lines.push_back ({ Line::plain, line });
    }
    repaint();
}

void ChartTextView::setScale (float s)
{
    scale = jlimit (0.5f, 3.0f, s);
    repaint();
}

float ChartTextView::lineHeight() const      { return 15.0f * scale * 1.4f; }

int ChartTextView::preferredHeight() const
{
    float h = 24.0f;
    for (auto& l : lines) h += l.kind == Line::title ? lineHeight() * 1.6f : lineHeight();
    return (int) std::ceil (h) + 24;
}

int ChartTextView::preferredWidth() const
{
    int chars = 20;
    for (auto& l : lines) chars = jmax (chars, l.text.length());
    return (int) (chars * 15.0f * scale * 0.62f) + 48;
}

void ChartTextView::paint (Graphics& g)
{
    g.fillAll (paper);
    float y = 20.0f;
    const float lh = lineHeight();
    for (auto& l : lines)
    {
        switch (l.kind)
        {
            case Line::title:
                g.setColour (ink);
                g.setFont (Font (FontOptions (22.0f * scale, Font::bold)));
                g.drawText (l.text, 24, (int) y, getWidth() - 48, (int) (lh * 1.6f), Justification::centredLeft);
                y += lh * 1.6f;
                break;
            case Line::subtitle:
                g.setColour (ink.withAlpha (0.7f));
                g.setFont (Font (FontOptions (15.0f * scale, Font::italic)));
                g.drawText (l.text, 24, (int) y, getWidth() - 48, (int) lh, Justification::centredLeft);
                y += lh;
                break;
            case Line::comment:
                g.setColour (ink.withAlpha (0.6f));
                g.setFont (Font (FontOptions (14.0f * scale, Font::italic)));
                g.drawText (l.text, 24, (int) y, getWidth() - 48, (int) lh, Justification::centredLeft);
                y += lh;
                break;
            case Line::chords:
                g.setColour (chordInk);
                g.setFont (monoFont (15.0f * scale, true));
                g.drawSingleLineText (l.text, 24, (int) (y + lh * 0.75f));
                y += lh;
                break;
            case Line::words:
            case Line::plain:
                g.setColour (ink);
                g.setFont (monoFont (15.0f * scale));
                g.drawSingleLineText (l.text, 24, (int) (y + lh * 0.75f));
                y += lh;
                break;
        }
    }
}

//==============================================================================
namespace
{
    /** An image shown at a zoom, for a scan or a PDF's page. */
    class ImageView : public Component
    {
    public:
        void setImage (Image im)  { image = std::move (im); repaint(); }
        void paint (Graphics& g) override
        {
            g.fillAll (bgPanel);
            if (image.isValid())
                g.drawImage (image, getLocalBounds().toFloat(), RectanglePlacement::centred);     // larger than the picture too: zoomed in
        }
        Image image;
    };

    /** One chart: its viewer, and for a typed chart its editor beside it. */
    class ChartPane : public Component,
                      private Timer,
                      private TextEditor::Listener,
                      private Engine::Listener
    {
    public:
        ChartPane (Engine& e, int song, int chartIndex)
            : engine (e), songIndex (song), index (chartIndex)
        {
            const auto& songs = engine.getSongs();
            if (songIndex < (int) songs.size() && index < (int) songs[(size_t) songIndex].charts.size())
                file = engine.chartFile (songs[(size_t) songIndex].charts[(size_t) index].file);
            kind = chartKindFor (file);

            addAndMakeVisible (openBtn);
            openBtn.setTooltip (tr ("Open the file in whatever the computer uses for it"));
            openBtn.onClick = [this]
            {
                // The desktop says nothing when it has no program for a file, so this does.
                if (! OpenOutside::file (file))
                    status.setText (file.existsAsFile() ? tr ("No program on this computer opens {ext} files.", { { "ext", file.getFileExtension() } })
                                                        : tr ("The file is gone: {file}", { { "file", file.getFileName() } }), dontSendNotification);
            };
            /* Whose chart this is. A tablet that has said which stand it is opens that stand's chart; for a tab
               it is the part shown here that is given, since one file holds the band. */
            addAndMakeVisible (forLabel);
            forLabel.setText (tr ("For"), dontSendNotification);
            forLabel.setColour (Label::textColourId, textDim);
            forLabel.setJustificationType (Justification::centredRight);
            addAndMakeVisible (forBox);
            forBox.setEditableText (true);
            forBox.setTooltip (tr ("Whose chart this is: pick a stand or type a new one (Cello, Trumpet). A tablet that says "
                               "\"I play Cello\" on its chart page opens this one by itself, song after song. For a tab, it is the part shown here"));
            forBox.onChange = [this]
            {
                auto name = forBox.getText().trim();
                if (forBox.getSelectedId() == 1 || name == "Everyone" || name == tr ("Everyone")) name = {};
                {
                    const ScopedValueSetter<bool> busy (choosingFor, true);
                    engine.setSongChartStand (songIndex, index, name, forPart());
                }
                showFor (true);
            };
            engine.addListener (this);
            showFor();
            addAndMakeVisible (status);
            status.setColour (Label::textColourId, textDim);
            status.setFont (FontOptions (12.0f));
            status.setMinimumHorizontalScale (0.8f);

            if (pictured())
            {
                for (auto* b : { &prevBtn, &nextBtn, &zoomOut, &zoomIn, &fitBtn }) addAndMakeVisible (b);
                prevBtn.onClick = [this] { showPage (pageNo - 1); };
                nextBtn.onClick = [this] { showPage (pageNo + 1); };
                // From "fit" (zoom 0) the step is taken from the size fit comes to, or there is nothing to step from.
                zoomOut.onClick = [this] { setZoom ((zoom <= 0.0f ? fitZoom() : zoom) / 1.25f); };
                zoomIn.onClick  = [this] { setZoom ((zoom <= 0.0f ? fitZoom() : zoom) * 1.25f); };
                fitBtn.onClick  = [this] { setZoom (0.0f); };
                prevBtn.setVisible (paged());
                nextBtn.setVisible (paged());
                addAndMakeVisible (viewport);
                viewport.setViewedComponent (&imageView, false);
                viewport.setScrollBarsShown (true, true);
                if (kind == "pdf")
                {
                    pages = chartPages (file);
                    if (pages.isEmpty())
                    {
                        String err;
                        rendering = true;
                        prerenderPdfPagesAsync (file);
                        status.setText (tr ("Turning the PDF into pages..."), dontSendNotification);
                        startTimer (500);
                    }
                    showPage (1);
                }
                else if (kind == "musicxml")
                {
                    /* A score of several instruments: the whole of it, or one player's part alone. */
                    scoreParts = notationParts (file);
                    if (! scoreParts.isEmpty())
                    {
                        addAndMakeVisible (partBox);
                        partBox.setTooltip (tr ("The whole score, or one instrument's part alone"));
                        partBox.onChange = [this] { tabPart = jmax (0, partBox.getSelectedId() - 1); pageNo = 1; loadNotation(); showFor(); };
                    }
                    loadNotation();
                }
                else if (kind == "guitarpro")
                {
                    /* A tab: a set of pages for each part, chosen here, and the key it is written in. Tab files
                       often name no key, and it is the key moved from: said here, it is kept with the setup
                       and the tablets draw from it too. */
                    addAndMakeVisible (partBox);
                    partBox.setTooltip (tr ("The part of the tab shown in this window"));
                    partBox.onChange = [this] { tabPart = jmax (0, partBox.getSelectedId() - 1); pageNo = 1; loadNotation(); showFor(); };
                    addAndMakeVisible (writtenLabel);
                    writtenLabel.setText (tr ("Written in"), dontSendNotification);
                    writtenLabel.setColour (Label::textColourId, textDim);
                    writtenLabel.setJustificationType (Justification::centredRight);
                    addAndMakeVisible (writtenBox);
                    writtenBox.setTooltip (tr ("The key this tab is written in. It follows the song's key from here: "
                                           "say it when the file names no key, or the wrong one"));
                    writtenBox.addItem (tr ("What the file says"), 1);
                    {
                        static const char* const keys[] = { "C / Am", "Db / Bbm", "D / Bm", "Eb / Cm", "E / C#m", "F / Dm",
                                                            "F# / D#m", "G / Em", "Ab / Fm", "A / F#m", "Bb / Gm", "B / G#m" };
                        for (int k = 0; k < 12; ++k) writtenBox.addItem (keys[k], k + 2);
                    }
                    writtenBox.onChange = [this] { engine.setSongChartWrittenIn (songIndex, index, writtenBox.getSelectedId() - 2); };
                    addAndMakeVisible (upBox);
                    upBox.setTooltip (tr ("Going up to the song's key: the frets stay as written under a capo, or the fret numbers themselves go up. "
                                      "Going down, the frets come down either way"));
                    upBox.addItem (tr ("Up: capo"), 1);
                    upBox.addItem (tr ("Up: move the frets"), 2);
                    upBox.onChange = [this] { engine.setSongChartMoveFrets (songIndex, index, upBox.getSelectedId() == 2); };
                    loadNotation();
                }
                else
                {
                    pageImage = ImageFileFormat::loadFrom (file);
                    if (! pageImage.isValid()) status.setText (tr ("The image could not be read."), dontSendNotification);
                    layoutImage();
                }
            }
            else
            {
                /* A typed chart: the file on the left, as you would type it, and
                   on the right what the stand will show. Saving writes the file
                   the tablet serves, so the two never disagree. */
                for (auto* b : { &saveBtn, &zoomOut, &zoomIn }) addAndMakeVisible (b);
                saveBtn.onClick = [this] { save(); };
                zoomOut.onClick = [this] { textView.setScale (textView.getScale() / 1.15f); layoutText(); };
                zoomIn.onClick  = [this] { textView.setScale (textView.getScale() * 1.15f); layoutText(); };
                addAndMakeVisible (editor);
                editor.setMultiLine (true, false);
                editor.setReturnKeyStartsNewLine (true);
                editor.setTabKeyUsedAsCharacter (true);
                editor.setFont (monoFont (14.0f));
                editor.setColour (TextEditor::backgroundColourId, bgRow);
                editor.setColour (TextEditor::textColourId, Colours::white);
                editor.setText (file.loadFileAsString(), false);
                editor.addListener (this);
                engine.addListener (this);          // the song's key moved (the tablet, Key...): the page follows
                addAndMakeVisible (viewport);
                viewport.setViewedComponent (&textView, false);
                viewport.setScrollBarsShown (true, true);
                showText();
                status.setText (kind == "chordpro" ? tr ("Chords go in square brackets before the syllable they fall on: [C]Some[G]where. "
                                                     "{title: ...}, {subtitle: ...} and {comment: ...} are shown; {key: G} lets the song's key move the chords.")
                                                   : tr ("Plain text, shown as typed in a fixed-width face. Ctrl+S saves."), dontSendNotification);
                layoutText();
            }
            setWantsKeyboardFocus (true);
        }

        ~ChartPane() override { stopTimer(); engine.removeListener (this); }

        bool isDirty() const  { return dirty; }
        File getFile() const  { return file; }
        String typedText() const  { return editor.getText(); }
        /** Typing that was not saved yet, put back after the tabs were made again. */
        void takeTyping (const String& text)
        {
            if (kind != "text" && kind != "chordpro") return;
            editor.setText (text, false);
            dirty = true;
            saveBtn.setEnabled (true);
            showText();
            layoutText();
        }

        bool save()
        {
            if (kind != "text" && kind != "chordpro") return true;
            if (! file.replaceWithText (editor.getText()))
            {
                status.setText (tr ("Could not write {file}", { { "file", file.getFileName() } }), dontSendNotification);
                return false;
            }
            dirty = false;
            saveBtn.setEnabled (false);
            status.setText (tr ("Saved. The tablet shows this version from now on."), dontSendNotification);
            return true;
        }

        /** As wide as designed, or as the word needs in another language. */
        static int wide (TextButton& b, int designed)  { return i18n::current() == "en" ? designed : roomFor (b, designed, 26); }

        void resized() override
        {
            auto r = getLocalBounds();
            auto bar = r.removeFromTop (34).reduced (8, 4);
            if (pictured())
            {
                if (paged())
                {
                    prevBtn.setBounds (bar.removeFromLeft (wide (prevBtn, 60)));   bar.removeFromLeft (4);
                    nextBtn.setBounds (bar.removeFromLeft (wide (nextBtn, 60)));   bar.removeFromLeft (12);
                }
                zoomOut.setBounds (bar.removeFromLeft (30));       bar.removeFromLeft (4);
                zoomIn.setBounds (bar.removeFromLeft (30));        bar.removeFromLeft (4);
                fitBtn.setBounds (bar.removeFromLeft (wide (fitBtn, 40)));        bar.removeFromLeft (12);
                if (kind == "musicxml" && ! scoreParts.isEmpty()) { partBox.setBounds (bar.removeFromLeft (150)); bar.removeFromLeft (12); }
                if (kind == "guitarpro")
                {
                    partBox.setBounds (bar.removeFromLeft (150));      bar.removeFromLeft (4);
                    writtenLabel.setBounds (bar.removeFromLeft (70));  bar.removeFromLeft (4);
                    writtenBox.setBounds (bar.removeFromLeft (150));   bar.removeFromLeft (4);
                    upBox.setBounds (bar.removeFromLeft (150));        bar.removeFromLeft (12);
                }
            }
            else
            {
                saveBtn.setBounds (bar.removeFromLeft (wide (saveBtn, 70)));       bar.removeFromLeft (12);
                zoomOut.setBounds (bar.removeFromLeft (30));       bar.removeFromLeft (4);
                zoomIn.setBounds (bar.removeFromLeft (30));        bar.removeFromLeft (12);
            }
            openBtn.setBounds (bar.removeFromRight (i18n::current() == "en" ? 190 : roomFor (openBtn, 110, 26)));
            bar.removeFromRight (8);
            forBox.setBounds (bar.removeFromRight (130));
            forLabel.setBounds (bar.removeFromRight (34));
            bar.removeFromRight (8);
            status.setBounds (bar);
            r.removeFromTop (2);
            if (kind == "text" || kind == "chordpro")
            {
                editor.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (4, 0));
                viewport.setBounds (r.reduced (4, 0));
                layoutText();
            }
            else
            {
                viewport.setBounds (r);
                layoutImage();
            }
        }

        bool keyPressed (const KeyPress& k) override
        {
            if (k == KeyPress ('s', ModifierKeys::commandModifier, 0)) { save(); return true; }
            if (paged())
            {
                if (k == KeyPress::rightKey || k == KeyPress::pageDownKey || k == KeyPress::spaceKey) { showPage (pageNo + 1); return true; }
                if (k == KeyPress::leftKey || k == KeyPress::pageUpKey) { showPage (pageNo - 1); return true; }
            }
            return false;
        }

        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
        {
            if (! (e.mods.isCtrlDown() || e.mods.isCommandDown())) { Component::mouseWheelMove (e, w); return; }
            if (pictured()) setZoom ((zoom <= 0.0f ? fitZoom() : zoom) * (w.deltaY > 0 ? 1.1f : 0.9f));
            else { textView.setScale (textView.getScale() * (w.deltaY > 0 ? 1.1f : 0.9f)); layoutText(); }
        }

    private:
        void textEditorTextChanged (TextEditor&) override
        {
            dirty = true;
            saveBtn.setEnabled (true);
            showText();
            layoutText();
        }

        /** The page as the stand shows it: in the song's key when the song has one and the chart names its own. */
        void showText()
        {
            const auto& songs = engine.getSongs();
            // The song may have gone (a new setup, the last song deleted) with this window still open.
            const bool hasKey = songIndex >= 0 && songIndex < (int) songs.size() && songs[(size_t) songIndex].hasKey();
            shownRoot = hasKey ? songs[(size_t) songIndex].chartRoot() : -1;
            shownFlats = hasKey && MidiFx::keyPrefersFlats (songs[(size_t) songIndex].chartRoot(), songs[(size_t) songIndex].keyMode);
            shownMinor = hasKey ? (MidiFx::keyIsMinor (songs[(size_t) songIndex].keyMode) ? 1 : 0) : -1;
            textView.setText (editor.getText(), kind == "chordpro", shownRoot, shownFlats, shownMinor);
        }

        void setupChanged() override
        {
            const auto& songs = engine.getSongs();
            if (songIndex >= (int) songs.size()) return;
            showFor();
            if (drawn())
            {
                // The song's key moved, or the key a tab is said to be written in: the pages are drawn from the new one.
                if (keyNow() != notationKey || (kind == "guitarpro" && writtenNow() != tabWritten)) loadNotation();
                return;
            }
            const auto& sg = songs[(size_t) songIndex];
            const int root = sg.hasKey() ? sg.chartRoot() : -1;
            const bool flats = sg.hasKey() && MidiFx::keyPrefersFlats (sg.chartRoot(), sg.keyMode);
            const int minor = sg.hasKey() ? (MidiFx::keyIsMinor (sg.keyMode) ? 1 : 0) : -1;
            if (root != shownRoot || flats != shownFlats || minor != shownMinor) { showText(); layoutText(); }
        }

        void timerCallback() override
        {
            if (! rendering) { stopTimer(); return; }
            pages = drawn() ? drawnPages() : chartPages (file);
            if (kind == "guitarpro" ? (tabParts (file, notationKey, tabWritten).isEmpty() && drawnError().isEmpty())
                                    : (pages.isEmpty() && ! (drawn() && drawnError().isNotEmpty()))) return;
            rendering = false;
            stopTimer();
            showParts();
            showPage (pageNo);
        }

        bool drawn() const      { return kind == "musicxml" || kind == "guitarpro"; }     // pages StageRig draws, in the song's key
        bool paged() const      { return kind == "pdf" || drawn(); }

        /** How this tab is to be drawn: the key the player has said it is written in, and what going up does to its frets. */
        TabHow writtenNow() const
        {
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size() || index >= (int) songs[(size_t) songIndex].charts.size()) return {};
            const auto& c = songs[(size_t) songIndex].charts[(size_t) index];
            return { c.writtenIn, c.moveFrets };
        }

        /** A score's part shown, from 0, or -1 for the whole score (the first in its box). */
        int scorePart() const           { return kind == "musicxml" && ! scoreParts.isEmpty() ? tabPart - 1 : -1; }
        /** The part "For" speaks of: a tab's, a score's, or -1 for the chart as a whole. */
        int forPart() const             { return kind == "guitarpro" ? tabPart : scorePart(); }
        Array<File> drawnPages() const  { return kind == "guitarpro" ? tabPages (file, notationKey, tabWritten, tabPart) : notationPages (file, notationKey, scorePart()); }
        String drawnError() const       { return kind == "guitarpro" ? tabError (file, notationKey, tabWritten) : notationError (file, notationKey, scorePart()); }

        /** A tab's parts in their box, and the key it is written in in its own. */
        void showParts()
        {
            if (kind == "musicxml" && ! scoreParts.isEmpty())
            {
                if (tabPart > scoreParts.size()) tabPart = 0;
                partBox.clear (dontSendNotification);
                partBox.addItem (tr ("Score"), 1);
                for (int p = 0; p < scoreParts.size(); ++p) partBox.addItem (scoreParts[p], p + 2);
                partBox.setSelectedId (tabPart + 1, dontSendNotification);
            }
            if (kind != "guitarpro") return;
            writtenBox.setSelectedId (tabWritten.writtenIn + 2, dontSendNotification);
            upBox.setSelectedId (tabWritten.moveFrets ? 2 : 1, dontSendNotification);
            const auto parts = tabParts (file, notationKey, tabWritten);
            if (tabPart >= parts.size()) tabPart = 0;
            partBox.clear (dontSendNotification);
            for (int p = 0; p < parts.size(); ++p) partBox.addItem (parts[p], p + 1);
            partBox.setSelectedId (parts.isEmpty() ? 0 : tabPart + 1, dontSendNotification);
            partBox.setEnabled (parts.size() > 1);
        }
        bool pictured() const   { return paged() || kind == "image"; }

        /** The stands in their box, and the one this chart (a tab: the part shown) is for. */
        void showFor (bool afterChoosing = false)
        {
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size() || index >= (int) songs[(size_t) songIndex].charts.size()) return;
            if (choosingFor && ! afterChoosing) return;                              // our own change, coming back round
            if (! afterChoosing && forBox.hasKeyboardFocus (true)) return;          // being typed in
            const auto& c = songs[(size_t) songIndex].charts[(size_t) index];
            const auto mine = forPart() >= 0 ? c.partStands[forPart()] : c.stand;
            const auto stands = chartStands (songs);
            forBox.clear (dontSendNotification);
            forBox.addItem (tr ("Everyone"), 1);
            for (int i = 0; i < stands.size(); ++i) forBox.addItem (stands[i], i + 2);
            if (mine.isEmpty()) forBox.setSelectedId (1, dontSendNotification);
            else                forBox.setText (mine, dontSendNotification);
        }

        /** The key written music is drawn in: the song's, as its signature's major key; empty without one. */
        String keyNow() const
        {
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size()) return {};
            const auto& sg = songs[(size_t) songIndex];
            return notationKeyFor (sg.hasKey() ? sg.chartRoot() : -1, MidiFx::keyIsMinor (sg.keyMode));
        }

        /** Written music in the song's key: its pages if they are drawn, or drawn now and shown when they are. */
        void loadNotation()
        {
            notationKey = keyNow();
            tabWritten = writtenNow();
            showParts();
            if (kind == "guitarpro" && tabPart >= jmax (1, tabParts (file, notationKey, tabWritten).size())) tabPart = 0;
            pages = drawnPages();
            rendering = false;
            if (pages.isEmpty() && drawnError().isEmpty()
                 && ! (kind == "guitarpro" && ! tabParts (file, notationKey, tabWritten).isEmpty()))
            {
                rendering = true;
                if (kind == "guitarpro") makeTabPagesAsync (file, notationKey, tabWritten);
                else                     makeNotationPagesAsync (file, notationKey, {}, scorePart());
                status.setText (tr ("Drawing the pages..."), dontSendNotification);
                startTimer (250);
            }
            showPage (pageNo);
        }

        void showPage (int n)
        {
            if (! paged()) return;
            if (pages.isEmpty())
            {
                pageImage = {};
                layoutImage();
                if (! rendering && drawn())
                    status.setText (drawnError().isNotEmpty() ? tr ("This chart could not be drawn: {error}", { { "error", drawnError() } }) : tr ("This part has nothing to show."), dontSendNotification);
                else if (! rendering)
                    status.setText (tr ("The PDF's pages could not be made (is poppler-utils installed?). Open it with the button on the right."), dontSendNotification);
                prevBtn.setEnabled (false);
                nextBtn.setEnabled (false);
                return;
            }
            pageNo = jlimit (1, pages.size(), n);
            pageImage = drawn() ? notationPageImage (pages[pageNo - 1], 1800) : ImageFileFormat::loadFrom (pages[pageNo - 1]);
            status.setText ((drawn() && notationKey.isNotEmpty() ? tr ("Page {page} of {pages}   in the song's key", { { "page", String (pageNo) }, { "pages", String (pages.size()) } })
                                                                 : tr ("Page {page} of {pages}", { { "page", String (pageNo) }, { "pages", String (pages.size()) } }))
                              + "   " + tr ("(arrow keys turn pages; Ctrl+wheel zooms)"), dontSendNotification);
            prevBtn.setEnabled (pageNo > 1);
            nextBtn.setEnabled (pageNo < pages.size());
            layoutImage();
            viewport.setViewPosition (0, 0);
        }

        float fitZoom() const
        {
            if (! pageImage.isValid() || viewport.getWidth() <= 0) return 1.0f;
            return (float) (viewport.getWidth() - 2) / (float) pageImage.getWidth();
        }

        void setZoom (float z)
        {
            zoom = z <= 0.0f ? 0.0f : jlimit (0.1f, 8.0f, z);
            layoutImage();
        }

        void layoutImage()
        {
            if (! pageImage.isValid()) { imageView.setImage ({}); imageView.setSize (viewport.getWidth(), viewport.getHeight()); return; }
            const float z = zoom <= 0.0f ? fitZoom() : zoom;
            const int wide = jmax (1, (int) ((float) pageImage.getWidth() * z)), tall = jmax (1, (int) ((float) pageImage.getHeight() * z));
            /* Pages StageRig draws are painted again when shown larger than they were painted, so a tab or written
               music stays sharp zoomed in; a PDF's page or an image is only stretched. */
            if (drawn() && wide > pageImage.getWidth() && pageNo >= 1 && pageNo <= pages.size())
                if (const auto sharper = notationPageImage (pages[pageNo - 1], jmin (3600, wide)); sharper.isValid())
                {
                    zoom = zoom <= 0.0f ? 0.0f : zoom * (float) pageImage.getWidth() / (float) sharper.getWidth();     // the same size on screen
                    pageImage = sharper;
                }
            imageView.setImage (pageImage);
            imageView.setSize (wide, tall);
        }

        void layoutText()
        {
            textView.setSize (jmax (viewport.getWidth() - 2, textView.preferredWidth()), jmax (viewport.getHeight() - 2, textView.preferredHeight()));
        }

        Engine& engine;
        const int songIndex, index;
        File file;
        String kind;
        Array<File> pages;
        int pageNo = 1;
        bool rendering = false, dirty = false;
        Image pageImage;
        float zoom = 0.0f;                        // 0 = fit to width
        Viewport viewport;
        ImageView imageView;
        ChartTextView textView;
        TextEditor editor;
        Label status, writtenLabel, forLabel;
        ComboBox forBox;                           // whose chart it is: a stand, or everyone
        bool choosingFor = false;
        ComboBox writtenBox, partBox, upBox;       // a tab's: the key it is written in, the part shown here, and what going up does
        int tabPart = 0;                           // (for a score: 0 is the whole of it, 1 its first instrument)
        StringArray scoreParts;                    // a score's instruments, when it has more than one
        TabHow tabWritten;                         // how the pages shown were drawn
        int shownRoot = -1, shownMinor = -1;
        bool shownFlats = false;
        String notationKey;                       // the key written music is shown in (see keyNow)
        TextButton prevBtn { tr ("< Page") }, nextBtn { tr ("Page >") }, zoomOut { "-" }, zoomIn { "+" }, fitBtn { tr ("Fit") },
                   saveBtn { tr ("Save") }, openBtn { tr ("Open in the system app...") };
    };

    /** The window: a tab per chart of the song. */
    class ChartWindow : public DocumentWindow
    {
    public:
        ChartWindow (Engine& e, int song)
            : DocumentWindow (tr ("Charts: {names}", { { "names", e.getSongs()[(size_t) song].name } }), bgPanel, DocumentWindow::allButtons),
              engine (e), songIndex (song)
        {
            tabs.setTabBarDepth (30);
            tabs.setColour (TabbedComponent::backgroundColourId, bgPanel);
            tabs.setColour (TabbedComponent::outlineColourId, bgPanel);
            rebuildTabs();
            setContentNonOwned (&tabs, false);
            setUsingNativeTitleBar (true);
            setResizable (true, true);
            setResizeLimits (640, 420, 10000, 10000);
            centreWithSize (jmin (1100, getParentMonitorArea().getWidth() - 80), jmin (900, getParentMonitorArea().getHeight() - 80));
            getProperties().set ("keepInFront", true);      // a click in the main window leaves it in front (SongsPanel::bringSongWindowsForward)
            setVisible (true);
        }

        void rebuildTabs()
        {
            /* What was typed and not saved goes over to the new tab of the
               same file: opening a chart of this song again (the window is
               brought forward, its tabs made again) threw the typing away. */
            std::vector<std::pair<File, String>> typed;
            for (auto& p : panes)
                if (p->isDirty()) typed.emplace_back (p->getFile(), p->typedText());
            const ScopeGuard putBack { [&]
            {
                for (auto& p : panes)
                    for (auto& [f, text] : typed)
                        if (p->getFile() == f) p->takeTyping (text);
            } };
            tabs.clearTabs();
            panes.clear();
            const auto& songs = engine.getSongs();
            if (songIndex >= (int) songs.size()) return;
            const auto& sg = songs[(size_t) songIndex];
            for (int i = 0; i < (int) sg.charts.size(); ++i)
            {
                auto pane = std::make_unique<ChartPane> (engine, songIndex, i);
                tabs.addTab (sg.charts[(size_t) i].displayName(), bgPanel, pane.get(), false);
                panes.push_back (std::move (pane));
            }
            tabs.setTabBarDepth (panes.size() > 1 ? 30 : 0);
        }

        void selectChart (int i)
        {
            if (i >= 0 && i < tabs.getNumTabs()) tabs.setCurrentTabIndex (i);
            toFront (true);
        }

        int getSongIndex() const  { return songIndex; }

        void unsavedInto (StringArray& names) const
        {
            for (auto& p : panes) if (p->isDirty()) names.add (p->getFile().getFileName());
        }
        bool saveAll()
        {
            bool ok = true;
            for (auto& p : panes) if (p->isDirty() && ! p->save()) ok = false;
            return ok;
        }

        void closeButtonPressed() override
        {
            std::vector<ChartPane*> unsaved;
            for (auto& p : panes) if (p->isDirty()) unsaved.push_back (p.get());
            if (unsaved.empty()) { close(); return; }
            SafePointer<ChartWindow> self (this);
            AlertWindow::showYesNoCancelBox (MessageBoxIconType::QuestionIcon, tr ("Save changes?"),
                                             tr ("Save your edits to {file}?", { { "file", unsaved.front()->getFile().getFileName() } }),
                                             tr ("Save"), tr ("Discard"), tr ("Cancel"), this,
                                             ModalCallbackFunction::create ([self, unsaved] (int r)
                                             {
                                                 if (self == nullptr) return;
                                                 if (r == 1) for (auto* p : unsaved) if (! p->save()) return;
                                                 if (r == 1 || r == 2) self->close();
                                             }));
        }

    private:
        void close()
        {
            setVisible (false);
            MessageManager::callAsync ([w = this] { delete w; });
        }

        Engine& engine;
        const int songIndex;
        TabbedComponent tabs { TabbedButtonBar::TabsAtTop };
        std::vector<std::unique_ptr<ChartPane>> panes;
    };

    std::vector<Component::SafePointer<ChartWindow>> openWindows;
}

void showChartViewer (Engine& engine, int songIndex, int chartIndex)
{
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size() || songs[(size_t) songIndex].charts.empty()) return;

    openWindows.erase (std::remove_if (openWindows.begin(), openWindows.end(), [] (auto& w) { return w == nullptr; }), openWindows.end());
    for (auto& w : openWindows)
        if (w != nullptr && w->getSongIndex() == songIndex)
        {
            w->rebuildTabs();
            w->selectChart (chartIndex);
            return;
        }
    auto* w = new ChartWindow (engine, songIndex);      // deletes itself when closed
    w->selectChart (chartIndex);
    openWindows.push_back (w);
}

void unsavedChartEdits (StringArray& names)
{
    for (auto& w : openWindows)
        if (w != nullptr && w->isVisible()) w->unsavedInto (names);
}

bool saveChartEdits()
{
    bool ok = true;
    for (auto& w : openWindows)
        if (w != nullptr && w->isVisible() && ! w->saveAll()) ok = false;
    return ok;
}

} // namespace perf
