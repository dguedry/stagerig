#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace perf
{

/** The window that offers StageRig Sounds: the sample packs and the free
    plugins, a checkbox each with its size and whether it is installed, up to
    date or out of date, and Download, which runs the release's install.sh
    for this user and shows what it says. Opened on the first start when
    nothing is installed (with Not now and Don't ask again), and from
    Options ▸ Download sounds and plugins... any time after.

    `status` is told the outcome, on the message thread. */
void showSoundsDownload (juce::PropertiesFile& settings, bool firstTime, std::function<void (const juce::String&)> status);

} // namespace perf
