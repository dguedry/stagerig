#pragma once

namespace perf
{

class MainComponent;

/** Options, as a window of tabs rather than one long menu: Sounds and
    plugins (getting sounds -- the free packs, Windows plugins, sample
    libraries -- first, since that is what a new player needs), Keyboards,
    Audio and sync, The show, and StageRig itself. Each row is a button or a
    tick with a line saying what it does; doing it is MainComponent::runOption.
    One window: Options again brings it forward. */
void showOptionsWindow (MainComponent&);

} // namespace perf
