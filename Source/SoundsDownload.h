#pragma once

#include "SoundsPacks.h"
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

    A download carries on when the window is closed: `status` then hears how
    far it is, and the window opened again shows it, with Stop. It runs at the
    lowest priority, so someone playing meanwhile is not disturbed.

    `status` is told the outcome, on the message thread. */
void showSoundsDownload (juce::PropertiesFile& settings, bool firstTime, std::function<void (const juce::String&)> status,
                         std::function<void (bool installed)> finished = {});

/** The same window for what the release has new (SoundsPacks::whatsNew): those
    packs ticked and the rest not, packs this StageRig does not know listed too. */
void showSoundsNews (juce::PropertiesFile& settings, const std::vector<SoundsPacks::Pack>& news, std::function<void (const juce::String&)> status);

/** Stops a download still running: the app is closing. The next one carries on from there. */
void stopSoundsDownload();

} // namespace perf
