#include "ControlMaps.h"
#include "I18n.h"
#include "ClapPluginFormat.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <set>

namespace perf
{
using namespace juce;

namespace
{
    String str (const var& v, const char* name)
    {
        if (auto* o = v.getDynamicObject()) return o->getProperty (name).toString();
        return {};
    }
}

bool ControlMap::appliesTo (const PluginDescription& d) const
{
    if (! pluginName.equalsIgnoreCase (d.name)) return false;
    return pluginManufacturer.isEmpty() || d.manufacturerName.isEmpty()
        || pluginManufacturer.equalsIgnoreCase (d.manufacturerName);
}

bool ControlMap::isSameAs (const ControlMap& o) const
{
    return pluginName.equalsIgnoreCase (o.pluginName) && name.equalsIgnoreCase (o.name)
        && (pluginManufacturer.isEmpty() || o.pluginManufacturer.isEmpty() || pluginManufacturer.equalsIgnoreCase (o.pluginManufacturer));
}

String ControlMap::colourToText (uint32 c)
{
    return "#" + String::toHexString ((int) (c & 0xffffff)).paddedLeft ('0', 6);
}

uint32 ControlMap::colourFromText (const String& t, uint32 fallback)
{
    const auto hex = t.trim().trimCharactersAtStart ("#");
    if (hex.length() != 6 || ! hex.containsOnly ("0123456789abcdefABCDEF")) return fallback;
    return (uint32) hex.getHexValue32() & 0xffffff;
}

var ControlMap::toVar() const
{
    DynamicObject::Ptr o (new DynamicObject());
    o->setProperty ("format", formatTag);
    o->setProperty ("version", formatVersion);
    o->setProperty ("name", name);
    o->setProperty ("plugin", pluginName);
    if (pluginManufacturer.isNotEmpty()) o->setProperty ("manufacturer", pluginManufacturer);
    if (author.isNotEmpty())             o->setProperty ("author", author);
    if (notes.isNotEmpty())              o->setProperty ("notes", notes);

    Array<var> pageList;
    for (const auto& p : pages)
    {
        DynamicObject::Ptr po (new DynamicObject());
        po->setProperty ("name", p.name);
        Array<var> knobList;
        for (const auto& k : p.knobs)
        {
            DynamicObject::Ptr ko (new DynamicObject());
            if (k.paramId.isNotEmpty())   ko->setProperty ("id", k.paramId);
            if (k.paramName.isNotEmpty()) ko->setProperty ("param", k.paramName);
            if (k.label.isNotEmpty())     ko->setProperty ("label", k.label);
            if (k.isSwitch)               ko->setProperty ("switch", true);
            knobList.add (var (ko.get()));
        }
        po->setProperty ("knobs", var (knobList));
        pageList.add (var (po.get()));
    }
    o->setProperty ("pages", var (pageList));

    Array<var> buttonList;
    for (const auto& k : buttons)
    {
        DynamicObject::Ptr ko (new DynamicObject());
        if (k.paramId.isNotEmpty())   ko->setProperty ("id", k.paramId);
        if (k.paramName.isNotEmpty()) ko->setProperty ("param", k.paramName);
        if (k.label.isNotEmpty())     ko->setProperty ("label", k.label);
        buttonList.add (var (ko.get()));
    }
    if (! buttonList.isEmpty()) o->setProperty ("buttons", var (buttonList));

    Array<var> keyList;
    for (const auto& z : keys)
    {
        DynamicObject::Ptr zo (new DynamicObject());
        zo->setProperty ("low", z.low);
        zo->setProperty ("high", z.high);
        zo->setProperty ("colour", colourToText (z.colour));
        if (z.label.isNotEmpty()) zo->setProperty ("label", z.label);
        keyList.add (var (zo.get()));
    }
    if (! keyList.isEmpty()) o->setProperty ("keys", var (keyList));
    return var (o.get());
}

String shownPageName (const String& name, int index)
{
    static const auto own = trNames ("Front panel", "Sound");
    if (name.isEmpty()) return tr ("Page {n}", { { "n", String (index + 1) } });
    if (own.contains (name)) return tr (name);
    auto numbered = [&name] (const char* word) { const auto n = name.fromFirstOccurrenceOf (word, false, false);
                                                 return name.startsWith (word) && n.isNotEmpty() && n.containsOnly ("0123456789") ? n : String(); };
    if (const auto n = numbered ("Page "); n.isNotEmpty())       return tr ("Page {n}", { { "n", n } });
    if (const auto n = numbered ("Parameters "); n.isNotEmpty()) return tr ("Parameters {n}", { { "n", n } });
    return name;
}

bool ControlMap::fromVar (const var& v, ControlMap& out, String& error)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr || o->getProperty ("format").toString() != formatTag)
    {
        error = tr ("This is not a StageRig controller setup.");
        return false;
    }
    if ((int) o->getProperty ("version") > formatVersion)
    {
        error = tr ("This setup was made by a newer StageRig. Update StageRig to use it.");
        return false;
    }
    ControlMap m;
    m.name               = str (v, "name").trim();
    m.pluginName         = str (v, "plugin").trim();
    m.pluginManufacturer = str (v, "manufacturer").trim();
    m.author             = str (v, "author");
    m.notes              = str (v, "notes");
    if (m.pluginName.isEmpty())
    {
        error = tr ("The setup does not say which plugin it is for.");
        return false;
    }
    if (m.name.isEmpty()) m.name = m.pluginName;

    if (auto* buttonList = o->getProperty ("buttons").getArray())
        for (const auto& kv : *buttonList)
        {
            if ((int) m.buttons.size() >= ControlMap::maxButtons) break;
            ControlKnob k { str (kv, "id"), str (kv, "param"), str (kv, "label"), true };
            if (! k.isEmpty()) m.buttons.push_back (std::move (k));
        }

    if (auto* pageList = o->getProperty ("pages").getArray())
        for (const auto& pv : *pageList)
        {
            ControlPage p;
            p.name = str (pv, "name");
            if (auto* po = pv.getDynamicObject())
                if (auto* knobList = po->getProperty ("knobs").getArray())
                    for (const auto& kv : *knobList)
                    {
                        if ((int) p.knobs.size() >= ControlPage::numKnobs) break;
                        p.knobs.push_back ({ str (kv, "id"), str (kv, "param"), str (kv, "label"), (bool) kv.getProperty ("switch", false) });
                    }
            if (p.name.isEmpty()) p.name = "Page " + String ((int) m.pages.size() + 1);
            m.pages.push_back (std::move (p));
            if (m.pages.size() >= 64) break;
        }

    if (auto* keyList = o->getProperty ("keys").getArray())
        for (const auto& kv : *keyList)
        {
            auto* zo = kv.getDynamicObject();
            if (zo == nullptr) continue;
            KeyZone z;
            z.low    = jlimit (0, 127, (int) zo->getProperty ("low"));
            z.high   = jlimit (0, 127, zo->hasProperty ("high") ? (int) zo->getProperty ("high") : z.low);
            if (z.high < z.low) std::swap (z.low, z.high);
            z.colour = colourFromText (zo->getProperty ("colour").toString(), 0xff8000);
            z.label  = zo->getProperty ("label").toString();
            m.keys.push_back (z);
            if (m.keys.size() >= 128) break;
        }

    out = std::move (m);
    return true;
}

Result ControlMap::saveToFile (const File& f) const
{
    if (! f.getParentDirectory().createDirectory()) return Result::fail (tr ("Could not make the folder {folder}", { { "folder", f.getParentDirectory().getFullPathName() } }));
    const auto tmp = f.getSiblingFile (f.getFileName() + ".tmp");
    if (! tmp.replaceWithText (JSON::toString (toVar(), false)))
        return Result::fail (tr ("Could not write {file}", { { "file", tmp.getFullPathName() } }));
    if (! tmp.moveFileTo (f))
    {
        tmp.deleteFile();
        return Result::fail (tr ("Could not write {file}", { { "file", f.getFullPathName() } }));
    }
    return Result::ok();
}

Result ControlMap::loadFromFile (const File& f, ControlMap& out)
{
    if (! f.existsAsFile()) return Result::fail (tr ("There is no file {file}", { { "file", f.getFullPathName() } }));
    if (f.getSize() > 4 * 1024 * 1024) return Result::fail (tr ("{file} is too big to be a controller setup.", { { "file", f.getFileName() } }));
    var v;
    if (const auto r = JSON::parse (f.loadFileAsString(), v); r.failed())
        return Result::fail (tr ("{file} is not a controller setup: {problem}", { { "file", f.getFileName() }, { "problem", r.getErrorMessage() } }));
    String error;
    if (! fromVar (v, out, error)) return Result::fail (f.getFileName() + ": " + error);
    return Result::ok();
}

int parseNoteName (const String& text)
{
    const auto t = text.trim();
    if (t.isEmpty()) return -1;
    if (t.containsOnly ("0123456789")) { const int n = t.getIntValue(); return n >= 0 && n <= 127 ? n : -1; }
    static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };     // A B C D E F G
    const auto letter = CharacterFunctions::toUpperCase (t[0]);
    if (letter < 'A' || letter > 'G') return -1;
    int pc = semis[letter - 'A'];
    int i = 1;
    if (t[i] == '#') { ++pc; ++i; }
    else if (t[i] == 'b' && t.length() > 2) { --pc; ++i; }
    const auto octaveText = t.substring (i).trim();
    if (octaveText.isEmpty() || ! octaveText.trimCharactersAtStart ("-").containsOnly ("0123456789")) return -1;
    const int n = (octaveText.getIntValue() + 1) * 12 + pc;
    return n >= 0 && n <= 127 ? n : -1;
}

