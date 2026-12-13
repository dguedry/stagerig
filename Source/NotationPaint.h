#pragma once

#include <juce_graphics/juce_graphics.h>

namespace perf
{

/** One page of written music (an SVG made by Notation.h's makeNotationPages)
    as an image `width` pixels wide, black on white, for the chart window on
    the computer. Invalid if the page could not be read.

    The tablets are handed the SVG itself and their browsers draw it. JUCE's
    own SVG reader draws almost nothing of these pages, so this paints the
    handful of things Verovio writes: outlines, the music signs it defines
    once and uses by name, lines, and text, with the flats and sharps inside
    chord names taken from the music font's outlines. */
juce::Image notationPageImage (const juce::File& svgPage, int width);

} // namespace perf
