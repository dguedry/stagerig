#pragma once

#include <juce_core/juce_core.h>

namespace perf
{

/**
    MusicXML charts: written music drawn as pages, in the song's key.

    The file stays as it was given. Its pages are drawn from it (by Verovio,
    compiled in: see NotationEngine.h) once for each key it is asked for, kept
    beside it in "<chart>.pages/" as SVG, and drawn again when the file
    changes. Notes, key signature and chord symbols all move together.

    Drawing takes a moment, so it happens on a thread of its own; until the
    pages are there, there are none, and whoever shows the chart asks again.
*/

/** The key to draw in, as the major key with the song's signature: "D", "Bb";
    for a song in a minor key, its relative major (B minor -> "D"). Empty for
    root -1: the music as it is written. */
juce::String notationKeyFor (int root, bool minor);

/** The pages drawn for this chart in this key, in order. Empty while they are
    not made yet (see makeNotationPagesAsync), or could not be (notationError). */
juce::Array<juce::File> notationPages (const juce::File& chart, const juce::String& key, int part = -1);

/** Draws the pages now, replacing any for this key. Blocks. */
bool makeNotationPages (const juce::File& chart, const juce::String& key, juce::String& error, int part = -1);

/** Draws them on another thread, unless they are there, being drawn, or this
    file has already failed. `whenDone` is then called on the message thread. */
void makeNotationPagesAsync (const juce::File& chart, const juce::String& key, std::function<void()> whenDone = {}, int part = -1);

/** Why this chart has no pages, when drawing it failed; empty otherwise. */
juce::String notationError (const juce::File& chart, const juce::String& key, int part = -1);

/** The instruments of a score, by name, when the file holds more than one: each can be drawn alone, as the
    player's own part (`part` above, from 0; -1 is the whole score). A part for a transposing instrument -- a
    trumpet in B flat, an alto saxophone -- is drawn in its own written key for the song's sounding key. Empty for
    a file with one part. Read once and remembered until the file changes. */
juce::StringArray notationParts (const juce::File& chart);

//==============================================================================
/**
    Guitar Pro charts: a tab drawn as pages, in the song's key.

    Drawn by alphaTab, which StageRig runs itself (TabEngine.h), and kept
    beside the file like the pages of written music: once for each key, and
    for each key the player has said the tab is written in. Every part of the
    tab is drawn in one go and has pages of its own; whoever shows the chart
    says which part.

    `key` is as for written music (empty: as written). `writtenIn` is the key
    the player says the tab is in, 0 = C .. 11 = B as the major key with its
    signature, or -1: then the file's own signature is believed, and a tab
    with none is shown as written. Going up, its frets stay under a capo, or
    go up themselves when the player asks for that (TabHow).
*/
/** How a tab is moved to the key: from what, and what going up does to its frets. */
struct TabHow
{
    TabHow (int writtenInKey = -1, bool fretsMove = false) : writtenIn (writtenInKey), moveFrets (fretsMove) {}
    int writtenIn;          // the key the player says it is in, or -1
    bool moveFrets;         // going up: the fret numbers go up (true), or stay under a capo
    bool operator== (const TabHow& o) const { return writtenIn == o.writtenIn && moveFrets == o.moveFrets; }
    bool operator!= (const TabHow& o) const { return ! (*this == o); }
};

juce::StringArray tabParts (const juce::File& chart, const juce::String& key, TabHow how);
juce::Array<juce::File> tabPages (const juce::File& chart, const juce::String& key, TabHow how, int part);
bool makeTabPages (const juce::File& chart, const juce::String& key, TabHow how, juce::String& error);
void makeTabPagesAsync (const juce::File& chart, const juce::String& key, TabHow how, std::function<void()> whenDone = {});
juce::String tabError (const juce::File& chart, const juce::String& key, TabHow how);

/** Where Verovio's fonts are: share/stagerig/notation beside the program, or
    the source tree for a copy run from the build folder. */
juce::File notationFontFolder();

} // namespace perf