//==============================================================================
ControlMapLibrary::ControlMapLibrary (const File& f) : folder (f)
{
    reload();
}

static String signatureOf (const File& folder)
{
    String s;
    for (const auto& f : folder.findChildFiles (File::findFiles, false, String ("*") + ControlMap::fileExtension))
        s << f.getFileName() << "|" << f.getLastModificationTime().toMilliseconds() << ";";
    return s;
}

bool ControlMapLibrary::reloadIfChanged()
{
    if (signatureOf (folder) == folderSignature) return false;
    reload();
    return true;
}

void ControlMapLibrary::reload()
{
    folderSignature = signatureOf (folder);
    maps.clear();
    for (const auto& f : folder.findChildFiles (File::findFiles, false, String ("*") + ControlMap::fileExtension))
    {
        ControlMap m;
        if (ControlMap::loadFromFile (f, m).wasOk())
            maps.push_back ({ f, std::move (m) });
    }
    std::sort (maps.begin(), maps.end(), [] (const Entry& a, const Entry& b)
    {
        const int byPlugin = a.map.pluginName.compareNatural (b.map.pluginName);
        return byPlugin != 0 ? byPlugin < 0 : a.map.name.compareNatural (b.map.name) < 0;
    });
}

std::vector<const ControlMap*> ControlMapLibrary::forPlugin (const PluginDescription& d) const
{
    std::vector<const ControlMap*> found;
    for (const auto& e : maps)
        if (e.map.appliesTo (d)) found.push_back (&e.map);
    return found;
}

const ControlMap* ControlMapLibrary::find (const PluginDescription& d, const String& name) const
{
    for (const auto& e : maps)
        if (e.map.appliesTo (d) && (name.isEmpty() || e.map.name.equalsIgnoreCase (name)))
            return &e.map;
    return nullptr;
}

File ControlMapLibrary::fileFor (const ControlMap& m) const
{
    auto base = m.name.equalsIgnoreCase (m.pluginName) ? m.pluginName : m.pluginName + " - " + m.name;
    base = File::createLegalFileName (base).trim();
    if (base.isEmpty()) base = "Setup";
    return folder.getChildFile (base + ControlMap::fileExtension);
}

Result ControlMapLibrary::save (const ControlMap& m)
{
    if (m.pluginName.isEmpty()) return Result::fail (tr ("A setup needs a plugin."));
    // The same setup kept under another file name (imported as "copy of...") goes: one file per setup.
    for (const auto& e : maps)
        if (e.map.isSameAs (m) && e.file != fileFor (m)) e.file.deleteFile();
    const auto r = m.saveToFile (fileFor (m));
    reload();
    return r;
}

Result ControlMapLibrary::remove (const ControlMap& m)
{
    bool gone = false;
    for (const auto& e : maps)
        if (e.map.isSameAs (m)) gone = e.file.deleteFile() || gone;
    reload();
    return gone ? Result::ok() : Result::fail (tr ("That setup was not found."));
}

Result ControlMapLibrary::importFile (const File& f, ControlMap* imported)
{
    ControlMap m;
    if (const auto r = ControlMap::loadFromFile (f, m); r.failed()) return r;
    if (const auto r = save (m); r.failed()) return r;
    if (imported != nullptr) *imported = m;
    return Result::ok();
}

//==============================================================================
// NKS presets
//==============================================================================
namespace
{
    /* MessagePack, as the chunks of an .nksf are written: just what they use,
       read into vars. Anything malformed stops the reading. */
    struct MsgPack
    {
        const uint8* p;
        const uint8* end;
        bool ok = true;

        bool need (size_t n)                    { if ((size_t) (end - p) < n) ok = false; return ok; }
        uint64 be (int n)                       { uint64 v = 0; for (int i = 0; i < n; ++i) v = (v << 8) | *p++; return v; }

        var read (int depth = 0)
        {
            if (depth > 32 || ! need (1)) { ok = false; return {}; }
            const uint8 t = *p++;
            if (t <= 0x7f)               return (int) t;
            if (t >= 0xe0)               return (int) (int8) t;
            if ((t & 0xf0) == 0x80)      return map (t & 0x0f, depth);
            if ((t & 0xf0) == 0x90)      return array (t & 0x0f, depth);
            if ((t & 0xe0) == 0xa0)      return text (t & 0x1f);
            switch (t)
            {
                case 0xc0: return {};
                case 0xc2: return false;
                case 0xc3: return true;
                case 0xc4: case 0xc5: case 0xc6:            // bytes: passed over
                {
                    const int w = t == 0xc4 ? 1 : t == 0xc5 ? 2 : 4;
                    if (! need ((size_t) w)) return {};
                    const auto n = (size_t) be (w);
                    if (need (n)) p += n;
                    return {};
                }
                case 0xca: { if (! need (4)) return {}; const auto b = (uint32) be (4); float f; std::memcpy (&f, &b, 4); return (double) f; }
                case 0xcb: { if (! need (8)) return {}; const auto b = be (8); double d; std::memcpy (&d, &b, 8); return d; }
                case 0xcc: return need (1) ? var ((int) be (1)) : var();
                case 0xcd: return need (2) ? var ((int) be (2)) : var();
                case 0xce: return need (4) ? var ((int64) be (4)) : var();
                case 0xcf: return need (8) ? var ((int64) be (8)) : var();
                case 0xd0: return need (1) ? var ((int) (int8) be (1)) : var();
                case 0xd1: return need (2) ? var ((int) (int16) be (2)) : var();
                case 0xd2: return need (4) ? var ((int) (int32) be (4)) : var();
                case 0xd3: return need (8) ? var ((int64) be (8)) : var();
                case 0xd9: return need (1) ? text ((size_t) be (1)) : var();
                case 0xda: return need (2) ? text ((size_t) be (2)) : var();
                case 0xdb: return need (4) ? text ((size_t) be (4)) : var();
                case 0xdc: return need (2) ? array ((size_t) be (2), depth) : var();
                case 0xdd: return need (4) ? array ((size_t) be (4), depth) : var();
                case 0xde: return need (2) ? map ((size_t) be (2), depth) : var();
                case 0xdf: return need (4) ? map ((size_t) be (4), depth) : var();
                default:   ok = false; return {};
            }
        }
        var text (size_t n)
        {
            if (! need (n)) return {};
            const auto s = String::fromUTF8 ((const char*) p, (int) n);
            p += n;
            return s;
        }
        /* A preset's pages are a few dozen entries; a count beyond this is a
           corrupt or hostile file, not something to allocate for. */
        static constexpr size_t maxEntries = 4096;
        var array (size_t n, int depth)
        {
            if (n > maxEntries) { ok = false; return {}; }
            Array<var> a;
            for (size_t i = 0; i < n && ok; ++i) a.add (read (depth + 1));
            return a;
        }
        var map (size_t n, int depth)
        {
            if (n > maxEntries) { ok = false; return {}; }
            DynamicObject::Ptr o (new DynamicObject());
            for (size_t i = 0; i < n && ok; ++i)
            {
                const auto key = read (depth + 1).toString();
                const auto value = read (depth + 1);
                if (key.isNotEmpty()) o->setProperty (key, value);
            }
            return var (o.get());
        }
    };

    /* "Env Amt" and "Envelope Amount", "Cutoff" and "Filter Cutoff": the
       maker's short names for a knob against the plugin's own. */
    String plainWords (const String& s)
    {
        String out;
        for (auto c : s.toLowerCase()) out << (CharacterFunctions::isLetterOrDigit (c) ? c : (juce_wchar) ' ');
        return StringArray::fromTokens (out, " ", "").joinIntoString (" ");
    }
    /* "amt" for "amount", "pres" for "pressure": the same first letter, and
       the rest in order. Numbers are themselves. */
    bool wordAbbreviates (const String& w, const String& full)
    {
        if (full.startsWith (w)) return true;
        if (w.isEmpty() || full.isEmpty() || w[0] != full[0] || w.containsOnly ("0123456789")) return false;
        int at = 1;
        for (int i = 1; i < w.length(); ++i)
        {
            while (at < full.length() && full[at] != w[i]) ++at;
            if (at++ >= full.length()) return false;
        }
        return true;
    }
    bool wordsAbbreviate (const StringArray& shortWords, const StringArray& longWords)
    {
        int at = 0;
        for (const auto& w : shortWords)
        {
            while (at < longWords.size() && ! wordAbbreviates (w, longWords[at])) ++at;
            if (at == longWords.size()) return false;
            ++at;
        }
        return ! shortWords.isEmpty();
    }
    bool sameKnobName (const String& a, const String& b)
    {
        const auto pa = plainWords (a), pb = plainWords (b);
        if (pa.isEmpty() || pb.isEmpty()) return false;
        if (pa == pb) return true;
        const auto wa = StringArray::fromTokens (pa, " ", ""), wb = StringArray::fromTokens (pb, " ", "");
        return wordsAbbreviate (wa, wb) || wordsAbbreviate (wb, wa);
    }
}

Result NksPreset::read (const File& f, NksPreset& out)
{
    if (f.getSize() > 64 * 1024 * 1024) return Result::fail (tr ("{file} is too big to be an NKS preset.", { { "file", f.getFileName() } }));
    MemoryBlock data;
    if (! f.loadFileAsData (data)) return Result::fail (tr ("Could not read {file}", { { "file", f.getFullPathName() } }));
    return parse (data.getData(), data.getSize(), out);
}

