#pragma once

#include "Engine.h"
#include <functional>

namespace perf
{

/** The song's scenes, in a window of their own: verse, chorus, solo, each
    with what every keyboard plays in that part of the song. For a song with
    a backing track these are the track's sections, timed by the track, and
    the window says so and lists them the same way.

    `changed` is called after anything here changes the song. */
void showScenesDialog (Engine&, int songIndex, std::function<void()> changed);

} // namespace perf
