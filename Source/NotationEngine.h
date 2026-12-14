#pragma once

#include <string>
#include <vector>

namespace perf
{

/**
    The one doorway to Verovio, the library that draws MusicXML as pages of
    notation. Plain strings in and out: Verovio's headers stay inside
    NotationEngine.cpp, which is built with the library and not with the rest
    of StageRig (see CMakeLists.txt for why).
*/
struct NotationPages
{
    std::vector<std::string> svg;   ///< one drawing per page, in order
    std::string error;              ///< why there are none
};

/** Draws a MusicXML file (.musicxml, .xml, or compressed .mxl).

    `toMajorTonic` is the major key the page should be written in ("D", "Bb",
    "F#"), or empty to leave the music where it is. Verovio reads the key the
    file is in from its first key signature, as a major key, and moves notes,
    key signatures and chord symbols together.

    `fontFolder` is Verovio's data folder. Blocks, for a second or so on a long
    score; call it off the message thread. Safe from several threads. */
NotationPages drawMusicXml (const std::string& file, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent = 100);

/** The same from MusicXML already read, as text: one part taken out of a score (Notation.cpp does that). */
NotationPages drawMusicXmlText (const std::string& xml, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent = 100);

} // namespace perf
