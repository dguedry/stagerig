#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdlib>
#include <utility>
#include <vector>
#include "I18n.h"

/** The one palette, and the one way a dialog is opened. Every window and
    panel draws from here, so a dialog opened from the songs panel is the
    same grey as one opened from Options. */
namespace perf::theme
{
/* The colours every window draws from. Blue is for what you work -- buttons
   that are on, sliders, where typing goes. Amber is for what is live now --
   the program a keyboard is on, the song playing. They are variables, not
   constants, because the player chooses a look (Options): applyLook() sets
   them at the start, before any window is made, and changeLook() when
   another is chosen. The tablet page is given the same ones (RemoteServer.cpp). */
struct Look
{
    juce::String name;
    juce::Colour bgDark,      // the window's ground
                 bgPanel,     // a panel on it, and every dialog
                 bgRow,       // a row on a panel
                 bgRaised,    // a button, a box to type in
                 bgPane,      // the songs pane, set into the ground rather than raised from it
                 bgPaneRow,
                 border,
                 accent, accentDim,
                 amber, amberDim,   // live now; amberDim is a row lit in it, under white words
                 gold,
                 text, textDim,
                 selected,    // the row chosen in a list
                 heading;     // the small headings over the lists
    bool glow = false;        // the tablet's blue and amber haze behind its header
};

/** The looks that come with StageRig. The first is the one a new rig has.
    No two colours of a look are exactly the same (a chosen row is a shade off
    accentDim, not accentDim): changeLook() tells which is which by its value. */
inline std::vector<Look> builtInLooks()
{
    using C = juce::Colour;
    return {
        // Calm: a near-black that is only faintly blue, softer blue and amber, amber kept for what is live.
        { "Calm", C (0xff0b0e13), C (0xff12161d), C (0xff1a2029), C (0xff232b37), C (0xff080a0e), C (0xff0f1318),
          C (0xff2a3442), C (0xff3d8fe6), C (0xff1f4573), C (0xffe39a3c), C (0xff7a5220), C (0xffc9a45c),
          C (0xfff2efea), C (0xff98a2ae), C (0xff1f4674), C (0xffc9d3df), false },
        // Vivid: the wallpaper's own picture -- midnight blue, electric blue and the amber of "Rig", headings and chosen rows in amber.
        { "Vivid", C (0xff000712), C (0xff001025), C (0xff0d1c33), C (0xff10294d), C (0xff00040b), C (0xff000c1d),
          C (0xff1a3555), C (0xff0087fc), C (0xff0a3770), C (0xfff08a14), C (0xff8a4a08), C (0xffcea04a),
          C (0xfffaf4eb), C (0xff9aa9bc), C (0xff8a4b08), C (0xfff08b14), true },
        // Classic: plain dark grey with one blue, as StageRig was before it had colours of its own.
        { "Classic", C (0xff1e1f24), C (0xff26282f), C (0xff2e313a), C (0xff373b46), C (0xff1b1d22), C (0xff23262d),
          C (0xff3c404b), C (0xff4f9dff), C (0xff2b4f80), C (0xffe0a030), C (0xff6e5320), C (0xffcea04a),
          C (0xfffefefe), C (0xff9aa0ab), C (0xff2b5080), C (0xff4f9eff), false },
    };
}

/** The built-in looks, then any the player made: a text file in the "Looks"
    folder beside the settings, named for the look, with lines such as
    `accent #3d8fe6`. A line `from Vivid` starts from that look (Calm
    otherwise), so a file needs only the colours it changes. */
inline std::vector<Look> allLooks (const juce::File& settingsFolder)
{
    auto looks = builtInLooks();
    static const std::pair<const char*, juce::Colour Look::*> names[] = {
        { "bgDark", &Look::bgDark }, { "bgPanel", &Look::bgPanel }, { "bgRow", &Look::bgRow }, { "bgRaised", &Look::bgRaised },
        { "bgPane", &Look::bgPane }, { "bgPaneRow", &Look::bgPaneRow }, { "border", &Look::border }, { "accent", &Look::accent },
        { "accentDim", &Look::accentDim }, { "amber", &Look::amber }, { "amberDim", &Look::amberDim }, { "gold", &Look::gold },
        { "text", &Look::text }, { "textDim", &Look::textDim }, { "selected", &Look::selected }, { "heading", &Look::heading } };

    auto files = settingsFolder.getChildFile ("Looks").findChildFiles (juce::File::findFiles, false, "*.txt");
    files.sort();
    for (const auto& f : files)
    {
        Look look = looks.front();
        juce::StringArray lines;
        f.readLines (lines);
        for (const auto& raw : lines)
        {
            const auto key = raw.trim().upToFirstOccurrenceOf (" ", false, false);
            const auto value = raw.trim().fromFirstOccurrenceOf (" ", false, false).trim();
            if (key == "from")
            {
                for (const auto& b : builtInLooks()) if (b.name.equalsIgnoreCase (value)) look = b;
            }
            else if (key == "glow")
                look.glow = value.equalsIgnoreCase ("yes");
            else if (const auto hex = value.trimCharactersAtStart ("#"); hex.length() == 6 && hex.containsOnly ("0123456789abcdefABCDEF"))
                for (const auto& [name, member] : names)
                    if (key == name) look.*member = juce::Colour ((juce::uint32) (0xff000000u | (juce::uint32) hex.getHexValue32()));
        }
        look.name = f.getFileNameWithoutExtension();
        bool builtIn = false;
        for (const auto& b : looks) builtIn = builtIn || b.name.equalsIgnoreCase (look.name);
        if (! builtIn) looks.push_back (look);
    }
    return looks;
}

/** A look's name as the player reads it: the built-in ones in their language, the player's own as they named it. */
inline juce::String lookName (const Look& l)
{
    return l.name == "Calm" ? tr ("Calm") : l.name == "Vivid" ? tr ("Vivid") : l.name == "Classic" ? tr ("Classic") : l.name;
}

/** The look of that name, or the first one when there is none of that name. */
inline Look findLook (const juce::File& settingsFolder, const juce::String& name)
{
    const auto looks = allLooks (settingsFolder);
    for (const auto& l : looks) if (l.name.equalsIgnoreCase (name)) return l;
    return looks.front();
}

inline juce::Colour bgDark, bgPanel, bgRow, bgRaised, bgPane, bgPaneRow, border, accent, accentDim,
                    amber, amberDim, gold, text, textDim, selected, heading;

/** Sets the colours above. At the start; changeLook() is the one for later. */
inline void applyLook (const Look& l)
{
    bgDark = l.bgDark; bgPanel = l.bgPanel; bgRow = l.bgRow; bgRaised = l.bgRaised; bgPane = l.bgPane; bgPaneRow = l.bgPaneRow;
    border = l.border; accent = l.accent; accentDim = l.accentDim; amber = l.amber; amberDim = l.amberDim; gold = l.gold;
    text = l.text; textDim = l.textDim; selected = l.selected; heading = l.heading;
}

/** The same colours for everything JUCE draws by itself: buttons, boxes, menus, sliders. */
inline juce::LookAndFeel_V4::ColourScheme colourScheme();

/** A colour given to a component when it was made (setColour) is still the
    old look's: where it is one of the old look's colours, it becomes the new
    look's colour of the same name, keeping how see-through it was. */
inline void recolour (juce::Component& c, const std::vector<std::pair<juce::Colour, juce::Colour>>& oldToNew)
{
    std::vector<std::pair<int, juce::Colour>> changes;
    const auto& props = c.getProperties();
    for (int i = 0; i < props.size(); ++i)
    {
        const auto name = props.getName (i).toString();
        if (! name.startsWith ("jcclr_")) continue;          // how JUCE keeps a component's own colours
        const juce::Colour now ((juce::uint32) (int) props.getValueAt (i));
        for (const auto& [from, to] : oldToNew)
            if (now.withAlpha (1.0f) == from) { changes.push_back ({ (int) name.substring (6).getHexValue32(), to.withAlpha (now.getAlpha()) }); break; }
    }
    for (const auto& [id, colour] : changes) c.setColour (id, colour);
    for (auto* child : c.getChildren()) recolour (*child, oldToNew);
}

/** Another look, now, in every window that is open: the colours above, what
    JUCE draws by itself, and the colours components were given when made. */
inline void changeLook (const Look& next)
{
    const std::vector<std::pair<juce::Colour, juce::Colour>> oldToNew = {
        { selected, next.selected }, { heading, next.heading },
        { bgDark, next.bgDark }, { bgPanel, next.bgPanel }, { bgRow, next.bgRow }, { bgRaised, next.bgRaised },
        { bgPane, next.bgPane }, { bgPaneRow, next.bgPaneRow }, { border, next.border }, { accent, next.accent },
        { accentDim, next.accentDim }, { amber, next.amber }, { amberDim, next.amberDim }, { gold, next.gold },
        { text, next.text }, { textDim, next.textDim } };
    applyLook (next);
    if (auto* look = dynamic_cast<juce::LookAndFeel_V4*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        look->setColourScheme (colourScheme());
    auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* window = desktop.getComponent (i))
        {
            recolour (*window, oldToNew);
            window->sendLookAndFeelChange();
            window->repaint();
        }
}

/* Until a look is chosen the colours are the first look's, so nothing is ever drawn with none. */
inline const bool lookSet = (applyLook (builtInLooks().front()), true);

inline juce::LookAndFeel_V4::ColourScheme colourScheme()
{
    return { bgDark,                    // windowBackground
             bgRaised,                  // widgetBackground
             bgPanel,                   // menuBackground
             border.brighter (0.25f),   // outline
             text,                      // defaultText
             accent,                    // defaultFill
             text,                      // highlightedText
             accentDim,                 // highlightedFill
             text };                    // menuText
}

/** Opens a dialog the way every dialog here opens: the panel colour, the
    system's title bar, Escape closes it. The content is owned by the window;
    a size of 0 keeps the one the content already has. */
/** A window title, marked when this is a separate copy (its own settings folder,
    STAGERIG_SETTINGS_DIR) so it is never taken for the rig playing beside it. */
/** How big everything is drawn: the sizes on offer, in percent. Kept in the
    settings as "uiSize"; 100 is as designed. */
inline const int uiSizes[] = { 75, 100, 110, 125, 150, 175, 200 };

/** The biggest size at which the main window still fits this screen at its
    smallest (960 x 600 and a title bar): a notebook is not offered a size
    that would push the window's buttons off the edge. */
inline int largestUiSizeThatFits()
{
    auto& desktop = juce::Desktop::getInstance();
    const auto* display = desktop.getDisplays().getPrimaryDisplay();
    if (display == nullptr) return 100;
    const float now = desktop.getGlobalScaleFactor();
    const float room = juce::jmin ((float) display->userArea.getWidth() * now / 960.0f, (float) display->userArea.getHeight() * now / 640.0f);
    int best = 100;
    for (const int s : uiSizes) if (s > 100 && (float) s <= room * 100.0f + 0.5f) best = s;
    return best;
}

/** Draws everything at this size (75%: more fits on a small screen), every window at once. Plugins' own windows are other programs' and keep theirs. */
inline void applyUiSize (int percent)
{
    juce::Desktop::getInstance().setGlobalScaleFactor ((float) juce::jlimit (75, 200, percent) / 100.0f);
}

inline juce::String windowTitle (const juce::String& title)
{
    return std::getenv ("STAGERIG_SETTINGS_DIR") != nullptr ? tr ("{title} (separate copy)", { { "title", title } }) : title;
}

/** A dialog that asks for words puts the typing in its first box, so a name
    can be typed the moment it opens -- JUCE leaves the focus on the window.
    Once it is up, and again after the window manager has handed it focus;
    never over a box the player has already clicked into. */
inline void focusTypingBox (juce::AlertWindow& w)
{
    juce::Component::SafePointer<juce::AlertWindow> safe (&w);
    auto focus = [safe]
    {
        if (safe == nullptr || ! safe->isShowing()) return;
        juce::TextEditor* first = nullptr;
        for (auto* c : safe->getChildren())
            if (auto* t = dynamic_cast<juce::TextEditor*> (c); t != nullptr && t->isVisible())
            {
                if (t->hasKeyboardFocus (false)) return;
                if (first == nullptr) first = t;
            }
        if (first != nullptr) { first->grabKeyboardFocus(); first->selectAll(); }
    };
    juce::MessageManager::callAsync (focus);
    juce::Timer::callAfterDelay (250, focus);
}

inline juce::DialogWindow* launchDialog (juce::Component* content, const juce::String& title, int w, int h, bool resizable = true)
{
    if (w > 0 && h > 0) content->setSize (w, h);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = windowTitle (title);
    o.dialogBackgroundColour = bgPanel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = resizable;
    auto* window = o.launchAsync();
    // Drawn bigger (Options > StageRig > Size), a tall window can be more than the screen holds: brought inside it, buttons and all.
    if (window != nullptr)
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds()))
            if (const auto fits = window->getBounds().constrainedWithin (d->userArea.reduced (0, 16)); fits != window->getBounds())
                window->setBounds (fits);
    return window;
}
}
