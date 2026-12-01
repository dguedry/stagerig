#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

namespace perf::SystemVolume
{

/** The computer's own volume for the output StageRig plays into: PipeWire's
    (or PulseAudio's) volume for that device, read and set through pactl. It
    is applied after StageRig's levels, to everything on that device. */
struct Sink
{
    juce::String name, description;
    int percent = -1;           // as the desktop's volume slider shows it
    double db = 0.0;            // what that does to the sound: 100% is 0 dB
};

inline juce::String pactl (const juce::StringArray& args)
{
    juce::ChildProcess p;
    juce::StringArray cmd { "pactl" };
    cmd.addArray (args);
    if (! p.start (cmd)) return {};
    auto out = p.readAllProcessOutput();
    return p.waitForProcessToFinish (3000) && p.getExitCode() == 0 ? out : juce::String();
}

inline std::vector<Sink> sinks()
{
    std::vector<Sink> out;
    const auto parsed = juce::JSON::parse (pactl ({ "-f", "json", "list", "sinks" }));
    if (auto* arr = parsed.getArray())
        for (const auto& s : *arr)
        {
            Sink k;
            k.name = s["name"].toString();
            k.description = s["description"].toString();
            if (auto* chans = s["volume"].getDynamicObject())
                for (const auto& ch : chans->getProperties())
                {
                    k.percent = ch.value["value_percent"].toString().upToFirstOccurrenceOf ("%", false, false).getIntValue();
                    const auto db = ch.value["db"].toString().upToFirstOccurrenceOf ("dB", false, false).trim();
                    // "-inf" at 0%; otherwise PipeWire's cubic curve, should pactl not say
                    k.db = db.containsIgnoreCase ("inf") ? -100.0
                         : db.isNotEmpty() ? db.getDoubleValue()
                         : k.percent > 0 ? 60.0 * std::log10 (k.percent / 100.0) : -100.0;
                    break;
                }
            out.push_back (k);
        }
    return out;
}

/** The device StageRig plays into, or a Sink with no name when it has no such
    volume (ALSA straight to a card, a JACK server of its own). Through JACK on
    PipeWire the output's name is the device's description; through ALSA's
    PipeWire device it is the desktop's default output. */
inline Sink forDevice (juce::AudioDeviceManager& dm)
{
    const auto type = dm.getCurrentAudioDeviceType();
    const auto out = dm.getAudioDeviceSetup().outputDeviceName;
    juce::String wantName, wantDesc;
    if (type == "JACK") wantDesc = out;
    else if (type == "ALSA" && out.contains ("PipeWire")) wantName = pactl ({ "get-default-sink" }).trim();
    else return {};
    if (wantDesc.isEmpty() && wantName.isEmpty()) return {};
    for (const auto& s : sinks())
        if ((wantDesc.isNotEmpty() && s.description == wantDesc) || (wantName.isNotEmpty() && s.name == wantName))
            return s;
    return {};
}

inline bool setPercent (const juce::String& sinkName, int percent)
{
    juce::ChildProcess p;
    return p.start (juce::StringArray { "pactl", "set-sink-volume", sinkName, juce::String (percent) + "%" })
        && p.waitForProcessToFinish (3000) && p.getExitCode() == 0;
}

} // namespace perf::SystemVolume