Result NksPreset::parse (const void* data, size_t size, NksPreset& out)
{
    const auto* d = static_cast<const uint8*> (data);
    if (size < 12 || std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "NIKS", 4) != 0)
        return Result::fail (tr ("This is not an NKS preset."));
    NksPreset n;
    var info, controls, plugin;
    for (size_t at = 12; at + 8 <= size;)
    {
        const uint32 len = (uint32) d[at + 4] | ((uint32) d[at + 5] << 8) | ((uint32) d[at + 6] << 16) | ((uint32) d[at + 7] << 24);
        const auto* body = d + at + 8;
        if (len > size - at - 8) break;
        // Each of these is a version (four bytes) and then MessagePack.
        auto unpack = [&] (var& into) { if (len > 4) { MsgPack m { body + 4, body + len }; into = m.read(); if (! m.ok) into = var(); } };
        if      (std::memcmp (d + at, "NISI", 4) == 0) unpack (info);
        else if (std::memcmp (d + at, "NICA", 4) == 0) unpack (controls);
        else if (std::memcmp (d + at, "PLID", 4) == 0) unpack (plugin);
        at += 8 + (size_t) len + (len & 1);
    }

    n.name   = info["name"].toString();
    n.vendor = info["vendor"].toString();
    if (auto* chain = info["bankchain"].getArray(); chain != nullptr && ! chain->isEmpty()) n.product = chain->getReference (0).toString();
    n.pluginName   = plugin["pluginName"].toString();
    n.pluginVendor = plugin["pluginVendor"].toString();
    if (auto* uid = plugin["VST3.uid"].getArray())
        for (const auto& part : *uid)
            if ((int64) part != 0) n.vst3Ids = true;

    if (auto* pageList = controls["ni8"].getArray())
        for (const auto& pv : *pageList)
        {
            auto* knobs = pv.getArray();
            if (knobs == nullptr) continue;
            ControlPage page;
            StringArray sections;
            bool any = false;
            String section;     // a knob's section goes on to the knobs after it, until the next
            for (const auto& kv : *knobs)
            {
                if ((int) page.knobs.size() >= ControlPage::numKnobs) break;
                ControlKnob k;
                if (auto* o = kv.getDynamicObject())
                    if (const auto sec = o->getProperty ("section").toString(); sec.isNotEmpty()) { section = sec; sections.addIfNotAlreadyThere (sec); }
                if (auto* o = kv.getDynamicObject(); o != nullptr && o->hasProperty ("id"))
                {
                    k.paramId = String ((int64) o->getProperty ("id"));
                    k.label = o->getProperty ("name").toString();
                    k.paramName = section;
                    any = true;
                }
                page.knobs.push_back (k);
            }
            if (! any) continue;
            page.name = sections.isEmpty() ? "Page " + String ((int) n.pages.size() + 1) : sections.joinIntoString (", ");
            n.pages.push_back (std::move (page));
            if (n.pages.size() >= 64) break;
        }
    if (n.pages.empty()) return Result::fail (tr ("This NKS preset has no knob pages."));
    out = std::move (n);
    return Result::ok();
}

namespace
{
    /** By the names an NKS file gives its plugin and maker. */
    int nksNameMatch (const PluginDescription& d, const String& product, const String& pluginName,
                      const String& vendor, const String& pluginVendor)
    {
        const auto wanted = plainWords (d.name);
        if (wanted.isEmpty()) return 0;
        const auto maker = plainWords (pluginVendor.isNotEmpty() ? pluginVendor : vendor), theirs = plainWords (d.manufacturerName);
        if (maker.isNotEmpty() && theirs.isNotEmpty() && ! maker.contains (theirs) && ! theirs.contains (maker)) return 0;
        int best = 0;
        for (const auto& c : { plainWords (pluginName), plainWords (product) })
        {
            if (c.isEmpty()) continue;
            if (c == wanted)                           best = jmax (best, 3);
            else if (c.endsWith (" " + wanted))        best = jmax (best, 2);
            else if (c.startsWith (wanted + " "))      best = jmax (best, 1);
        }
        return best;
    }

    uint32 le32 (const uint8* p) { return (uint32) p[0] | ((uint32) p[1] << 8) | ((uint32) p[2] << 16) | ((uint32) p[3] << 24); }
    uint64 le64 (const uint8* p) { return (uint64) le32 (p) | ((uint64) le32 (p + 4) << 32); }

    /** The chunks of an NKS file: id -> body (after the four-byte version). */
    bool nksChunks (const MemoryBlock& data, std::map<String, std::pair<size_t, size_t>>& out)
    {
        const auto* d = static_cast<const uint8*> (data.getData());
        const auto size = data.getSize();
        if (size < 12 || std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "NIKS", 4) != 0) return false;
        for (size_t at = 12; at + 8 <= size;)
        {
            const uint32 len = le32 (d + at + 4);
            if (len > size - at - 8) break;
            if (len >= 4) out[String::fromUTF8 ((const char*) d + at, 4)] = { at + 12, (size_t) len - 4 };
            at += 8 + (size_t) len + (len & 1);
        }
        return true;
    }
}

Result NksSound::read (const File& f, NksSound& out)
{
    /* Only the description and the plugin's id, which come before the sound:
       read a chunk header at a time and the sound passed over. */
    FileInputStream in (f);
    if (! in.openedOk()) return Result::fail (tr ("Could not read {file}", { { "file", f.getFullPathName() } }));
    char head[12];
    if (in.read (head, 12) != 12 || std::memcmp (head, "RIFF", 4) != 0 || std::memcmp (head + 8, "NIKS", 4) != 0)
        return Result::fail (tr ("This is not an NKS preset."));
    var info, plugin;
    for (int n = 0; n < 16 && ! in.isExhausted(); ++n)
    {
        uint8 h[8];
        if (in.read (h, 8) != 8) break;
        const uint32 len = le32 (h + 4);
        const bool wanted = std::memcmp (h, "NISI", 4) == 0 || std::memcmp (h, "PLID", 4) == 0;
        if (wanted && len > 4 && len < 1024 * 1024)
        {
            MemoryBlock body;
            if (in.readIntoMemoryBlock (body, (ssize_t) len) != (size_t) len) break;
            MsgPack m { static_cast<const uint8*> (body.getData()) + 4, static_cast<const uint8*> (body.getData()) + len };
            auto v = m.read();
            if (m.ok) (std::memcmp (h, "NISI", 4) == 0 ? info : plugin) = v;
            if (len & 1) in.skipNextBytes (1);
        }
        else if (! in.setPosition (in.getPosition() + (int64) len + (len & 1))) break;
        if (! info.isVoid() && ! plugin.isVoid()) break;
    }
    if (info.isVoid()) return Result::fail (tr ("This NKS preset has no description."));

    NksSound s;
    s.file = f;
    s.name = info["name"].toString();
    if (s.name.isEmpty()) s.name = f.getFileNameWithoutExtension();
    s.vendor = info["vendor"].toString();
    if (auto* chain = info["bankchain"].getArray())
    {
        StringArray parts;
        for (int i = 0; i < chain->size(); ++i)
            if (const auto part = chain->getReference (i).toString().trim(); part.isNotEmpty())
                (i == 0 ? s.product = part : (parts.add (part), s.product));
        s.bank = parts.joinIntoString (" / ");
        s.banks = parts;
    }
    if (auto* types = info["types"].getArray(); types != nullptr && ! types->isEmpty())
    {
        const auto& first = types->getReference (0);
        s.kind = (first.isArray() ? (first.size() > 0 ? first[0].toString() : String()) : first.toString()).trim();
    }
    auto addTags = [&s] (const var& list)
    {
        if (auto* a = list.getArray())
            for (const auto& t : *a)
            {
                if (auto* inner = t.getArray()) { for (const auto& x : *inner) s.tags.addIfNotAlreadyThere (x.toString()); }
                else s.tags.addIfNotAlreadyThere (t.toString());
            }
    };
    addTags (info["types"]);
    addTags (info["modes"]);
    s.tags.removeEmptyStrings();
    s.pluginName = plugin["pluginName"].toString();
    s.pluginVendor = plugin["pluginVendor"].toString();
    if (auto* uid = plugin["VST3.uid"].getArray(); uid != nullptr && uid->size() == 4)
    {
        uint32 hash = 0;      // as JUCE makes PluginDescription::uniqueId from the class id
        bool any = false;
        for (const auto& part : *uid)
        {
            const auto v = (uint32) (int64) part;
            any = any || v != 0;
            hash = hash * 31 + v;
        }
        s.hasVst3Id = any;
        s.vst3UniqueId = (int) hash;
    }
    out = std::move (s);
    return Result::ok();
}

int NksSound::matches (const PluginDescription& d) const
{
    if (hasVst3Id && d.pluginFormatName == "VST3") return d.uniqueId == vst3UniqueId ? 4 : 0;
    return nksNameMatch (d, product, pluginName, vendor, pluginVendor);
}

