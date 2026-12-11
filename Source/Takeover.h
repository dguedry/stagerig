#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>

namespace perf
{
/** What a knob that reports where it is (0..127, not endless) does when the
    value it turns is somewhere else -- after a change of sound, page or
    part, or a move from the tablet. Saved as these numbers. */
enum class TakeoverMode { pickup = 0, scale = 1, jump = 2 };

inline TakeoverMode takeoverModeOf (int n)   { return n == 1 ? TakeoverMode::scale : n == 2 ? TakeoverMode::jump : TakeoverMode::pickup; }

/** One knob's hold on one value. Positions and values are 0..1 in the knob's
    own terms (for a mapping with a range, where in that range the value is).

    Pickup: nothing is sent until the knob reaches the value or passes it;
    from then on the knob is the value. Scale: the knob works at once and
    the gap closes as it turns, so knob and value meet at the end of its
    travel. Jump: the value goes wherever the knob is, as it always did.

    A value moved by something else while the knob holds it lets go: the
    knob waits again. Only once the knob has been still a moment, so the
    value catching up with the knob's own last moves never counts. */
struct Takeover
{
    float prev = -1.0f;            // where the knob was, -1 for not known yet
    float sent = -1.0f;            // what it last set the value to
    std::uint32_t sentAt = 0;      // when, in ms
    bool caught = false;

    void reset() { prev = sent = -1.0f; sentAt = 0; caught = false; }

    /** The knob is waiting for the value: moved, and not caught yet. */
    bool waiting() const { return ! caught && prev >= 0.0f; }

    /** The knob is at `knob`; the value it turns is at `now`. Returns what to
        set the value to, or -1 to leave it. `tolerance`: how near counts as
        there (a stepped value's half step). `ms`: the time now. */
    float move (float knob, float now, float tolerance, TakeoverMode mode, std::uint32_t ms)
    {
        knob = std::clamp (knob, 0.0f, 1.0f);
        now = std::clamp (now, 0.0f, 1.0f);
        float out = -1.0f;
        if (mode == TakeoverMode::jump)
        {
            caught = true;
            out = knob;
        }
        else
        {
            if (caught && sent >= 0.0f && ms - sentAt > 1000 && std::abs (now - sent) > tolerance)
                caught = false;                         // moved by something else since: wait again
            // What the knob sent a moment ago is the value, whether or not it has arrived yet.
            if (sent >= 0.0f && ms - sentAt <= 1000) now = sent;
            if (! caught && (std::abs (knob - now) <= tolerance || (prev >= 0.0f && (prev - now) * (knob - now) <= 0.0f)))
                caught = true;                          // there, or just passed it
            if (caught)
                out = knob;
            else if (mode == TakeoverMode::scale && prev >= 0.0f && knob != prev)
            {
                // The rest of the knob's travel that way covers the rest of the value's.
                const float d = knob - prev;
                if (d > 0.0f) out = prev < 1.0f ? now + d * (1.0f - now) / (1.0f - prev) : now;
                else          out = prev > 0.0f ? now + d * now / prev : now;
                out = std::clamp (out, 0.0f, 1.0f);
                if (std::abs (out - knob) <= tolerance) { caught = true; out = knob; }
            }
        }
        prev = knob;
        if (out >= 0.0f) { sent = out; sentAt = ms; }
        return out;
    }
};

/** How near a knob must come to a value to take it: one and a half of a
    knob's 128 steps, or half a step of a value that has steps. */
inline float takeoverTolerance (int numSteps)
{
    const float knob = 1.5f / 127.0f;
    return numSteps > 1 && numSteps < 128 ? std::max (knob, 0.5f / (float) (numSteps - 1)) : knob;
}
}
