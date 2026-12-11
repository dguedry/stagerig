#pragma once

#include "Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace perf
{

/** The MIDI a sound sends as it is chosen and as it is left (SoundMessage): a
    window with the two lists, a Send button on each line to check the device
    answers, Edit... and + Add.... A line goes to one of the sound's own MIDI
    devices, on its port and channel (its bank and program are that device's
    patch recall), or to any other port on a channel of its own. `changed` is
    called after every edit so the window behind can refresh. */
void showSoundMessages (Engine&, int inputIndex, int program, std::function<void()> changed);

} // namespace perf