std::vector<StringArray> nksGroupsFor (std::vector<NksSound>& sounds)
{
    std::stable_sort (sounds.begin(), sounds.end(), [] (const NksSound& a, const NksSound& b) { return a.product.compareNatural (b.product) < 0; });
    StringArray products;
    for (const auto& s : sounds) if (s.product.isNotEmpty()) products.addIfNotAlreadyThere (s.product);
    std::vector<StringArray> groups;
    groups.reserve (sounds.size());
    for (const auto& s : sounds)
    {
        StringArray group;
        if (products.size() > 1) group.add (s.product.isNotEmpty() ? s.product : String ("Other"));
        group.addArray (s.banks);
        groups.push_back (group);
    }
    constexpr int tooLong = 60;
    struct Size { int sounds = 0, withKind = 0; StringArray kinds; };
    std::map<String, Size> sizes;
    auto keyOf = [] (const StringArray& g) { return g.joinIntoString ("\n"); };
    for (size_t i = 0; i < sounds.size(); ++i)
    {
        auto& n = sizes[keyOf (groups[i])];
        ++n.sounds;
        if (sounds[i].kind.isNotEmpty()) ++n.withKind;
        n.kinds.addIfNotAlreadyThere (sounds[i].kind);
    }
    for (size_t i = 0; i < sounds.size(); ++i)
    {
        // By kind only where that divides it: a bank of leads is all one kind.
        const auto& n = sizes[keyOf (groups[i])];
        if (n.sounds > tooLong && n.withKind * 2 >= n.sounds && n.kinds.size() > 1) groups[i].add (sounds[i].kind.isNotEmpty() ? sounds[i].kind : String ("Other"));
    }
    // In the order they are read: group by group, and by name inside one.
    std::vector<size_t> order (sounds.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b)
    {
        const auto& ga = groups[a]; const auto& gb = groups[b];
        for (int i = 0; i < jmin (ga.size(), gb.size()); ++i)
            if (const int c = ga[i].compareNatural (gb[i]); c != 0) return c < 0;
        if (ga.size() != gb.size()) return ga.size() < gb.size();
        return sounds[a].name.compareNatural (sounds[b].name) < 0;
    });
    std::vector<NksSound> sortedSounds; std::vector<StringArray> sortedGroups;
    sortedSounds.reserve (order.size()); sortedGroups.reserve (order.size());
    for (const auto i : order) { sortedSounds.push_back (std::move (sounds[i])); sortedGroups.push_back (std::move (groups[i])); }
    sounds = std::move (sortedSounds);
    return sortedGroups;
}

namespace
{
    /** A VST3 preset: "VST3", version, the class id as 32 characters, where
        its list of parts is; the list names the component's part ("Comp")
        and the controller's ("Cont") by place and size. */
    Result vstPresetToState (const uint8* d, size_t n, MemoryBlock& out)
    {
        if (n < 48 || std::memcmp (d, "VST3", 4) != 0) return Result::fail (tr ("This is not a VST3 preset."));
        XmlElement state ("VST3PluginState");
        const auto listAt = le64 (d + 40);
        if (listAt + 8 > n || std::memcmp (d + listAt, "List", 4) != 0) return Result::fail (tr ("This preset's sound is damaged."));
        const auto count = le32 (d + listAt + 4);
        bool comp = false;
        for (uint32 i = 0; i < count && i < 64; ++i)
        {
            const auto at = listAt + 8 + (uint64) i * 20;
            if (at + 20 > n) break;
            const auto offset = le64 (d + at + 4), size = le64 (d + at + 12);
            if (offset > n || size > n - offset || size == 0) continue;
            const bool isComp = std::memcmp (d + at, "Comp", 4) == 0;
            if (isComp || std::memcmp (d + at, "Cont", 4) == 0)
                state.createNewChildElement (isComp ? "IComponent" : "IEditController")
                     ->addTextElement (MemoryBlock (d + offset, (size_t) size).toBase64Encoding());
            comp = comp || isComp;
        }
        if (! comp) return Result::fail (tr ("This preset's sound is damaged."));
        AudioProcessor::copyXmlToBinary (state, out);
        return Result::ok();
    }

    /** One part of a VST3 preset ("Comp": the sound itself), where it lies in the preset. */
    bool vstPresetPart (const uint8* d, size_t n, const char* name, const uint8*& part, size_t& partSize)
    {
        if (n < 48 || std::memcmp (d, "VST3", 4) != 0) return false;
        const auto listAt = le64 (d + 40);
        if (listAt > n || n - listAt < 8 || std::memcmp (d + listAt, "List", 4) != 0) return false;
        const auto count = le32 (d + listAt + 4);
        for (uint32 i = 0; i < count && i < 64; ++i)
        {
            const auto at = listAt + 8 + (uint64) i * 20;
            if (at + 20 > n) break;
            const auto offset = le64 (d + at + 4), size = le64 (d + at + 12);
            if (offset > n || size > n - offset || size == 0 || std::memcmp (d + at, name, 4) != 0) continue;
            part = d + offset;
            partSize = (size_t) size;
            return true;
        }
        return false;
    }

    /** JUCE's id (PluginDescription::uniqueId) for a class id written as 32 hex characters. */
    bool classIdHash (const char* hex32, int& out)
    {
        uint32 hash = 0;
        for (int part = 0; part < 4; ++part)
        {
            const String h (hex32 + part * 8, 8);
            if (! h.containsOnly ("0123456789abcdefABCDEF")) return false;
            hash = hash * 31 + (uint32) h.getHexValue64();
        }
        out = (int) hash;
        return true;
    }

    /** Every Wine prefix's drive C here, where Windows plugins keep their files. */
    Array<File> wineDrives()
    {
        Array<File> drives;
       #if JUCE_LINUX || JUCE_BSD
        const auto home = File::getSpecialLocation (File::userHomeDirectory);
        Array<File> prefixes;
        if (const char* p = std::getenv ("WINEPREFIX"); p != nullptr && *p != 0) prefixes.add (File (p));
        prefixes.add (home.getChildFile (".wine"));
        for (const auto& f : home.findChildFiles (File::findDirectories, false, ".wine-*")) prefixes.addIfNotAlreadyThere (f);
        prefixes.add (home.getChildFile (".local/share/vstenv/prefix"));
        for (const auto& p : prefixes)
            if (p.getChildFile ("drive_c").isDirectory()) drives.addIfNotAlreadyThere (p.getChildFile ("drive_c"));
       #endif
        return drives;
    }
}

std::vector<File> vst3PresetFilesFor (const PluginDescription& d)
{
    std::vector<File> out;
    if (d.pluginFormatName != "VST3") return out;
    Array<File> roots;
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
   #if JUCE_LINUX || JUCE_BSD
    roots.add (home.getChildFile (".vst3/presets"));
    roots.add (File ("/usr/share/vst3/presets"));
    roots.add (File ("/usr/local/share/vst3/presets"));
    for (const auto& c : wineDrives())
    {
        roots.add (c.getChildFile ("ProgramData/VST3 Presets"));
        for (const auto& user : c.getChildFile ("users").findChildFiles (File::findDirectories, false))
            roots.add (user.getChildFile ("Documents/VST3 Presets"));
    }
   #elif JUCE_WINDOWS
    roots.add (File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("VST3 Presets"));
    roots.add (File ("C:\\ProgramData\\VST3 Presets"));
   #elif JUCE_MAC
    roots.add (home.getChildFile ("Library/Audio/Presets"));
    roots.add (File ("/Library/Audio/Presets"));
   #endif
    const auto wanted = plainWords (d.name);
    for (const auto& root : roots)
    {
        if (! root.isDirectory()) continue;
        for (const auto& maker : root.findChildFiles (File::findDirectories, false))
            for (const auto& folder : maker.findChildFiles (File::findDirectories, false))
            {
                if (plainWords (folder.getFileName()) != wanted) continue;
                for (const auto& f : folder.findChildFiles (File::findFiles, true, "*.vstpreset"))
                {
                    if (out.size() >= 5000) return out;
                    // The file names its plugin: only this one's.
                    FileInputStream in (f);
                    char head[40];
                    int id = 0;
                    if (in.openedOk() && in.read (head, 40) == 40 && std::memcmp (head, "VST3", 4) == 0
                        && classIdHash (head + 8, id) && id == d.uniqueId)
                        out.push_back (f);
                }
            }
    }
    return out;
}

Result vst3PresetState (const File& f, MemoryBlock& out)
{
    if (f.getSize() > 256 * 1024 * 1024) return Result::fail (tr ("{file} is too big to be a preset.", { { "file", f.getFileName() } }));
    MemoryBlock data;
    if (! f.loadFileAsData (data)) return Result::fail (tr ("Could not read {file}", { { "file", f.getFullPathName() } }));
    return vstPresetToState (static_cast<const uint8*> (data.getData()), data.getSize(), out);
}

namespace
{
    /* The quoted literals in an LV2 state's text that hold base64: where a
       wrapper keeps the plugin's own sound. JUCE's keeps it under
       <...:StateString>; others (the DISTRHO wrapper older Linux builds of
       Dexed and the like use) under keys of their own, plain or typed
       ^^xsd:base64Binary. Each with its span in the text and what it decodes to. */
    struct Lv2Literal { size_t from, to; MemoryBlock bytes; bool juceDialect; };

    // JUCE's MemoryBlock::toBase64Encoding: "<byte count>.<its own alphabet>"; everyone else: standard base64
    bool decodeLiteral (const String& text, MemoryBlock& out, bool& juceDialect)
    {
        const auto dot = text.indexOfChar ('.');
        juceDialect = dot > 0 && text.substring (0, dot).containsOnly ("0123456789");
        if (juceDialect) return out.fromBase64Encoding (text);
        out.reset();
        MemoryOutputStream m (out, false);
        return Base64::convertFromBase64 (m, text);
    }

    String encodeLiteral (const void* data, size_t size, bool juceDialect)
    {
        return juceDialect ? MemoryBlock (data, size).toBase64Encoding() : Base64::toBase64 (data, size);
    }

