#include "VelocityCurveEditor.h"
#include "Theme.h"

namespace perf
{
using namespace juce;

VelocityCurveEditor::VelocityCurveEditor (Engine& e, int inputIndex, int prog, int s, std::function<void()> onChanged)
    : engine (e), input (inputIndex), program (prog), slotIndex (s), changed (std::move (onChanged))
{
    title.setText (tr ("VELOCITY CURVE"), dontSendNotification);
    title.setFont (FontOptions (12.0f, Font::bold));
    title.setColour (Label::textColourId, theme::textDim);
    help.setFont (FontOptions (12.5f));
    help.setColour (Label::textColourId, theme::textDim);
    help.setJustificationType (Justification::topLeft);
    problem.setFont (FontOptions (12.5f));
    text.setFont (FontOptions (14.0f));
    text.setTextToShowWhenEmpty (tr ("Type played,sent pairs, e.g. 0,0; 60,60; 100,85; 127,100"), theme::textDim);
    text.onReturnKey = [this] { fromText(); };
    text.onFocusLost = [this] { fromText(); };
    text.onTextChange = [this] { showProblem ({}); };
    done.setTooltip (tr ("Close this box. Every change is already in use; save the setup as usual to keep it"));
    done.onClick = [this]
    {
        if (! fromText()) return;              // typed points with a problem: say so, stay open
        if (auto* box = findParentComponentOfClass<CallOutBox>()) box->dismiss();
    };
    straight.setTooltip (tr ("Two points, 0,0 and 127,127: every velocity as played, to draw from"));
    straight.onClick = [this] { apply ({ { 0, 0 }, { 127, 127 } }); };
    useBar.setTooltip (tr ("Take the drawn points away: only the instrument's curve bar shapes the velocity again"));
    useBar.onClick = [this] { apply ({}); };
    for (auto* c : std::initializer_list<Component*> { &title, &help, &problem, &text, &straight, &useBar, &done })
        addAndMakeVisible (c);
    showProblem ({});
    load();
    setSize (360, 506 + helpRoom() - 34);
}

/** The help's lines: other languages take one more than English does. */
int VelocityCurveEditor::helpRoom() { return i18n::current() == "en" ? 34 : 50; }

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
    help.setText (points.empty() ? tr ("No drawn curve: the line is the curve bar's bend. Press on the graph and drag to draw your own, or type points below.")
                  : barBend() != 0.0f ? tr ("Drag a point; double-click to add one or take one away. The dashed line is yours; the curve bar bends it into the solid one.")
                                      : tr ("Drag a point; double-click to add one or take one away. The curve bar on the row bends it further, softer or harder."),
                  dontSendNotification);
    useBar.setEnabled (! points.empty());
    repaint();
}

float VelocityCurveEditor::barBend() const
{
    return slot() != nullptr ? slot()->velocityCurve : 0.0f;
}

float VelocityCurveEditor::sentFor (float played) const
{
    // What reaches the synth: the drawn points (or as played), then the bar's bend.
    // (Unrounded, for a smooth line; the engine's whole numbers follow it within one.)
    float v = played;
    if (! points.empty())
    {
        if (played <= (float) points.front().in)      v = (float) points.front().out;
        else if (played >= (float) points.back().in)  v = (float) points.back().out;
        else
            for (size_t i = 1; i < points.size(); ++i)
                if (played <= (float) points[i].in)
                {
                    const auto& a = points[i - 1]; const auto& b = points[i];
                    v = (float) a.out + (float) (b.out - a.out) * (played - (float) a.in) / (float) (b.in - a.in);
                    break;
                }
    }
    if (const float curve = barBend(); curve != 0.0f)
        v = 127.0f * std::pow (jlimit (0.0f, 1.0f, v / 127.0f), std::pow (4.0f, -jlimit (-1.0f, 1.0f, curve)));
    return v;
}

