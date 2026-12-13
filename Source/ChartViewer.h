#pragma once

#include "Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace perf
{

/** Opens a song's chart on the laptop, in a window of its own: a PDF's pages
    one at a time, an image, or a text or ChordPro chart beside an editor
    that saves back to the file the tablet shows. Several charts on one song
    appear as tabs. Opening the same song's charts again brings the window
    forward instead of opening another. */
void showChartViewer (Engine&, int songIndex, int chartIndex);

/** How a chart window finds the tablet page for a chart, to show in a browser on this computer:
    the page's address, or nothing while the tablets are off. A Guitar Pro chart is drawn only there. */
void setChartPageAddress (std::function<juce::String (int songIndex, int chartIndex)>);

/** The chart files with typing in an open chart window that is not saved yet, added to `names`
    (asked before the program closes). */
void unsavedChartEdits (juce::StringArray& names);
/** Saves them all. False when one could not be written. */
bool saveChartEdits();

/** The text of a ChordPro or plain chart laid out for reading: a title, a
    subtitle, comments, and each line of words with its chords set above it
    by character, as the tablet does. Monospace, so the chords line up. */
class ChartTextView : public juce::Component
{
public:
    /** With a key (0..11) the chords of a ChordPro chart that names its own key are shown moved to it, and a line says so. */
    void setText (const juce::String& text, bool chordPro, int keyRoot = -1, bool flats = false);
    void setScale (float);                       // 1 = 15 px text
    float getScale() const { return scale; }
    int preferredHeight() const;
    int preferredWidth() const;
    void paint (juce::Graphics&) override;

private:
    struct Line { enum Kind { title, subtitle, comment, chords, words, plain } kind; juce::String text; };
    std::vector<Line> lines;
    float scale = 1.0f;
    float lineHeight() const;
};

} // namespace perf
