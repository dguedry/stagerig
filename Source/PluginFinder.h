#pragma once

#include "SoundBrowser.h"
#include "PluginIcons.h"
#include "Theme.h"
#include "FitRow.h"
#include "I18n.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <functional>
#include <vector>

namespace perf
{

/** A favorite plugin, by what it is and its format: "Surge XT (VST3)". */
inline juce::String pluginFavoriteKey (const juce::PluginDescription& d) { return d.name + " (" + d.pluginFormatName + ")"; }

/** The plugins that have every word of `query` in their name, maker, format or
    kind, best first: a name that starts with what was typed, then a word of the
    name that does, then the rest; each by name. */
inline std::vector<int> searchPlugins (const juce::Array<juce::PluginDescription>& types, const juce::String& query)
{
    juce::StringArray words;
    words.addTokens (query.toLowerCase(), " \t", {});
    words.removeEmptyStrings();
    const auto typed = words.joinIntoString (" ");
    std::vector<std::pair<int, int>> found;          // rank, index
    for (int i = 0; i < types.size(); ++i)
    {
        const auto& d = types.getReference (i);
        const auto name = d.name.toLowerCase();
        const auto all = name + " " + d.manufacturerName.toLowerCase() + " " + d.pluginFormatName.toLowerCase() + " " + d.category.toLowerCase();
        bool every = true;
        for (const auto& w : words) every = every && all.contains (w);
        if (! every) continue;
        int rank = 2;
        if (typed.isEmpty() || name.startsWith (typed)) rank = 0;
        else if (! words.isEmpty() && (" " + name).contains (" " + words[0])) rank = 1;
        found.push_back ({ rank, i });
    }
    std::sort (found.begin(), found.end(), [&] (const auto& a, const auto& b)
    {
        if (a.first != b.first) return a.first < b.first;
        const int c = types.getReference (a.second).name.compareNatural (types.getReference (b.second).name);
        return c != 0 ? c < 0 : a.second < b.second;
    });
    std::vector<int> out;
    for (const auto& f : found) out.push_back (f.second);
    return out;
}

/** Find a plugin: the effects (or the instruments) on this computer in one list,
    narrowed as you type, across every maker. Return, a double click or Add puts
    the one chosen where the window was opened from. Each line has a star: a
    click on it, or Ctrl+D on the line chosen, makes the plugin a favorite.
    Favorites head the Add menus, and the Favorites button shows only those. */
class PluginFinder : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::KeyListener
{
public:
    std::function<void (const juce::PluginDescription&)> add;
    /** A plugin was starred (true) or no longer is. */
    std::function<void (const juce::PluginDescription&, bool)> favorite;
    /** How players rate a plugin ("4.3/5", or "" for none yet), shown on its line (PluginRatings). */
    std::function<juce::String (const juce::PluginDescription&)> ratingText;
    /** Rate the plugin: a menu of 1 to 5 beside `target`. Rate... or a right click on a line. */
    std::function<void (const juce::PluginDescription&, juce::Component* target)> rate;
    /** For Best rated: a plugin's place, higher first (PluginRatings::score), and how many rated it. */
    std::function<std::pair<double, int> (const juce::PluginDescription&)> ratingScore;
    /** Best rated was switched on or off (kept in the settings). */
    std::function<void (bool)> sortChanged;

    PluginFinder (juce::Array<juce::PluginDescription> plugins, const juce::StringArray& starredKeys, PluginIcons* iconsToUse, bool instruments)
        : types (std::move (plugins)), icons (iconsToUse)
    {
        for (const auto& d : types) stars.push_back (starredKeys.contains (pluginFavoriteKey (d)));

        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty (instruments ? tr ("Type an instrument or its maker: \"surge\", \"dexed\", \"u-he\"")
                                                   : tr ("Type an effect, its maker or its kind: \"reverb\", \"calf comp\", \"valhalla\""), theme::textDim);
        search.onTextChange = [this] { filter(); };
        search.addKeyListener (this);

        addAndMakeVisible (favBtn);
        favBtn.setClickingTogglesState (true);
        favBtn.setColour (juce::TextButton::buttonOnColourId, theme::amber.withAlpha (0.35f));
        favBtn.setTooltip (tr ("Only your favorite plugins. Click the star at the end of a line (or press Ctrl+D) to make it one: favorites head the Add menus"));
        favBtn.onClick = [this] { filter(); };

        addAndMakeVisible (bestBtn);
        bestBtn.setClickingTogglesState (true);
        bestBtn.setColour (juce::TextButton::buttonOnColourId, theme::amber.withAlpha (0.35f));
        bestBtn.setTooltip (tr ("The best rated first, by what players gave them in StageRig and VST Environment: "
                            "a plugin rated by many counts for more than one rated once. Again: by name"));
        bestBtn.onClick = [this] { if (sortChanged) sortChanged (bestBtn.getToggleState()); filter(); };

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (36);
        list.setWantsKeyboardFocus (false);
        list.setMouseClickGrabsKeyboardFocus (false);
        list.setColour (juce::ListBox::backgroundColourId, theme::bgDark);

        addAndMakeVisible (rateBtn);
        rateBtn.setTooltip (tr ("Rate the plugin chosen, 1 to 5, for other players (a right click on a line does too)"));
        rateBtn.onClick = [this] { rateChosen (&rateBtn); };

        addAndMakeVisible (addBtn);
        addBtn.setButtonText (instruments ? tr ("Add to this sound") : tr ("Add this effect"));
        addBtn.onClick = [this] { addChosen(); };

        addAndMakeVisible (hint);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);

