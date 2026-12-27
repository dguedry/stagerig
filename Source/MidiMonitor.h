#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Engine.h"
#include "Theme.h"
#include "I18n.h"

namespace perf
{

/** What an input heard, in words: "Program change 5", "Controller 64 (Sustain) = 127". */
inline juce::String describeMidi (const juce::MidiMessage& m)
{
    using juce::String;
    if (m.isNoteOn())           return tr ("Note on {note} ({number})  velocity {velocity}", { { "note", juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 3) }, { "number", String (m.getNoteNumber()) }, { "velocity", String ((int) m.getVelocity()) } });
    if (m.isNoteOff())          return tr ("Note off {note} ({number})", { { "note", juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 3) }, { "number", String (m.getNoteNumber()) } });
    if (m.isProgramChange())    return tr ("Program change {n}", { { "n", String (m.getProgramChangeNumber()) } });
    if (m.isController())
    {
        const char* name = juce::MidiMessage::getControllerName (m.getControllerNumber());
        // The value before the name: a long name is what gets cut short in a narrow column, never the value.
        return tr ("Controller {n} = {value}", { { "n", String (m.getControllerNumber()) }, { "value", String (m.getControllerValue()) } }) + (name != nullptr && *name != 0 ? "   " + String (name) : String());
    }
    if (m.isPitchWheel())       return tr ("Pitch wheel {value}", { { "value", String (m.getPitchWheelValue() - 8192) } });
    if (m.isChannelPressure())  return tr ("Aftertouch {value}", { { "value", String (m.getChannelPressureValue()) } });
    if (m.isAftertouch())       return tr ("Key aftertouch {note} = {value}", { { "note", juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 3) }, { "value", String (m.getAfterTouchValue()) } });
    return juce::String::toHexString (m.getRawData(), m.getRawDataSize());
}

/** What became of it: moved to the keyboard's channel, taken, or why not. Empty when there is nothing to say. */
inline juce::String describeMidiOutcome (const Engine::MidiSeen& s)
{
    using juce::String;
    using What = Engine::MidiSeen::What;
    String t;
    if (s.movedToChannel > 0) t = tr ("moved to ch {n}", { { "n", String (s.movedToChannel) } });
    auto add = [&t] (const String& more) { t = t.isEmpty() ? more : t + "; " + more; };
    switch (s.what)
    {
        case What::accepted:             add (tr ("accepted")); break;
        case What::respondOff:           add (tr ("ignored: Respond to Program Change is off")); break;
        case What::wrongProgramChannel:  add (tr ("ignored: Arrive on wants ch {n}", { { "n", String (s.wants) } })); break;
        case What::otherChannel:         add (tr ("not this input's channel (ch {n})", { { "n", String (s.wants) } })); break;
        case What::plain:                break;
    }
    return t;
}

/** The MIDI monitor: every message the inputs hear, newest at the bottom, with
    the input, the device, the channel it came on and what became of it. For
    finding out what a pad, a pedal or a knob really sends. */
