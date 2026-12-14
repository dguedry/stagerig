#include "NotationPaint.h"
#include "Notation.h"

#include <juce_gui_basics/juce_gui_basics.h>     // Drawable::parseSVGPath

#include <map>

using namespace juce;

namespace perf
{

namespace
{
    /* "translate(1627, 2779) scale(0.72, 0.72)": the first named is applied last. */
    AffineTransform transformFrom (const String& text)
    {
        auto result = AffineTransform();
        auto rest = text.trim();
        while (rest.isNotEmpty())
        {
            const auto name = rest.upToFirstOccurrenceOf ("(", false, false).trim();
            const auto args = StringArray::fromTokens (rest.fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false), ", ", {});
            StringArray a;
            for (const auto& s : args) if (s.isNotEmpty()) a.add (s);
            rest = rest.fromFirstOccurrenceOf (")", false, false).trim();
            const auto n = [&a] (int i, float otherwise) { return i < a.size() ? a[i].getFloatValue() : otherwise; };

            auto one = AffineTransform();
            if (name == "translate")    one = AffineTransform::translation (n (0, 0.0f), n (1, 0.0f));
            else if (name == "scale")   one = AffineTransform::scale (n (0, 1.0f), n (1, n (0, 1.0f)));
            else if (name == "rotate")  one = AffineTransform::rotation (degreesToRadians (n (0, 0.0f)), n (1, 0.0f), n (2, 0.0f));
            else if (name == "matrix")  one = AffineTransform (n (0, 1.0f), n (2, 0.0f), n (4, 0.0f), n (1, 0.0f), n (3, 1.0f), n (5, 0.0f));
            else if (name.isEmpty())    break;
            result = one.followedBy (result);
        }
        return result;
    }

    Rectangle<float> viewBoxOf (const XmlElement& e)
    {
        const auto v = StringArray::fromTokens (e.getStringAttribute ("viewBox"), ", ", {});
        return v.size() == 4 ? Rectangle<float> (v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue(), v[3].getFloatValue()) : Rectangle<float>();
    }

    /* The music font's outlines, for the signs that stand inside text (the
       flat of "Bb", the note of a tempo mark): one file a sign, named by its
       code, with how far each moves the pen in the font's own list. */
    struct MusicFont
    {
        explicit MusicFont (const String& family) : folder (notationFontFolder().getChildFile (family))
        {
            if (auto list = parseXML (notationFontFolder().getChildFile (family + ".xml")))
            {
                unitsPerEm = jmax (1.0f, (float) list->getDoubleAttribute ("units-per-em", 1000.0));
                for (auto* g : list->getChildWithTagNameIterator ("g"))
                    advances[g->getStringAttribute ("c").getHexValue32()] = (float) g->getDoubleAttribute ("h-a-x");
            }
        }

        bool there() const      { return folder.isDirectory(); }

        const Path& outline (juce_wchar code)
        {
            if (auto it = outlines.find (code); it != outlines.end()) return it->second;
            Path p;
            if (auto sign = parseXML (folder.getChildFile (String::toHexString ((int) code).toUpperCase() + ".xml")))
                for (auto* e : sign->getChildWithTagNameIterator ("path"))
                    p.addPath (Drawable::parseSVGPath (e->getStringAttribute ("d")), transformFrom (e->getStringAttribute ("transform")));
            return outlines[code] = p;
        }

        float advance (juce_wchar code) const
        {
            const auto it = advances.find ((int) code);
            return it != advances.end() ? it->second : 0.0f;
        }

        File folder;
        float unitsPerEm = 1000.0f;
        std::map<int, float> advances;
        std::map<juce_wchar, Path> outlines;
    };

    struct TextStyle
    {
        float size = 0.0f;
        bool italic = false, bold = false;
        String family;          // empty: the page's text font
        Colour fill { Colours::black };     // what shapes and letters are filled with, handed down (a tab's grey lines and red bar numbers)
    };

