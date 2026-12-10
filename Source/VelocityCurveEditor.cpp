#include "VelocityCurveEditor.h"
#include "Theme.h"

namespace perf
{
using namespace juce;

VelocityCurveEditor::VelocityCurveEditor (Engine& e, int inputIndex, int prog, int s, std::function<void()> onChanged)
    : engine (e), input (inputIndex), program (prog), slotIndex (s), changed (std::move (onChanged))
{
    title.setText ("VELOCITY CURVE", dontSendNotification);
    title.setFont (FontOptions (12.0f, Font::bold));
    title.setColour (Label::textColourId, theme::textDim);
    help.setFont (FontOptions (12.5f));
    help.setColour (Label::textColourId, theme::textDim);
    help.setJustificationType (Justification::topLeft);
    problem.setFont (FontOptions (12.5f));
    text.setFont (FontOptions (14.0f));
    text.setTextToShowWhenEmpty ("Type played,sent pairs, e.g. 0,0; 60,60; 100,85; 127,100", theme::textDim);
    text.onReturnKey = [this] { fromText(); };
    text.onFocusLost = [this] { fromText(); };
    text.onTextChange = [this] { showProblem ({}); };
    done.setTooltip ("Close this box. Every change is already in use; save the setup as usual to keep it");
    done.onClick = [this]
    {
        if (! fromText()) return;              // typed points with a problem: say so, stay open
        if (auto* box = findParentComponentOfClass<CallOutBox>()) box->dismiss();
    };
    straight.setTooltip ("Two points, 0,0 and 127,127: every velocity as played, to draw from");
    straight.onClick = [this] { apply ({ { 0, 0 }, { 127, 127 } }); };
    useBar.setTooltip ("No drawn curve: the instrument's curve bar shapes the velocity again");
    useBar.onClick = [this] { apply ({}); };
    for (auto* c : std::initializer_list<Component*> { &title, &help, &problem, &text, &straight, &useBar, &done })
        addAndMakeVisible (c);
    showProblem ({});
    load();
    setSize (360, 506);
}

const SlotDef* VelocityCurveEditor::slot() const
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size()) return nullptr;
    const auto& progs = inputs[(size_t) input].programs;
    if (program < 0 || program >= (int) progs.size()) return nullptr;
    const auto& slots = progs[(size_t) program].slots;
    return slotIndex >= 0 && slotIndex < (int) slots.size() ? &slots[(size_t) slotIndex] : nullptr;
}

void VelocityCurveEditor::load()
{
    if (const auto* s = slot()) points = s->velocityPoints;
    text.setText (SlotDef::velocityPointsText (points), dontSendNotification);
    help.setText (points.empty() ? "No drawn curve: the curve bar shapes it (the dashed line). Press on the graph and drag to draw over it, or type points below."
                                 : "Drag a point; double-click to add one or to take one away. Played across, sent up.",
                  dontSendNotification);
    useBar.setEnabled (! points.empty());
    repaint();
}

void VelocityCurveEditor::apply (std::vector<Point> pts)
{
    engine.setSlotVelocityPoints (input, program, slotIndex, pts);
    showProblem ({});
    load();
    if (changed) changed();
}

bool VelocityCurveEditor::fromText()
{
    std::vector<Point> pts;
    String why;
    if (! SlotDef::parseVelocityPoints (text.getText(), pts, &why)) { showProblem (why); return false; }
    if (SlotDef::velocityPointsText (pts) != SlotDef::velocityPointsText (points)) apply (pts);
    return true;
}

void VelocityCurveEditor::showProblem (const String& why)
{
    // Under the box: what was wrong with the typed points, or else how they are typed.
    problem.setColour (Label::textColourId, why.isEmpty() ? theme::textDim : Colours::orangered);
    problem.setText (why.isEmpty() ? String ("Typed: played,sent pairs, e.g. 0,0; 60,60; 100,85; 127,100") : why, dontSendNotification);
}

