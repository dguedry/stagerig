#include "NotationEngine.h"

#include "toolkit.h"
#include "vrv.h"

#include <mutex>

namespace perf
{

static NotationPages draw (const std::string& source, bool isFile, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent);

NotationPages drawMusicXml (const std::string& file, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent)   { return draw (file, true, toMajorTonic, fontFolder, scalePercent); }
NotationPages drawMusicXmlText (const std::string& xml, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent) { return draw (xml, false, toMajorTonic, fontFolder, scalePercent); }

static NotationPages draw (const std::string& source, bool isFile, const std::string& toMajorTonic, const std::string& fontFolder, int scalePercent)
{
    // One at a time: Verovio keeps its log in one buffer for the whole program.
    static std::mutex oneAtATime;
    const std::lock_guard<std::mutex> lock (oneAtATime);

    NotationPages out;

    try
    {
        vrv::EnableLogToBuffer (true);          // not onto the terminal
        vrv::EnableLog (vrv::LOG_ERROR);

        vrv::Toolkit kit (false);
        if (! kit.SetResourcePath (fontFolder))
        {
            out.error = "The notation fonts were not found in " + fontFolder;
            return out;
        }

        /* A page the size of a printed sheet (210 mm by 297 mm), so a line holds what a line of print holds
           and a page what a page does; a player who wants the notes larger makes the page larger (the - and +
           on the tablet's chart page and in the chart window). No "engraved by" line at the foot; and a view
           box, so the browser fits the page to the screen. A change to any of this needs notationLook
           (Notation.cpp) moved on, or pages already drawn stay as they were. */
        /* A full score is drawn smaller, as a printed one is: the same notes on a sheet that much larger, which
           the screen then shows at its own width. */
        const int sc = scalePercent < 30 || scalePercent > 100 ? 100 : scalePercent;
        const auto mm = [sc] (int tenths) { return std::to_string (tenths * 100 / sc); };
        std::string options = "{\"footer\":\"none\",\"svgViewBox\":true,\"pageWidth\":" + mm (2100) + ",\"pageHeight\":" + mm (2970)
                            + ",\"pageMarginTop\":" + mm (80) + ",\"pageMarginBottom\":" + mm (80) + ",\"pageMarginLeft\":" + mm (80) + ",\"pageMarginRight\":" + mm (80);
        if (! toMajorTonic.empty())
            options += ",\"transpose\":\"" + toMajorTonic + "\"";
        options += "}";

        if (! kit.SetOptions (options))
        {
            out.error = "The notation settings were refused: " + kit.GetLog();
            return out;
        }

        if (! (isFile ? kit.LoadFile (source) : kit.LoadData (source)))
        {
            out.error = kit.GetLog();
            if (out.error.empty())
                out.error = "The file could not be read as MusicXML";
            return out;
        }

        const int pages = kit.GetPageCount();
        for (int p = 1; p <= pages; ++p)
        {
            auto svg = kit.RenderToSVG (p, true);
            if (svg.empty())
            {
                out.svg.clear();
                out.error = "Page " + std::to_string (p) + " could not be drawn";
                return out;
            }
            out.svg.push_back (std::move (svg));
        }

        if (out.svg.empty())
            out.error = "The file has no music in it";
    }
    catch (const std::exception& e)
    {
        out.svg.clear();
        out.error = e.what();
    }
    catch (...)
    {
        out.svg.clear();
        out.error = "The file could not be drawn";
    }

    return out;
}

} // namespace perf