    // "#a0a0a0", "#000": a colour as SVG writes it. Anything else is black.
    Colour colourFrom (const String& text)
    {
        const auto h = text.trim().fromFirstOccurrenceOf ("#", false, false);
        if (! text.trim().startsWithChar ('#') || ! h.containsOnly ("0123456789abcdefABCDEF")) return Colours::black;
        if (h.length() == 3) return Colour ((uint8) (h.substring (0, 1).getHexValue32() * 17), (uint8) (h.substring (1, 2).getHexValue32() * 17), (uint8) (h.substring (2, 3).getHexValue32() * 17));
        if (h.length() == 6) return Colour ((uint32) (0xff000000u | (uint32) h.getHexValue32()));
        return Colours::black;
    }

    struct Painter
    {
        Graphics& g;
        std::map<String, const XmlElement*> named;      // what <use> refers to
        std::map<String, std::unique_ptr<MusicFont>> musicFonts;

        void findNamed (const XmlElement& e)
        {
            for (auto* c : e.getChildIterator())
            {
                if (c->hasAttribute ("id")) named[c->getStringAttribute ("id")] = c;
                if (c->hasTagName ("defs") || c->hasTagName ("g") || c->hasTagName ("svg")) findNamed (*c);
            }
        }

        MusicFont* musicFont (const String& family)
        {
            if (family.isEmpty() || family.containsIgnoreCase ("Times") || family.containsIgnoreCase ("serif")) return nullptr;
            auto& f = musicFonts[family];
            if (f == nullptr) f = std::make_unique<MusicFont> (family);
            return f->there() ? f.get() : nullptr;
        }

        void shape (const XmlElement& e, const Path& p, const AffineTransform& t, const TextStyle& style)
        {
            // Verovio's pages are one colour, and "none" the only other thing said; a tab's have a few.
            if (e.getStringAttribute ("fill") != "none")
            {
                g.setColour (style.fill);
                g.fillPath (p, t);
            }
            if (const auto w = (float) e.getDoubleAttribute ("stroke-width"); w > 0.0f && e.getStringAttribute ("stroke") != "none")
            {
                g.setColour (e.hasAttribute ("stroke") && e.getStringAttribute ("stroke") != "currentColor" ? colourFrom (e.getStringAttribute ("stroke")) : Colours::black);
                const bool round = e.getStringAttribute ("stroke-linecap") == "round";
                // JUCE moves the outline first and strokes it after, so the line's width has to be scaled by hand.
                const float scale = std::sqrt (std::abs (t.getDeterminant()));
                g.strokePath (p, PathStrokeType (w * scale, e.getStringAttribute ("stroke-linejoin") == "round" ? PathStrokeType::curved : PathStrokeType::mitered,
                                                 round ? PathStrokeType::rounded : PathStrokeType::butt), t);
            }
        }

