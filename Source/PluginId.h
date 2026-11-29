#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace perf
{

/** What identifies a plugin wherever it is installed, whatever its file is
    called, on Windows or Linux alike: "vst3:<class id hash>" (JUCE's uniqueId,
    from the VST3 class id), "clap:<id>", "lv2:<uri>"; empty for a sampled
    instrument and for formats without one. A sound and a library entry carry
    it, and SoundFiles::findPlugin matches on it before anything by name. */
juce::String stablePluginId (const juce::PluginDescription&);

/** Puts a stable id back into a description that has only a name, format and
    maker (a library entry), so a match on it can be made. */
void applyStablePluginId (juce::PluginDescription&, const juce::String& stableId);

} // namespace perf