        filter();
        setSize (640, 600);
    }

    ~PluginFinder() override { search.removeKeyListener (this); }

    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (28);
        favBtn.setBounds (top.removeFromRight (roomFor (favBtn, 94, 28)));
        top.removeFromRight (6);
        bestBtn.setBounds (top.removeFromRight (roomFor (bestBtn, 100, 28)));
        top.removeFromRight (6);
        search.setBounds (top);
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (30);
        addBtn.setBounds (bottom.removeFromRight (roomFor (addBtn, 200, 30)));
        bottom.removeFromRight (6);
        rateBtn.setBounds (bottom.removeFromRight (roomFor (rateBtn, 90, 30)));
        r.removeFromBottom (4);
        hint.setBounds (r.removeFromBottom (i18n::current() == "en" ? 34 : 50));     // a line more where words are longer
        list.setBounds (r);
    }

    /** For the tests: the names listed, in order. */
    juce::StringArray lines() const
    {
        juce::StringArray out;
        for (int i : shown) out.add (types.getReference (i).name);
        return out;
    }
    void setSearch (const juce::String& t) { search.setText (t, false); filter(); }
    void showFavoritesOnly (bool only) { favBtn.setToggleState (only, juce::sendNotificationSync); }
    /** Best rated first (true), or as the search ranks them. */
    void sortBestRated (bool on) { bestBtn.setToggleState (on, juce::dontSendNotification); filter(); }
    bool starred (int line) const { return line >= 0 && line < (int) shown.size() && stars[(size_t) shown[(size_t) line]]; }

    /** Stars a line's plugin, or puts its star out. */
    void toggleFavorite (int line)
    {
        if (line < 0 || line >= (int) shown.size()) return;
        const int i = shown[(size_t) line];
        stars[(size_t) i] = ! stars[(size_t) i];
        // Every format's line of the same key follows (there is one, but twins in the list must agree)
        const auto key = pluginFavoriteKey (types.getReference (i));
        for (int k = 0; k < types.size(); ++k)
            if (pluginFavoriteKey (types.getReference (k)) == key) stars[(size_t) k] = stars[(size_t) i];
        if (favorite) favorite (types.getReference (i), stars[(size_t) i]);
        if (favBtn.getToggleState())
        {
            const int next = line + 1 < (int) shown.size() ? line + 1 : line - 1;
            filter (next >= 0 ? shown[(size_t) next] : -1);
        }
        else list.repaint();
    }

    /** Up, Down, Page Up and Down move through the list; Return adds the one chosen (the first, after typing); Ctrl+D stars it. */
    bool navigate (const juce::KeyPress& k)
    {
        using KP = juce::KeyPress;
        const int now = list.getSelectedRow(), last = (int) shown.size() - 1;
        const int page = juce::jmax (1, list.getHeight() / list.getRowHeight() - 1);
        auto moveTo = [&] (int row) { if (last >= 0) { list.selectRow (juce::jlimit (0, last, row)); } return true; };
        if (k.isKeyCode (KP::downKey))     return moveTo (now + 1);
        if (k.isKeyCode (KP::upKey))       return moveTo (now - 1);
        if (k.isKeyCode (KP::pageDownKey)) return moveTo (now + page);
        if (k.isKeyCode (KP::pageUpKey))   return moveTo (now - page);
        if (k.isKeyCode (KP::returnKey))   { addChosen(); return true; }
        if (k.getModifiers().isCommandDown() && juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode()) == 'D')
        {
            toggleFavorite (now);
            return true;
        }
        return false;
    }

    /** Rates the line chosen, or the first when none is. */
    void rateChosen (juce::Component* target)
    {
        int row = list.getSelectedRow();
        if (row < 0 && ! shown.empty()) row = 0;
        if (row < 0 || row >= (int) shown.size() || ! rate) return;
        rate (types.getReference (shown[(size_t) row]), target);
    }

    /** Adds the line chosen, or the first when none is. */
    void addChosen()
    {
        int row = list.getSelectedRow();
        if (row < 0 && ! shown.empty()) row = 0;
        if (row < 0 || row >= (int) shown.size() || ! add) return;
        add (types.getReference (shown[(size_t) row]));
    }

