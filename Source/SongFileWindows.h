#pragma once

#include "SongFiles.h"
#include <functional>

namespace perf
{

/** The two dialogs of a song file: what is said of a song as it is written to
    one, and which of your keyboards plays what as one is opened. */
struct SongFileWindows
{
    /** Asks what to say of the song, then where to put the file. `startIn` is the folder the chooser opens on. */
    static void share (Engine&, int songIndex, const juce::File& settingsFolder, const juce::File& startIn,
                       std::function<void (const juce::File& written)> done);

    /** Reads the file and asks where its parts go; `added` gets the song's index once it is in the setup. */
    static void open (Engine&, const juce::File& songFile, const juce::File& settingsFolder, std::function<void (int songIndex)> added);

    /** The content of open()'s dialog, for a test to look at. */
    static std::unique_ptr<juce::Component> openContent (Engine&, const SongFiles::Song&, const juce::StringArray& left,
                                                         const juce::StringArray& standIns, std::function<void (int songIndex)> added);
};

} // namespace perf
