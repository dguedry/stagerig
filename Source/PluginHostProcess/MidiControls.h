#pragma once

/*  Controls for a plugin that publishes none.

    setBfree, the tonewheel organ, has no parameters: its drawbars, percussion,
    vibrato and Leslie answer to MIDI controllers only, so there was nothing
    for a StageRig knob, a pedal, the Stage view or the tablet to take hold of.
    Here each of them is made a parameter like any other plugin's. Turning one
    sends setBfree its controller, with the next block; where each one stands
    is read out of the state the organ saves, which names them all, so a
    drawbar pulled in its own window or by a preset is known too.

    The controllers are setBfree's own defaults (src/midi.c, midiPrimeControllerMapping):
    channel 1 the upper manual and everything shared, 2 the lower, 3 the pedals. */

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace perf
{

struct MidiControl
{
    enum Kind { drawbar, toggle, knob, vibrato, leslie };
    const char* key;        // as setBfree's saved state names it, and the parameter's ID
    const char* name;
    int channel, cc;
    Kind kind;

    static const std::vector<MidiControl>& organ()
    {
        static const std::vector<MidiControl> list
        {
            { "upper.drawbar16",  "Upper drawbar 16'",     1, 70, drawbar }, { "upper.drawbar513", "Upper drawbar 5 1/3'", 1, 71, drawbar },
            { "upper.drawbar8",   "Upper drawbar 8'",      1, 72, drawbar }, { "upper.drawbar4",   "Upper drawbar 4'",     1, 73, drawbar },
            { "upper.drawbar223", "Upper drawbar 2 2/3'",  1, 74, drawbar }, { "upper.drawbar2",   "Upper drawbar 2'",     1, 75, drawbar },
            { "upper.drawbar135", "Upper drawbar 1 3/5'",  1, 76, drawbar }, { "upper.drawbar113", "Upper drawbar 1 1/3'", 1, 77, drawbar },
            { "upper.drawbar1",   "Upper drawbar 1'",      1, 78, drawbar },
            { "rotary.speed-preset", "Leslie speed",       1, 1,  leslie },
            { "percussion.enable",   "Percussion",         1, 80, toggle },  { "percussion.volume",   "Percussion soft",  1, 81, toggle },
            { "percussion.decay",    "Percussion fast",    1, 82, toggle },  { "percussion.harmonic", "Percussion 2nd harmonic", 1, 83, toggle },
            { "vibrato.knob",  "Vibrato and chorus",       1, 92, vibrato },
            { "vibrato.upper", "Vibrato on upper manual",  1, 31, toggle },  { "vibrato.lower", "Vibrato on lower manual", 1, 30, toggle },
            { "overdrive.enable",     "Overdrive",         1, 65, toggle },  { "overdrive.character",  "Overdrive character", 1, 93, knob },
            { "overdrive.inputgain",  "Overdrive input",   1, 21, knob },    { "overdrive.outputgain", "Overdrive output",    1, 22, knob },
            { "reverb.mix",  "Reverb",                     1, 91, knob },    { "swellpedal1", "Swell pedal",                  1, 7,  knob },
            { "lower.drawbar16",  "Lower drawbar 16'",     2, 70, drawbar }, { "lower.drawbar513", "Lower drawbar 5 1/3'", 2, 71, drawbar },
            { "lower.drawbar8",   "Lower drawbar 8'",      2, 72, drawbar }, { "lower.drawbar4",   "Lower drawbar 4'",     2, 73, drawbar },
            { "lower.drawbar223", "Lower drawbar 2 2/3'",  2, 74, drawbar }, { "lower.drawbar2",   "Lower drawbar 2'",     2, 75, drawbar },
            { "lower.drawbar135", "Lower drawbar 1 3/5'",  2, 76, drawbar }, { "lower.drawbar113", "Lower drawbar 1 1/3'", 2, 77, drawbar },
            { "lower.drawbar1",   "Lower drawbar 1'",      2, 78, drawbar },
            { "pedal.drawbar16",  "Pedal drawbar 16'",     3, 70, drawbar }, { "pedal.drawbar8",   "Pedal drawbar 8'",     3, 72, drawbar },
        };
        return list;
    }

    int steps() const { return kind == drawbar ? 9 : kind == toggle ? 2 : kind == vibrato ? 6 : kind == leslie ? 3 : 128; }

    /** The controller's value for a setting, 0..1: a drawbar's runs the other way, 0 being all the way out. */
    int toCc (float v) const
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        switch (kind)
        {
            case drawbar: return 127 - juce::roundToInt (v * 127.0f);
            case toggle:  return v >= 0.5f ? 127 : 0;
            case vibrato: return juce::roundToInt (v * 5.0f) * 23 + 11;      // it reads value / 23: the middle of each
            case leslie:  return juce::roundToInt (v * 2.0f) * 43 + 20;      // value / 43
            case knob:    break;
        }
        return juce::roundToInt (v * 127.0f);
    }

    float fromCc (int c) const
    {
        c = juce::jlimit (0, 127, c);
        switch (kind)
        {
            case drawbar: return (float) (127 - c) / 127.0f;
            case toggle:  return c >= 64 ? 1.0f : 0.0f;
            case vibrato: return (float) juce::jmin (5, c / 23) / 5.0f;
            case leslie:  return (float) juce::jmin (2, c / 43) / 2.0f;
            case knob:    break;
        }
        return (float) c / 127.0f;
    }

    /** The organ takes these two and never writes them down again: its state goes on
        saying what the last one loaded said, or nothing. So where they stand is
        StageRig's to know, and to write into what is saved (MidiControls::complete). */
    bool isUnsaid() const { return cc == 21 || cc == 22; }
    /** Where the organ starts with it, for those; the rest are read from it. */
    float atFirst() const { return cc == 21 ? 0.3567f : cc == 22 ? 0.07873f : 0.0f; }

    juce::String text (float v) const
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        static const char* const vibs[] = { "V1", "C1", "V2", "C2", "V3", "C3" };
        static const char* const speeds[] = { "Slow", "Stop", "Fast" };
        switch (kind)
        {
            case drawbar: return juce::String (juce::roundToInt (v * 8.0f));
            case toggle:  return v >= 0.5f ? "On" : "Off";
            case vibrato: return vibs[juce::roundToInt (v * 5.0f)];
            case leslie:  return speeds[juce::roundToInt (v * 2.0f)];
            case knob:    break;
        }
        return juce::String (juce::roundToInt (v * 100.0f)) + " %";
    }

    float valueForText (const juce::String& t) const
    {
        for (int i = 0; i < steps() && kind != knob; ++i)
            if (const float v = (float) i / (float) (steps() - 1); text (v).equalsIgnoreCase (t.trim())) return v;
        const double n = t.retainCharacters ("0123456789.-").getDoubleValue();
        return juce::jlimit (0.0f, 1.0f, (float) (kind == drawbar ? n / 8.0 : n / 100.0));
    }

    /** Where this control stands in the organ's saved state ("M upper.drawbar16=32"); -1 when it is not said. */
    int ccInState (const juce::String& state) const
    {
        const juce::String mark = "M " + juce::String (key) + "=";
        const int at = state.lastIndexOf (mark);
        if (at >= 0) return state.substring (at + mark.length(), at + mark.length() + 3).getIntValue();
        /* The Leslie is also set by a finer selector of nine: 4 is both slow, 0 both stopped, 8 both fast. */
        if (kind == leslie)
            if (const int sel = state.lastIndexOf ("M rotary.speed-select="); sel >= 0)
            {
                const int nth = state.substring (sel + 22, sel + 25).getIntValue() / 15;
                return nth >= 8 ? 106 : nth == 0 ? 63 : 20;
            }
        return -1;
    }
};