    std::vector<Lv2Literal> lv2Base64Literals (const MemoryBlock& state)
    {
        std::vector<Lv2Literal> out;
        const auto* text = static_cast<const char*> (state.getData());
        const size_t n = state.getSize();
        auto b64 = [] (char c) { return CharacterFunctions::isLetterOrDigit (c) || c == '+' || c == '/' || c == '=' || c == '.'; };
        for (size_t i = 0; i < n; ++i)
        {
            if (text[i] != '"') continue;
            size_t j = i + 1;
            while (j < n && b64 (text[j])) ++j;
            if (j < n && text[j] == '"' && j - i - 1 >= 8)
            {
                MemoryBlock bytes;
                bool juceDialect = false;
                if (decodeLiteral (String::fromUTF8 (text + i + 1, (int) (j - i - 1)), bytes, juceDialect) && bytes.getSize() >= 4)
                    out.push_back ({ i + 1, j, std::move (bytes), juceDialect });
            }
            i = j;      // past the closing quote, or what stopped the literal
        }
        return out;
    }
}

Result rawSoundToState (const uint8* d, size_t n, const MemoryBlock& current, MemoryBlock& out)
{
    auto head = AudioProcessor::getXmlFromBinary (current.getData(), (int) current.getSize());
    const bool vst3 = head != nullptr && head->hasTagName ("VST3PluginState");
    if (! vst3)
    {
        /* The plugin's CLAP or LV2 version. A plugin that keeps one form of
           its sound in every version (Surge XT, and most made the same way)
           takes the sound out of the file as it is; whether this is one is
           read off the sound it has now, which must begin as the file's does.
           Any other is left alone: a sound it cannot read could do anything. */
        const auto wrongKind = Result::fail (tr ("The maker's sounds load into the VST3 version of this plugin only."));
        const uint8* sound = d;
        size_t size = n;
        if (n >= 48 && std::memcmp (d, "VST3", 4) == 0 && ! vstPresetPart (d, n, "Comp", sound, size)) return wrongKind;
        // What JUCE's VST3 wrapper adds after the plugin's own state: not the plugin's.
        static const char trailer[] = "JUCEPrivateData";
        const size_t trailerSize = sizeof (trailer) - 1;
        if (size >= trailerSize + 8 && std::memcmp (sound + size - trailerSize, trailer, trailerSize) == 0)
            if (const auto own = le64 (sound + size - trailerSize - 8); own <= size - trailerSize - 8)
                size -= trailerSize + 8 + (size_t) own;
        if (size < 4) return wrongKind;

        /* An LV2 plugin made with JUCE, or with another wrapper that keeps the
           plugin's own sound as base64 inside the LV2 state's text: the literal
           that holds a sound of the same kind (it begins as this one does) is
           written over with it. Under any key, so the wrapper does not matter. */
        const auto* currentText = static_cast<const char*> (current.getData());
        static const char stateBlock[] = "state:state";
        const bool lv2Text = current.getSize() > 0 && (currentText[0] == '@' || currentText[0] == '<')
                          && std::search (currentText, currentText + current.getSize(), stateBlock, stateBlock + sizeof (stateBlock) - 1) != currentText + current.getSize();
        if (lv2Text)
        {
            for (const auto& lit : lv2Base64Literals (current))
                if (std::memcmp (lit.bytes.getData(), sound, 4) == 0)
                {
                    const auto* text = static_cast<const char*> (current.getData());
                    out.reset();
                    out.append (text, lit.from);
                    const auto written = encodeLiteral (sound, size, lit.juceDialect);      // in the dialect the plugin's wrapper reads
                    out.append (written.toRawUTF8(), written.getNumBytesAsUTF8());
                    out.append (text + lit.to, current.getSize() - lit.to);
                    return Result::ok();
                }
            return wrongKind;
        }
        if (current.getSize() < 4 || std::memcmp (current.getData(), sound, 4) != 0) return wrongKind;
        out.reset();
        out.append (sound, size);
        return Result::ok();
    }
    if (n >= 48 && std::memcmp (d, "VST3", 4) == 0) return vstPresetToState (d, n, out);
    XmlElement state ("VST3PluginState");
    state.createNewChildElement ("IComponent")->addTextElement (MemoryBlock (d, n).toBase64Encoding());   // the VST2 sound, which most makers' VST3 versions read the same
    AudioProcessor::copyXmlToBinary (state, out);
    return Result::ok();
}

bool rawSoundFromState (const MemoryBlock& state, const String& format, MemoryBlock& raw)
{
    raw.reset();
    if (format == "VST3")
    {
        auto head = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        if (head == nullptr || ! head->hasTagName ("VST3PluginState")) return false;
        auto* c = head->getChildByName ("IComponent");
        if (c == nullptr || ! raw.fromBase64Encoding (c->getAllSubText())) return false;
        const auto* d = static_cast<const uint8*> (raw.getData());
        size_t size = raw.getSize();
        if (size >= 48 && std::memcmp (d, "VST3", 4) == 0) { const uint8* sound; size_t n; if (! vstPresetPart (d, size, "Comp", sound, n)) return false; raw = MemoryBlock (sound, n); d = static_cast<const uint8*> (raw.getData()); size = n; }
        static const char trailer[] = "JUCEPrivateData";
        const size_t trailerSize = sizeof (trailer) - 1;
        if (size >= trailerSize + 8 && std::memcmp (d + size - trailerSize, trailer, trailerSize) == 0)
            if (const auto own = le64 (d + size - trailerSize - 8); own <= size - trailerSize - 8)
                raw.setSize (size - trailerSize - 8 - (size_t) own);
        return raw.getSize() >= 4;
    }
    if (format == "LV2")
    {
        /* The plugin's own sound, under whatever key its wrapper uses: JUCE's
           <...:StateString> when it is there, else the largest base64 literal. */
        const Lv2Literal* best = nullptr;
        const auto literals = lv2Base64Literals (state);
        const auto* text = static_cast<const char*> (state.getData());
        static const char juceKey[] = ":StateString> \"";
        const size_t keyLen = sizeof (juceKey) - 1;
        for (const auto& lit : literals)
            if (lit.from >= keyLen && std::memcmp (text + lit.from - keyLen, juceKey, keyLen) == 0) { best = &lit; break; }
        if (best == nullptr)
            for (const auto& lit : literals) if (best == nullptr || lit.bytes.getSize() > best->bytes.getSize()) best = &lit;
        if (best == nullptr) return false;
        raw = best->bytes;
        return true;
    }
    if (format == ClapPluginFormat::getFormatName()) { raw = state; return raw.getSize() >= 4; }
    return false;
}

Result convertPluginState (const MemoryBlock& state, const String& fromFormat, const MemoryBlock& current, MemoryBlock& out)
{
    MemoryBlock raw;
    if (! rawSoundFromState (state, fromFormat, raw)) return Result::fail (tr ("its sound was saved by the {format} version in a form this one cannot read", { { "format", fromFormat } }));
    const auto r = rawSoundToState (static_cast<const uint8*> (raw.getData()), raw.getSize(), current, out);
    return r.wasOk() ? r : Result::fail (tr ("the {format} version keeps its sound in another form, so it was not carried over", { { "format", fromFormat } }));
}

Result nksStateFor (const File& f, const MemoryBlock& current, MemoryBlock& out)
{
    auto head = AudioProcessor::getXmlFromBinary (current.getData(), (int) current.getSize());
    const bool vst3 = head != nullptr && head->hasTagName ("VST3PluginState");
    if (f.getSize() > 256 * 1024 * 1024) return Result::fail (tr ("{file} is too big to be an NKS preset.", { { "file", f.getFileName() } }));
    MemoryBlock data;
    if (! f.loadFileAsData (data)) return Result::fail (tr ("Could not read {file}", { { "file", f.getFullPathName() } }));
    std::map<String, std::pair<size_t, size_t>> chunks;
    if (! nksChunks (data, chunks)) return Result::fail (tr ("This is not an NKS preset."));
    const auto pchk = chunks.find ("PCHK");
    if (pchk == chunks.end()) return Result::fail (tr ("This NKS preset holds no sound."));
    const auto* d = static_cast<const uint8*> (data.getData()) + pchk->second.first;
    const auto n = pchk->second.second;
    if (vst3)
    {
        MemoryBlock now;
        if (auto* c = head->getChildByName ("IComponent")) now.fromBase64Encoding (c->getAllSubText());
        const auto* p = static_cast<const uint8*> (now.getData());
        if (now.getSize() >= 12 && std::memcmp (p, "RIFF", 4) == 0 && std::memcmp (p + 8, "NIKS", 4) == 0)
        {
            // Native Instruments' plugins keep their VST3 state as a preset file: the file itself, then.
            XmlElement state ("VST3PluginState");
            for (const auto* part : { "IComponent", "IEditController" })
                state.createNewChildElement (part)->addTextElement (data.toBase64Encoding());
            AudioProcessor::copyXmlToBinary (state, out);
            return Result::ok();
        }
    }
    return rawSoundToState (d, n, current, out);
}

// ---- .fxp patch files ----------------------------------------------------------------
namespace
{
    /* The plugins whose makers ship patches as plain .fxp files, by the words
       of the plugin's name; the folders, each with how the list names it; and
       the four letters the files carry as the plugin's id, so a file of another
       plugin's is passed over. */
    struct FxpHome { const char* plugin; const char* fxId; const char* label; std::function<Array<File>()> folders; const char* pattern = "*.fxp"; };

