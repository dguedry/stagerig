#pragma once

#include <juce_core/juce_core.h>

namespace perf
{

/**
    Sheet music for the stand: what counts as a chart, how to serve it, and the
    page images a PDF is turned into so every tablet shows it the same way.

    A PDF is pre-rendered to PNG pages when it is attached, because browsers
    differ about PDFs inside a page -- iPad Safari shows the first page in a
    frame and will not scroll it -- while an image is an image everywhere, and
    pages the tablet can turn one at a time. pdftoppm does the rendering; where
    it is not installed the PDF is handed to the browser as it is.
*/

/** "pdf", "image", "text", "chordpro", "musicxml" (written music: see Notation.h), "guitarpro" (drawn by the tablet), or empty for something unsupported. */
juce::String chartKindFor (const juce::File&);

bool isChartFile (const juce::File&);

/** For a file chooser. */
juce::String chartFilePatterns();

/** What a song can carry as a backing-track stem: audio (WAV, AIFF, FLAC, Ogg, MP3) or a MIDI file. */
bool isTrackFile (const juce::File&);
juce::String trackFilePatterns();

/** The MIME type to serve the file with. */
juce::String chartContentTypeFor (const juce::File&);

/** Where a chart's rendered pages live: "<chart>.pages/" beside it. */
juce::File chartPagesFolder (const juce::File& chart);

/** The rendered pages of a PDF, in order. Empty if not rendered. */
juce::Array<juce::File> chartPages (const juce::File& chart);

/** Renders a PDF to page images, replacing any previous rendering. Blocks;
    see prerenderPdfPagesAsync. False, with a reason, if it could not. */
bool prerenderPdfPages (const juce::File& pdf, juce::String& error);

/** The same on a background thread, because a thick score takes seconds. */
void prerenderPdfPagesAsync (const juce::File& pdf);

/** A note by pitch class (0 = C .. 11 = B), spelt with flats or sharps. */
juce::String noteNameFor (int pitchClass, bool flats);

/** The pitch class a note name starts with ("Bb", "F#m7" -> 10, 6), or -1 if it is not one. */
int pitchClassOf (const juce::String& name);

/** The key a ChordPro chart says it is in ({key: G}, {key: Am}): its root, or -1 when it does not say. */
int chordProKeyRoot (const juce::String& text);

/** The same, as a key of the song's kind: a chart in F sharp minor is, for a song in a major key, in A -- the
    same notes and the same signature, so nothing is to move for a song in A. `asMinor` is 1 for a song in a
    minor key, 0 for a major one, and -1 to take the chart's key as it is said. */
int chordProKeyRootAs (const juce::String& text, int asMinor);

/** A chord name moved by `semitones` -- its root and any slash bass, the rest of the name kept -- spelt with flats or sharps. "N.C." and the like come back as they are.
    Given the key it lands in (`keyMajorRoot`, the major of that key: C for A minor), a chord outside the scale of a
    sharp key is spelt as players write it: Bb in C, not A#; the leading tone of a minor key stays sharp. */
juce::String transposeChordName (const juce::String& chord, int semitones, bool flats, int keyMajorRoot = -1, bool keyMinor = false);

/** The chart with every [chord] moved from the key it names to `toRoot`, and its {key:} line following.
    Unchanged when it names no key, or is in that key already. The words are never touched. `toMinor` says
    whether `toRoot` is a minor key (1), a major one (0), or of the chart's own kind (-1): a chart in a minor
    key shown for a song in a major one is moved from its relative major (see chordProKeyRootAs). */
juce::String transposeChordPro (const juce::String& text, int toRoot, bool flats, int toMinor = -1);

/** True when the text has chords written on lines of their own above the words -- the way charts are
    typed on the web -- so it can be turned into ChordPro. */
bool hasChordsOverWords (const juce::String& text);

/** The key a list of chord lines is most likely in ("E", "F#m"): a guess from which chords are there and
    how often. Empty when there are no chords to go by. */
juce::String guessKeyOfChordsOverWords (const juce::String& text);

/** Chords-above-the-words text as ChordPro: each chord goes into the line of words under it, at the
    column it stood over; a line of chords with no words under it keeps its chords, in brackets; a
    [Verse] heading becomes {comment: Verse}. With a title and a key ({key:} is what lets the chart
    follow the song's key), which are left out when empty. */
juce::String chordProFromChordsOverWords (const juce::String& text, const juce::String& title, const juce::String& key);

} // namespace perf
