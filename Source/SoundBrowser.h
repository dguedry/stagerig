#pragma once

#include "Theme.h"
#include "FitRow.h"
#include "I18n.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <functional>
#include <optional>
#include <vector>

namespace perf
{

/** One sound a plugin can be given, wherever it comes from. */
struct SoundChoice
{
    enum class From { before, kept, program, vst3Preset, nks,
                      fxp,            // a plugin's own patch file (Surge XT's .fxp): `file`
                      dexed,          // a voice of a DX7 cartridge (Dexed's .syx): `file`, `program` the voice (0-31)
                      dw8000,         // a patch of a DW-8000 bank (WJ-8000's .syx): `file`, `program` the slot (0-63)
                      gm,             // the General MIDI player's: `program` is the instrument, 1000 + a kit, or -1 for what the notes say
                      instrument,     // the built-in sampler's: another sampled instrument, `file` its .sfz
                      clapPreset };   // a CLAP plugin's own listed sound: `file` where (none: inside the plugin), `key` which one, `program` the kind of place
    From from = From::nks;
    juce::String name;
    juce::String detail;         // the second line: where it comes from, its bank and kind
    juce::File file;             // kept, vst3Preset, nks
    int program = -1;            // program: the plugin's own number for it
    /** Where it sits, outermost first, as its maker groups it: "Scarbee Mark I",
        "Factory", "Leads". The list is browsed a group at a time. */
    juce::StringArray group;
    juce::String key;            // clapPreset: which of the file's (or plugin's) sounds
    bool favorite = false;       // starred: lit wherever it is listed, and in Favorites
};

/** What a sound is remembered by among a plugin's favorites: where it comes from,
    its file and its place in it, and its name -- a cartridge's voice is its
    file and number, and a cartridge changed under it loses the star. */
inline juce::String favoriteKey (const SoundChoice& c)
{
    return juce::String ((int) c.from) + "|" + c.file.getFullPathName() + "|" + juce::String (c.program)
         + "|" + c.key + "|" + c.name;
}
/** Where a sound sits, as it is shown: the groups StageRig names itself in the language in use, a maker's own as they are. */
inline juce::StringArray shownGroups (const SoundChoice& c)
{
    static const auto own = trNames ("Kept by you", "The plugin's own presets", "Built-in programs", "VST3 presets", "The maker's sounds",
                                     "Factory patches", "Third-party patches", "Your patches", "DX7 cartridges", "DW-8000 banks", "Other");
    static const auto gm = trNames ("Drum kits", "Piano", "Chromatic percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
                                    "Reed", "Pipe", "Synth lead", "Synth pad", "Synth effects", "Ethnic", "Percussive", "Sound effects");
    auto group = c.group;
    if (group.isEmpty()) return group;
    // A sampled instrument's outermost group is its kind (SfzSynth::categories()).
    if (own.contains (group[0]) || c.from == SoundChoice::From::instrument || (c.from == SoundChoice::From::gm && gm.contains (group[0])))
        group.set (0, tr (group[0]));
    return group;
}

/** The star at the end of a sound's line, where a click makes it a favorite: lit, or an outline. */
constexpr int favoriteStarWidth = 32;
inline void paintFavoriteStar (juce::Graphics& g, juce::Rectangle<float> area, bool lit)
{
    juce::Path star;
    star.addStar (area.getCentre(), 5, 4.0f, 9.0f, 0.0f);
    if (lit) { g.setColour (theme::amber); g.fillPath (star); }
    else     { g.setColour (theme::textDim.withAlpha (0.6f)); g.strokePath (star, juce::PathStrokeType (1.2f)); }
}

/** A blank preset: the empty sound a synth starts from, "INIT" (a DX7's "INIT VOICE").
    A name that only starts with it ("Init Saw", a template) is a sound and is not one. */
inline bool isBlankPresetName (const juce::String& name)
{
    const auto n = name.trim().toLowerCase();
    return n == "init" || n == "init voice";
}

/** Hidden by Hide INIT: a blank preset, unless it is one you kept, or the sound before. */
inline bool hiddenAsBlank (const SoundChoice& c)
{
    return c.from != SoundChoice::From::before && c.from != SoundChoice::From::kept && isBlankPresetName (c.name);
}

/** The list without blank presets, for the tablets: they choose by place in it, so both ask for the same list. */
inline std::vector<SoundChoice> withoutBlankPresets (std::vector<SoundChoice> all)
{
    all.erase (std::remove_if (all.begin(), all.end(), hiddenAsBlank), all.end());
    return all;
}

/** A plugin's sounds, to try while playing: a click, or the arrow keys, gives
    the plugin that sound at once. The list is every sound StageRig can find
    for it -- the ones you kept, the plugin's own programs, VST3 presets, its
    maker's patch files, the maker's NKS sounds -- and the first line puts back the sound it had when
    the window opened. A plugin with many sounds shows them a group at a
    time, as its maker groups them (a library, a bank, a kind of sound): a
    click on a group goes into it, the first line comes back out. Typing
    searches every group at once. The keys work wherever the focus is in the
    window: Up and Down (Page Up/Down, Home, End) play what they land on,
    Right or Return goes into a group, Left or Backspace (nothing typed) comes
    back out. Hide INIT leaves out blank presets, for every plugin. The star at
    the end of a line (a click on it, the right-click menu, or Ctrl+D for the
    line chosen) makes it a favorite: lit wherever it is listed, and Favorites
    shows only those, from every group at once. Keep... adds the sound the
    plugin is playing now (one chosen in its own window: a Kontakt
    instrument), to choose from here in any program. */
class SoundBrowser : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::KeyListener
{
public:
    struct Callbacks
    {
        std::function<void (const SoundChoice&)> choose;
        /** Keeps the sound playing now under this name; the new entry, or nothing if it could not. */
        std::function<std::optional<SoundChoice> (const juce::String&)> keep;
        std::function<bool (const SoundChoice&)> forget;
        /** Hide INIT was switched: kept for every plugin's list. */
        std::function<void (bool)> hideBlanks;
        /** A sound was starred (true) or no longer is: kept for this plugin. */
        std::function<void (const SoundChoice&, bool)> favorite;
    };