    // Where StageRig Sounds puts a plugin's own data: in the user's install, or the package's
    Array<File> packData (const char* sub)
    {
        return { File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/stagerig/StageRig Plugins/Plugin data").getChildFile (sub),
                 File ("/usr/lib/stagerig/StageRig Plugins/Plugin data").getChildFile (sub) };
    }
    const FxpHome fxpHomes[] = {
        { "surge xt", "cjs3", "Factory patches", []
          {
              Array<File> out;
              for (const auto* d : { "/usr/share/surge-xt/patches_factory", "/usr/local/share/surge-xt/patches_factory" }) out.add (File (d));
              out.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/surge-xt/patches_factory"));
              return out;
          } },
        { "surge xt", "cjs3", "Third-party patches", []
          {
              Array<File> out;
              for (const auto* d : { "/usr/share/surge-xt/patches_3rdparty", "/usr/local/share/surge-xt/patches_3rdparty" }) out.add (File (d));
              out.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/surge-xt/patches_3rdparty"));
              return out;
          } },
        { "surge xt", "cjs3", "Your patches", []
          {
              return Array<File> { File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Surge XT/Patches") };
          } },
        // OB-Xf: its factory patches, where it reads them and where StageRig Sounds keeps them
        { "ob xf", "OBXf", "Factory patches", []
          {
              auto out = packData ("Surge Synth Team/OB-Xf/Patches");
              out.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/Surge Synth Team/OB-Xf/Patches"));
              out.add (File ("/usr/share/Surge Synth Team/OB-Xf/Patches"));
              return out;
          } },
        { "ob xf", "OBXf", "Your patches", []
          {
              return Array<File> { File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Surge Synth Team/OB-Xf/Patches") };
          } },
        // Odin 2: its sound banks (.odin, a ValueTree), "Factory Presets" among them
        { "odin 2", nullptr, "", []
          {
              auto out = packData ("odin2");
              out.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/odin2/Soundbanks"));
              return out;
          }, "*.odin" },
    };

    // "OB-Xf", "ob xf" and "OBXf" alike; "Odin2" and "Odin 2"
    String squashed (const String& name) { return plainWords (name).removeCharacters (" "); }

    bool odinFile (const File& f)
    {
        FileInputStream in (f);
        char head[5] = {};
        return in.openedOk() && in.read (head, 5) == 5 && std::memcmp (head, "Odin", 5) == 0;
    }

    /* The plugin's own sound as XML, out of the state it has now, in
       whichever version it is: null when it does not keep it as JUCE's XML. */
    std::unique_ptr<XmlElement> soundXml (const MemoryBlock& current)
    {
        for (const auto* format : { "VST3", "LV2" })
        {
            MemoryBlock raw;
            if (rawSoundFromState (current, format, raw))
                if (auto x = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize())) return x;
        }
        auto x = AudioProcessor::getXmlFromBinary (current.getData(), (int) current.getSize());
        return x != nullptr && ! x->hasTagName ("VST3PluginState") ? std::move (x) : nullptr;
    }

    Result xmlSoundToState (const XmlElement& sound, const MemoryBlock& current, MemoryBlock& out)
    {
        MemoryBlock raw;
        AudioProcessor::copyXmlToBinary (sound, raw);
        return rawSoundToState (static_cast<const uint8*> (raw.getData()), raw.getSize(), current, out);
    }

    /* An Odin 2 preset: the ValueTree the file holds, as the XML Odin keeps
       its sound in, with the tuning and MIDI learn it has now (a preset
       carries neither). */
    Result odinState (const File& f, const MemoryBlock& current, MemoryBlock& out)
    {
        if (f.getSize() > 16 * 1024 * 1024 || ! odinFile (f)) return Result::fail (tr ("{file} is not an Odin 2 preset.", { { "file", f.getFileName() } }));
        FileInputStream in (f);
        const auto tree = ValueTree::readFromStream (in);
        auto xml = tree.isValid() ? tree.createXml() : nullptr;
        if (xml == nullptr) return Result::fail (tr ("Could not read {file}", { { "file", f.getFileName() } }) + ".");
        const auto now = soundXml (current);
        if (now == nullptr || ! now->hasTagName ("Odin")) return Result::fail (tr ("This plugin does not keep its sound as Odin 2 does."));
        for (auto* c : now->getChildIterator())
            if (c->hasTagName ("tuning_scl") || c->hasTagName ("tuning_kbm") || c->hasTagName ("midi_learn"))
                xml->addChildElement (new XmlElement (*c));
        return xmlSoundToState (*xml, current, out);
    }

    uint32 be32 (const uint8* p) { return ((uint32) p[0] << 24) | ((uint32) p[1] << 16) | ((uint32) p[2] << 8) | p[3]; }

    // The chunk inside an .fxp (FPCh: the plugin's own bytes), or 0 with why not
    size_t fxpChunk (const uint8* p, size_t n, const char* fxId, String& why)
    {
        if (n < 60 || std::memcmp (p, "CcnK", 4) != 0 || std::memcmp (p + 8, "FPCh", 4) != 0) { why = tr ("not a patch file holding the plugin's own sound (FPCh)"); return 0; }
        if (fxId != nullptr && std::memcmp (p + 16, fxId, 4) != 0) { why = tr ("another plugin's patch"); return 0; }
        const auto chunk = (size_t) be32 (p + 56);
        if (chunk == 0 || 60 + chunk > n) { why = tr ("cut short"); return 0; }
        return chunk;
    }
}

std::vector<FxpPatch> fxpPatchFilesFor (const PluginDescription& d)
{
    std::vector<FxpPatch> out;
    const auto wanted = squashed (d.name);
    std::set<String> seen;      // the same patch through a link (the pack's folder, linked where the plugin looks): once
    for (const auto& home : fxpHomes)
    {
        if (squashed (home.plugin) != wanted) continue;
        const bool odin = String (home.pattern) == "*.odin";
        for (const auto& root : home.folders())
        {
            if (! root.isDirectory()) continue;
            auto files = root.findChildFiles (File::findFiles, true, home.pattern);
            files.sort();
            for (const auto& f : files)
            {
                if (out.size() >= 5000) return out;
                if (odin)
                {
                    if (! odinFile (f)) continue;
                }
                else
                {
                    FileInputStream in (f);
                    uint8 head[60];
                    String why;
                    if (! in.openedOk() || in.read (head, 60) != 60 || fxpChunk (head, (size_t) f.getSize(), home.fxId, why) == 0) continue;
                }
                StringArray group;
                if (String (home.label).isNotEmpty()) group.add (home.label);
                for (const auto& part : StringArray::fromTokens (f.getParentDirectory().getRelativePathFrom (root), File::getSeparatorString(), {}))
                    if (part.isNotEmpty() && part != ".") group.add (part);
                if (! seen.insert (group.joinIntoString ("/") + "/" + f.getFileName()).second) continue;
                out.push_back ({ f, group });
            }
        }
    }
    return out;
}

Result fxpState (const File& f, const MemoryBlock& current, MemoryBlock& out)
{
    if (f.hasFileExtension ("odin")) return odinState (f, current, out);
    if (f.getSize() > 64 * 1024 * 1024) return Result::fail (tr ("{file} is too big to be a patch.", { { "file", f.getFileName() } }));
    MemoryBlock data;
    if (! f.loadFileAsData (data)) return Result::fail (tr ("Could not read {file}", { { "file", f.getFullPathName() } }));
    String why;
    const auto chunk = fxpChunk (static_cast<const uint8*> (data.getData()), data.getSize(), nullptr, why);
    if (chunk == 0) return Result::fail (f.getFileName() + ": " + why + ".");
    const auto* sound = static_cast<const uint8*> (data.getData()) + 60;
    /* OB-Xf's patch holds its sound's settings on its <OB-Xf> element; the
       plugin keeps them on a <program> inside that, beside what else it
       keeps. So the patch's settings go onto the program it has now. */
    if (auto patch = AudioProcessor::getXmlFromBinary (sound, (int) chunk); patch != nullptr && patch->hasTagName ("OB-Xf") && patch->getChildByName ("program") == nullptr)
    {
        auto now = soundXml (current);
        auto* program = now != nullptr && now->hasTagName ("OB-Xf") ? now->getChildByName ("program") : nullptr;
        if (program == nullptr) return Result::fail (tr ("This plugin does not keep its sound as OB-Xf does."));
        auto* made = new XmlElement ("program");
        for (int i = 0; i < patch->getNumAttributes(); ++i)
            if (patch->getAttributeName (i) != "ob-xf_version")
                made->setAttribute (patch->getAttributeName (i), patch->getAttributeValue (i));
        now->replaceChildElement (program, made);
        return xmlSoundToState (*now, current, out);
    }
    return rawSoundToState (sound, chunk, current, out);
}

//==============================================================================
// Dexed: DX7 cartridges
//==============================================================================
namespace
{
    constexpr int kDx7Cartridge = 4104;         // F0 43 0n 09 20 00, 32 x 128 packed voices, checksum, F7

    // A cartridge may carry more after its 32 voices (a DX7II's supplement dump): Dexed takes the first bank.
    constexpr int64 kDx7FileMax = 256 * 1024;

    bool dx7Cartridge (const MemoryBlock& b)
    {
        if (b.getSize() < (size_t) kDx7Cartridge) return false;
        const auto* d = static_cast<const uint8*> (b.getData());
        return d[0] == 0xf0 && d[1] == 0x43 && (d[2] & 0xf0) == 0 && d[3] == 0x09 && d[4] == 0x20 && d[5] == 0x00 && d[kDx7Cartridge - 1] == 0xf7;
    }

