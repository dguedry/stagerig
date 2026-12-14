#pragma once

#include <juce_core/juce_core.h>

namespace perf
{

/** How wide alphaTab is asked to draw a tab, in its own units: the page is this wide, and as tall as written music's. */
constexpr int tabPageWidth = 1000;

/**
    Lays one part of a tab out in pages.

    alphaTab draws a part as one long strip, in pieces (a line of music each,
    more or less), with its music signs as letters of a music font. Here the
    pieces are stacked into pages, and rewritten on the way into SVG that both
    of StageRig's readers show alike: a tablet's browser, which shows a page
    as a picture and so can load no font for it, and the chart window's own
    painter (NotationPaint.cpp). So the music signs become outlines, taken
    from Bravura once each and used by reference, and text is given plain
    attributes and an ordinary baseline.

    @param part         one entry of driver.js's "parts": { height, pieces: [ { x, y, w, h, svg } ] }
    @param glyphSize    the size alphaTab sets its music signs at, at scale 1
    @returns            the pages, as SVG
*/
std::vector<juce::String> tabPagesFrom (const juce::var& part, double glyphSize);

} // namespace perf