    SoundBrowser (std::vector<SoundChoice> all, const juce::String& current, const juce::String& pluginName, Callbacks cb,
                  bool hideBlankPresets = false)
        : sounds (std::move (all)), plugin (pluginName), callbacks (std::move (cb)), hideBlanks (hideBlankPresets)
    {
        for (auto& s : sounds) s.group = shownGroups (s);      // only shown and browsed by here

        SoundChoice before;
        before.from = SoundChoice::From::before;
        before.name = tr ("The preset before");
        before.detail = tr ("What {plugin} had when this list was opened", { { "plugin", plugin } });
        sounds.insert (sounds.begin(), before);

        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty (tr ("Search every group: name, bank or kind (\"pad warm\")"), theme::textDim);
        search.onTextChange = [this] { filter(); };
        search.addKeyListener (this);

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (34);
        // Typing goes on searching after a click in the list.
        list.setWantsKeyboardFocus (false);
        list.setMouseClickGrabsKeyboardFocus (false);
        list.setColour (juce::ListBox::backgroundColourId, theme::bgDark);

        addAndMakeVisible (keepBtn);
        keepBtn.setTooltip (tr ("Adds the preset {plugin} is playing now to this list, to choose in any sound: "
                                "pick one in the plugin's own window first (a Kontakt instrument, say)", { { "plugin", plugin } }));
        keepBtn.onClick = [this] { askToKeep(); };

        // Only where there are blank presets to hide.
        addChildComponent (hideBtn);
        hideBtn.setVisible (std::any_of (sounds.begin(), sounds.end(), hiddenAsBlank));
        hideBtn.setToggleState (hideBlanks, juce::dontSendNotification);
        hideBtn.setTooltip (tr ("Leaves out presets named INIT (a DX7's INIT VOICE): the blank sound a synth starts from. "
                            "For every plugin; ones you kept stay"));
        hideBtn.onClick = [this]
        {
            hideBlanks = hideBtn.getToggleState();
            if (callbacks.hideBlanks) callbacks.hideBlanks (hideBlanks);
            chosen = -1;
            filter();
        };

        addAndMakeVisible (favBtn);
        favBtn.setClickingTogglesState (true);
        favBtn.setColour (juce::TextButton::buttonOnColourId, theme::amber.withAlpha (0.35f));
        favBtn.setTooltip (tr ("Shows only your favorite presets, from every group at once. "
                           "Click the star at the end of a line (or Ctrl+D) to make one a favorite"));
        favBtn.onClick = [this]
        {
            chosen = -1;
            filter();
            list.scrollToEnsureRowIsOnscreen (0);
        };

        addAndMakeVisible (hint);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);