class MidiMonitorComponent : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit MidiMonitorComponent (Engine& e) : engine (e)
    {
        std::vector<Engine::MidiSeen> old;
        last = engine.readMidiSeen (old, 0);          // what was kept for an earlier window is not news
        engine.setMidiMonitor (true);
        startedMs = juce::Time::getMillisecondCounterHiRes();

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (20);
        list.setColour (juce::ListBox::backgroundColourId, theme::bgPanel);
        addAndMakeVisible (pauseBtn); addAndMakeVisible (clearBtn); addAndMakeVisible (hint);
        pauseBtn.setClickingTogglesState (true);
        pauseBtn.setTooltip (tr ("Stops the list moving so you can read it. Messages that come meanwhile are not shown."));
        pauseBtn.onClick = [this] { if (! pauseBtn.getToggleState()) { std::vector<Engine::MidiSeen> skip; last = engine.readMidiSeen (skip, last); } };
        clearBtn.onClick = [this] { rows.clear(); list.updateContent(); repaint(); };
        hint.setText (tr ("Shows what your inputs hear. A device that is on no input is not heard: add it to one first."),
                      juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setMinimumHorizontalScale (1.0f);
        startTimerHz (20);
    }

    ~MidiMonitorComponent() override { engine.setMidiMonitor (false); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto bottom = r.removeFromBottom (26);
        clearBtn.setBounds (bottom.removeFromRight (70));
        bottom.removeFromRight (6);
        pauseBtn.setBounds (bottom.removeFromRight (70));
        bottom.removeFromRight (8);
        hint.setBounds (bottom);
        r.removeFromBottom (6);
        header = r.removeFromTop (20);
        list.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bgPanel);
        g.setColour (theme::textDim);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        const auto c = columns (header.getWidth());
        const juce::String names[] = { tr ("TIME"), tr ("INPUT"), tr ("FROM"), tr ("CH"), tr ("MESSAGE"), tr ("WHAT BECAME OF IT") };
        for (int k = 0; k < 6; ++k) g.drawText (names[k], header.getX() + c[(size_t) k] + 6, header.getY(), c[(size_t) k + 1] - c[(size_t) k] - 8, header.getHeight(), juce::Justification::centredLeft, true);
        if (rows.empty())
        {
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (tr ("Nothing yet"), list.getBounds(), juce::Justification::centred, true);
        }
    }

private:
    struct Row { juce::String time, input, from, channel, message, outcome; bool ignored = false; };

    static std::array<int, 7> columns (int w)
    {
        const int rest = juce::jmax (200, w - 70 - 130 - 150 - 36);
        return { 0, 70, 200, 350, 386, 386 + rest * 52 / 100, w };
    }

    int getNumRows() override { return (int) rows.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto& r = rows[(size_t) row];
        g.fillAll (row % 2 ? theme::bgRow : theme::bgPanel);
        const auto c = columns (w);
        const juce::String* cells[] = { &r.time, &r.input, &r.from, &r.channel, &r.message, &r.outcome };
        g.setFont (juce::FontOptions (13.0f));
        for (int k = 0; k < 6; ++k)
        {
            g.setColour (k == 0 || k == 5 ? (k == 5 && r.ignored ? theme::amber : theme::textDim) : juce::Colours::white);
            g.drawText (*cells[k], c[(size_t) k] + 6, 0, c[(size_t) k + 1] - c[(size_t) k] - 8, h, juce::Justification::centredLeft, true);
        }
    }

    void timerCallback() override
    {
        if (pauseBtn.getToggleState()) return;
        std::vector<Engine::MidiSeen> fresh;
        last = engine.readMidiSeen (fresh, last);
        if (fresh.empty()) return;
        const auto& inputs = engine.getSetup().inputs;
        using What = Engine::MidiSeen::What;
        for (const auto& s : fresh)
        {
            Row r;
            r.time = juce::String (juce::jmax (0.0, s.timeMs - startedMs) / 1000.0, 2);
            const bool known = s.input >= 0 && s.input < (int) inputs.size();
            r.input = known ? inputs[(size_t) s.input].name : juce::String ("?");
            r.from = s.controller.isNotEmpty() ? s.controller
                   : known && inputs[(size_t) s.input].midiDeviceName.isNotEmpty() ? inputs[(size_t) s.input].midiDeviceName : tr ("the keyboard");
            r.channel = juce::String (s.message.getChannel());
            r.message = describeMidi (s.message);
            r.outcome = describeMidiOutcome (s);
            r.ignored = s.what == What::respondOff || s.what == What::wrongProgramChannel || s.what == What::otherChannel;
            rows.push_back (std::move (r));
        }
        if (rows.size() > 500) rows.erase (rows.begin(), rows.begin() + (std::ptrdiff_t) (rows.size() - 500));
        list.updateContent();
        list.repaint();
        list.scrollToEnsureRowIsOnscreen ((int) rows.size() - 1);
        repaint (header);
    }

    Engine& engine;
    juce::ListBox list;
    juce::TextButton pauseBtn { tr ("Pause") }, clearBtn { tr ("Clear") };
    juce::Label hint;
    juce::Rectangle<int> header;
    std::vector<Row> rows;
    juce::uint64 last = 0;
    double startedMs = 0.0;
};

} // namespace perf
