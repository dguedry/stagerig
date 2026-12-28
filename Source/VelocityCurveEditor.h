#pragma once

#include "Engine.h"
#include <functional>

namespace perf
{
/** An instrument's velocity curve drawn by points (SlotDef::velocityPoints):
    a graph to drag them on -- double-click to add one or take one away -- and
    the same points as text, to type or paste ("0,0;10,10;60,60;80,75;100,85;127,100",
    or two columns from a spreadsheet). Every change is heard at once. The
    instrument's curve bar bends the result, drawn or not, for a quick softer or
    harder; the graph shows what is sent. Opened in a call-out from the instrument's row. */
class VelocityCurveEditor : public juce::Component
{
public:
    VelocityCurveEditor (Engine&, int inputIndex, int program, int slot, std::function<void()> onChanged);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    using Point = SlotDef::VelocityPoint;
    const SlotDef* slot() const;
    void load();
    void apply (std::vector<Point>);            // to the engine, the text and the graph
    bool fromText();                            // false: the text has a problem, shown
    void showProblem (const juce::String&);     // empty = the typing example
    std::vector<Point> seedFromBar() const;
    static int helpRoom();
    float barBend() const;                      // the instrument's curve bar, bending what is drawn
    float sentFor (float played) const;         // the points, then the bend: what the synth gets     // the bar's curve as points, to start a drawing from
    juce::Rectangle<float> graphArea() const;
    juce::Point<float> toScreen (Point) const;
    Point fromScreen (juce::Point<float>) const;
    int pointAt (juce::Point<float>) const;

    Engine& engine;
    const int input, program, slotIndex;
    std::function<void()> changed;
    std::vector<Point> points;                  // as drawn; empty = the bar's curve
    int dragging = -1;
    juce::Point<float> hover { -1.0f, -1.0f };
    juce::Label title, help, problem;
    juce::TextEditor text;
    juce::TextButton straight { tr ("Straight line") }, useBar { tr ("Remove the drawn curve") }, done { tr ("Done") };
};
}
