#include "NotationEngine.h"

#include "toolkit.h"
#include "vrv.h"

#include <mutex>

namespace perf
{

static NotationPages draw (const std::string& source, bool isFile, const std::string& toMajorTonic, const std::string& fontFolder);

NotationPages drawMusicXml (const std::string& file, const std::string& toMajorTonic, const std::string& fontFolder)       { return draw (file, true, toMajorTonic, fontFolder); }
NotationPages drawMusicXmlText (const std::string& xml, const std::string& toMajorTonic, const std::string& fontFolder)    { return draw (xml, false, toMajorTonic, fontFolder); }

static NotationPages draw (const std::string& source, bool isFile, const std::string& toMajorTonic, const std::string& fontFolder)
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

        /* A page the shape of paper but a little under two thirds its size
           (130 mm by 184 mm, where a printed sheet is 210 by 297), so that on
           a tablet -- about that wide, and further from the eye than a book --
           the notes come out as large as print or larger. No "engraved by"
           line at the foot; and a view box, so the browser fits the page to
           the screen. A change to any of this needs notationLook
           (Notation.cpp) moved on, or pages already drawn stay as they were. */
        std::string options = "{\"footer\":\"none\",\"svgViewBox\":true,\"pageWidth\":1300,\"pageHeight\":1840,"
                              "\"pageMarginTop\":50,\"pageMarginBottom\":50,\"pageMarginLeft\":50,\"pageMarginRight\":50";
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