        void draw (const XmlElement& e, AffineTransform t, TextStyle style, int depth = 0)
        {
            if (depth > 64 || e.isTextElement()) return;
            t = transformFrom (e.getStringAttribute ("transform")).followedBy (t);
            if (const auto fill = e.getStringAttribute ("fill"); fill.startsWithChar ('#')) style.fill = colourFrom (fill);

            /* The page's style sheet, in the three lines of it that change what is drawn. */
            const auto classes = StringArray::fromTokens (e.getStringAttribute ("class"), " ", {});
            if (classes.contains ("placeholder")) return;
            if (classes.contains ("ending") || classes.contains ("fing") || classes.contains ("reh") || classes.contains ("tempo")) style.bold = true;
            if (classes.contains ("dir") || classes.contains ("dynam") || classes.contains ("mNum")) style.italic = true;
            if (classes.contains ("label")) style.bold = false;

            if (e.hasTagName ("g"))
            {
                for (auto* c : e.getChildIterator()) draw (*c, t, style, depth + 1);
            }
            else if (e.hasTagName ("svg"))
            {
                // A drawing inside the drawing, in finer units: it fills the one around it.
                for (auto* c : e.getChildIterator()) draw (*c, t, style, depth + 1);
            }
            else if (e.hasTagName ("use"))
            {
                auto ref = e.getStringAttribute ("xlink:href", e.getStringAttribute ("href"));
                if (const auto it = named.find (ref.fromFirstOccurrenceOf ("#", false, false)); it != named.end())
                    for (auto* c : it->second->getChildIterator()) draw (*c, t, style, depth + 1);
            }
            else if (e.hasTagName ("path"))
            {
                shape (e, Drawable::parseSVGPath (e.getStringAttribute ("d")), t, style);
            }
            else if (e.hasTagName ("rect"))
            {
                Path p;
                p.addRectangle ((float) e.getDoubleAttribute ("x"), (float) e.getDoubleAttribute ("y"), (float) e.getDoubleAttribute ("width"), (float) e.getDoubleAttribute ("height"));
                shape (e, p, t, style);
            }
            else if (e.hasTagName ("ellipse") || e.hasTagName ("circle"))
            {
                const auto rx = (float) e.getDoubleAttribute (e.hasTagName ("circle") ? "r" : "rx"), ry = (float) e.getDoubleAttribute (e.hasTagName ("circle") ? "r" : "ry");
                Path p;
                p.addEllipse ((float) e.getDoubleAttribute ("cx") - rx, (float) e.getDoubleAttribute ("cy") - ry, rx * 2.0f, ry * 2.0f);
                shape (e, p, t, style);
            }
            else if (e.hasTagName ("polygon") || e.hasTagName ("polyline"))
            {
                const auto n = StringArray::fromTokens (e.getStringAttribute ("points"), ", ", {});
                Path p;
                for (int i = 0; i + 1 < n.size(); i += 2)
                    if (i == 0) p.startNewSubPath (n[i].getFloatValue(), n[i + 1].getFloatValue());
                    else        p.lineTo (n[i].getFloatValue(), n[i + 1].getFloatValue());
                if (e.hasTagName ("polygon")) p.closeSubPath();
                shape (e, p, t, style);
            }
            else if (e.hasTagName ("line"))
            {
                Path p;
                p.startNewSubPath ((float) e.getDoubleAttribute ("x1"), (float) e.getDoubleAttribute ("y1"));
                p.lineTo ((float) e.getDoubleAttribute ("x2"), (float) e.getDoubleAttribute ("y2"));
                shape (e, p, t, style);
            }
            else if (e.hasTagName ("text"))
            {
                std::vector<Line> lines;
                gather (e, style, "start", lines, 0);
                g.setColour (style.fill);
                for (const auto& l : lines) write (l, t);
            }
        }

        //----------------------------------------------------------------------
        // Text: runs of letters, each in its own size and face, set one after
        // another from where the line starts.
        struct Run  { String text; TextStyle style; };
        struct Line { float x = 0.0f, y = 0.0f; String anchor; std::vector<Run> runs; };

        void gather (const XmlElement& e, TextStyle style, String anchor, std::vector<Line>& lines, int depth)
        {
            if (depth > 32) return;
            if (e.isTextElement())
            {
                if (lines.empty()) lines.push_back ({ 0.0f, 0.0f, anchor, {} });
                if (style.size > 0.0f) lines.back().runs.push_back ({ e.getText(), style });     // text of no size is the gaps between the pieces
                return;
            }
            if (e.hasTagName ("title") || e.hasTagName ("desc")) return;

            if (e.hasAttribute ("font-size"))   style.size = e.getStringAttribute ("font-size").getFloatValue();
            if (e.hasAttribute ("font-family")) style.family = e.getStringAttribute ("font-family");
            if (e.hasAttribute ("font-style"))  style.italic = e.getStringAttribute ("font-style") != "normal";
            if (e.hasAttribute ("font-weight")) style.bold = e.getStringAttribute ("font-weight") != "normal";
            if (e.hasAttribute ("text-anchor")) anchor = e.getStringAttribute ("text-anchor");
            if (e.hasAttribute ("x") || e.hasAttribute ("y"))
            {
                const auto before = lines.empty() ? Line() : lines.back();
                lines.push_back ({ e.hasAttribute ("x") ? (float) e.getDoubleAttribute ("x") : before.x,
                                   e.hasAttribute ("y") ? (float) e.getDoubleAttribute ("y") : before.y, anchor, {} });
            }
            else if (! lines.empty() && lines.back().runs.empty())
                lines.back().anchor = anchor;

            for (auto* c : e.getChildIterator()) gather (*c, style, anchor, lines, depth + 1);
        }

