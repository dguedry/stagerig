#include "Notation.h"
#include "I18n.h"
#include "Charts.h"
#include "NotationEngine.h"
#include "TabEngine.h"
#include "TabPages.h"
#include "BinaryData.h"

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
        StringArray parts;      // a tab's parts, by name; its pages are named for the part they belong to
    };

    CriticalSection& lock()                     { static CriticalSection l; return l; }
    std::map<String, Known>& known()            { static std::map<String, Known> m; return m; }
    std::set<String>& inWork()                  { static std::set<String> s; return s; }

    // "D" -> "D", "F#" -> "Fs", none -> "written": the start of the page files' names.
    String variantFor (const String& key)       { return key.isEmpty() ? String ("written") : key.replace ("#", "s").retainCharacters ("ABCDEFGbs"); }

    /* A tab is drawn for a key and for the key it is said to be written in: "Bb~9", "written~f" (what the file says). */
    String tabVariantFor (const String& key, TabHow how)
    {
        return variantFor (key) + "~" + (how.writtenIn < 0 ? String ("f") : String (jlimit (0, 11, how.writtenIn))) + (how.moveFrets ? "m" : "");      // "Bb~9m": its frets moved
    }

    String idFor (const File& chart, const String& variant)   { return chart.getFullPathName() + "|" + variant; }

    /* Moved on whenever pages come out looking different (the settings in NotationEngine.cpp,
       a newer Verovio), so those drawn before are drawn again. */
    const int notationLook = 2;
    const int tabLook = 1;          // the same for tabs: TabPages.cpp, driver.js, a newer alphaTab

    // Date and size: a file edited or swapped for another draws again.
    String stampFor (const File& chart)
    {
        return "look " + String (chartKindFor (chart) == "guitarpro" ? tabLook : notationLook) + " " + String (chart.getLastModificationTime().toMilliseconds()) + " " + String (chart.getSize());
    }

    File stampFile (const File& chart, const String& variant) { return chartPagesFolder (chart).getChildFile (variant + ".stamp"); }
    File partsFile (const File& chart, const String& variant) { return chartPagesFolder (chart).getChildFile (variant + ".parts"); }

    Array<File> pagesOnDisk (const File& chart, const String& variant)
    {
        Array<File> pages;
        chartPagesFolder (chart).findChildFiles (pages, File::findFiles, false, variant + "-*.svg");
        pages.sort();
        return pages;
    }

    /* The stamp file's first line is the chart's stamp; a second line, when
       there is one, is why drawing failed. */
    Known readFromDisk (const File& chart, const String& variant)
    {
        Known k;
        const auto lines = StringArray::fromLines (stampFile (chart, variant).loadFileAsString());
        if (lines.size() == 0 || lines[0] != stampFor (chart)) return k;      // not drawn, or drawn from an older file
        k.stamp = lines[0];
        if (lines.size() > 1 && lines[1].isNotEmpty()) k.error = lines[1];
        else                                           k.pages = pagesOnDisk (chart, variant);
        if (const auto parts = partsFile (chart, variant); parts.existsAsFile())
        {
            k.parts = StringArray::fromLines (parts.loadFileAsString());
            k.parts.removeEmptyStrings();
        }
        return k;
    }

    Known find (const File& chart, const String& variant)
    {
        const auto id = idFor (chart, variant);
        const auto stamp = stampFor (chart);
        {
            const ScopedLock sl (lock());
            if (auto it = known().find (id); it != known().end() && it->second.stamp == stamp) return it->second;
        }
        auto k = readFromDisk (chart, variant);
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

namespace
{
    /* A score's own part alone is drawn for the key and the part: "D~p03"; the whole score is "D", as it always was. */
    String scoreVariantFor (const String& key, int part)
    {
        return variantFor (key) + (part < 0 ? String() : "~p" + String (part + 1).paddedLeft ('0', 2));
    }

    /* What a MusicXML file says of its parts: the names, and how far each instrument sounds from what is written. */
    struct ScoreParts
    {
        String stamp;
        StringArray ids, names;
        Array<int> chromatic;           // semitones from written to sounding: -2 for a trumpet in B flat
        Array<bool> unpitched;          // drums: a line for each drum, and nothing to move to another key
    };

    /* The MusicXML inside the file: itself, or for a compressed .mxl the score its container names. */
    String scoreText (const File& chart)
    {
        if (! chart.hasFileExtension ("mxl")) return chart.loadFileAsString();
        ZipFile zip (chart);
        String rootName;
        if (const auto* e = zip.getEntry ("META-INF/container.xml"))
            if (std::unique_ptr<InputStream> in (zip.createStreamForEntry (*e)); in != nullptr)
                if (const auto box = parseXML (in->readEntireStreamAsString()))
                    if (const auto* files = box->getChildByName ("rootfiles"))
                        if (const auto* f = files->getChildByName ("rootfile")) rootName = f->getStringAttribute ("full-path");
        int index = rootName.isNotEmpty() ? zip.getIndexOfFileName (rootName) : -1;
        for (int i = 0; index < 0 && i < zip.getNumEntries(); ++i)
        {
            const auto name = zip.getEntry (i)->filename;
            if (! name.startsWithIgnoreCase ("META-INF") && (name.endsWithIgnoreCase (".xml") || name.endsWithIgnoreCase (".musicxml"))) index = i;
        }
        if (index < 0) return {};
        std::unique_ptr<InputStream> in (zip.createStreamForEntry (index));
        return in != nullptr ? in->readEntireStreamAsString() : String();
    }

    ScoreParts readScoreParts (const File& chart)
    {
        ScoreParts sp;
        sp.stamp = stampFor (chart);
        const auto text = scoreText (chart);
        if (text.length() > 64 * 1024 * 1024) return sp;
        const auto root = parseXML (text);
        if (root == nullptr || ! root->hasTagName ("score-partwise")) return sp;       // a timewise score is drawn whole
        if (const auto* list = root->getChildByName ("part-list"))
            for (const auto* p : list->getChildWithTagNameIterator ("score-part"))
            {
                auto name = p->getChildElementAllSubText ("part-name", {}).replaceCharacters ("\r\n\t", "   ").trim();
                if (name.isEmpty()) name = p->getChildElementAllSubText ("part-abbreviation", {}).trim();
                if (name.isEmpty() || name == "MusicXML Part") name = "Part " + String (sp.ids.size() + 1);
                sp.ids.add (p->getStringAttribute ("id"));
                sp.names.add (name.substring (0, 60));
                sp.chromatic.add (0);
                sp.unpitched.add (false);
            }
        for (const auto* part : root->getChildWithTagNameIterator ("part"))
        {
            const int at = sp.ids.indexOf (part->getStringAttribute ("id"));
            if (at < 0) continue;
            // Where the instrument sounds is said with the first bar's clef and key
            if (const auto* bar = part->getChildByName ("measure"))
                for (const auto* attrs : bar->getChildWithTagNameIterator ("attributes"))
                {
                    if (const auto* clef = attrs->getChildByName ("clef"); clef != nullptr && clef->getChildElementAllSubText ("sign", {}).trim() == "percussion")
                        sp.unpitched.set (at, true);
                    if (const auto* tr = attrs->getChildByName ("transpose"))
                    {
                        sp.chromatic.set (at, tr->getChildElementAllSubText ("chromatic", "0").getIntValue());
                        break;
                    }
                }
        }
        return sp;
    }

    ScoreParts scoreParts (const File& chart)
    {
        static std::map<String, ScoreParts> all;
        const auto stamp = stampFor (chart);
        {
            const ScopedLock sl (lock());
            if (auto it = all.find (chart.getFullPathName()); it != all.end() && it->second.stamp == stamp) return it->second;
        }
        auto sp = readScoreParts (chart);
        const ScopedLock sl (lock());
        all[chart.getFullPathName()] = sp;
        return sp;
    }

    /* The key a part is written in for the song to sound in `key`: a trumpet in B flat sounds a tone under what it
       reads, so for a song in C its page is in D. */
    String writtenKeyFor (const String& key, int chromatic)
    {
        static const char* const majors[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        for (int i = 0; i < 12; ++i)
            if (key == majors[i]) return majors[(((i - chromatic) % 12) + 12) % 12];
        return key;
    }

    /* The score with its drum staves' key signatures set so that they come out with none. Moving the score to
       another key moves every staff's signature by the same step, and a drum staff, which has none, would be
       given one (three flats under the drums, going from A to C): so it starts the opposite step away. */
    String withDrumKeysFor (const File& chart, const ScoreParts& sp, const String& toKey)
    {
        static const char* const majors[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        static const int sharps[] = { 0, -5, 2, -3, 4, -1, -6, 1, -4, 3, -2, 5 };
        int to = 99;
        for (int i = 0; i < 12; ++i) if (toKey == majors[i]) to = sharps[i];
        auto root = parseXML (scoreText (chart));
        if (root == nullptr || to == 99) return {};

        // The step is reckoned from the first key signature in the file
        int from = 0;
        if (const auto* first = root->getChildByName ("part"))
            if (const auto* bar = first->getChildByName ("measure"))
                for (const auto* attrs : bar->getChildWithTagNameIterator ("attributes"))
                    if (const auto* key = attrs->getChildByName ("key")) { from = key->getChildElementAllSubText ("fifths", "0").getIntValue(); break; }
        int start = from - to;
        while (start > 6)  start -= 12;
        while (start < -6) start += 12;

        for (auto* part : root->getChildWithTagNameIterator ("part"))
        {
            const int at = sp.ids.indexOf (part->getStringAttribute ("id"));
            if (at < 0 || ! sp.unpitched[at]) continue;
            bool said = false;
            for (auto* bar : part->getChildWithTagNameIterator ("measure"))
                for (auto* attrs : bar->getChildWithTagNameIterator ("attributes"))
                {
                    while (auto* key = attrs->getChildByName ("key")) attrs->removeChildElement (key, true);
                    if (said) continue;
                    said = true;
                    auto* key = new XmlElement ("key");
                    key->createNewChildElement ("fifths")->addTextElement (String (start));
                    int where = 0;                              // a key comes after the divisions and before the time
                    if (attrs->getChildByName ("divisions") != nullptr)
                    {
                        int n = 0;
                        for (auto* e = attrs->getFirstChildElement(); e != nullptr; e = e->getNextElement(), ++n)
                            if (e->hasTagName ("divisions")) where = n + 1;
                    }
                    attrs->insertChildElement (key, where);
                }
        }
        return root->toString (XmlElement::TextFormat().singleLine());
    }

    /* The score with one part left in it. */
    String onePartOf (const File& chart, const String& id)
    {
        auto root = parseXML (scoreText (chart));
        if (root == nullptr) return {};
        if (auto* list = root->getChildByName ("part-list"))
            for (auto* e = list->getFirstChildElement(); e != nullptr;)
            {
                auto* next = e->getNextElement();
                if (e->hasTagName ("part-group") || (e->hasTagName ("score-part") && e->getStringAttribute ("id") != id)) list->removeChildElement (e, true);
                else if (e->hasTagName ("score-part"))
                {
                    /* Alone on the page, the instrument is named once, at the first line: the short name a
                       score repeats down its margin tells a player nothing and takes room from the music. */
                    for (const char* tag : { "part-abbreviation", "part-abbreviation-display" })
                        while (auto* shortName = e->getChildByName (tag)) e->removeChildElement (shortName, true);
                }
                e = next;
            }
        for (auto* e = root->getFirstChildElement(); e != nullptr;)
        {
            auto* next = e->getNextElement();
            if (e->hasTagName ("part") && e->getStringAttribute ("id") != id) root->removeChildElement (e, true);
            e = next;
        }
        return root->toString (XmlElement::TextFormat().singleLine());
    }
}

namespace
{
    /* Why a chart was not drawn is kept beside it, and logged, in English; it is put in the player's language as
       it is read, so it follows the language chosen. What a library says of a file stays as it says it. */
    String shownError (const String& why)
    {
        static const auto known = trNames ("The file is gone", "The notation fonts are not installed", "The score has no such part",
                                           "The file could not be read as MusicXML", "The tab has no parts", "The file has no music in it",
                                           "The file could not be drawn", "The tab could not be read", "The script engine could not start",
                                           "The tab took too long to draw", "The tab came back empty");
        if (known.contains (why)) return tr (why);
        const auto rest = [&why] (const char* start) { return why.fromFirstOccurrenceOf (start, false, false); };
        if (why.startsWith ("Could not write "))                       return tr ("Could not write {file}", { { "file", rest ("Could not write ") } });
        if (why.startsWith ("The notation fonts were not found in "))  return tr ("The notation fonts were not found in {folder}", { { "folder", rest ("not found in ") } });
        if (why.startsWith ("The notation settings were refused: "))   return tr ("The notation settings were refused: {why}", { { "why", rest ("were refused: ") } });
        if (why.startsWith ("Page ") && why.endsWith (" could not be drawn"))
            return tr ("Page {n} could not be drawn", { { "n", rest ("Page ").upToFirstOccurrenceOf (" ", false, false) } });
        return why;
    }

    /* A part the file does not name is "Part 3", kept so with the pages, and shown in the player's language. */
    StringArray shownParts (StringArray names)
    {
        for (auto& n : names)
            if (const auto number = n.fromFirstOccurrenceOf ("Part ", false, false);
                n.startsWith ("Part ") && number.isNotEmpty() && number.containsOnly ("0123456789"))
                n = tr ("Part") + " " + number;
        return names;
    }
}

StringArray notationParts (const File& chart)
{
    const auto sp = scoreParts (chart);
    return sp.names.size() > 1 ? shownParts (sp.names) : StringArray();
}

Array<File> notationPages (const File& chart, const String& key, int part)    { return find (chart, scoreVariantFor (key, part)).pages; }
String notationError (const File& chart, const String& key, int part)         { return shownError (find (chart, scoreVariantFor (key, part)).error); }

namespace
{
    /* What a drawing came to: pages of SVG, each named for where it belongs, or why there are none. */
    struct Drawn
    {
        struct Page { String name; String svg; };       // name: "001", or "p02-001" for a tab's second part
        std::vector<Page> pages;
        StringArray parts;
        String error;
    };

    /* Puts a drawing beside the chart in place of the one before it, and remembers it. */
    bool keep (const File& chart, const String& variant, const String& stamp, Drawn drawn, String& error)
    {
        Known k;
        k.stamp = stamp;
        k.error = drawn.error.replaceCharacters ("\r\n", "  ").trim();
        k.parts = drawn.parts;

        const auto folder = chartPagesFolder (chart);
        folder.createDirectory();
        for (const auto& old : pagesOnDisk (chart, variant)) old.deleteFile();
        partsFile (chart, variant).deleteFile();

        if (k.error.isEmpty())
        {
            for (const auto& p : drawn.pages)
            {
                const auto page = folder.getChildFile (variant + "-" + p.name + ".svg");
                if (! page.replaceWithText (p.svg, false, false, "\n")) { k.error = "Could not write " + page.getFullPathName(); break; }
                k.pages.add (page);
            }
            if (k.error.isEmpty() && ! k.parts.isEmpty())
                partsFile (chart, variant).replaceWithText (k.parts.joinIntoString ("\n") + "\n", false, false, "\n");
            if (k.error.isNotEmpty())
            {
                for (const auto& p : k.pages) p.deleteFile();
                k.pages.clear();
            }
            k.pages.sort();
        }

        // Written last: pages without a stamp are drawn again, never shown half-made.
        stampFile (chart, variant).replaceWithText (k.stamp + "\n" + k.error + "\n");

        {
            const ScopedLock sl (lock());
            known()[idFor (chart, variant)] = k;
        }
        error = k.error;
        return error.isEmpty();
    }

    /* Draws on another thread, unless the pages are there, being drawn, or this file has already failed. */
    void makeAsync (const File& chart, const String& variant, std::function<bool (String&)> make, std::function<void()> whenDone)
    {
        if (const auto k = find (chart, variant); k.stamp.isNotEmpty()) return;      // drawn, or failed, from the file as it is now

        const auto id = idFor (chart, variant);
        {
            const ScopedLock sl (lock());
            if (! inWork().insert (id).second) return;
        }

        Thread::launch ([chart, id, make = std::move (make), whenDone = std::move (whenDone)]
        {
            String error;
            if (! make (error))
                Logger::writeToLog ("Chart: " + chart.getFileName() + ": " + error);
            {
                const ScopedLock sl (lock());
                inWork().erase (id);
            }
            if (whenDone) MessageManager::callAsync (whenDone);
        });
    }
}

bool makeNotationPages (const File& chart, const String& key, String& error, int part)
{
    const auto stamp = stampFor (chart);
    const auto fonts = notationFontFolder();

    NotationPages made;
    if (! chart.existsAsFile())     made.error = "The file is gone";
    else if (fonts == File())       made.error = "The notation fonts are not installed";
    else
    {
        /* The key is moved from the first key signature on the page. When the instrument that signature belongs
           to sounds elsewhere than it reads, the key asked for is the one it reads in. */
        const auto sp = scoreParts (chart);
        const auto fontPath = fonts.getFullPathName().toStdString();
        if (part < 0)
        {
            /* A score of many instruments is drawn with smaller staves, as a printed full score is: a line holds
               more bars and a page more of the band. */
            const auto toKey = writtenKeyFor (key, sp.chromatic.isEmpty() ? 0 : sp.chromatic[0]).toStdString();
            const int size = sp.ids.size() >= 9 ? 55 : sp.ids.size() >= 5 ? 70 : 100;
            String noDrumKeys;
            if (! toKey.empty() && sp.unpitched.contains (true)) noDrumKeys = withDrumKeysFor (chart, sp, String (toKey));
            made = noDrumKeys.isNotEmpty() ? drawMusicXmlText (noDrumKeys.toStdString(), toKey, fontPath, size)
                                           : drawMusicXml (chart.getFullPathName().toStdString(), toKey, fontPath, size);
        }
        else if (part >= sp.ids.size())
            made.error = "The score has no such part";
        else if (const auto one = onePartOf (chart, sp.ids[part]); one.isEmpty())
            made.error = "The file could not be read as MusicXML";
        else
            made = drawMusicXmlText (one.toStdString(), sp.unpitched[part] ? std::string() : writtenKeyFor (key, sp.chromatic[part]).toStdString(), fontPath);
    }

    Drawn drawn;
    drawn.error = String (CharPointer_UTF8 (made.error.c_str()));
    int n = 0;
    for (const auto& svg : made.svg)
        drawn.pages.push_back ({ String (++n).paddedLeft ('0', 3), String (CharPointer_UTF8 (svg.c_str())) });
    return keep (chart, scoreVariantFor (key, part), stamp, std::move (drawn), error);
}

void makeNotationPagesAsync (const File& chart, const String& key, std::function<void()> whenDone, int part)
{
    makeAsync (chart, scoreVariantFor (key, part), [chart, key, part] (String& error) { return makeNotationPages (chart, key, error, part); }, std::move (whenDone));
}

//==============================================================================
StringArray tabParts (const File& chart, const String& key, TabHow how)      { return shownParts (find (chart, tabVariantFor (key, how)).parts); }
String tabError (const File& chart, const String& key, TabHow how)           { return shownError (find (chart, tabVariantFor (key, how)).error); }

Array<File> tabPages (const File& chart, const String& key, TabHow how, int part)
{
    Array<File> pages;
    const auto mark = "-p" + String (part + 1).paddedLeft ('0', 2) + "-";
    for (const auto& f : find (chart, tabVariantFor (key, how)).pages)
        if (f.getFileName().contains (mark)) pages.add (f);
    return pages;
}

bool makeTabPages (const File& chart, const String& key, TabHow how, String& error)
{
    const auto stamp = stampFor (chart);
    Drawn drawn;

    MemoryBlock bytes;
    if (! chart.loadFileAsData (bytes) || bytes.isEmpty())
        drawn.error = "The file is gone";
    else
    {
        /* driver.js is in two halves, around alphaTab: what alphaTab needs of a browser, then what StageRig asks of alphaTab. */
        const String driver (CharPointer_UTF8 (BinaryData::driver_js), (size_t) BinaryData::driver_jsSize);
        const String cut ("/* ---- alphaTab goes here ---- */");
        static const char* const majors[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        int to = -1;
        for (int i = 0; i < 12; ++i) if (key == majors[i]) to = i;

        DynamicObject::Ptr o (new DynamicObject());
        o->setProperty ("to", to);
        o->setProperty ("from", jlimit (-1, 11, how.writtenIn));
        o->setProperty ("frets", how.moveFrets);
        o->setProperty ("flats", to == 5 || to == 10 || to == 3 || to == 8 || to == 1 || to == 6);
        o->setProperty ("width", tabPageWidth);
        o->setProperty ("scale", 1.0);

        std::string why;
        const auto answer = runTabScript (driver.upToFirstOccurrenceOf (cut, false, false).toStdString(),
                                          std::string (BinaryData::alphaTab_min_js, (size_t) BinaryData::alphaTab_min_jsSize),
                                          driver.fromFirstOccurrenceOf (cut, false, false).toStdString(),
                                          std::string (static_cast<const char*> (bytes.getData()), bytes.getSize()),
                                          JSON::toString (var (o.get()), true).toStdString(), why);
        const auto tab = JSON::parse (String (CharPointer_UTF8 (answer.c_str())));
        const auto* parts = tab["parts"].getArray();
        if (! why.empty())                              drawn.error = String (CharPointer_UTF8 (why.c_str()));
        else if (parts == nullptr || parts->isEmpty())  drawn.error = "The tab has no parts";
        else
        {
            for (int p = 0; p < parts->size(); ++p)
            {
                drawn.parts.add (parts->getReference (p)["name"].toString().replaceCharacters ("\r\n", "  ").trim());
                if (drawn.parts[p].isEmpty()) drawn.parts.set (p, "Part " + String (p + 1));
                int n = 0;
                for (const auto& svg : tabPagesFrom (parts->getReference (p), (double) tab["glyph"]))
                    drawn.pages.push_back ({ "p" + String (p + 1).paddedLeft ('0', 2) + "-" + String (++n).paddedLeft ('0', 3), svg });
            }
        }
    }
    return keep (chart, tabVariantFor (key, how), stamp, std::move (drawn), error);
}

void makeTabPagesAsync (const File& chart, const String& key, TabHow how, std::function<void()> whenDone)
{
    makeAsync (chart, tabVariantFor (key, how), [chart, key, how] (String& error) { return makeTabPages (chart, key, how, error); }, std::move (whenDone));
}

} // namespace perf