/** The parameter that stands for one of them. Set on any thread; sent by takeMidi() on the audio thread. */
class MidiControlParameter : public juce::AudioPluginInstance::HostedParameter
{
public:
    explicit MidiControlParameter (const MidiControl& c) : control (c), value (c.atFirst()) {}

    float getValue() const override                                     { return value.load (std::memory_order_relaxed); }
    void  setValue (float v) override                                   { known.store (true); value.store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed);
                                                                          turns.fetch_add (1); state.store (waiting, std::memory_order_release); }
    float getDefaultValue() const override                              { return control.atFirst(); }
    juce::String getName (int max) const override                       { return juce::String (control.name).substring (0, max); }
    juce::String getLabel() const override                              { return {}; }
    juce::String getText (float v, int) const override                  { return control.text (v); }
    float getValueForText (const juce::String& t) const override        { return control.valueForText (t); }
    int  getNumSteps() const override                                   { return control.steps(); }
    bool isDiscrete() const override                                    { return control.kind != MidiControl::knob; }
    bool isBoolean() const override                                     { return control.kind == MidiControl::toggle; }
    juce::String getParameterID() const override                        { return control.key; }

    /** Known to stand here (read from the organ, so not sent to it). False when it already did, or one is on its way. */
    bool learn (float v)
    {
        if (state.load (std::memory_order_acquire) != idle || control.toCc (v) == control.toCc (getValue())) return false;
        value.store (v, std::memory_order_relaxed);
        return true;
    }

    const MidiControl& control;
    std::atomic<bool> known { false };      // isUnsaid(): turned here, or said by the state that was loaded
    std::atomic<float> value;
    /* Turned and not yet sent, sent with the block being rendered, or taken in. */
    enum State { idle, waiting, sending };
    std::atomic<int> state { idle };
    /** Every turn of any of them: a state asked for before one and read after it is out of date. */
    static inline std::atomic<int> turns { 0 };
};