        static Font fontFor (const TextStyle& s)
        {
            // A tab's fret numbers are in a plain face ("Arial, sans-serif"); everything else on these pages has serifs.
            const bool plain = s.family.containsIgnoreCase ("sans") || s.family.containsIgnoreCase ("Arial");
            return Font (FontOptions().withName (plain ? Font::getDefaultSansSerifFontName() : Font::getDefaultSerifFontName())
                                      .withStyle (s.bold ? (s.italic ? "Bold Italic" : "Bold") : (s.italic ? "Italic" : "Regular"))
                                      .withPointHeight (s.size));
        }

        float widthOf (const Run& r)
        {
            if (auto* music = musicFont (r.style.family))
            {
                float w = 0.0f;
                for (auto c = r.text.getCharPointer(); ! c.isEmpty();) w += music->advance (c.getAndAdvance()) * r.style.size / music->unitsPerEm;
                return w;
            }
            return GlyphArrangement::getStringWidth (fontFor (r.style), r.text);
        }

        void write (const Line& line, const AffineTransform& t)
        {
            float total = 0.0f;
            for (const auto& r : line.runs) total += widthOf (r);
            float x = line.x - (line.anchor == "middle" ? total * 0.5f : line.anchor == "end" ? total : 0.0f);

            for (const auto& r : line.runs)
            {
                if (auto* music = musicFont (r.style.family))
                {
                    const float scale = r.style.size / music->unitsPerEm;
                    for (auto c = r.text.getCharPointer(); ! c.isEmpty();)
                    {
                        const auto code = c.getAndAdvance();
                        g.fillPath (music->outline (code), AffineTransform::scale (scale).translated (x, line.y).followedBy (t));
                        x += music->advance (code) * scale;
                    }
                }
                else
                {
                    GlyphArrangement ga;
                    ga.addLineOfText (fontFor (r.style), r.text, x, line.y);
                    ga.draw (g, t);
                    x += widthOf (r);
                }
            }
        }
    };
}

Image notationPageImage (const File& svgPage, int width)
{
    const auto page = parseXML (svgPage);
    if (page == nullptr || ! page->hasTagName ("svg") || width <= 0) return {};

    // The page's size is its view box; the drawing inside it has finer units of its own.
    const auto outer = viewBoxOf (*page);
    if (outer.getWidth() <= 0.0f || outer.getHeight() <= 0.0f) return {};
    const float toPixels = (float) width / outer.getWidth();

    Image image (Image::RGB, width, jmax (1, roundToInt (outer.getHeight() * toPixels)), false);
    Graphics g (image);
    g.fillAll (Colours::white);
    g.setColour (Colours::black);

    Painter painter { g, {}, {} };
    painter.findNamed (*page);

    for (auto* c : page->getChildIterator())
    {
        if (c->hasTagName ("defs") || c->hasTagName ("style") || c->hasTagName ("desc")) continue;
        auto t = AffineTransform::scale (toPixels);
        if (c->hasTagName ("svg"))
            if (const auto inner = viewBoxOf (*c); inner.getWidth() > 0.0f)
                t = AffineTransform::translation (-inner.getX(), -inner.getY()).scaled (outer.getWidth() / inner.getWidth()).followedBy (t);
        painter.draw (*c, t, {});
    }
    return image;
}

} // namespace perf
