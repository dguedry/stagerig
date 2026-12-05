#pragma once

#include <juce_core/juce_core.h>

namespace perf
{

/** A reverb or delay on a send must give its effect alone: the sound itself
    already reaches the output, so whatever of it the plugin passes on is the
    sound a second time, only louder. Plugins start with that dry part on
    ("Dry Level" 80 %, "Mix" 30 %), so one put on a send is set all wet. What
    to do with a parameter is told by its name, the only thing every plugin
    format gives. */
enum class WetMove { leave, toZero, toFull };

inline WetMove wetMoveFor (const juce::String& parameterName)
{
    juce::StringArray words;
    words.addTokens (parameterName.toLowerCase().replaceCharacters ("/-_:()[]", "        "), " ", "");
    words.removeEmptyStrings();
    const bool dry = words.contains ("dry"), wet = words.contains ("wet");

    // "Dry/Wet", "Dry Wet Mix", "Mix": one knob from the sound to the effect.
    if (dry && wet) return WetMove::toFull;
    if (words.size() == 1 && words[0] == "mix") return WetMove::toFull;

    // "Dry", "Dry Level", "Dry Amount": how much of the sound passes. Nothing
    // more particular ("Dry Low Cut", "Dry Pan") is touched.
    if (dry)
    {
        static const juce::StringArray plain { "dry", "level", "amount", "gain", "volume", "mix", "signal", "out", "output", "db" };
        for (auto& w : words) if (! plain.contains (w)) return WetMove::leave;
        return WetMove::toZero;
    }
    return WetMove::leave;
}

/** "Wet", "Wet Level", "Wet Amount": how loud the effect itself is. */
inline bool isWetLevel (const juce::String& parameterName)
{
    juce::StringArray words;
    words.addTokens (parameterName.toLowerCase().replaceCharacters ("/-_:()[]", "        "), " ", "");
    words.removeEmptyStrings();
    if (! words.contains ("wet") || words.contains ("dry")) return false;
    static const juce::StringArray plain { "wet", "level", "amount", "gain", "volume", "mix", "signal", "out", "output", "db" };
    for (auto& w : words) if (! plain.contains (w)) return false;
    return true;
}

} // namespace perf
