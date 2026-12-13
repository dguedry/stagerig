#include "Notation.h"
#include "Charts.h"
#include "NotationEngine.h"

#include <juce_events/juce_events.h>

#include <map>
#include <set>

using namespace juce;

namespace perf
{

namespace
{
    /* What is known about one chart in one key, so that asking every second
       (the tablets do) costs a look at the file's date and nothing more. */
    struct Known
    {
        String stamp;           // the chart file these pages were drawn from
        Array<File> pages;
        String error;
    };

    CriticalSection& lock()                     { static CriticalSection l; return l; }
    std::map<String, Known>& known()            { static std::map<String, Known> m; return m; }
    std::set<String>& inWork()                  { static std::set<String> s; return s; }

    // "D" -> "D", "F#" -> "Fs", none -> "written": the start of the page files' names.
    String variantFor (const String& key)       { return key.isEmpty() ? String ("written") : key.replace ("#", "s").retainCharacters ("ABCDEFGbs"); }

    String idFor (const File& chart, const String& key)   { return chart.getFullPathName() + "|" + variantFor (key); }

    /* Moved on whenever pages come out looking different (the settings in NotationEngine.cpp,
       a newer Verovio), so those drawn before are drawn again. */
    const int notationLook = 1;

    // Date and size: a file edited or swapped for another draws again.
    String stampFor (const File& chart)
    {
        return "look " + String (notationLook) + " " + String (chart.getLastModificationTime().toMilliseconds()) + " " + String (chart.getSize());
    }

    File stampFile (const File& chart, const String& key) { return chartPagesFolder (chart).getChildFile (variantFor (key) + ".stamp"); }

    Array<File> pagesOnDisk (const File& chart, const String& key)
    {
        Array<File> pages;
        chartPagesFolder (chart).findChildFiles (pages, File::findFiles, false, variantFor (key) + "-*.svg");
        pages.sort();
        return pages;
    }

    /* The stamp file's first line is the chart's stamp; a second line, when
       there is one, is why drawing failed. */
    Known readFromDisk (const File& chart, const String& key)
    {
        Known k;
        const auto lines = StringArray::fromLines (stampFile (chart, key).loadFileAsString());
        if (lines.size() == 0 || lines[0] != stampFor (chart)) return k;      // not drawn, or drawn from an older file
        k.stamp = lines[0];
        if (lines.size() > 1 && lines[1].isNotEmpty()) k.error = lines[1];
        else                                           k.pages = pagesOnDisk (chart, key);
        return k;
    }

    Known find (const File& chart, const String& key)
    {
        const auto id = idFor (chart, key);
        const auto stamp = stampFor (chart);
        {
            const ScopedLock sl (lock());
            if (auto it = known().find (id); it != known().end() && it->second.stamp == stamp) return it->second;
        }
        auto k = readFromDisk (chart, key);
        if (k.stamp.isNotEmpty())
        {
            const ScopedLock sl (lock());
            known()[id] = k;
        }
        return k;
    }
}

String notationKeyFor (int root, bool minor)
{
    if (root < 0) return {};
    static const char* const majors[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return majors[((root + (minor ? 3 : 0)) % 12 + 12) % 12];
}

File notationFontFolder()
{
    const auto exe = File::getSpecialLocation (File::currentExecutableFile);
    Array<File> candidates;
    candidates.add (exe.getParentDirectory().getParentDirectory().getChildFile ("share/stagerig/notation"));    // bin/../share
    candidates.add (File ("/usr/share/stagerig/notation"));
    candidates.add (File ("/usr/local/share/stagerig/notation"));
   #ifdef STAGERIG_NOTATION_DATA
    candidates.add (File (STAGERIG_NOTATION_DATA));     // run from the build folder
   #endif
    for (const auto& c : candidates)
        if (c.getChildFile ("Leipzig.xml").existsAsFile()) return c;
    return {};
}

Array<File> notationPages (const File& chart, const String& key)    { return find (chart, key).pages; }
String notationError (const File& chart, const String& key)         { return find (chart, key).error; }

bool makeNotationPages (const File& chart, const String& key, String& error)
{
    const auto stamp = stampFor (chart);
    const auto fonts = notationFontFolder();

    NotationPages drawn;
    if (! chart.existsAsFile())     drawn.error = "The file is gone";
    else if (fonts == File())       drawn.error = "The notation fonts are not installed";
    else                            drawn = drawMusicXml (chart.getFullPathName().toStdString(), key.toStdString(), fonts.getFullPathName().toStdString());

    Known k;
    k.stamp = stamp;
    k.error = String (CharPointer_UTF8 (drawn.error.c_str())).replaceCharacters ("\r\n", "  ").trim();

    const auto folder = chartPagesFolder (chart);
    folder.createDirectory();
    for (const auto& old : pagesOnDisk (chart, key)) old.deleteFile();

    if (k.error.isEmpty())
    {
        int n = 0;
        for (const auto& svg : drawn.svg)
        {
            const auto page = folder.getChildFile (variantFor (key) + "-" + String (++n).paddedLeft ('0', 3) + ".svg");
            if (! page.replaceWithData (svg.data(), svg.size())) { k.error = "Could not write " + page.getFullPathName(); break; }
            k.pages.add (page);
        }
        if (k.error.isNotEmpty())
        {
            for (const auto& p : k.pages) p.deleteFile();
            k.pages.clear();
        }
    }

    // Written last: pages without a stamp are drawn again, never shown half-made.
    stampFile (chart, key).replaceWithText (k.stamp + "\n" + k.error + "\n");

    {
        const ScopedLock sl (lock());
        known()[idFor (chart, key)] = k;
    }
    error = k.error;
    return error.isEmpty();
}

void makeNotationPagesAsync (const File& chart, const String& key, std::function<void()> whenDone)
{
    if (const auto k = find (chart, key); k.stamp.isNotEmpty()) return;      // drawn, or failed, from the file as it is now

    const auto id = idFor (chart, key);
    {
        const ScopedLock sl (lock());
        if (! inWork().insert (id).second) return;
    }

    Thread::launch ([chart, key, id, whenDone = std::move (whenDone)]
    {
        String error;
        if (! makeNotationPages (chart, key, error))
            Logger::writeToLog ("Chart: " + chart.getFileName() + ": " + error);
        {
            const ScopedLock sl (lock());
            inWork().erase (id);
        }
        if (whenDone) MessageManager::callAsync (whenDone);
    });
}

} // namespace perf