private:
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return navigate (k); }
    bool keyPressed (const juce::KeyPress& k) override { return navigate (k); }

    int getNumRows() override { return (int) shown.size(); }
    bool onStar (int row, const juce::MouseEvent& e) const { return row >= 0 && row < (int) shown.size() && e.x >= list.getVisibleRowWidth() - favoriteStarWidth; }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const int i = shown[(size_t) row];
        const auto& d = types.getReference (i);
        g.fillAll (selected ? theme::selected : (row % 2 == 0 ? theme::bgDark : theme::bgDark.brighter (0.03f)));
        paintFavoriteStar (g, { (float) (w - favoriteStarWidth), 0.0f, (float) favoriteStarWidth, (float) h }, stars[(size_t) i]);
        w -= favoriteStarWidth;
        int x = 10;
        if (icons != nullptr)
        {
            const auto icon = icons->get (d, 32);
            if (icon.isValid()) g.drawImageWithin (icon, 6, 4, h - 8, h - 8, juce::RectanglePlacement::centred);
            x = h + 6;
        }
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (d.name, x, 2, w - x - 10, 17, juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (theme::textDim.brighter (0.3f));
        juce::StringArray second;
        if (d.manufacturerName.isNotEmpty()) second.add (d.manufacturerName);
        second.add (d.pluginFormatName);
        if (d.category.isNotEmpty()) second.add (d.category.replace ("|", ", "));
        if (ratingText)
            if (const auto r = ratingText (d); r.isNotEmpty()) second.add (tr ("rated {rating}", { { "rating", r } }));
        g.drawText (second.joinIntoString ("  -  "), x, 19, w - x - 10, 14, juce::Justification::centredLeft);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override { if (! onStar (row, e)) addChosen(); }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (onStar (row, e) && ! e.mods.isPopupMenu()) toggleFavorite (row);
        else if (e.mods.isPopupMenu() && rate && row >= 0 && row < (int) shown.size())
        {
            list.selectRow (row);
            rate (types.getReference (shown[(size_t) row]), &rateBtn);
        }
        if (! search.hasKeyboardFocus (false)) search.grabKeyboardFocus();
    }
    void returnKeyPressed (int) override { addChosen(); }

    void filter (int keep = -1)
    {
        shown = searchPlugins (types, search.getText());
        if (bestBtn.getToggleState() && ratingScore)
        {
            // Stable: equal places keep the search's order (a name that starts with what was typed first)
            std::vector<std::pair<double, int>> place;
            for (const auto& d : types) place.push_back (ratingScore (d));
            std::stable_sort (shown.begin(), shown.end(), [&] (int a, int b)
            {
                const auto& x = place[(size_t) a]; const auto& y = place[(size_t) b];
                return x.first != y.first ? x.first > y.first : x.second > y.second;
            });
        }
        const bool favorites = favBtn.getToggleState();
        if (favorites) shown.erase (std::remove_if (shown.begin(), shown.end(), [this] (int i) { return ! stars[(size_t) i]; }), shown.end());
        list.updateContent();
        list.deselectAllRows();
        if (const auto it = std::find (shown.begin(), shown.end(), keep); keep >= 0 && it != shown.end())
            list.selectRow ((int) (it - shown.begin()), true, true);
        else list.scrollToEnsureRowIsOnscreen (0);
        list.repaint();
        if (favorites && std::none_of (stars.begin(), stars.end(), [] (bool s) { return s; }))
        {
            hint.setText (tr ("No favorites yet. Click the star at the end of a line (or press Ctrl+D) to make it one; click Favorites again to see every plugin."),
                          juce::dontSendNotification);
            return;
        }
        hint.setText (tr ("{listed} of {total} plugins. Return or a double click adds the one chosen.", { { "listed", juce::String (shown.size()) }, { "total", juce::String (types.size()) } }) + "\n"
                      + tr ("A star makes a plugin a favorite: favorites come first in the Add menus. Rate... (or a right click) rates one for other players."), juce::dontSendNotification);
    }

    juce::Array<juce::PluginDescription> types;
    std::vector<bool> stars;
    std::vector<int> shown;
    PluginIcons* icons = nullptr;
    juce::TextEditor search;
    juce::ListBox list;
    juce::Label hint;
    juce::TextButton favBtn { tr ("Favorites") };
    juce::TextButton bestBtn { tr ("Best rated") };
    juce::TextButton addBtn { tr ("Add") };
    juce::TextButton rateBtn { tr ("Rate...") };
};

} // namespace perf