        playing = current;
        // Opens where the sound playing now is.
        for (const auto& s : sounds)
            if (s.from != SoundChoice::From::before && s.name == playing) { at = s.group; break; }
        filter();
        setSize (480, 600);
    }

    ~SoundBrowser() override { search.removeKeyListener (this); }

    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (28);
        favBtn.setBounds (top.removeFromRight (roomFor (favBtn, 110, 28)));
        top.removeFromRight (6);
        search.setBounds (top);
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (30);
        keepBtn.setBounds (bottom.removeFromRight (roomFor (keepBtn, 230, 30)));
        hideBtn.setBounds (bottom.removeFromLeft (i18n::current() == "en" ? 160 : bottom.getWidth() - 6));
        r.removeFromBottom (4);
        hint.setBounds (r.removeFromBottom (i18n::current() == "en" ? 34 : 50));     // a line more where words are longer
        list.setBounds (r);
    }

    /** A key that moves through the list, from the search box or anywhere else in
        the window: Up/Down, Page Up/Down, Home/End (nothing typed) play what they
        land on and rest on a group; Return opens the line chosen (the first, after
        typing); Right goes into a group; Left or Backspace, with nothing typed,
        comes back out of one. False for any other key. */
    bool navigate (const juce::KeyPress& k)
    {
        using KP = juce::KeyPress;
        const bool typed = search.getText().isNotEmpty();
        const int now = list.getSelectedRow(), last = (int) rows.size() - 1;
        const int page = juce::jmax (1, list.getHeight() / list.getRowHeight() - 1);
        auto moveTo = [this, last] (int row)
        {
            pick (juce::jlimit (0, last, row));
            list.scrollToEnsureRowIsOnscreen (list.getSelectedRow());
            return true;
        };
        if (k.isKeyCode (KP::downKey))     return moveTo (now + 1);
        if (k.isKeyCode (KP::upKey))       return moveTo (now - 1);
        if (k.isKeyCode (KP::pageDownKey)) return moveTo (now + page);
        if (k.isKeyCode (KP::pageUpKey))   return moveTo (now - page);
        if (! typed && k.isKeyCode (KP::homeKey)) return moveTo (0);
        if (! typed && k.isKeyCode (KP::endKey))  return moveTo (last);
        if (k.isKeyCode (KP::returnKey))
        {
            if (now >= 0) enter (now);
            else if (rows.size() > 1) enter (1);
            return true;
        }
        if (! typed && k.isKeyCode (KP::rightKey))
        {
            if (now >= 0 && rows[(size_t) now].sound < 0 && ! rows[(size_t) now].out) enter (now);
            return true;
        }
        if (k.getModifiers().isCommandDown() && juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode()) == 'D')
        {
            toggleFavorite (now);
            return true;
        }
        if (! typed && (k.isKeyCode (KP::leftKey) || k.isKeyCode (KP::backspaceKey)))
        {
            for (int row = 0; row <= last; ++row)
                if (rows[(size_t) row].out) { enter (row); break; }
            return true;
        }
        return false;
    }

    /** What the list shows, line by line: a group's name, or a sound's (for the tests). */
    juce::StringArray lines() const
    {
        juce::StringArray out;
        for (const auto& r : rows) out.add (r.sound >= 0 ? sounds[(size_t) r.sound].name : r.name);
        return out;
    }
    int selectedLine() const { return list.getSelectedRow(); }
    /** Whether the line shows a lit star (for the tests). */
    bool starred (int line) const
    {
        return line >= 0 && line < (int) rows.size() && rows[(size_t) line].sound > 0 && sounds[(size_t) rows[(size_t) line].sound].favorite;
    }

    /** Stars a sound's line, or puts its star out; nothing on a group or the sound before. */
    void toggleFavorite (int line)
    {
        if (line < 0 || line >= (int) rows.size()) return;
        const int index = rows[(size_t) line].sound;
        if (index <= 0) return;
        auto& s = sounds[(size_t) index];
        s.favorite = ! s.favorite;
        if (callbacks.favorite) callbacks.favorite (s, s.favorite);
        // Out of Favorites, it leaves the list; elsewhere only the star changes.
        if (favBtn.getToggleState() && ! s.favorite)
        {
            filter();
            pickQuietly (juce::jmin (line, (int) rows.size() - 1));
        }
        else list.repaintRow (line);
    }

    /** Favorites: only the starred sounds, from every group. */
    void showFavoritesOnly (bool only) { favBtn.setToggleState (only, juce::sendNotificationSync); }

