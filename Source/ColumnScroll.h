#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace perf
{
/** Scrolls a column up and down when the window is too short for all of it,
    rather than squeezing its last rows to nothing.

    The panel lays itself out in what area() gives back: its own bounds while
    there is room, else a taller piece, moved up by how far it is scrolled, with
    the bar down its right side. */
class ColumnScroll : private juce::ScrollBar::Listener
{
public:
    explicit ColumnScroll (juce::Component& p) : panel (p)
    {
        panel.addChildComponent (bar);
        bar.setAutoHide (false);
        bar.addListener (this);
    }
    ~ColumnScroll() override { bar.removeListener (this); }

    juce::Rectangle<int> area (int needed)
    {
        const auto r = panel.getLocalBounds();
        const bool scrolls = r.getHeight() > 0 && needed > r.getHeight();
        bar.setVisible (scrolls);
        if (! scrolls) { offset = 0; return r; }
        offset = juce::jlimit (0, needed - r.getHeight(), offset);
        bar.setBounds (r.withLeft (r.getRight() - thickness).reduced (0, 4));
        bar.setRangeLimits (0.0, needed, juce::dontSendNotification);
        bar.setCurrentRange (offset, r.getHeight(), juce::dontSendNotification);
        bar.toFront (false);
        return { r.getX(), r.getY() - offset, r.getWidth() - thickness + 2, needed };
    }

    /** From the panel's mouseWheelMove; false when there is nothing to scroll. */
    bool wheel (const juce::MouseWheelDetails& w)
    {
        if (! bar.isVisible() || w.deltaY == 0.0f) return false;
        const int by = juce::roundToInt (w.deltaY * 220.0f);
        moveTo (offset - (by != 0 ? by : w.deltaY > 0.0f ? 1 : -1));
        return true;
    }

private:
    void scrollBarMoved (juce::ScrollBar*, double start) override { moveTo (juce::roundToInt (start)); }
    void moveTo (int to)
    {
        const int was = offset;
        offset = juce::jmax (0, to);
        if (offset != was) panel.resized();
    }

    static constexpr int thickness = 10;
    juce::Component& panel;
    juce::ScrollBar bar { true };
    int offset = 0;
};
}
