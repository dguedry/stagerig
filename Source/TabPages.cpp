#include "TabPages.h"
#include "BinaryData.h"

#include <juce_graphics/juce_graphics.h>

#include <map>

using namespace juce;

namespace perf
{

namespace
{
    String num (double v)
    {
        auto s = String (v, 2);
        if (s.containsChar ('.')) { s = s.trimCharactersAtEnd ("0"); s = s.trimCharactersAtEnd ("."); }
        return s == "-0" ? String ("0") : s;
    }

    String escaped (const String& text)
    {
        return text.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
    }

    /* One sign of the music font: its outline at 1000 units to the em, y downwards from the baseline, as an SVG path,
       and how far it moves the pen. */
    struct Sign { String d; float advance = 0.0f; };

    /* Bravura, read once. Outlines are asked of it from the drawing thread, one drawing at a time. */
    struct MusicSigns
    {
        MusicSigns() : face (Typeface::createSystemTypefaceFor (BinaryData::Bravura_otf, (size_t) BinaryData::Bravura_otfSize)) {}

        const Sign& sign (juce_wchar code)
        {
            const ScopedLock sl (lock);
            if (auto it = signs.find (code); it != signs.end()) return it->second;
            Sign s;
            if (face != nullptr)
            {
                const Font font (FontOptions (face).withPointHeight (1000.0f));
                const auto text = String::charToString (code);
                GlyphArrangement ga;
                ga.addLineOfText (font, text, 0.0f, 0.0f);
                Path p;
                ga.createPath (p);
                s.advance = GlyphArrangement::getStringWidth (font, text);

                String d;
                for (Path::Iterator i (p); i.next();)
                {
                    switch (i.elementType)
                    {
                        case Path::Iterator::startNewSubPath: d << "M" << num (i.x1) << " " << num (i.y1); break;
                        case Path::Iterator::lineTo:          d << "L" << num (i.x1) << " " << num (i.y1); break;
                        case Path::Iterator::quadraticTo:     d << "Q" << num (i.x1) << " " << num (i.y1) << " " << num (i.x2) << " " << num (i.y2); break;
                        case Path::Iterator::cubicTo:         d << "C" << num (i.x1) << " " << num (i.y1) << " " << num (i.x2) << " " << num (i.y2) << " " << num (i.x3) << " " << num (i.y3); break;
                        case Path::Iterator::closePath:       d << "Z"; break;
                    }
                }
                s.d = d;
            }
            return signs[code] = s;
        }

        Typeface::Ptr face;
        CriticalSection lock;
        std::map<juce_wchar, Sign> signs;
    };

    MusicSigns& musicSigns()    { static MusicSigns m; return m; }

    /* "stroke: none; font:italic 12px Georgia, serif; dominant-baseline: hanging" -> its parts by name. */
    StringPairArray styleOf (const XmlElement& e)
    {
        StringPairArray out;
        for (const auto& piece : StringArray::fromTokens (e.getStringAttribute ("style"), ";", {}))
            if (piece.containsChar (':'))
                out.set (piece.upToFirstOccurrenceOf (":", false, false).trim(), piece.fromFirstOccurrenceOf (":", false, false).trim());
        return out;
    }

    /* A page being written: what is drawn on it, and the signs it uses, each defined once. */
    struct Page
    {
        String body;
        std::map<juce_wchar, bool> used;
        double height = 0.0;
    };

    struct Writer
    {
        Page& page;
        double glyphSize;

        static String fillOf (const XmlElement& e)
        {
            const auto f = e.getStringAttribute ("fill");
            return f.isNotEmpty() && f != "#000000" && f != "#000" ? " fill=\"" + escaped (f) + "\"" : String();
        }

        void write (const XmlElement& e, bool signs, int depth = 0)
        {
            if (depth > 48 || e.isTextElement()) return;

            if (e.hasTagName ("svg"))
            {
                for (auto* c : e.getChildIterator()) write (*c, signs, depth + 1);
            }
            else if (e.hasTagName ("g"))
            {
                const auto t = e.getStringAttribute ("transform");
                page.body << "<g" << (t.isNotEmpty() ? " transform=\"" + escaped (t) + "\"" : String()) << ">";
                // class "at": what is inside is set in the music font.
                const bool music = signs || StringArray::fromTokens (e.getStringAttribute ("class"), " ", {}).contains ("at");
                for (auto* c : e.getChildIterator()) write (*c, music, depth + 1);
                page.body << "</g>\n";
            }
            else if (e.hasTagName ("rect"))
            {
                page.body << "<rect x=\"" << num (e.getDoubleAttribute ("x")) << "\" y=\"" << num (e.getDoubleAttribute ("y"))
                          << "\" width=\"" << num (e.getDoubleAttribute ("width")) << "\" height=\"" << num (e.getDoubleAttribute ("height")) << "\"" << fillOf (e) << "/>";
            }
            else if (e.hasTagName ("path"))
            {
                const auto style = styleOf (e);
                const bool filled = style["fill"] != "none" && e.getStringAttribute ("fill") != "none";
                const auto stroke = e.getStringAttribute ("stroke", style["stroke"]);
                page.body << "<path d=\"" << escaped (e.getStringAttribute ("d").trim()) << "\"" << (filled ? fillOf (e) : String (" fill=\"none\""));
                if (stroke.isNotEmpty() && stroke != "none")
                    page.body << " stroke=\"" << escaped (stroke) << "\" stroke-width=\"" << num (e.hasAttribute ("stroke-width") ? e.getDoubleAttribute ("stroke-width") : 1.0) << "\"";
                page.body << "/>";
            }
            else if (e.hasTagName ("text"))
            {
                if (signs) writeSigns (e); else writeText (e);
            }
        }

