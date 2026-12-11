#pragma once

#include "Model.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace perf
{

/** Where a MIDI action can go: a sound's own instrument (its channel fixed, > 0)
    or a port, on a channel asked for (channel 0). */
struct MidiTarget
{
    juce::String name;
    int fixedChannel = 0;
};

struct MidiEditorOptions
{
    juce::String title;
    std::vector<MidiTarget> targets;
    int target = 0;                 // the one picked when it opens
    SoundMessage start;             // what the boxes start with (type, channel, numbers)
    bool editing = false;           // OK rather than Add
    bool banks = true;              // a program change can carry a bank
    /** The line saying what goes out, for target and message. */
    std::function<juce::String (int, const SoundMessage&)> describe;
    /** Send now: sends it, to check the device answers. */
    std::function<void (int, const SoundMessage&)> tryIt;
    /** Add / OK. */
    std::function<void (int, const SoundMessage&)> done;
};

/** One MIDI action, added or changed -- the same editor for a sound's actions and a
    song part's: Send to, What to send, and only the boxes that kind needs, with a
    line saying exactly what will go out and Send now to try it. */
void showMidiMessageEditor (MidiEditorOptions);

} // namespace perf