private:
    // The search box's keys come here before it moves its caret; the rest of the window's when nothing there takes them.
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return navigate (k); }
    bool keyPressed (const juce::KeyPress& k) override { return navigate (k); }

    /** Return, or Right on a group: goes in or out, and the keys go on from where that lands --
        the way back out once inside, the group just left once out of it. */
    void enter (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto r = rows[(size_t) row];
        const auto left = at.isEmpty() ? juce::String() : at[at.size() - 1];
        open (row);
        if (r.sound >= 0) return;
        for (int i = 0; i < (int) rows.size(); ++i)
            if (r.out ? (rows[(size_t) i].sound < 0 && ! rows[(size_t) i].out && rows[(size_t) i].name == left) : rows[(size_t) i].out)
                { pick (i); list.scrollToEnsureRowIsOnscreen (i); return; }
    }

    /** Hide INIT leaves this one out. */
    bool shown (size_t i) const { return ! (hideBlanks && hiddenAsBlank (sounds[i])); }

    int getNumRows() override { return (int) rows.size(); }

    static constexpr int starWidth = favoriteStarWidth;

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        g.fillAll (selected ? theme::selected : (row % 2 == 0 ? theme::bgDark : theme::bgDark.brighter (0.03f)));
        const auto& r = rows[(size_t) row];
        if (r.sound < 0)
        {
            // A group to go into, or the way back out.
            g.setColour (r.out ? theme::textDim : juce::Colours::white);
            g.setFont (juce::FontOptions (14.0f, r.out ? juce::Font::plain : juce::Font::bold));
            const auto left = r.out ? "<   " + r.name : r.name;
            const int leftW = juce::jmin (w - 90, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), left) + 24);
            g.drawText (left, 10, 0, leftW, h, juce::Justification::centredLeft);
            // Beside the way out, where this is; beside a group, how many it holds.
            g.setColour (r.out ? juce::Colours::white : theme::textDim);
            g.setFont (juce::FontOptions (12.0f, r.out ? juce::Font::bold : juce::Font::plain));
            g.drawText (r.out ? r.detail : juce::String (r.count) + "   >", 10 + leftW, 0, w - 20 - leftW, h, juce::Justification::centredRight);
            return;
        }
        const auto& s = sounds[(size_t) r.sound];
        const bool before = s.from == SoundChoice::From::before;
        // Every sound but the one before has its star at the end of the line.
        const int textW = before ? w - 20 : w - 20 - starWidth;
        if (! before) paintFavoriteStar (g, { (float) (w - starWidth), 0.0f, (float) starWidth, (float) h }, s.favorite);
        g.setColour (! before && s.name == playing ? theme::amber : juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f, before ? juce::Font::italic : juce::Font::bold));
        if (r.detail.isEmpty()) { g.drawText (s.name, 10, 0, textW, h, juce::Justification::centredLeft); return; }
        g.drawText (s.name, 10, 2, textW, 17, juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (r.detail, 10, 18, textW, 14, juce::Justification::centredLeft);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { offerMenu (row); return; }
        // The star: only the star changes, the sound playing stays.
        if (row >= 0 && row < (int) rows.size() && rows[(size_t) row].sound > 0 && e.x >= list.getVisibleRowWidth() - starWidth)
        {
            toggleFavorite (row);
            if (! search.hasKeyboardFocus (false)) search.grabKeyboardFocus();
            return;
        }
        open (row);
        // The keys go on working after a click: they are the search box's.
        if (! search.hasKeyboardFocus (false)) search.grabKeyboardFocus();
    }
    void returnKeyPressed (int row) override { open (row); }
    /* Being selected plays nothing: the list selects a row on any click before it
       says where the click was, and one on the star, or the right button, must
       leave the sound playing as it is. Clicks play in open(), keys in navigate(). */

    /** A click or Return: into a group, back out of one, or the sound. */
    void open (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto r = rows[(size_t) row];
        if (r.sound >= 0) { pick (row); return; }
        if (r.out)
        {
            // Out past the groups that hold nothing but one other group.
            do at.remove (at.size() - 1); while (at.size() > floor.size() && passesThrough (at));
        }
        else
        {
            at.add (r.name);
            search.setText ({}, false);
        }
        chosen = -1;
        filter();
        list.scrollToEnsureRowIsOnscreen (0);
    }

    /** Rests on a line without playing it. */
    void pickQuietly (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const juce::ScopedValueSetter<bool> q (quiet, true);
        list.selectRow (row);
    }

    /** The arrow keys: plays a sound, only rests on a group. */
    void pick (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        {
            const juce::ScopedValueSetter<bool> q (quiet, true);
            list.selectRow (row);
        }
        const int index = rows[(size_t) row].sound;
        if (index < 0) return;
        if (index == chosen && index != 0) return;
        chosen = index;
        const auto& s = sounds[(size_t) index];
        playing = s.from == SoundChoice::From::before ? juce::String() : s.name;
        if (callbacks.choose) callbacks.choose (s);
        list.repaint();
    }

    void askToKeep()
    {
        auto* w = new juce::AlertWindow (tr ("Keep this preset"),
                                         tr ("A name for the preset {plugin} is playing now. It is added to this list, "
                                             "to choose in any sound with {plugin}.", { { "plugin", plugin } }), juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", playing, tr ("Name"));
        w->addButton (tr ("Keep"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<SoundBrowser> (this), w] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (sp == nullptr || r != 1 || name.isEmpty() || ! sp->callbacks.keep) return;
            if (auto added = sp->callbacks.keep (name))
            {
                added->group = shownGroups (*added);
                auto& all = sp->sounds;
                // A sound kept under a name already there replaces it.
                all.erase (std::remove_if (all.begin(), all.end(), [&] (const SoundChoice& c)
                                           { return c.from == SoundChoice::From::kept && c.name == added->name; }), all.end());
                all.insert (all.begin() + 1, *added);
                sp->playing = added->name;
                sp->at = added->group;
                sp->search.setText ({}, false);
                sp->chosen = -1;
                sp->filter();
            }
        }), true);
    }

    /** Right-click on a sound: star it or not, and forget one you kept. */
    void offerMenu (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const int index = rows[(size_t) row].sound;
        if (index <= 0) return;
        const auto& s = sounds[(size_t) index];
        juce::PopupMenu m;
        m.addItem (2, s.favorite ? tr ("Remove from favorites") : tr ("Add to favorites"));
        if (s.from == SoundChoice::From::kept) m.addItem (1, tr ("Remove \"{name}\" from the list", { { "name", s.name } }));
        m.showMenuAsync (juce::PopupMenu::Options(), [sp = juce::Component::SafePointer<SoundBrowser> (this), index, row] (int r)
        {
            if (sp == nullptr) return;
            if (r == 2) { sp->toggleFavorite (row); return; }
            if (r != 1 || ! sp->callbacks.forget) return;
            if (sp->callbacks.forget (sp->sounds[(size_t) index]))
            {
                sp->sounds.erase (sp->sounds.begin() + index);
                sp->chosen = -1;
                sp->filter();
            }
        });
    }

    static bool startsWith (const juce::StringArray& group, const juce::StringArray& path)
    {
        if (group.size() < path.size()) return false;
        for (int i = 0; i < path.size(); ++i) if (group[i] != path[i]) return false;
        return true;
    }

    /** The groups straight under a path, in the order they first come, and whether sounds sit there too. */
    juce::StringArray groupsUnder (const juce::StringArray& path, bool* soundsHere = nullptr) const
    {
        juce::StringArray under;
        if (soundsHere != nullptr) *soundsHere = false;
        for (size_t i = 1; i < sounds.size(); ++i)
        {
            const auto& g = sounds[i].group;
            if (! shown (i) || ! startsWith (g, path)) continue;
            if (g.size() > path.size()) under.addIfNotAlreadyThere (g[path.size()]);
            else if (soundsHere != nullptr) *soundsHere = true;
        }
        return under;
    }

    /** A group with nothing in it but one other group: not worth a stop. */
    bool passesThrough (const juce::StringArray& path) const
    {
        bool soundsHere = false;
        return groupsUnder (path, &soundsHere).size() == 1 && ! soundsHere;
    }

    void filter()
    {
        const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", "\"");
        const bool searching = words.joinIntoString ({}).isNotEmpty();
        const bool favorites = favBtn.getToggleState();
        int total = 0, starredCount = 0;
        for (size_t i = 1; i < sounds.size(); ++i)
        {
            total += shown (i) ? 1 : 0;
            starredCount += shown (i) && sounds[i].favorite ? 1 : 0;
        }

        // A short list is shown whole; a long one a group at a time.
        const bool grouped = total > shortList && ! groupsUnder ({}).isEmpty();
        floor.clear();
        if (grouped) while (passesThrough (floor)) floor.add (groupsUnder (floor)[0]);
        if (! grouped) at.clear();
        else
        {
            // Somewhere that is still there (a kept sound's group goes with its last sound).
            bool soundsHere = false;
            while (! at.isEmpty() && groupsUnder (at, &soundsHere).isEmpty() && ! soundsHere) at.remove (at.size() - 1);
            if (! startsWith (at, floor)) at = floor;
            while (passesThrough (at)) at.add (groupsUnder (at)[0]);
        }

        rows.clear();
        rows.push_back ({ 0, false, {}, 0, sounds[0].detail });
        int listed = 0;
        if (favorites || searching || ! grouped)
        {
            // Favorites, a search or a short list: one list, each line saying where it is.
            for (int i = 1; i < (int) sounds.size(); ++i)
            {
                if (! shown ((size_t) i) || (favorites && ! sounds[(size_t) i].favorite)) continue;
                const auto& s = sounds[(size_t) i];
                const auto where = s.group.joinIntoString ("  >  ");
                const auto detail = where.isEmpty() ? s.detail : s.detail.isEmpty() ? where : where + "  -  " + s.detail;
                const auto text = (s.name + " " + detail).toLowerCase();
                bool all = true;
                for (const auto& w : words) if (w.isNotEmpty() && ! text.contains (w)) { all = false; break; }
                if (all) { rows.push_back ({ i, false, {}, 0, detail }); ++listed; }
            }
        }
        else
        {
            if (at.size() > floor.size())
            {
                auto above = at; above.remove (above.size() - 1);
                while (above.size() > floor.size() && passesThrough (above)) above.remove (above.size() - 1);
                rows.push_back ({ -1, true, above.size() > floor.size() ? above[above.size() - 1] : tr ("All presets"), 0, at.joinIntoString ("  >  ") });
            }
            for (const auto& name : groupsUnder (at))
            {
                auto path = at; path.add (name);
                int count = 0;
                for (size_t i = 1; i < sounds.size(); ++i) if (shown (i) && startsWith (sounds[i].group, path)) ++count;
                rows.push_back ({ -1, false, name, count, {} });
            }
            for (int i = 1; i < (int) sounds.size(); ++i)
                if (shown ((size_t) i) && sounds[(size_t) i].group == at) { rows.push_back ({ i, false, {}, 0, sounds[(size_t) i].detail }); ++listed; }
        }

        const juce::ScopedValueSetter<bool> q (quiet, true);
        list.updateContent();
        list.deselectAllRows();
        list.repaint();
        const auto how = " " + tr ("Click a preset, or use Up and Down, to hear it while you play (Right goes into a group, Left back out):"
                                   " the sound keeps the last one chosen.");
        const juce::String some (listed), all (total);
        hint.setText (total == 0 ? tr ("No presets for {plugin} were found to list. Choose one in its own window, then Keep it here.", { { "plugin", plugin } })
                      : favorites && starredCount == 0 ? tr ("No favorites yet. Click the star at the end of a preset's line (or press Ctrl+D) "
                                                             "to make it one; click Favorites again to see every preset.")
                      : favorites ? tr ("{listed} of {total} favorites, from every group.", { { "listed", some }, { "total", juce::String (starredCount) } }) + how
                      : searching || ! grouped ? tr ("{listed} of {total} presets.", { { "listed", some }, { "total", all } }) + how
                      : tr ("{total} presets, in groups: click a group to go into it, or type to search them all.", { { "total", all } }) + how,
                      juce::dontSendNotification);
    }

    /** One line of the list: a sound, a group to go into, or the way back out. */
    struct Row
    {
        int sound = -1;          // its place in sounds; -1 for a group
        bool out = false;        // the way back out
        juce::String name;       // a group's
        int count = 0;           // a group's sounds, the ones in its own groups too
        juce::String detail;     // a sound's second line
    };
    static constexpr int shortList = 24;

    std::vector<SoundChoice> sounds;         // [0]: the sound before
    std::vector<Row> rows;
    juce::StringArray at, floor;             // the group shown, and the outermost one worth showing
    juce::String plugin, playing;
    int chosen = -1;
    Callbacks callbacks;
    bool quiet = false;

    juce::TextEditor search;
    juce::ListBox list;
    juce::Label hint;
    juce::TextButton keepBtn { tr ("Keep the preset playing now...") };
    juce::ToggleButton hideBtn { tr ("Hide INIT presets") };
    juce::TextButton favBtn { tr ("Favorites") };
    bool hideBlanks = false;
};

} // namespace perf