    Array<File> dexedCartridgeFolders()
    {
        Array<File> out;
        // StageRig Plugins' own (StageRig Sounds): Yamaha's factory and VRC cartridges, in the user's install or the package's
        for (const auto& pack : { File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/stagerig/StageRig Plugins"),
                                  File ("/usr/lib/stagerig/StageRig Plugins") })
            out.add (pack.getChildFile ("DX7 cartridges"));
        // Dexed's own on Linux: $XDG_DATA_HOME, else ~/.local/share (Dexed's resolvAppDir), not JUCE's ~/.config.
        const auto xdgData = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
        const File dataHome = File::isAbsolutePath (xdgData) ? File (xdgData)
                                                             : File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share");
        out.add (dataHome.getChildFile ("DigitalSuburban/Dexed/Cartridges"));
        for (const auto& drive : wineDrives())
            for (const auto& user : drive.getChildFile ("users").findChildFiles (File::findDirectories, false))
                out.addIfNotAlreadyThere (user.getChildFile ("AppData/Roaming/DigitalSuburban/Dexed/Cartridges"));
        // A folder that is a link to another one listed is read once.
        Array<File> once;
        StringArray seen;
        for (const auto& f : out)
            if (! seen.contains (f.getLinkedTarget().getFullPathName()))
            {
                seen.add (f.getLinkedTarget().getFullPathName());
                once.add (f);
            }
        return once;
    }
}

bool dexedCartridgeNames (const File& f, StringArray& names)
{
    names.clear();
    MemoryBlock b;
    if (f.getSize() < kDx7Cartridge || f.getSize() > kDx7FileMax || ! f.loadFileAsData (b) || ! dx7Cartridge (b)) return false;
    const auto* d = static_cast<const uint8*> (b.getData());
    for (int v = 0; v < 32; ++v)
    {
        String name;
        for (int c = 118; c < 128; ++c)
        {
            const auto ch = d[6 + v * 128 + c] & 0x7f;
            name << (ch >= 32 && ch < 127 ? String::charToString ((juce_wchar) ch) : String (" "));
        }
        names.add (name.trim().isNotEmpty() ? name.trim() : "Voice " + String (v + 1));
    }
    return true;
}

std::vector<DexedVoice> dexedVoicesFor (const PluginDescription& d)
{
    std::vector<DexedVoice> out;
    if (plainWords (d.name) != "dexed") return out;
    for (const auto& root : dexedCartridgeFolders())
    {
        if (! root.isDirectory()) continue;
        auto files = root.findChildFiles (File::findFiles, true, "*.syx;*.SYX");
        files.sort();
        for (const auto& f : files)
        {
            if (out.size() >= 200000) return out;    // as for NKS: a whole DX7 archive is some 70,000 voices
            StringArray names;
            if (! dexedCartridgeNames (f, names)) continue;
            StringArray group { "DX7 cartridges" };
            for (const auto& part : StringArray::fromTokens (f.getParentDirectory().getRelativePathFrom (root), File::getSeparatorString(), {}))
                if (part.isNotEmpty() && part != ".") group.add (part);
            group.add (f.getFileNameWithoutExtension());
            for (int v = 0; v < 32; ++v) out.push_back ({ f, v, names[v], group });
        }
    }
    return out;
}

Result dexedVoiceState (const File& f, int index, const MemoryBlock& current, MemoryBlock& out)
{
    MemoryBlock b;
    if (f.getSize() < kDx7Cartridge || f.getSize() > kDx7FileMax || ! f.loadFileAsData (b) || ! dx7Cartridge (b))
        return Result::fail (tr ("{file} is not a DX7 cartridge (a 32-voice bulk dump, 4104 bytes).", { { "file", f.getFileName() } }));
    b.setSize ((size_t) kDx7Cartridge);     // the first bank; Dexed's state holds one
    /* Dexed's 1.0 state, which every Dexed since reads (1.1 through its legacy
       loader): the cartridge as a binary attribute (JUCE spells those
       "base64:<name>"), and the voice to take from it. No edited voice, so
       the voice is the cartridge's own. */
    XmlElement state ("dexedState");
    state.setAttribute ("currentProgram", jlimit (0, 31, index));
    state.createNewChildElement ("dexedBlob")->setAttribute ("base64:sysex", b.toBase64Encoding());
    MemoryBlock raw;
    AudioProcessor::copyXmlToBinary (state, raw);
    return rawSoundToState (static_cast<const uint8*> (raw.getData()), raw.getSize(), current, out);
}

//==============================================================================
// WJ-8000: Korg DW-8000 banks
//==============================================================================
namespace
{
    constexpr int kDw8kPatches = 64, kDw8kParams = 51;
    constexpr int64 kDw8kFileMax = 64 * 1024;
    using Dw8kBank = std::array<std::array<uint8, kDw8kParams>, kDw8kPatches>;