void VelocityCurveEditor::apply (std::vector<Point> pts)
{
    // A first drawing takes in the bar's bend (it starts from it, or the typed
    // points say exactly what is sent): the bar goes back to the middle, from where
    // it bends the drawing.
    if (points.empty() && ! pts.empty() && barBend() != 0.0f)
        engine.setSlotVelocityCurve (input, program, slotIndex, 0.0f);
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
    problem.setText (why.isEmpty() ? tr ("Typed: played,sent pairs, e.g. 0,0; 60,60; 100,85; 127,100") : why, dontSendNotification);
}

std::vector<SlotDef::VelocityPoint> VelocityCurveEditor::seedFromBar() const
{
    const float curve = barBend();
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

    // What is sent, solid: the drawn points (straight between them, flat past the
    // ends) bent by the curve bar. With a bend, the points' own line is dashed.
    const float curve = barBend();
    const auto at = [&r] (float in, float out) { return juce::Point<float> (r.getX() + r.getWidth() * in / 127.0f, r.getBottom() - r.getHeight() * out / 127.0f); };
    Path sent;
    if (curve == 0.0f && ! points.empty())
    {
        sent.startNewSubPath (at (0.0f, (float) points.front().out));
        for (const auto& q : points) sent.lineTo (at ((float) q.in, (float) q.out));
        sent.lineTo (at (127.0f, (float) points.back().out));
    }
    else
        for (int i = 0; i <= 254; ++i)
        {
            const float in = (float) i / 2.0f;
            const auto s = at (in, sentFor (in));
            if (i == 0) sent.startNewSubPath (s); else sent.lineTo (s);
        }
    if (! points.empty() && curve != 0.0f)
    {
        Path drawn, dashed;
        drawn.startNewSubPath (at (0.0f, (float) points.front().out));
        for (const auto& q : points) drawn.lineTo (at ((float) q.in, (float) q.out));
        drawn.lineTo (at (127.0f, (float) points.back().out));
        const float dashes[] = { 5.0f, 4.0f };
        PathStrokeType (1.5f).createDashedStroke (dashed, drawn, dashes, 2);
        g.setColour (theme::accent.withAlpha (0.55f));
        g.fillPath (dashed);
    }
    g.setColour (theme::accent);
    g.strokePath (sent, PathStrokeType (2.0f));
    for (int i = 0; i < (int) points.size(); ++i)
    {
        const auto s = toScreen (points[(size_t) i]);
        g.setColour (i == dragging ? Colours::white : theme::accent);
        g.fillEllipse (s.x - 5.0f, s.y - 5.0f, 10.0f, 10.0f);
    }

    g.setColour (theme::textDim);
    g.setFont (FontOptions (11.0f));
    const auto under = r.withTrimmedTop (r.getHeight() + 2).withHeight (14);
    g.drawText ("0", under, Justification::centredLeft);
    g.drawText (tr ("played") + String::fromUTF8 (" \xe2\x86\x92"), under, Justification::centred);
    g.drawText ("127", under, Justification::centredRight);
    g.drawText (tr ("sent") + String::fromUTF8 (" \xe2\x86\x91 127"), r.withY (r.getY() - 16.0f).withHeight (14), Justification::centredRight);
    if (graphArea().contains (hover))
    {
        // Where the pointer is: what that played velocity is sent as.
        const auto at = fromScreen (hover);
        const int in = jmax (1, at.in);
        const int out = points.empty() ? (curve == 0.0f ? in : Engine::curveVelocity (in, curve))
                                       : (curve == 0.0f ? SlotDef::velocityThrough (points, in) : Engine::curveVelocity (SlotDef::velocityThrough (points, in), curve));
        g.setColour (Colours::white);
        g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText (tr ("played") + " " + String (in) + String::fromUTF8 ("  \xe2\x86\x92  ") + tr ("sent") + " " + String (out), r.reduced (6).removeFromTop (16), Justification::topLeft);
    }
}

void VelocityCurveEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    title.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    r.removeFromTop (300);
    r.removeFromTop (20);
    help.setBounds (r.removeFromTop (helpRoom()));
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
