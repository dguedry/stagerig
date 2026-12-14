#pragma once

#include <string>

namespace perf
{

/**
    Runs alphaTab on a Guitar Pro file, inside StageRig.

    alphaTab is JavaScript. Rather than hand the file to a browser, StageRig
    runs alphaTab in QuickJS, a small JavaScript engine compiled in
    (external/quickjs): no browser, nothing installed, and the tab comes back
    as pieces of SVG that are laid out in pages like any other written chart
    (Notation.cpp).

    Nothing of JUCE in here, and nothing of QuickJS in the header: only
    TabEngine.cpp sees the engine.

    @param before   Resources/tab/driver.js up to its "alphaTab goes here" line
    @param library  alphaTab.min.js
    @param after    the rest of driver.js, which defines stagerigTab
    @param file     the Guitar Pro file's bytes
    @param options  JSON for stagerigTab: the keys and the width
    @param error    why there is no answer, when the result is empty
    @returns        stagerigTab's JSON: every part as pieces of SVG

    One at a time (a lock inside); a file that never ends is stopped after
    half a minute, and one that asks for too much memory is refused.
*/
std::string runTabScript (const std::string& before, const std::string& library, const std::string& after,
                          const std::string& file, const std::string& options, std::string& error);

} // namespace perf