/** All of a plugin's, when it is one of those; empty for every other plugin. */
class MidiControls
{
public:
    void addTo (juce::AudioPluginInstance& plugin)
    {
        params.clear();
        const auto d = plugin.getPluginDescription();
        if (d.pluginFormatName != "LV2" || d.fileOrIdentifier != "http://gareus.org/oss/lv2/b_synth" || ! plugin.getParameters().isEmpty()) return;
        for (const auto& c : MidiControl::organ())
        {
            auto p = std::make_unique<MidiControlParameter> (c);
            params.push_back (p.get());
            plugin.addHostedParameter (std::move (p));
        }
    }

    bool isEmpty() const { return params.empty(); }
    /** Audio thread: what was turned since the last block; taken() once that block is rendered. */
    void takeMidi (juce::MidiBuffer& midi)
    {
        for (auto* p : params)
            if (p->state.load (std::memory_order_acquire) == MidiControlParameter::waiting)
            {
                p->state.store (MidiControlParameter::sending, std::memory_order_release);   // before the value is read: turned again now, it is sent again
                midi.addEvent (juce::MidiMessage::controllerEvent (p->control.channel, p->control.cc, p->control.toCc (p->getValue())), 0);
            }
    }
    void taken()
    {
        for (auto* p : params) { int was = MidiControlParameter::sending; p->state.compare_exchange_strong (was, MidiControlParameter::idle); }
    }

    /** Where the organ says everything stands; returns the ones that had moved.
        `turnsThen`: MidiControlParameter::turns from before the state was asked for. */
    std::vector<MidiControlParameter*> readState (const void* data, size_t size, int turnsThen, bool loaded = false)
    {
        std::vector<MidiControlParameter*> moved;
        if (params.empty() || data == nullptr || turnsThen != MidiControlParameter::turns.load()) return moved;
        const auto text = juce::String::fromUTF8 (static_cast<const char*> (data), (int) size);
        for (auto* p : params)
        {
            if (p->control.isUnsaid() && ! loaded) continue;       // what it says of these is what it was given, not where they are
            const int cc = p->control.ccInState (text);
            if (cc < 0) continue;
            if (loaded) p->known.store (true);
            if (p->learn (p->control.fromCc (cc))) moved.push_back (p);
        }
        return moved;
    }

    /** The organ's state, with what it leaves out of it put in (MidiControl::isUnsaid). */
    void complete (juce::MemoryBlock& state) const
    {
        bool any = false;
        for (auto* p : params) any = any || (p->control.isUnsaid() && p->known.load());
        if (! any || state.isEmpty()) return;
        auto text = juce::String::fromUTF8 (static_cast<const char*> (state.getData()), (int) state.getSize());
        for (auto* p : params)
        {
            if (! p->control.isUnsaid() || ! p->known.load()) continue;
            const juce::String mark = "M " + juce::String (p->control.key) + "=";
            const juce::String value (p->control.toCc (p->getValue()));
            if (const int at = text.lastIndexOf (mark); at >= 0)
            {
                int end = at + mark.length();
                while (juce::CharacterFunctions::isDigit (text[end])) ++end;
                text = text.substring (0, at) + mark + value + text.substring (end);
                continue;
            }
            // Before a line it always writes, ended as that one is: a real line end, or one written as \n
            const int before = text.indexOf ("M reverb.mix=");
            if (before < 0) continue;
            int end = before + 13;
            while (juce::CharacterFunctions::isDigit (text[end])) ++end;
            text = text.substring (0, before) + mark + value + (text[end] == '\\' ? "\\n" : "\n") + text.substring (before);
        }
        state.replaceAll (text.toRawUTF8(), text.getNumBytesAsUTF8());
    }

private:
    std::vector<MidiControlParameter*> params;       // the plugin's, which owns them
};

} // namespace perf
