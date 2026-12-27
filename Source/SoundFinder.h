#pragma once

#include "SoundIndex.h"
#include "SoundFiles.h"
#include "SfzSynth.h"
#include "Theme.h"
#include "FitRow.h"
#include "I18n.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <map>
#include <vector>

namespace perf
{

/** Find a sound: every sound on this computer in one list -- ready sounds,
    sampled instruments, and the sounds every plugin has in files -- searched by
    name, plugin, kind and the maker's groups and tags ("warm pad", "dx7 bass",
    "surge keys"). Return, a double click or Add puts the one chosen into the
    sound being edited: a ready sound as Ready sound does, anything else as a
    new instrument playing it. A ready sound (yours in My sounds too) has a star
    at the end of its line: a click on it, or Ctrl+D on the line chosen, makes it
    a favorite, and Favorites shows only those. The list comes in two goes: what is quick to
    read at once, the plugins' files when they have been read. */
class SoundFinder : public juce::Component,
                    private juce::ListBoxModel,
                    private juce::KeyListener
{
public:
    std::function<void (const FoundSound&)> add;
    /** A ready sound was starred (true) or no longer is. */
    std::function<void (const FoundSound&, bool)> favorite;
    /** The window is going: whatever is still looking can stop. */
    std::function<void()> closing;

    SoundFinder()
    {
        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty (tr ("Type a sound, a plugin or a kind: \"warm pad\", \"dx7 bass\", \"surge keys\""), theme::textDim);
        search.onTextChange = [this] { filter(); };   // a new search starts at its best
        search.addKeyListener (this);

        addAndMakeVisible (kindBox);
        kindBox.addItem (tr ("Every kind"), 1);
        const auto kinds = trAll (SfzSynth::categories());
        for (int i = 0; i < kinds.size(); ++i) kindBox.addItem (kinds[i], i + 2);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.onChange = [this] { filter(); };

        // One plugin's sounds (or the ready sounds, or the sampled instruments), filled in as they are found.
        addAndMakeVisible (pluginBox);
        pluginBox.setTooltip (tr ("Only the sounds one plugin plays, or only the ready sounds or the sampled instruments"));
        pluginBox.onChange = [this] { filter(); };
        fillPlugins();

        addAndMakeVisible (favBtn);
        favBtn.setClickingTogglesState (true);
        favBtn.setColour (juce::TextButton::buttonOnColourId, theme::amber.withAlpha (0.35f));
        favBtn.setTooltip (tr ("Only your favorite ready sounds. Click the star at the end of a ready sound's line (or press Ctrl+D) to make it one"));
        favBtn.onClick = [this] { filter(); };

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (36);
        list.setWantsKeyboardFocus (false);
        list.setMouseClickGrabsKeyboardFocus (false);
        list.setColour (juce::ListBox::backgroundColourId, theme::bgDark);

        addAndMakeVisible (addBtn);
        addBtn.setTooltip (tr ("Puts the sound chosen into the sound you are editing: a ready sound as Ready sound does, "
                           "anything else as a new instrument playing it (remove the ones you do not want)"));
        addBtn.onClick = [this] { addChosen(); };

        addAndMakeVisible (hint);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);

        filter();
        setSize (860, 640);
    }

    ~SoundFinder() override
    {
        if (closing) closing();
        search.removeKeyListener (this);
    }

    /** How many lookers will still send sounds (each ends with `done`). */
    void expect (int lookers) { pending = lookers; filter(); }

    /** More sounds found: added to the list, which keeps what is typed and the line chosen. `done` when that looker has finished. */
    void addSounds (std::vector<FoundSound> more, bool done)
    {
        const int row = list.getSelectedRow();
        const int was = row >= 0 && row < (int) shown.size() ? shown[(size_t) row] : -1;
        // The one chosen stays chosen: found again by what it is, since twins can leave the list.
        const auto chosen = was >= 0 ? sounds[(size_t) was] : FoundSound();
        SoundIndex::addWithoutTwins (sounds, std::move (more));
        int keep = -1;
        if (was >= 0)
            for (size_t i = 0; i < sounds.size() && keep < 0; ++i)
                if (sounds[i].name == chosen.name && sounds[i].plugin == chosen.plugin && sounds[i].where == chosen.where) keep = (int) i;
        if (done) pending = juce::jmax (0, pending - 1);
        fillPlugins();
        filter (keep);
    }