        /* Music signs: each an outline, used by reference, at the font's size here. */
        void writeSigns (const XmlElement& e)
        {
            const auto style = styleOf (e);
            double size = glyphSize;
            if (const auto s = style["font-size"]; s.endsWithChar ('%'))  size *= s.getDoubleValue() / 100.0;
            else if (s.endsWith ("px"))                                   size = s.getDoubleValue();
            const double scale = size / 1000.0;

            const auto text = e.getAllSubText();
            double total = 0.0;
            for (auto c = text.getCharPointer(); ! c.isEmpty();) total += musicSigns().sign (c.getAndAdvance()).advance * scale;
            const auto anchor = e.getStringAttribute ("text-anchor");
            double x = e.getDoubleAttribute ("x") - (anchor == "middle" ? total * 0.5 : anchor == "end" ? total : 0.0);
            const double y = e.getDoubleAttribute ("y");

            for (auto c = text.getCharPointer(); ! c.isEmpty();)
            {
                const auto code = c.getAndAdvance();
                const auto& s = musicSigns().sign (code);
                if (s.d.isNotEmpty())
                {
                    page.used[code] = true;
                    const auto ref = "#s" + String::toHexString ((int) code);
                    page.body << "<use href=\"" << ref << "\" xlink:href=\"" << ref << "\" transform=\"translate(" << num (x) << " " << num (y) << ") scale(" << String (scale, 4) << ")\"" << fillOf (e) << "/>";
                }
                x += s.advance * scale;
            }
        }

        /* Words and fret numbers: the font's parts as plain attributes, and the line they stand on made the ordinary
           one -- alphaTab names others (the top of the letters, their middle), which the chart window's painter does
           not know, and browsers place a little differently from each other. */
        void writeText (const XmlElement& e)
        {
            const auto style = styleOf (e);
            const auto font = style["font"];            // "italic bold 12px Georgia, serif"
            const auto words = StringArray::fromTokens (font.upToFirstOccurrenceOf (",", false, false), " ", {});
            double size = 12.0;
            bool italic = false, bold = false, serif = true;
            for (const auto& w : words)
            {
                if (w == "italic") italic = true;
                else if (w == "bold") bold = true;
                else if (w.endsWith ("px")) size = w.getDoubleValue();
            }
            serif = ! (font.containsIgnoreCase ("Arial") || font.containsIgnoreCase ("sans"));

            double y = e.getDoubleAttribute ("y");
            const auto line = style["dominant-baseline"];
            if (line == "hanging")          y += size * 0.73;
            else if (line == "middle")      y += size * 0.27;
            else if (line == "ideographic") y -= size * 0.21;
            else if (line == "top" || line == "text-before-edge") y += size * 0.9;
            else if (line == "bottom" || line == "text-after-edge") y -= size * 0.21;

            const auto anchor = e.getStringAttribute ("text-anchor");
            page.body << "<text x=\"" << num (e.getDoubleAttribute ("x")) << "\" y=\"" << num (y) << "\" font-family=\"" << (serif ? "Georgia, serif" : "Arial, sans-serif")
                      << "\" font-size=\"" << num (size) << "\"" << (italic ? " font-style=\"italic\"" : "") << (bold ? " font-weight=\"bold\"" : "")
                      << (anchor.isNotEmpty() && anchor != "start" ? " text-anchor=\"" + escaped (anchor) + "\"" : String()) << fillOf (e)
                      << ">" << escaped (e.getAllSubText()) << "</text>";
        }
    };

    String finished (const Page& page, double width)
    {
        String svg;
        svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 " << num (width) << " " << num (page.height)
            << "\" width=\"" << num (width) << "\" height=\"" << num (page.height) << "\">\n<defs>\n";
        for (const auto& [code, yes] : page.used)
            svg << "<g id=\"s" << String::toHexString ((int) code) << "\"><path d=\"" << musicSigns().sign (code).d << "\"/></g>\n";
        svg << "</defs>\n<rect x=\"0\" y=\"0\" width=\"" << num (width) << "\" height=\"" << num (page.height) << "\" fill=\"#ffffff\"/>\n" << page.body << "</svg>\n";
        return svg;
    }
}

std::vector<String> tabPagesFrom (const var& part, double glyphSize)
{
    std::vector<String> out;
    const auto* pieces = part["pieces"].getArray();
    if (pieces == nullptr) return out;
    if (! (glyphSize > 0.0)) glyphSize = 34.0;

    const double width = tabPageWidth, margin = 24.0;
    const double tall = width * 1840.0 / 1300.0;        // a page of written music's shape (NotationEngine.cpp)

    /* The pieces come top to bottom, sometimes several side by side at one height. Those that start level go on the
       same page; a page takes rows until the next would not fit. */
    Page page;
    double top = 0.0, shift = margin;                   // where this page starts in the strip
    bool any = false;
    const auto close = [&]
    {
        page.height = tall;
        out.push_back (finished (page, width));
        page = Page();
        any = false;
    };

    for (int i = 0; i < pieces->size(); ++i)
    {
        const auto& piece = pieces->getReference (i);
        const double x = piece["x"], y = piece["y"], h = piece["h"];
        if (any && (y - top) + h + margin * 2.0 > tall && y > top) { close(); }
        if (! any) { top = y; shift = margin; any = true; }

        if (const auto xml = parseXML (piece["svg"].toString()))
        {
            page.body << "<g transform=\"translate(" << num (x) << " " << num (y - top + shift) << ")\">\n";
            Writer { page, glyphSize }.write (*xml, false);
            page.body << "</g>\n";
        }
    }
    if (any) close();
    return out;
}

} // namespace perf
