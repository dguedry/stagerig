#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <vector>

namespace perf
{
    /** How wide a button is: as designed, or as wide as its words need in another language. */
    inline int roomFor (juce::TextButton& b, int designed, int height)
    {
        return juce::jmax (designed, b.getBestWidthForHeight (height) - height + 14);
    }

    /** Shares a row of buttons out again when a word in it has no room.

        The widths a row is laid out with suit the English. In another language a
        word can be half as long again ("Songs", "Morceaux") while its neighbour has
        room to spare. Call this after setting the row's bounds, left to right: when
        every word fits, nothing moves; when one does not, each button gets what its
        word needs and a share of what is left, and the gaps between them stay. */
    inline void fitRow (const std::vector<juce::TextButton*>& row)
    {
        std::vector<float> needs;
        float needed = 0.0f, have = 0.0f;
        bool fits = true;
        for (auto* b : row)
        {
            // The look's own measure is the text and the button's height round it; 14 is enough here.
            const float need = (float) juce::jmax (24, b->getBestWidthForHeight (b->getHeight()) - b->getHeight() + 14);
            needs.push_back (need);
            needed += need;
            have += (float) b->getWidth();
            if (need > (float) b->getWidth()) fits = false;
        }
        if (fits || needed <= 0.0f || have <= 0.0f) return;
        /* Not enough for all: the longest give way first, down to one common width.
           A short word squeezed is unreadable; a long one still breaks over two lines. */
        float widest = have;
        if (needed > have)
        {
            float left = have;
            auto sorted = needs;
            std::sort (sorted.begin(), sorted.end());
            for (size_t k = 0; k < sorted.size(); ++k)
            {
                widest = left / (float) (sorted.size() - k);
                if (sorted[k] > widest) break;
                left -= sorted[k];
            }
        }
        const float spare = juce::jmax (0.0f, have - needed) / (float) row.size();
        float moved = 0.0f;      // how far this button's left edge goes: what those before it gained
        size_t i = 0;
        for (auto* b : row)
        {
            const auto was = b->getBounds();
            const float width = juce::jmin (needs[i++], widest) + spare;
            const int left = juce::roundToInt ((float) was.getX() + moved);
            moved += width - (float) was.getWidth();
            b->setBounds (left, was.getY(), juce::roundToInt ((float) was.getRight() + moved) - left, was.getHeight());
        }
    }
}
