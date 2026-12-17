#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Library.h"
#include <functional>

namespace perf
{
class PluginHost;

/** The community library, as a window: browse the sounds other players
    shared, see what each needs and whether this computer has it, put one into
    the program you are on (or keep it in My sounds for later), install a
    missing free plugin, share a program of your own, report a sound.

    One window; show() opens it or brings it forward, for the program the
    player was on. Everything it does to the setup goes through the callbacks
    in Context, so it knows nothing of MainComponent. */
class LibraryWindow
{
public:
    struct Context
    {
        Library* library = nullptr;
        PluginHost* host = nullptr;
        juce::File settingsFolder;

        /** Opened for sets of effects (.stagerig-effects) rather than sounds: the same
            window lists those, programLabel names the chain they would go on,
            openIntoProgram adds a fetched set to it and writeProgramAsSound
            writes that chain as a set to share. */
        bool effects = false;
        /** Opened for songs (.stagerig-song): openIntoProgram asks who plays what and adds a fetched one to the setup,
            writeProgramAsSound writes the selected song as a file to share, and leaves in
            `error` what of it stays behind. */
        bool songs = false;
        /** Go straight to sharing what the window was opened for: sign-in first if
            there is none, then the share form. */
        bool shareNow = false;

        /** The program the library was opened for: Upper 003 "Stage Rhodes". */
        juce::String programLabel;
        bool programHasSomething = false;

        /** Puts a downloaded sound into that program (MainComponent::openSound). */
        /** Returns what went wrong, or nothing when it was put in. */
        std::function<juce::String (const juce::File& soundFile)> openIntoProgram;
        /** Writes that program as a sound file to share, into `file`; false and
            `error` if it could not (an empty program, say). */
        std::function<bool (const juce::File& file, juce::String& error)> writeProgramAsSound;
    };

    static void show (const Context&);
    static void close();
};

} // namespace perf
