#pragma once

#include "Surfaces.h"

namespace perf
{

/** A control in words: "Expression pedal (CC 11)", "Key C2", "Launchkey pad 40"; the player's own name for it first. */
juce::String controlText (const Engine&, int input, Engine::ControlJob::By, int number, const juce::String& button = {});

/** The one Learn, whatever is taught: opens a window that waits for a knob,
    slider, pedal or button (a key too, for a part of a song), says what was
    moved and what that already does, and asks how far it should reach where
    there is a choice. Nothing changes until OK.

    `job` says what is taught (Engine::ControlJob: its kind, whose it is, and
    a..d; `what` is its name). The control it has now is looked up. A mapping
    with a place (c) of -1 is made from `fresh` when a control is chosen.
    `done` hears what was changed, in words; nothing when it was cancelled. */
void showLearn (Engine&, Engine::ControlJob job, std::function<void (const juce::String&)> done, MappingDef fresh = {});

/** The hub whose keyboards' own knobs and buttons the window hears; null: none. An open Learn window
    closes with it: called with null before the hub goes. */
void setLearnHub (SurfaceHub*);

/** Every control that was taught anything, what it does and where, each with
    Change... and Forget (the Controls panel's Learned tab). */
juce::Component* createLearnedList (Engine&, std::function<void (const juce::String&)> changed);

} // namespace perf
