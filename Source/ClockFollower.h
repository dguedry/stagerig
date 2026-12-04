#pragma once

#include <array>
#include <cmath>

namespace perf
{

/** The tempo of an incoming MIDI clock: 24 ticks a beat, timed as they arrive.
    A tick's own timing is rough -- USB delivers them a millisecond early or
    late -- so the tempo is read off a long run of them (up to four beats),
    which is steady enough that a synced delay does not warble. A real change
    of tempo is noticed within a few ticks and the old run is dropped, so the
    rig follows a new tempo in half a beat and not four. A pause of half a
    second is a clock that stopped: the next tick starts again from nothing. */
class ClockFollower
{
public:
    void reset() { count = 0; }

    /** A tick at `seconds`. Returns the tempo the run now gives, or 0 while it is too short to say. */
    double tick (double seconds)
    {
        if (count > 0 && (seconds - times[(size_t) count - 1] > 0.5 || seconds < times[(size_t) count - 1])) count = 0;
        if (count == maxTicks) { for (int i = 1; i < maxTicks; ++i) times[(size_t) i - 1] = times[(size_t) i]; --count; }
        times[(size_t) count++] = seconds;

        // The last six ticks against the whole run: well apart is a new tempo, and only they are kept.
        if (count >= 13)
        {
            const double recent = (times[(size_t) count - 1] - times[(size_t) count - 7]) / 6.0;
            const double whole  = (times[(size_t) count - 1] - times[0]) / (double) (count - 1);
            if (whole > 0.0 && std::abs (recent / whole - 1.0) > 0.08)
            {
                for (int i = 0; i < 7; ++i) times[(size_t) i] = times[(size_t) (count - 7 + i)];
                count = 7;
            }
        }
        if (count < minTicks) return 0.0;
        const double interval = (times[(size_t) count - 1] - times[0]) / (double) (count - 1);
        return interval > 0.0 ? 60.0 / (24.0 * interval) : 0.0;
    }

    static constexpr int minTicks = 13;      // half a beat
    static constexpr int maxTicks = 97;      // four beats

private:
    std::array<double, maxTicks> times {};
    int count = 0;
};

} // namespace perf
