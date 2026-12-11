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
    called after every edit so the window behind can refresh. Opened from an
    instrument's Device... menu, `slot` and `effect` name that device, and a new
    line starts on it.

    A port one of the sound's own instruments plays through is not offered as a
    port of its own: for that device the line goes to the instrument, which has
    its channel and follows it. */
void showSoundMessages (Engine&, int inputIndex, int program, std::function<void()> changed, int slot = -1, int effect = -1);

} // namespace perf