std::vector<SlotDef::VelocityPoint> VelocityCurveEditor::seedFromBar() const
{
    const float curve = slot() != nullptr ? slot()->velocityCurve : 0.0f;
    if (curve == 0.0f) return { { 0, 0 }, { 127, 127 } };
    std::vector<Point> pts { { 0, 0 } };
    for (int v : { 16, 32, 64, 96 }) pts.push_back ({ v, Engine::curveVelocity (v, curve) });
    pts.push_back ({ 127, 127 });
    return pts;
}

Rectangle<float> VelocityCurveEditor::graphArea() const
{
    return getLocalBounds().reduced (14).withTrimmedTop (22).removeFromTop (300).toFloat().withSizeKeepingCentre (300.0f, 300.0f);
}

Point<float> VelocityCurveEditor::toScreen (Point p) const
{
    const auto g = graphArea();
    return { g.getX() + g.getWidth() * (float) p.in / 127.0f, g.getBottom() - g.getHeight() * (float) p.out / 127.0f };
}

SlotDef::VelocityPoint VelocityCurveEditor::fromScreen (juce::Point<float> s) const
{
    const auto g = graphArea();
    return { jlimit (0, 127, roundToInt ((s.x - g.getX()) / g.getWidth() * 127.0f)),
             jlimit (0, 127, roundToInt ((g.getBottom() - s.y) / g.getHeight() * 127.0f)) };
}

int VelocityCurveEditor::pointAt (juce::Point<float> s) const
{
    for (int i = 0; i < (int) points.size(); ++i)
        if (toScreen (points[(size_t) i]).getDistanceFrom (s) < 9.0f) return i;
    return -1;
}

void VelocityCurveEditor::paint (Graphics& g)
{
    g.fillAll (theme::bgPanel);
    const auto r = graphArea();
    g.setColour (theme::bgDark);
    g.fillRect (r);
    g.setColour (theme::border);
    for (int v : { 32, 64, 96 })
    {
        const auto a = toScreen ({ v, 0 }), b = toScreen ({ 0, v });
        g.drawVerticalLine (roundToInt (a.x), r.getY(), r.getBottom());
        g.drawHorizontalLine (roundToInt (b.y), r.getX(), r.getRight());
    }
    g.drawRect (r);
    g.setColour (theme::textDim.withAlpha (0.35f));
    g.drawLine ({ toScreen ({ 0, 0 }), toScreen ({ 127, 127 }) }, 1.0f);       // as played

    // The curve as heard: straight through the points, flat past the ends; or the bar's, smooth.
    Path p;
    const float curve = slot() != nullptr ? slot()->velocityCurve : 0.0f;
    const auto at = [&r] (float in, float out) { return juce::Point<float> (r.getX() + r.getWidth() * in / 127.0f, r.getBottom() - r.getHeight() * out / 127.0f); };
    if (points.empty())
        for (int i = 0; i <= 127; ++i)
        {
            const float x = (float) i / 127.0f;
            const auto s = at ((float) i, 127.0f * std::pow (x, std::pow (4.0f, -curve)));
            if (i == 0) p.startNewSubPath (s); else p.lineTo (s);
        }
    else
    {
        p.startNewSubPath (at (0.0f, (float) points.front().out));
        for (const auto& q : points) p.lineTo (at ((float) q.in, (float) q.out));
        p.lineTo (at (127.0f, (float) points.back().out));
    }
    g.setColour (theme::accent);
    if (points.empty())
    {
        Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        PathStrokeType (2.0f).createDashedStroke (dashed, p, dashes, 2);
        g.fillPath (dashed);
    }
    else
    {
        g.strokePath (p, PathStrokeType (2.0f));
        for (int i = 0; i < (int) points.size(); ++i)
        {
            const auto s = toScreen (points[(size_t) i]);
            g.setColour (i == dragging ? Colours::white : theme::accent);
            g.fillEllipse (s.x - 5.0f, s.y - 5.0f, 10.0f, 10.0f);
        }
    }

    g.setColour (theme::textDim);
    g.setFont (FontOptions (11.0f));
    const auto under = r.withTrimmedTop (r.getHeight() + 2).withHeight (14);
    g.drawText ("0", under, Justification::centredLeft);
    g.drawText (String::fromUTF8 ("played \xe2\x86\x92"), under, Justification::centred);
    g.drawText ("127", under, Justification::centredRight);
    g.drawText (String::fromUTF8 ("sent \xe2\x86\x91 127"), r.withY (r.getY() - 16.0f).withHeight (14), Justification::centredRight);
    if (graphArea().contains (hover))
    {
        // Where the pointer is: what that played velocity is sent as.
        const auto at = fromScreen (hover);
        const int in = jmax (1, at.in);
        const int out = points.empty() ? (curve == 0.0f ? in : Engine::curveVelocity (in, curve)) : SlotDef::velocityThrough (points, in);
        g.setColour (Colours::white);
        g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText ("played " + String (in) + String::fromUTF8 ("  \xe2\x86\x92  sent ") + String (out), r.reduced (6).removeFromTop (16), Justification::topLeft);
    }
}

void VelocityCurveEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    title.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    r.removeFromTop (300);
    r.removeFromTop (20);
    help.setBounds (r.removeFromTop (34));
    text.setBounds (r.removeFromTop (26));
    problem.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    auto row = r.removeFromTop (26);
    straight.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    row.removeFromLeft (6);
    useBar.setBounds (row);
    r.removeFromTop (10);
    done.setBounds (r.removeFromTop (26).removeFromRight (90));
}

void VelocityCurveEditor::mouseDown (const MouseEvent& e)
{
    if (! graphArea().expanded (6).contains (e.position)) return;
    if (points.empty())
    {
        // Drawing starts from what is heard now, with a point where the press was, to drag.
        auto pts = seedFromBar();
        const auto p = fromScreen (e.position);
        pts.erase (std::remove_if (pts.begin(), pts.end(), [&p] (const Point& q) { return std::abs (q.in - p.in) < 6; }), pts.end());
        if (p.in > 0 && p.in < 127) pts.push_back (p);
        std::sort (pts.begin(), pts.end(), [] (const Point& a, const Point& b) { return a.in < b.in; });
        if (pts.size() < 2) pts = { { 0, 0 }, { 127, 127 } };
        apply (pts);
    }
    dragging = pointAt (e.position);
    repaint();
}

void VelocityCurveEditor::mouseDrag (const MouseEvent& e)
{
    hover = e.position;
    if (dragging < 0 || dragging >= (int) points.size()) return;
    auto p = fromScreen (e.position);
    // Between its neighbours: a point cannot pass another.
    const int lo = dragging > 0 ? points[(size_t) dragging - 1].in + 1 : 0;
    const int hi = dragging + 1 < (int) points.size() ? points[(size_t) dragging + 1].in - 1 : 127;
    p.in = jlimit (lo, jmax (lo, hi), p.in);
    points[(size_t) dragging] = p;
    engine.setSlotVelocityPoints (input, program, slotIndex, points);     // heard while dragging
    text.setText (SlotDef::velocityPointsText (points), dontSendNotification);
    repaint();
}

void VelocityCurveEditor::mouseUp (const MouseEvent&)
{
    if (dragging >= 0) { dragging = -1; apply (points); }
}

void VelocityCurveEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (! graphArea().contains (e.position) || points.empty()) return;
    if (const int i = pointAt (e.position); i >= 0)
    {
        if (points.size() > 2) { auto pts = points; pts.erase (pts.begin() + i); apply (pts); }
        return;
    }
    auto p = fromScreen (e.position);
    for (const auto& q : points) if (q.in == p.in) return;
    auto pts = points;
    pts.push_back (p);
    std::sort (pts.begin(), pts.end(), [] (const Point& a, const Point& b) { return a.in < b.in; });
    apply (pts);
}

void VelocityCurveEditor::mouseMove (const MouseEvent& e) { hover = e.position; repaint(); }
void VelocityCurveEditor::mouseExit (const MouseEvent&)   { hover = { -1.0f, -1.0f }; repaint(); }
}
