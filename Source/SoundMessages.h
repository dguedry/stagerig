#pragma once

#include "Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace perf
{

/** A sound's actions (SoundMessage): the same kind of window as a song part's
    actions, with two lists -- as the sound is chosen, and as another sound takes
    over -- a Send button on each line to check the device answers, Edit... and
    + Add.... A line goes to one of the sound's own MIDI instruments, on its port
    and channel (and follows it), or to any other port on a channel of its own;
    a port the sound's instruments already play through is reached through the
    instrument. The instruments' own patches stay on the instruments (Patch
    recall...). `changed` is called after every edit so the window behind can
    refresh. */
void showSoundMessages (Engine&, int inputIndex, int program, std::function<void()> changed);

} // namespace perf
