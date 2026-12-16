#include "Loudness.h"
#include "SfzSynth.h"

using namespace juce;

namespace perf
{

float matchForInstrument (const File& instrument, float* lufs)
{
    if (lufs != nullptr) *lufs = Loudness::silent;
    constexpr double rate = 48000.0;
    constexpr int block = 512;
    String error;
    auto synth = SfzSynth::create (rate, block, instrument, error);
    if (synth == nullptr) return 0.0f;
    synth->waitForSamples();        // its samples are read as they are needed, not left out when the disk is late

    Loudness meter;
    meter.prepare (rate);
    AudioBuffer<float> buf (2, block);
    auto render = [&] (const MidiBuffer& midi, bool listen)
    {
        buf.clear();
        synth->renderAdding (midi, buf.getWritePointer (0), buf.getWritePointer (1), block);
        if (listen) meter.add (buf.getReadPointer (0), buf.getReadPointer (1), block);
    };
    double power = 0.0;
    float peak = -100.0f;
    int sounded = 0;
    auto play = [&] (int note)
    {
        meter.reset();
        MidiBuffer on, off, none;
        on.addEvent (MidiMessage::noteOn (1, note, (uint8) 90), 0);
        off.addEvent (MidiMessage::noteOff (1, note), 0);
        render (on, true);
        for (int i = 1; i < (int) (rate * 1.5) / block; ++i) render (none, true);
        render (off, false);
        synth->silence();
        for (int i = 0; i < 4; ++i) render (none, false);
        if (meter.loudest() < -60.0f) return;
        power += std::pow (10.0, (double) meter.loudest() / 10.0);
        peak = jmax (peak, meter.peakDb());
        ++sounded;
    };
    // From the middle out, and the ends last: a key below an instrument's notes may be a switch that changes how the rest play.
    for (int n = 60; n <= 84; n += 4) play (n);
    for (int n = 56; n >= 36; n -= 4) play (n);
    if (sounded == 0) for (int n = 37; n <= 83; n += 2) play (n);      // a few pads of percussion, between those
    if (sounded == 0) { for (int n = 85; n <= 108; ++n) play (n); for (int n = 35; n >= 12; --n) play (n); }
    if (sounded == 0) return 0.0f;
    const auto loud = (float) (10.0 * std::log10 (power / sounded));
    if (lufs != nullptr) *lufs = loud;
    return Loudness::matchDb (loud, Loudness::noteTarget, peak, -6.0f);
}

} // namespace perf
