#pragma once

#include "SoundIndex.h"
#include "SfzSynth.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace perf
{

/** Find a sound: every sound on this computer in one list -- ready sounds,
    sampled instruments, and the sounds every plugin has in files -- searched by
    name, plugin, kind and the maker's groups and tags ("warm pad", "dx7 bass",
    "surge keys"). Return, a double click or Add puts the one chosen into the
    sound being edited: a ready sound as Ready sound does, anything else as a
    new instrument playing it. The list comes in two goes: what is quick to
    read at once, the plugins' files when they have been read. */
class SoundFinder : public juce::Component,
                    private juce::ListBoxModel,
                    private juce::KeyListener
{
public:
    std::function<void (const FoundSound&)> add;

    SoundFinder()
    {
        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty ("Type a sound, a plugin or a kind: \"warm pad\", \"dx7 bass\", \"surge keys\"", theme::textDim);
        search.onTextChange = [this] { filter(); };
        search.addKeyListener (this);

        addAndMakeVisible (kindBox);
        kindBox.addItem ("Every kind", 1);
        const auto kinds = SfzSynth::categories();
        for (int i = 0; i < kinds.size(); ++i) kindBox.addItem (kinds[i], i + 2);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.onChange = [this] { filter(); };

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (36);
        list.setWantsKeyboardFocus (false);
        list.setMouseClickGrabsKeyboardFocus (false);
        list.setColour (juce::ListBox::backgroundColourId, theme::bgDark);

        addAndMakeVisible (addBtn);
        addBtn.setTooltip ("Puts the sound chosen into the sound you are editing: a ready sound as Ready sound does, "
                           "anything else as a new instrument playing it (remove the ones you do not want)");
        addBtn.onClick = [this] { addChosen(); };

        addAndMakeVisible (hint);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);

        filter();
        setSize (640, 640);
    }

    ~SoundFinder() override { search.removeKeyListener (this); }

    /** More sounds found: added to the list, which keeps what is typed. `done` when nothing more is coming. */
    void addSounds (std::vector<FoundSound> more, bool done)
    {
        sounds.insert (sounds.end(), std::make_move_iterator (more.begin()), std::make_move_iterator (more.end()));
        looking = ! done;
        filter();
    }

    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (28);
        kindBox.setBounds (top.removeFromRight (170));
        top.removeFromRight (6);
        search.setBounds (top);
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (30);
        addBtn.setBounds (bottom.removeFromRight (200));
        r.removeFromBottom (4);
        hint.setBounds (r.removeFromBottom (34));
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

    /** Up, Down, Page Up and Down move through the list; Return adds the one chosen (the first, after typing). */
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
        return false;
    }

private:
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return navigate (k); }
    bool keyPressed (const juce::KeyPress& k) override { return navigate (k); }

    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto& s = sounds[(size_t) shown[(size_t) row]];
        g.fillAll (selected ? theme::selected : (row % 2 == 0 ? theme::bgDark : theme::bgDark.brighter (0.03f)));
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (s.name, 10, 2, w - 20, 17, juce::Justification::centredLeft);
        // What plays it, in amber for the finished ones.
        g.setFont (juce::FontOptions (12.0f));
        const auto who = s.plugin + "  -  " + s.kind;
        const int whoW = juce::jmin (w / 2, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), who) + 16);
        g.setColour (s.type == FoundSound::Type::ready ? theme::amber : theme::textDim.brighter (0.3f));
        g.drawText (who, 10, 19, whoW, 14, juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.drawText (s.where, 10 + whoW, 19, w - 20 - whoW, 14, juce::Justification::centredLeft);
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { addChosen(); }
    void listBoxItemClicked (int, const juce::MouseEvent&) override { if (! search.hasKeyboardFocus (false)) search.grabKeyboardFocus(); }
    void returnKeyPressed (int) override { addChosen(); }

    void addChosen()
    {
        int row = list.getSelectedRow();
        if (row < 0 && ! shown.empty()) row = 0;          // Return after typing: the best one
        if (row < 0 || row >= (int) shown.size() || ! add) return;
        add (sounds[(size_t) shown[(size_t) row]]);
    }

    void filter()
    {
        const int id = kindBox.getSelectedId();
        const auto kind = id > 1 ? kindBox.getItemText (id - 1) : juce::String();
        shown = SoundIndex::search (sounds, search.getText(), kind);
        list.updateContent();
        list.deselectAllRows();
        list.scrollToEnsureRowIsOnscreen (0);
        list.repaint();
        int presets = 0;
        for (const auto& s : sounds) presets += s.type == FoundSound::Type::preset ? 1 : 0;
        juce::String text = juce::String ((int) shown.size()) + " of " + juce::String ((int) sounds.size()) + " sounds";
        text << (looking ? ", still looking through the plugins' sounds..." : " (" + juce::String (presets) + " of them plugins' presets).");
        text << " Return or a double click puts the one chosen into this sound.";
        hint.setText (text, juce::dontSendNotification);
    }

    std::vector<FoundSound> sounds;
    std::vector<int> shown;
    bool looking = true;
    juce::TextEditor search;
    juce::ComboBox kindBox;
    juce::ListBox list;
    juce::Label hint;
    juce::TextButton addBtn { "Add to this sound" };
};

} // namespace perf