    // WJ-8000's blank patch, DW8000Patch::makeInit(): a slot holding it is INIT.
    constexpr std::array<uint8, kDw8kParams> kDw8kInit {
        0x01, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0x00,
        0x00, 0x00, 0x14, 0x05, 0x0f, 0x14, 0x0a, 0x0f, 0x0a, 0x03, 0x03, 0x0f, 0x19, 0x0a, 0x14, 0x0c, 0x03,
        0x00, 0x0a, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

    /* The 64 Data Dumps (F0 42 3n 03 40 <51 bytes> F7) of a bank file, in any
       layout: the hardware's, with a program change and a write request around
       each, or the dumps alone. Exactly 64, or it is no bank. */
    bool dw8000Bank (const File& f, Dw8kBank& bank)
    {
        MemoryBlock b;
        if (f.getSize() < kDw8kPatches * 57 || f.getSize() > kDw8kFileMax || ! f.loadFileAsData (b)) return false;
        const auto* d = static_cast<const uint8*> (b.getData());
        const size_t n = b.getSize();
        int found = 0;
        for (size_t i = 0; i + 57 <= n; ++i)
        {
            if (d[i] != 0xf0) continue;
            if (d[i + 1] == 0x42 && (d[i + 2] & 0xf0) == 0x30 && d[i + 3] == 0x03 && d[i + 4] == 0x40 && d[i + 56] == 0xf7
                && std::all_of (d + i + 5, d + i + 56, [] (uint8 v) { return v < 0x80; }))
            {
                if (found == kDw8kPatches) return false;
                std::copy (d + i + 5, d + i + 56, bank[(size_t) found++].begin());
                i += 56;
            }
        }
        return found == kDw8kPatches;
    }

    String dw8000SlotName (int index) { return String (index / 8 + 1) + String (index % 8 + 1); }

    File dw8000BankFolder()
    {
        const auto xdgData = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
        const File dataHome = File::isAbsolutePath (xdgData) ? File (xdgData)
                                                             : File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share");
        return dataHome.getChildFile ("stagerig/DW-8000 banks");
    }
}

std::vector<DexedVoice> dw8000PatchesFor (const PluginDescription& d)
{
    std::vector<DexedVoice> out;
    if (plainWords (d.name) != "wj 8000") return out;
    const auto root = dw8000BankFolder();
    if (! root.isDirectory()) return out;
    auto files = root.findChildFiles (File::findFiles, true, "*.syx;*.SYX");
    files.sort();
    for (const auto& f : files)
    {
        if (out.size() >= 100000) break;
        Dw8kBank bank;
        if (! dw8000Bank (f, bank)) continue;
        StringArray group { "DW-8000 banks" };
        for (const auto& part : StringArray::fromTokens (f.getParentDirectory().getRelativePathFrom (root), File::getSeparatorString(), {}))
            if (part.isNotEmpty() && part != ".") group.add (part);
        group.add (f.getFileNameWithoutExtension());
        for (int p = 0; p < kDw8kPatches; ++p)
            out.push_back ({ f, p, bank[(size_t) p] == kDw8kInit ? String ("INIT") : f.getFileNameWithoutExtension() + " " + dw8000SlotName (p), group });
    }
    return out;
}

Result dw8000PatchState (const File& f, int index, const MemoryBlock& current, MemoryBlock& out)
{
    Dw8kBank bank;
    if (! dw8000Bank (f, bank))
        return Result::fail (tr ("{file} is not a DW-8000 bank (64 patch dumps).", { { "file", f.getFileName() } }));
    /* WJ-8000's state is its parameters ("DW8000State") and a "PresetBank" of 64
       slots, each its 51 patch bytes as hex; on loading it plays the bank's
       currentPreset. The state it has now is kept but for the bank, so its
       keyboard settings and delay bypass stay as they are. */
    std::unique_ptr<XmlElement> state;
    MemoryBlock raw;
    for (const auto* format : { "VST3", "LV2", "CLAP" })
        if (state == nullptr && rawSoundFromState (current, format, raw))
            state = AudioProcessor::getXmlFromBinary (raw.getData(), (int) raw.getSize());
    if (state == nullptr || ! state->hasTagName ("DW8000State"))
        state = std::make_unique<XmlElement> ("DW8000State");
    state->deleteAllChildElementsWithTagName ("PresetBank");
    auto* bankEl = state->createNewChildElement ("PresetBank");
    bankEl->setAttribute ("currentPreset", jlimit (0, kDw8kPatches - 1, index));
    for (int p = 0; p < kDw8kPatches; ++p)
    {
        auto* slot = bankEl->createNewChildElement ("Preset");
        slot->setAttribute ("index", p);
        slot->setAttribute ("name", bank[(size_t) p] == kDw8kInit ? String ("INIT") : dw8000SlotName (p));
        StringArray hex;
        for (auto v : bank[(size_t) p]) hex.add (String::toHexString ((int) v).paddedLeft ('0', 2));
        slot->setAttribute ("data", hex.joinIntoString (" "));
    }
    MemoryBlock made;
    AudioProcessor::copyXmlToBinary (*state, made);
    return rawSoundToState (static_cast<const uint8*> (made.getData()), made.getSize(), current, out);
}

int NksPreset::matches (const PluginDescription& d) const
{
    return nksNameMatch (d, product, pluginName, vendor, pluginVendor);
}

String NksPreset::pagesKey() const
{
    String key;
    for (const auto& p : pages)
    {
        key << p.name << '|';
        for (const auto& k : p.knobs) key << k.paramId << '=' << k.label << ';';
        key << '\n';
    }
    return key;
}

ControlMap controlMapFromNks (const NksPreset& nks, const PluginDescription& d, const ParamInfoList& params)
{
    ControlMap m;
    m.name = d.name;
    m.pluginName = d.name;
    m.pluginManufacturer = d.manufacturerName;
    m.author = nks.vendor;
    m.notes = "From " + (nks.vendor.isNotEmpty() ? nks.vendor + "'s" : String ("the maker's")) + " NKS presets.";
    const bool sameKind = d.pluginFormatName == (nks.vst3Ids ? "VST3" : "VST");

    // The maker's name for a knob, with its section and without: "Filter Env: Attack", "Attack".
    auto fits = [] (const ParamInfo& p, const ControlKnob& k)
    {
        return sameKnobName (p.name, k.label) || (k.paramName.isNotEmpty() && sameKnobName (p.name, k.paramName + " " + k.label));
    };
    auto atNumber = [&params] (const ControlKnob& k) -> const ParamInfo*
    {
        const auto n = k.paramId.getLargeIntValue();
        return n >= 0 && n < (int64) params.size() && k.paramId.containsOnly ("0123456789") ? &params[(size_t) n] : nullptr;
    };

    /* VST2 numbers on another kind of plugin: some plugins keep them in their
       VST3 version (the parameter there is the one the maker meant, whatever
       it is called now), some do not. Kept if most of them land on a
       parameter with a name like the maker's. */
    bool numbersHold = false;
    if (! sameKind)
    {
        int asked = 0, landed = 0;
        for (const auto& np : nks.pages)
            for (const auto& k : np.knobs)
                if (k.paramId.isNotEmpty())
                {
                    ++asked;
                    if (const auto* p = atNumber (k); p != nullptr && fits (*p, k)) ++landed;
                }
        numbersHold = landed >= 2 && landed * 3 >= asked * 2;
    }

    /* By name: the same name, or the section and name, first; then a name
       like it, but only one -- "Attack" could be any envelope's. */
    auto byName = [&] (const ControlKnob& k) -> const ParamInfo*
    {
        const auto withSection = k.paramName.isNotEmpty() ? k.paramName + ": " + k.label : String();
        for (const auto& p : params)
            if (p.name.equalsIgnoreCase (k.label) || (withSection.isNotEmpty() && p.name.equalsIgnoreCase (withSection))) return &p;
        for (int pass = 0; pass < 2; ++pass)
        {
            if (pass == 0 && k.paramName.isEmpty()) continue;
            const auto wanted = pass == 0 ? k.paramName + " " + k.label : k.label;
            const ParamInfo* only = nullptr;
            int count = 0;
            for (const auto& p : params)
                if (p.midiController < 0 && sameKnobName (p.name, wanted)) { only = &p; ++count; }
            if (count == 1) return only;
        }
        return nullptr;
    };

    for (const auto& np : nks.pages)
    {
        ControlPage page;
        page.name = np.name;
        bool any = false;
        for (const auto& nk : np.knobs)
        {
            const ParamInfo* found = nullptr;
            if (nk.paramId.isNotEmpty())
            {
                if (sameKind)
                {
                    for (const auto& p : params) if (p.id == nk.paramId) { found = &p; break; }
                }
                else if (numbersHold) found = atNumber (nk);
                if (found == nullptr) found = byName (nk);
            }
            ControlKnob k;
            if (found != nullptr)
            {
                k = { found->id, found->name, nk.label.equalsIgnoreCase (found->name) ? String() : nk.label };
                any = true;
            }
            page.knobs.push_back (k);
        }
        while (! page.knobs.empty() && page.knobs.back().isEmpty()) page.knobs.pop_back();
        if (any) m.pages.push_back (std::move (page));
    }
    return m;
}

Array<File> ControlMapLibrary::defaultNksFolders()
{
    Array<File> folders;
    auto addWindowsTree = [&folders] (const File& drive)
    {
        for (const char* sub : { "Program Files", "Program Files (x86)", "ProgramData", "users", "Users" })
            if (const auto f = drive.getChildFile (sub); f.isDirectory()) folders.addIfNotAlreadyThere (f);
    };
   #if JUCE_LINUX || JUCE_BSD
    for (const auto& c : wineDrives()) addWindowsTree (c);
   #elif JUCE_WINDOWS
    addWindowsTree (File ("C:\\"));
   #elif JUCE_MAC
    for (const auto& f : { File ("/Library/Application Support"), File ("/Users/Shared"),
                           File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Application Support") })
        if (f.isDirectory()) folders.add (f);
   #endif
    return folders;
}

void ControlMapLibrary::startNksSearch (const Array<File>& folders)
{
    if (nksThread.joinable()) return;
    nksThread = std::thread ([this, folders]
    {
        // The presets by folder: a plugin keeps its presets together, and they mostly share their pages.
        std::map<String, Array<File>> byFolder;
        std::vector<File> every;      // every preset: the plugins' sounds
        int seen = 0;
        /* One folder at a time, so a stop (StageRig quitting) is seen within
           one folder's listing however big the tree; symlinks are not followed. */
        std::vector<File> toWalk (folders.begin(), folders.end());
        while (! toWalk.empty() && ! nksStop.load() && seen <= 200000)
        {
            const File dir = toWalk.back();
            toWalk.pop_back();
            if (dir.isSymbolicLink()) continue;
            for (const auto& child : dir.findChildFiles (File::findFilesAndDirectories | File::ignoreHiddenFiles, false))
            {
                if (child.isSymbolicLink()) continue;
                if (child.isDirectory()) { if (toWalk.size() < 100000) toWalk.push_back (child); continue; }
                if (! child.hasFileExtension (".nksf") || ++seen > 200000) continue;
                every.push_back (child);
                auto& list = byFolder[dir.getFullPathName()];
                if (list.size() < 16) list.add (child);
            }
        }
        std::vector<NksPreset> found;
        for (const auto& [dir, files] : byFolder)
        {
            if (nksStop.load()) break;
            std::map<String, std::pair<int, NksPreset>> kinds;
            for (const auto& f : files)
            {
                NksPreset n;
                if (NksPreset::read (f, n).failed()) continue;
                auto& k = kinds[n.pagesKey()];
                if (k.first++ == 0) k.second = std::move (n);
            }
            const std::pair<int, NksPreset>* most = nullptr;
            for (const auto& [key, k] : kinds) if (most == nullptr || k.first > most->first) most = &k;
            if (most != nullptr) found.push_back (most->second);
        }
        std::vector<NksSound> soundList;
        soundList.reserve (every.size());
        for (const auto& f : every)
        {
            if (nksStop.load()) break;
            NksSound sd;
            if (NksSound::read (f, sd).wasOk()) soundList.push_back (std::move (sd));
        }
        nks = std::move (found);
        sounds = std::move (soundList);
        ++nksGeneration;
    });
}

const NksPreset* ControlMapLibrary::findNks (const PluginDescription& d) const
{
    if (nksGeneration.load() == 0) return nullptr;
    const NksPreset* best = nullptr;
    int bestScore = 0;
    for (const auto& n : nks)
        if (const int s = n.matches (d); s > bestScore) { best = &n; bestScore = s; }
    return best;
}

const NksPreset* ControlMapLibrary::nksOfFile (const String& path) const
{
    if (path.isEmpty()) return nullptr;
    auto it = nksFiles.find (path);
    if (it == nksFiles.end())
    {
        NksPreset p;
        if (NksPreset::read (File (path), p).failed()) p.pages.clear();
        it = nksFiles.emplace (path, std::move (p)).first;
    }
    return it->second.pages.empty() ? nullptr : &it->second;
}

std::vector<NksSound> ControlMapLibrary::soundsFor (const PluginDescription& d) const
{
    std::vector<NksSound> out;
    if (nksGeneration.load() == 0) return out;
    // The surest match only: "Super 8 R2" names Super 8, but not when another library names it outright.
    int best = 0;
    for (const auto& s : sounds) best = jmax (best, s.matches (d));
    if (best == 0) return out;
    for (const auto& s : sounds) if (s.matches (d) == best) out.push_back (s);
    std::sort (out.begin(), out.end(), [] (const NksSound& a, const NksSound& b)
    {
        if (const int c = a.bank.compareNatural (b.bank); c != 0) return c < 0;
        return a.name.compareNatural (b.name) < 0;
    });
    return out;
}

bool ControlMapLibrary::waitForNks (int ms) const
{
    const auto until = Time::getMillisecondCounter() + (uint32) ms;
    while (nksGeneration.load() == 0 && nksThread.joinable() && Time::getMillisecondCounter() < until) Thread::sleep (20);
    return nksGeneration.load() > 0;
}

ControlMapLibrary::~ControlMapLibrary()
{
    nksStop = true;
    if (nksThread.joinable()) nksThread.join();
}

} // namespace perf