    /** What is being looked through now, for the line under the list ("Odin 2's own programs, 3 of 12"). */
    void setLooking (const juce::String& what) { lookingAt = what; filter (selectedSound()); }

    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (28);
        favBtn.setBounds (top.removeFromRight (roomFor (favBtn, 94, 28)));
        top.removeFromRight (6);
        kindBox.setBounds (top.removeFromRight (170));
        top.removeFromRight (6);
        pluginBox.setBounds (top.removeFromRight (210));
        top.removeFromRight (6);
        search.setBounds (top);
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (30);
        addBtn.setBounds (bottom.removeFromRight (roomFor (addBtn, 200, 30)));
        r.removeFromBottom (4);
        hint.setBounds (r.removeFromBottom (50));        // two lines of what was found, one of what is not listed
        list.setBounds (r);
    }

    /** For the tests: the names listed, in order, and how many sounds there are. */
    juce::StringArray lines() const
    {
        juce::StringArray out;
        for (int i : shown) out.add (sounds[(size_t) i].name);
        return out;
    }
    void setSearch (const juce::String& t) { search.setText (t, false); filter(); }
    /** Keeps to one plugin's sounds ("Dexed", "Ready sound"), or every one's (empty). For the tests. */
    void setPlugin (const juce::String& p)
    {
        for (int i = 0; i < pluginBox.getNumItems(); ++i)
            if (pluginOf (pluginBox.getItemId (i)) == p) { pluginBox.setSelectedId (pluginBox.getItemId (i), juce::dontSendNotification); break; }
        filter();
    }

    /** Only the starred ready sounds, or every sound again. */
    void showFavoritesOnly (bool only) { favBtn.setToggleState (only, juce::sendNotificationSync); }
    bool starred (int line) const { return line >= 0 && line < (int) shown.size() && sounds[(size_t) shown[(size_t) line]].favorite; }

    /** Stars a ready sound's line, or puts its star out; nothing on any other sound. */
    void toggleFavorite (int line)
    {
        if (! canStar (line)) return;
        auto& s = sounds[(size_t) shown[(size_t) line]];
        s.favorite = ! s.favorite;
        if (favorite) favorite (s, s.favorite);
        // Out of Favorites, it leaves the list, and the line after it is the one chosen; elsewhere only the star changes.
        if (favBtn.getToggleState())
        {
            const int next = line + 1 < (int) shown.size() ? line + 1 : line - 1;
            filter (next >= 0 ? shown[(size_t) next] : -1);
        }
        else list.repaintRow (line);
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

private:
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return navigate (k); }
    bool keyPressed (const juce::KeyPress& k) override { return navigate (k); }

    int getNumRows() override { return (int) shown.size(); }

    /** Ready sounds have a star. A plugin's own presets have theirs in its Presets... */
    bool canStar (int row) const { return row >= 0 && row < (int) shown.size() && sounds[(size_t) shown[(size_t) row]].type == FoundSound::Type::ready; }
    bool onStar (int row, const juce::MouseEvent& e) const { return canStar (row) && e.x >= list.getVisibleRowWidth() - favoriteStarWidth; }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto& s = sounds[(size_t) shown[(size_t) row]];
        g.fillAll (selected ? theme::selected : (row % 2 == 0 ? theme::bgDark : theme::bgDark.brighter (0.03f)));
        if (canStar (row))
        {
            paintFavoriteStar (g, { (float) (w - favoriteStarWidth), 0.0f, (float) favoriteStarWidth, (float) h }, s.favorite);
            w -= favoriteStarWidth;
        }
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (SoundFiles::withEngine (s.name, s.engine), 10, 2, w - 20, 17, juce::Justification::centredLeft);
        // What plays it, in amber for the finished ones.
        g.setFont (juce::FontOptions (12.0f));
        const auto who = shownPlayer (s.plugin) + "  -  " + tr (s.kind);
        const int whoW = juce::jmin (w / 2, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), who) + 16);
        g.setColour (s.type == FoundSound::Type::ready ? theme::amber : theme::textDim.brighter (0.3f));
        g.drawText (who, 10, 19, whoW, 14, juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.drawText (s.where, 10 + whoW, 19, w - 20 - whoW, 14, juce::Justification::centredLeft);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override { if (! onStar (row, e)) addChosen(); }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (onStar (row, e) && ! e.mods.isPopupMenu()) toggleFavorite (row);
        if (! search.hasKeyboardFocus (false)) search.grabKeyboardFocus();
    }
    void returnKeyPressed (int) override { addChosen(); }

    void addChosen()
    {
        int row = list.getSelectedRow();
        if (row < 0 && ! shown.empty()) row = 0;          // Return after typing: the best one
        if (row < 0 || row >= (int) shown.size() || ! add) return;
        add (sounds[(size_t) shown[(size_t) row]]);
    }

    /** The plugins with sounds in the list, with how many each: the ready sounds and
        the sampled instruments first, then the plugins by name. Keeps the one chosen. */
    void fillPlugins()
    {
        std::map<juce::String, int> counts;
        for (const auto& s : sounds) ++counts[s.plugin];
        juce::StringArray order;
        for (const char* first : { "Ready sound", "Sampled instrument" }) if (counts.count (first)) order.add (first);
        const int firsts = order.size();
        juce::StringArray rest;
        for (const auto& [name, n] : counts) if (! order.contains (name)) rest.add (name);
        rest.sortNatural();
        order.addArray (rest);
        if (order == plugins && counts == pluginCounts) return;
        const auto chosen = pluginOf (pluginBox.getSelectedId());
        plugins = order;
        pluginCounts = counts;
        pluginBox.clear (juce::dontSendNotification);
        pluginBox.addItem (tr ("Every plugin"), 1);
        for (int i = 0; i < plugins.size(); ++i)
        {
            const auto& p = plugins[i];
            const auto label = p == "Ready sound" ? tr ("Ready sounds") : p == "Sampled instrument" ? tr ("Sampled instruments") : shownPlayer (p);
            pluginBox.addItem (label + "  (" + juce::String (counts[p]) + ")", i + 2);
            if (i == firsts - 1) pluginBox.addSeparator();             // the plugins after the ready sounds and sampled instruments
        }
        const int at = chosen.isEmpty() ? 1 : plugins.indexOf (chosen) + 2;
        pluginBox.setSelectedId (at >= 2 || chosen.isEmpty() ? at : 1, juce::dontSendNotification);
    }

    juce::String pluginOf (int id) const { return id >= 2 && id - 2 < plugins.size() ? plugins[id - 2] : juce::String(); }

    int selectedSound() const
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) shown.size() ? shown[(size_t) row] : -1;
    }

    /** The list again, as typed and chosen; `keep` stays chosen if it is still listed (sounds arriving must not move it). */
    void filter (int keep = -1)
    {
        const int id = kindBox.getSelectedId();
        const auto kind = id > 1 ? SfzSynth::categories()[id - 2] : juce::String();      // the box shows it in the language in use
        shown = SoundIndex::search (sounds, search.getText(), kind, pluginOf (pluginBox.getSelectedId()));
        const bool favorites = favBtn.getToggleState();
        if (favorites) shown.erase (std::remove_if (shown.begin(), shown.end(), [this] (int i) { return ! sounds[(size_t) i].favorite; }), shown.end());
        list.updateContent();
        list.deselectAllRows();
        if (const auto it = std::find (shown.begin(), shown.end(), keep); keep >= 0 && it != shown.end())
        {
            list.selectRow ((int) (it - shown.begin()), true, true);
        }
        else list.scrollToEnsureRowIsOnscreen (0);
        list.repaint();
        int presets = 0;
        for (const auto& s : sounds) presets += s.type == FoundSound::Type::preset ? 1 : 0;
        if (favorites && std::none_of (sounds.begin(), sounds.end(), [] (const FoundSound& s) { return s.favorite; }))
        {
            hint.setText (tr ("No favorites yet. Click the star at the end of a ready sound's line (or press Ctrl+D) to make it one; "
                          "click Favorites again to see every sound."), juce::dontSendNotification);
            return;
        }
        const juce::String listed (shown.size()), total (sounds.size());
        juce::String text = pending <= 0           ? tr ("{listed} of {total} sounds ({presets} of them plugins' sounds).", { { "listed", listed }, { "total", total }, { "presets", juce::String (presets) } })
                          : lookingAt.isNotEmpty() ? tr ("{listed} of {total} sounds, still looking: {what}.", { { "listed", listed }, { "total", total }, { "what", lookingAt } })
                                                   : tr ("{listed} of {total} sounds, still looking...", { { "listed", listed }, { "total", total } });
        text << " " << tr ("Return or a double click puts the one chosen into this sound.") << "\n"
             << tr ("Not every sound is listed: some plugins (Kontakt, Serum 2) show theirs only in their own window.");
        hint.setText (text, juce::dontSendNotification);
    }

    std::vector<FoundSound> sounds;
    std::vector<int> shown;
    int pending = 0;
    juce::String lookingAt;
    juce::TextEditor search;
    juce::ComboBox kindBox, pluginBox;
    juce::StringArray plugins;               // pluginBox's, in its order
    std::map<juce::String, int> pluginCounts;
    juce::ListBox list;
    juce::Label hint;
    juce::TextButton favBtn { tr ("Favorites") };
    juce::TextButton addBtn { tr ("Add to this sound") };
};

} // namespace perf
