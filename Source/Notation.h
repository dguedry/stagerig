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
juce::Array<juce::File> notationPages (const juce::File& chart, const juce::String& key);

/** Draws the pages now, replacing any for this key. Blocks. */
bool makeNotationPages (const juce::File& chart, const juce::String& key, juce::String& error);

/** Draws them on another thread, unless they are there, being drawn, or this
    file has already failed. `whenDone` is then called on the message thread. */
void makeNotationPagesAsync (const juce::File& chart, const juce::String& key, std::function<void()> whenDone = {});

/** Why this chart has no pages, when drawing it failed; empty otherwise. */
juce::String notationError (const juce::File& chart, const juce::String& key);

/** Where Verovio's fonts are: share/stagerig/notation beside the program, or
    the source tree for a copy run from the build folder. */
juce::File notationFontFolder();

} // namespace perf
