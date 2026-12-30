#include "ControllerWindows.h"
#include "Theme.h"
#include "FitRow.h"
#include "ParamPicker.h"
#include "PanelParams.h"
#include "RemotePlugin.h"

namespace perf
{
using namespace juce;

namespace
{
    using namespace perf::theme;

    String noteName (int n) { return MidiMessage::getMidiNoteName (n, true, true, 4); }

    struct NamedColour { const char* name; uint32 rgb; };
    /** Named in English, shown through tr(). */
    const auto keyColourNames = [] { return trNames ("Orange", "Red", "Yellow", "Green", "Teal", "Blue", "Violet", "Pink", "White"); };
    const NamedColour keyColourChoices[] = {
        { "Orange", 0xff8a00 }, { "Red", 0xff3c3c }, { "Yellow", 0xffdc00 }, { "Green", 0x3cdc3c },
        { "Teal", 0x00e6c8 }, { "Blue", 0x00b4ff }, { "Violet", 0x5a64ff }, { "Pink", 0xff3cc8 }, { "White", 0xffffff },
    };

    Label& caption (Label& l, const String& text)
    {
        l.setText (text, dontSendNotification);
        l.setFont (FontOptions (11.0f, Font::bold));
        l.setColour (Label::textColourId, textDim);
        return l;
    }

    /** How StageRig talks to a keyboard (ControlSurface::getLanguage()): compared and reported in English, shown through this. */
    String shownLanguage (const String& language)
    {
        static const auto known = trNames ("plain MIDI", "standard MIDI-CI", "Novation's published protocol", "Native Instruments' DAW protocol",
                                           "its USB connection, as StageRig worked it out (experimental)");
        return known.contains (language) ? tr (language) : language;
    }

    /** How wide a caption beside a box is: as designed, or as its words need. */
    int roomFor (const Label& l, int designed)
    {
        return i18n::current() == "en" ? designed : jmax (designed, GlyphArrangement::getStringWidthInt (l.getFont(), l.getText()) + 14);
    }
    using perf::roomFor;

    /** ... and a button whose words change: room for all of them. */
    int roomForAny (TextButton& b, const StringArray& words, int designed, int height)
    {
        if (i18n::current() == "en") return designed;
        const auto now = b.getButtonText();
        int w = designed;
        for (const auto& t : words) { b.setButtonText (t); w = perf::roomFor (b, w, height); }
        b.setButtonText (now);
        return w;
    }

    Component* launch (Component* content, const String& title, int w, int h)
    {
        content->setSize (w, h);
        return perf::theme::launchDialog (content, title, 0, 0);
    }
}

//==============================================================================
namespace
{
/** What the keyboard's eight knobs turn on one instrument, shown as the
    eight knobs: each box is a knob, named and valued, lit when that knob is
    turned. Click one to change it underneath. The layout is the plugin's, so
    every program with it shares it; it starts automatic (the maker's pages,
    or StageRig's picks) and becomes yours, saved as you go, the moment one
    thing is changed. Nothing here is about keyboards: what a knob turns is
    the same on all of them. */
class ControlMapEditor : public Component, private Timer, private Engine::Listener
{
public:
    ControlMapEditor (Engine& e, SurfaceHub& h, ControlMapLibrary& lib, int in, int prog, int sl, std::function<void()> ch)
        : engine (e), hub (h), library (lib), input (in), program (prog), slot (sl), changed (std::move (ch))
    {
        if (const auto* sd = slotAt()) plugin = sd->plugin;
        engine.addListener (this);

        addAndMakeVisible (title);
        title.setFont (FontOptions (18.0f, Font::bold));
        title.setText (tr ("Physical knobs for {plugin}", { { "plugin", plugin.name } }), dontSendNotification);
        addAndMakeVisible (subtitle);
        subtitle.setColour (Label::textColourId, textDim);
        subtitle.setJustificationType (Justification::topLeft);
        subtitle.setText (tr ("How it works: turning knob 1 to 8 on your keyboard turns the parameter in box 1 to 8 here, the same in every sound with {plugin}. "
                          "It takes a keyboard StageRig can talk to: a Komplete Kontrol (S MK1, MK2, MK3, A or M), a Launchkey MK4, any MIDI 2.0 keyboard, "
                          "or one whose eight knobs you taught in the Controls panel. Those with a screen show these names and values.", { { "plugin", plugin.name } }), dontSendNotification);

        for (auto* b : { &knobsTab, &buttonsTab, &keysTab })
        {
            addAndMakeVisible (b);
            b->setClickingTogglesState (true);
            b->setRadioGroupId (1);
            b->onClick = [this] { showTab(); };
        }
        knobsTab.setToggleState (true, dontSendNotification);

        addAndMakeVisible (caption (layoutCap, tr ("LAYOUT")));
        addAndMakeVisible (layoutBox);
        layoutBox.onChange = [this] { chooseLayout(); };
        addAndMakeVisible (shareBtn);
        shareBtn.onClick = [this] { shareMenu(); };

        addAndMakeVisible (addPageBtn);
        addPageBtn.setTooltip (tr ("Another page of eight knobs: the keyboard's page buttons step to it"));
        addPageBtn.onClick = [this] { makeOwn(); edit.pages.push_back ({ "Page " + String ((int) edit.pages.size() + 1), {} }); page = (int) edit.pages.size() - 1; saveAndShow(); };
        addAndMakeVisible (removePageBtn);
        removePageBtn.onClick = [this]
        {
            makeOwn();
            if (edit.pages.size() <= 1) return;
            edit.pages.erase (edit.pages.begin() + page);
            page = jmax (0, page - 1);
            saveAndShow();
        };
        addChildComponent (pageBox);
        pageBox.onChange = [this] { if (pageBox.getSelectedId() > 0 && pageBox.getSelectedId() - 1 != page) { page = pageBox.getSelectedId() - 1; showAll(); } };
        addAndMakeVisible (pageNameEd);
        pageNameEd.setTextToShowWhenEmpty (tr ("Page name"), textDim);
        pageNameEd.setTooltip (tr ("The page's name, shown when you step to it"));
        pageNameEd.onReturnKey = pageNameEd.onFocusLost = [this] { renamePage(); };

        for (int k = 0; k < ControlPage::numKnobs; ++k)
        {
            auto& t = tiles[(size_t) k];
            addAndMakeVisible (t);
            t.number = k + 1;
            t.onClick = [this, k] { select (k); };
        }

        addAndMakeVisible (caption (editCap, ""));
        addAndMakeVisible (paramPicker);
        paramPicker.onChange = [this] { pickParam (paramPicker.getSelectedId() - 2); };
        addAndMakeVisible (labelEd);
        labelEd.setTextToShowWhenEmpty (tr ("Name on the screen (the parameter's own when empty)"), textDim);
        labelEd.onReturnKey = labelEd.onFocusLost = [this] { renameKnob(); };
        addAndMakeVisible (shownAs);
        shownAs.setText (tr ("Shown as"), dontSendNotification);
        shownAs.setColour (Label::textColourId, textDim);
        shownAs.setJustificationType (Justification::centredRight);
        for (auto* b : { &asKnobBtn, &asButtonBtn })
        {
            addAndMakeVisible (*b);
            b->setClickingTogglesState (true);
            b->setRadioGroupId (7301);
            b->setColour (TextButton::buttonOnColourId, accentDim);
            b->setTooltip (tr ("A knob turns through a range. A button is on or off: the Stage view and the tablet show it as a switch, one tap to flip. "
                           "Choose Button for an on/off control the plugin gives as a range (Kontakt's all are); "
                           "one the plugin says is on or off is a button already."));
            b->onClick = [this, b]
            {
                if (! b->getToggleState()) return;
                const ControlPage* pg = page < (int) edit.pages.size() ? &edit.pages[(size_t) page] : nullptr;
                const bool have = pg != nullptr && selected < (int) pg->knobs.size() && ! pg->knobs[(size_t) selected].isEmpty();
                if (! have) { showSelected(); return; }
                if (b == &asKnobBtn)
                {
                    if (! pg->knobs[(size_t) selected].isSwitch) return;
                    knobForEdit().isSwitch = false;         // one marked a switch in its place, from before there were buttons
                    saveAndShow();
                    return;
                }
                // A button: it leaves the knobs and joins the buttons.
                auto moved = knobForEdit();
                moved.isSwitch = true;
                bool already = false;
                for (const auto& hb : edit.buttons) already = already || paramIndexOf (hb) == paramIndexOf (moved);
                if (! already && (int) edit.buttons.size() < ControlMap::maxButtons) edit.buttons.push_back (moved);
                knobForEdit() = {};
                trimPage();
                saveAndShow();
                status.setText (tr ("{name} is a button now: it is on the Buttons tab, and knob {n} is free.",
                                    { { "name", moved.label.isNotEmpty() ? moved.label : moved.paramName }, { "n", String (selected + 1) } }), dontSendNotification);
            };
        }
        asKnobBtn.setConnectedEdges (Button::ConnectedOnRight);
        asButtonBtn.setConnectedEdges (Button::ConnectedOnLeft);
        addAndMakeVisible (fromWindowBtn);
        fromWindowBtn.setTooltip (tr ("Opens the plugin's window: move the control you want, and this knob turns it"));
        fromWindowBtn.onClick = [this] { pickFromWindow(); };
        addAndMakeVisible (clearBtn);
        clearBtn.onClick = [this] { pickParam (-1); };

        addChildComponent (caption (buttonsCap, tr ("BUTTONS: this instrument's on/off controls, the ones wanted most first")));
        addChildComponent (buttonsList);
        buttonsList.setModel (&buttonsModel);
        buttonsList.setRowHeight (28);
        buttonsList.setColour (ListBox::backgroundColourId, bgRow);
        addChildComponent (buttonsHelp);
        buttonsHelp.setColour (Label::textColourId, textDim);
        buttonsHelp.setJustificationType (Justification::topLeft);
        buttonsHelp.setText (tr ("A button is on or off. It is a button to press on the Stage view and on the tablet, above the knobs, and takes none of the "
                             "keyboard's eight knobs. Add one from the list of the plugin's controls, or press it in the plugin's own window. "
                             "On a knob, Make it a button moves it here."), dontSendNotification);
        addChildComponent (buttonPicker);
        buttonPicker.onChange = [this] { addButton (buttonPicker.getSelectedId() - 2); };
        addChildComponent (buttonFromWindow);
        buttonFromWindow.setTooltip (tr ("Opens the plugin's window: press the button you want there, and it is added here"));
        buttonFromWindow.onClick = [this]
        {
            if (! stillHere() || livePlugin() == nullptr) return;
            waitingForButton = ! waitingForButton;
            waitingForWindow = false;
            if (waitingForButton)
                if (const auto problem = engine.openPluginWindow (input, program, slot, -1); problem.isNotEmpty())
                { status.setText (problem, dontSendNotification); waitingForButton = false; }
            showButtonSelected();
        };
        addChildComponent (buttonNameEd);
        buttonNameEd.setTextToShowWhenEmpty (tr ("Name on the button (the control's own when empty)"), textDim);
        buttonNameEd.onReturnKey = buttonNameEd.onFocusLost = [this]
        {
            const int row = buttonsList.getSelectedRow();
            if (row < 0 || row >= (int) edit.buttons.size() || edit.buttons[(size_t) row].label == buttonNameEd.getText().trim()) return;
            makeOwn();
            edit.buttons[(size_t) row].label = buttonNameEd.getText().trim();
            saveAndShow();
            buttonsList.selectRow (row);
        };
        for (auto* b : { &buttonEarlier, &buttonLater, &buttonRemove }) addChildComponent (b);
        buttonEarlier.onClick = [this] { moveButton (-1); };
        buttonLater.onClick = [this] { moveButton (1); };
        buttonRemove.onClick = [this]
        {
            const int row = buttonsList.getSelectedRow();
            if (row < 0 || row >= (int) edit.buttons.size()) return;
            makeOwn();
            edit.buttons.erase (edit.buttons.begin() + row);
            saveAndShow();
            buttonsList.selectRow (jmin (row, (int) edit.buttons.size() - 1));
        };

        addAndMakeVisible (caption (keysCap, tr ("KEY COLOURS: keyswitches, a kit's pads, the range that plays")));
        addAndMakeVisible (keysView);
        keysView.setViewedComponent (&keysList, false);
        keysView.setScrollBarsShown (true, false);
        addAndMakeVisible (addKeysBtn);
        addKeysBtn.onClick = [this] { makeOwn(); storeKeys(); edit.keys.push_back ({ 36, 47, keyColourChoices[edit.keys.size() % 9].rgb, {} }); saveAndShow(); };

        addAndMakeVisible (where);
        where.setColour (Label::textColourId, textDim);
        addAndMakeVisible (status);
        status.setColour (Label::textColourId, textDim);

        fillParams();
        load();
        showTab();
        startTimerHz (15);
    }

    ~ControlMapEditor() override
    {
        engine.removeListener (this);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (26);
        keysTab.setBounds (top.removeFromRight (roomFor (keysTab, 110, 26)));
        top.removeFromRight (4);
        buttonsTab.setBounds (top.removeFromRight (roomForAny (buttonsTab, { tr ("Buttons ({n})", { { "n", "88" } }) }, 80, 26)));
        top.removeFromRight (4);
        knobsTab.setBounds (top.removeFromRight (roomFor (knobsTab, 80, 26)));
        title.setBounds (top);
        subtitle.setBounds (r.removeFromTop (i18n::current() == "en" ? 50 : 66));      // a line more where words are longer
        r.removeFromTop (6);

        auto row = r.removeFromTop (26);
        layoutCap.setBounds (row.removeFromLeft (roomFor (layoutCap, 56)));
        shareBtn.setBounds (row.removeFromRight (roomFor (shareBtn, 90, 26)));
        row.removeFromRight (8);
        layoutBox.setBounds (row);
        r.removeFromTop (12);

        auto bottom = r.removeFromBottom (20);
        status.setBounds (bottom);
        where.setBounds (r.removeFromBottom (20));
        r.removeFromBottom (6);

        // Knobs: the pages, the eight boxes, and the chosen one's editor.
        auto knobsArea = r;
        row = knobsArea.removeFromTop (26);
        removePageBtn.setBounds (row.removeFromRight (roomFor (removePageBtn, 110, 26)));
        row.removeFromRight (4);
        addPageBtn.setBounds (row.removeFromRight (roomFor (addPageBtn, 80, 26)));
        row.removeFromRight (8);
        pageNameEd.setBounds (row.removeFromRight (160));
        row.removeFromRight (8);
        pageTabsArea = row;
        layoutPageTabs();
        knobsArea.removeFromTop (10);
        auto tileRow = knobsArea.removeFromTop (118);
        const int gap = 6, w = (tileRow.getWidth() - gap * 7) / 8;
        for (int k = 0; k < ControlPage::numKnobs; ++k)
            tiles[(size_t) k].setBounds (tileRow.getX() + k * (w + gap), tileRow.getY(), w, tileRow.getHeight());
        knobsArea.removeFromTop (12);
        editCap.setBounds (knobsArea.removeFromTop (18));
        row = knobsArea.removeFromTop (28);
        clearBtn.setBounds (row.removeFromRight (roomFor (clearBtn, 70, 28)));
        row.removeFromRight (4);
        fromWindowBtn.setBounds (row.removeFromRight (roomForAny (fromWindowBtn, { tr ("Move it in the plugin now..."), tr ("Pick it in the plugin's window") }, 190, 28)));
        row.removeFromRight (8);
        paramPicker.setBounds (row);
        knobsArea.removeFromTop (6);
        row = knobsArea.removeFromTop (26);
        asButtonBtn.setBounds (row.removeFromRight (roomFor (asButtonBtn, 130, 26)));
        asKnobBtn.setBounds (row.removeFromRight (roomFor (asKnobBtn, 70, 26)));
        shownAs.setBounds (row.removeFromRight (roomFor (shownAs, 74)));
        row.removeFromRight (4);
        labelEd.setBounds (row);

        // Buttons.
        {
            auto b = r;
            buttonsCap.setBounds (b.removeFromTop (22));
            auto add = b.removeFromBottom (28);
            buttonFromWindow.setBounds (add.removeFromRight (roomForAny (buttonFromWindow, { tr ("Press it in the plugin now..."), tr ("Pick it in the plugin's window") }, 220, 28)));
            add.removeFromRight (8);
            buttonPicker.setBounds (add);
            b.removeFromBottom (6);
            auto acts = b.removeFromBottom (26);
            buttonRemove.setBounds (acts.removeFromRight (roomFor (buttonRemove, 80, 26))); acts.removeFromRight (4);
            buttonLater.setBounds (acts.removeFromRight (roomFor (buttonLater, 70, 26))); acts.removeFromRight (4);
            buttonEarlier.setBounds (acts.removeFromRight (roomFor (buttonEarlier, 70, 26))); acts.removeFromRight (8);
            buttonNameEd.setBounds (acts);
            b.removeFromBottom (6);
            buttonsHelp.setBounds (b.removeFromBottom (48));
            b.removeFromBottom (4);
            buttonsList.setBounds (b);
        }

        // Keys.
        auto keysArea = r;
        row = keysArea.removeFromTop (26);
        addKeysBtn.setBounds (row.removeFromRight (roomFor (addKeysBtn, 110, 26)));
        keysCap.setBounds (row);
        keysArea.removeFromTop (4);
        keysView.setBounds (keysArea);
        layoutKeys();
    }

private:
    /** One knob: its name, what it turns, and where it is. */
    struct Tile : public Component
    {
        int number = 1;
        String name, param, value;
        float level = -1.0f;
        bool selected = false, lit = false, empty = true, isSwitch = false;
        std::function<void()> onClick;

        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (lit ? accentDim : bgRow);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (selected ? accent : border.brighter (0.25f));
            g.drawRoundedRectangle (r, 6.0f, selected ? 2.0f : 1.0f);

            auto inner = getLocalBounds().reduced (6);
            g.setColour (textDim);
            g.setFont (FontOptions (10.5f));
            g.drawText (tr ("KNOB {n}", { { "n", String (number) } }), inner.removeFromTop (14), Justification::centred);

            auto dial = inner.removeFromTop (46).toFloat().withSizeKeepingCentre (40.0f, 40.0f);
            if (isSwitch)
            {
                // A button: lit when on.
                const auto pill = dial.withSizeKeepingCentre (56.0f, 26.0f);
                const bool on = level >= 0.5f;
                g.setColour (on ? accentDim : border);
                g.fillRoundedRectangle (pill, 6.0f);
                g.setColour (on ? accent : border.brighter (0.4f));
                g.drawRoundedRectangle (pill, 6.0f, 1.5f);
                g.setColour (Colours::white);
                g.setFont (FontOptions (12.0f, Font::bold));
                g.drawText (level < 0.0f ? tr ("button") : tr (on ? "ON" : "OFF"), pill.toNearestInt(), Justification::centred);
            }
            else
            {
            // The knob itself: an arc to where it is.
            const float range = MathConstants<float>::pi * 1.5f;
            Path track;
            track.addCentredArc (dial.getCentreX(), dial.getCentreY(), 17.0f, 17.0f, 0.0f, -range / 2.0f, range / 2.0f, true);
            g.setColour (border.brighter (0.4f));
            g.strokePath (track, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            if (level >= 0.0f)
            {
                Path on;
                on.addCentredArc (dial.getCentreX(), dial.getCentreY(), 17.0f, 17.0f, 0.0f, -range / 2.0f, -range / 2.0f + range * level, true);
                g.setColour (accent);
                g.strokePath (on, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            }

            g.setColour (empty ? textDim : Colours::white);
            g.setFont (FontOptions (13.5f, Font::bold));
            g.drawFittedText (empty ? tr ("(nothing)") : name, inner.removeFromTop (20), Justification::centred, 1, 0.8f);
            g.setColour (textDim);
            g.setFont (FontOptions (11.5f));
            g.drawFittedText (value.isNotEmpty() ? value : param, inner.removeFromTop (16), Justification::centred, 1, 0.8f);
            if (value.isNotEmpty() && param.isNotEmpty() && param != name)
                g.drawFittedText (param, inner.removeFromTop (14), Justification::centred, 1, 0.8f);
        }
        void mouseDown (const MouseEvent&) override { if (onClick) onClick(); }
    };

    struct KeyRow : public Component
    {
        TextEditor low, high, label;
        ComboBox colour;
        TextButton remove { "x" };
        KeyRow()
        {
            for (auto* c : std::initializer_list<Component*> { &low, &high, &label, &colour, &remove }) addAndMakeVisible (c);
            low.setTooltip (tr ("The lowest key, as a note (C1, F#2) or a number, as the plugin hears it"));
            high.setTooltip (tr ("The highest key"));
            label.setTextToShowWhenEmpty (tr ("What these keys are (\"Articulations\")"), textDim);
            for (int i = 0; i < (int) std::size (keyColourChoices); ++i) colour.addItem (tr (keyColourChoices[i].name), i + 1);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 2);
            remove.setBounds (r.removeFromRight (26)); r.removeFromRight (6);
            low.setBounds (r.removeFromLeft (64)); r.removeFromLeft (4);
            high.setBounds (r.removeFromLeft (64)); r.removeFromLeft (6);
            colour.setBounds (r.removeFromLeft (100)); r.removeFromLeft (6);
            label.setBounds (r);
        }
    };

    /** Whatever plugin sits in this window's slot now, or null when there is none. */
    const SlotDef* slotAt() const
    {
        const auto& inputs = engine.getSetup().inputs;
        if (input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return nullptr;
        const auto& prog = inputs[(size_t) input].programs[(size_t) program];
        if (slot < 0 || slot >= (int) prog.slots.size() || ! prog.slots[(size_t) slot].isPlugin()) return nullptr;
        return &prog.slots[(size_t) slot];
    }

    /** The instrument this window is for, or null once it is gone (removed,
        replaced by another plugin, or its input). Only meaningful after the
        constructor has taken the plugin from the slot. */
    const SlotDef* slotDef() const
    {
        const auto* sd = slotAt();
        return sd != nullptr && sd->plugin.name == plugin.name && sd->plugin.fileOrIdentifier == plugin.fileOrIdentifier ? sd : nullptr;
    }
    RemotePlugin* livePlugin() const { return slotDef() != nullptr && engine.isPluginAlive (input, program, slot) ? engine.getPlugin (input, program, slot) : nullptr; }

    /** The instrument went (or another took its place): the window closes rather than edit the wrong thing. */
    bool stillHere()
    {
        if (slotDef() != nullptr) return true;
        if (! closing)
        {
            closing = true;
            MessageManager::callAsync ([sp = SafePointer<ControlMapEditor> (this)]
            {
                if (sp == nullptr) return;
                if (auto* dw = sp->findParentComponentOfClass<DialogWindow>()) delete dw;
            });
        }
        return false;
    }
    void setupChanged() override                        { stillHere(); }
    void programContentChanged (int, int) override      { stillHere(); }

    void fillParams()
    {
        auto* p = livePlugin();
        params = p != nullptr ? p->getParameters() : ParamInfoList();
        paramPicker.clear (dontSendNotification);
        paramPicker.addItem (tr ("(nothing)"), 1);
        buttonPicker.clear (dontSendNotification);
        buttonPicker.addItem (tr ("Add a button: choose the control..."), 1);
        for (const auto& prm : params)
            if (prm.midiController < 0) { paramPicker.addItem (prm, prm.index + 2); buttonPicker.addItem (prm, prm.index + 2); }
        buttonPicker.setSelectedId (1, dontSendNotification);
    }

    int paramIndexOf (const ControlKnob& knob) const
    {
        for (const auto& prm : params)
            if ((knob.paramId.isNotEmpty() && prm.id == knob.paramId) || (knob.paramId.isEmpty() && knob.paramName.isNotEmpty() && prm.name.equalsIgnoreCase (knob.paramName)))
                return prm.index;
        return -1;
    }

    /** What is in use now: one of yours, or the automatic pages made into a layout to show (not saved). */
    void load()
    {
        if (! stillHere()) return;
        names.clear();
        for (const auto* m : library.forPlugin (plugin)) names.add (m->name);
        const auto chosen = slotDef()->controlMap;
        own = false;
        edit = {};
        if (chosen != "-")
            if (const auto* m = library.find (plugin, chosen)) { edit = *m; own = true; }
        if (! own) edit = automaticLayout();

        layoutBox.clear (dontSendNotification);
        layoutBox.addItem (automaticName(), 1);
        for (int i = 0; i < names.size(); ++i) layoutBox.addItem (tr ("Yours: {name}", { { "name", names[i] } }), 10 + i);
        layoutBox.setSelectedId (own ? 10 + jmax (0, names.indexOf (edit.name, true)) : 1, dontSendNotification);
        page = jlimit (0, jmax (0, (int) edit.pages.size() - 1), page);
        showAll();
    }

    String automaticName() const
    {
        // The sound it was given has pages of its own (a Kontakt instrument's): those, by its name.
        if (const auto* sd = slotDef(); sd != nullptr && library.nksOfFile (sd->soundFile) != nullptr)
            return sd->soundName.isNotEmpty() ? tr ("Automatic: the maker's pages for {sound}", { { "sound", sd->soundName } }) : tr ("Automatic: the maker's pages for this sound");
        if (const auto* nks = library.findNks (plugin))
            return nks->vendor.isNotEmpty() ? tr ("Automatic: {maker}'s own pages", { { "maker", nks->vendor } }) : tr ("Automatic: the maker's own pages");
        return tr ("Automatic: StageRig's picks, then every parameter");
    }

    ControlMap automaticLayout() const
    {
        if (livePlugin() == nullptr)
        {
            ControlMap m;
            m.pluginName = plugin.name;
            m.pluginManufacturer = plugin.manufacturerName;
            return m;
        }
        return hub.automaticMapFor (input, program, slot);
    }

    /** About to change something: an automatic layout becomes yours first. */
    void makeOwn()
    {
        storeKeys();
        if (own) return;
        auto m = automaticLayout();
        m.name = hub.newLayoutNameFor (input, program, slot);
        if (m.name.isEmpty()) m.name = plugin.name;
        if (const auto* nks = library.findNks (plugin)) m.notes = "Made from " + (nks->vendor.isNotEmpty() ? nks->vendor + "'s" : String ("the maker's")) + " pages.";
        m.keys = edit.keys;
        edit = m;
        own = true;
        madeOwn = true;
    }

    void saveAndShow()
    {
        if (! stillHere()) return;
        if (own)
        {
            if (const auto r = library.save (edit); r.failed()) { status.setText (r.getErrorMessage(), dontSendNotification); return; }
            engine.setSlotControlMap (input, program, slot, edit.name);
            hub.libraryChanged();
            if (changed) changed();
            status.setText (madeOwn ? tr ("Saved as your layout \"{name}\": every sound with {plugin} now uses it. "
                                          "Automatic is still there in Layout.", { { "name", edit.name }, { "plugin", plugin.name } })
                                    : tr ("Saved."), dontSendNotification);
            madeOwn = false;
        }
        const int keepPage = page, keepSel = selected;
        load();
        page = jlimit (0, jmax (0, (int) edit.pages.size() - 1), keepPage);
        selected = keepSel;
        showAll();
    }

    void chooseLayout()
    {
        if (! stillHere()) return;
        const int id = layoutBox.getSelectedId();
        storeKeys();
        engine.setSlotControlMap (input, program, slot, id >= 10 ? names[id - 10] : String ("-"));
        hub.libraryChanged();
        if (changed) changed();
        page = 0;
        load();
        status.setText (id >= 10 ? String() : tr ("Automatic: StageRig works the pages out. Change a knob to make them yours."), dontSendNotification);
    }

    void showAll()
    {
        buttonsList.updateContent();
        buttonsList.repaint();
        showButtonSelected();
        // Page tabs: made again only when the pages change, never from inside a tab's own click.
        StringArray tabNames;
        for (int i = 0; i < (int) edit.pages.size(); ++i)
            tabNames.add (shownPageName (edit.pages[(size_t) i].name, i));
        bool sameTabs = tabNames.size() == (int) pageTabs.size();
        for (int i = 0; sameTabs && i < tabNames.size(); ++i)
            sameTabs = pageTabs[(size_t) i]->getButtonText() == tabNames[i];
        if (! sameTabs)
        {
            pageTabs.clear();
            for (int i = 0; i < tabNames.size(); ++i)
            {
                auto b = std::make_unique<TextButton> (tabNames[i]);
                b->setRadioGroupId (2);
                b->onClick = [this, i]
                {
                    if (i == page) { showTabStates(); return; }
                    page = i;
                    MessageManager::callAsync ([sp = SafePointer<ControlMapEditor> (this)] { if (sp != nullptr) sp->showAll(); });
                    showTabStates();
                };
                addAndMakeVisible (*b);
                pageTabs.push_back (std::move (b));
            }
        }
        showTabStates();
        pageBox.clear (dontSendNotification);
        for (int i = 0; i < (int) edit.pages.size(); ++i)
            pageBox.addItem (tr ("Page {page} of {pages}: {name}", { { "page", String (i + 1) }, { "pages", String ((int) edit.pages.size()) }, { "name", shownPageName (edit.pages[(size_t) i].name, i) } }), i + 1);
        pageBox.setSelectedId (page + 1, dontSendNotification);
        layoutPageTabs();
        pageNameEd.setText (page < (int) edit.pages.size() ? shownPageName (edit.pages[(size_t) page].name, page) : String(), dontSendNotification);
        removePageBtn.setEnabled (edit.pages.size() > 1);
        shareBtn.setEnabled (true);

        showTiles();
        showSelected();
        showKeys();

        StringArray shown, turned, taught, untaught, silent;
        for (const auto& k : hub.getKeyboards())
        {
            if (k.input != input) continue;
            if (k.knobsSilent && ! k.knobsByThemselves) silent.add (k.name);
            else if (k.plain || ! k.knobsByThemselves) (k.knobsByThemselves ? taught : untaught).add (k.name);
            else (k.screen ? shown : turned).add (k.name);
        }
        StringArray text;
        auto named = [] (const StringArray& keyboards) { return keyboards.joinIntoString (", "); };
        if (! shown.isEmpty())    text.add (tr ("Shown on {keyboards}.", { { "keyboards", named (shown) } }));
        if (! turned.isEmpty())   text.add (trn (turned.size(), "Turned by {keyboards}, which has no screen for the names.",
                                                 "Turned by {keyboards}, which have no screen for the names.", { { "keyboards", named (turned) } }));
        if (! taught.isEmpty())   text.add (tr ("Turned by the taught knobs of {keyboards}.", { { "keyboards", named (taught) } }));
        if (! untaught.isEmpty()) text.add (tr ("{keyboards} plays this input as plain MIDI: teach its knobs in the Controls panel (Everywhere, and each keyboard).",
                                                { { "keyboards", named (untaught) } }));
        if (! silent.isEmpty())   text.add (tr ("{keyboards} plays this input as plain MIDI, and its knobs send no MIDI at all: "
                                                "untick Plain MIDI for it in Options > Inputs > Your keyboards and they turn these.", { { "keyboards", named (silent) } }));
        if (text.isEmpty()) text.add (tr ("No keyboard plays this input yet: choose its MIDI device in the Inputs list."));
        // The other kind of control, in this program only: a pedal or wheel mapped to this plugin.
        StringArray mapped;
        for (const auto& m : engine.getSetup().inputs[(size_t) input].programs[(size_t) program].mappings)
            if (m.slot == slot && m.effect < 0)
                mapped.add (tr ("{control} turns {parameter}", { { "control", m.sourceDescription() }, { "parameter", m.paramName.isNotEmpty() ? m.paramName : m.paramId } }));
        if (! mapped.isEmpty()) text.add (tr ("In this sound {mappings} (MIDI mappings).", { { "mappings", mapped.joinIntoString (", ") } }));
        where.setText (text.joinIntoString (" "), dontSendNotification);
        if (livePlugin() == nullptr) status.setText (tr ("The plugin is not running, so its parameters cannot be listed. Load the sound first."), dontSendNotification);
    }

    void showTabStates()
    {
        for (int i = 0; i < (int) pageTabs.size(); ++i)
            pageTabs[(size_t) i]->setToggleState (i == page, dontSendNotification);
    }

    /** The pages as tabs while they fit across; a list when there are too many (an automatic layout can have dozens). */
    void layoutPageTabs()
    {
        auto r = pageTabsArea;
        int needed = 0;
        for (auto& b : pageTabs) needed += jmin (140, jmax (60, b->getBestWidthForHeight (r.getHeight()))) + 4;
        const bool asTabs = needed <= r.getWidth();
        pageBox.setVisible (! asTabs && knobsTab.getToggleState());
        pageBox.setBounds (r.withWidth (jmin (260, r.getWidth())));
        for (auto& b : pageTabs)
        {
            b->setVisible (asTabs && knobsTab.getToggleState());
            const int w = jmin (140, jmax (60, b->getBestWidthForHeight (r.getHeight())));
            b->setBounds (r.removeFromLeft (w));
            r.removeFromLeft (4);
        }
    }

    void showTiles()
    {
        auto* p = livePlugin();
        const ControlPage* pg = page < (int) edit.pages.size() ? &edit.pages[(size_t) page] : nullptr;
        for (int k = 0; k < ControlPage::numKnobs; ++k)
        {
            auto& t = tiles[(size_t) k];
            ControlKnob knob;
            if (pg != nullptr && k < (int) pg->knobs.size()) knob = pg->knobs[(size_t) k];
            const int idx = paramIndexOf (knob);
            t.empty = idx < 0;
            t.param = idx >= 0 ? params[(size_t) idx].name : String();
            t.name = knob.label.isNotEmpty() ? knob.label : t.param;
            t.level = -1.0f;
            t.value = {};
            t.isSwitch = knob.isSwitch;
            if (p != nullptr && idx >= 0 && idx < (int) p->getParameters().size())
            {
                const auto& prm = p->getParameters()[(size_t) idx];
                t.level = jlimit (0.0f, 1.0f, p->getCachedParameterValue (idx));
                t.isSwitch = prm.boolean || prm.numSteps == 2 || knob.isSwitch;
                t.value = t.isSwitch ? tr (t.level >= 0.5f ? "On" : "Off") : String (roundToInt (t.level * 100.0f)) + "%";
            }
            t.selected = k == selected;
            t.repaint();
        }
    }

    void select (int k)
    {
        selected = k;
        waitingForWindow = false;
        showTiles();
        showSelected();
    }

    void showSelected()
    {
        const ControlPage* pg = page < (int) edit.pages.size() ? &edit.pages[(size_t) page] : nullptr;
        ControlKnob knob;
        if (pg != nullptr && selected < (int) pg->knobs.size()) knob = pg->knobs[(size_t) selected];
        editCap.setText (tr ("KNOB {n} TURNS", { { "n", String (selected + 1) } }), dontSendNotification);
        const int idx = paramIndexOf (knob);
        paramPicker.setSelectedId (idx >= 0 ? idx + 2 : 1, dontSendNotification);
        labelEd.setText (knob.label, dontSendNotification);
        const bool running = livePlugin() != nullptr;
        paramPicker.setEnabled (running);
        fromWindowBtn.setEnabled (running);
        fromWindowBtn.setButtonText (tr (waitingForWindow ? "Move it in the plugin now..." : "Pick it in the plugin's window"));
        clearBtn.setEnabled (idx >= 0 || knob.label.isNotEmpty());
        // On or off: as the plugin says where it does, else as set here.
        const bool byPlugin = idx >= 0 && idx < (int) params.size() && (params[(size_t) idx].boolean || params[(size_t) idx].numSteps == 2);
        asButtonBtn.setToggleState (byPlugin || knob.isSwitch, dontSendNotification);
        asKnobBtn.setToggleState (! (byPlugin || knob.isSwitch), dontSendNotification);
        asKnobBtn.setEnabled (idx >= 0 && ! byPlugin);
        asButtonBtn.setEnabled (idx >= 0 && ! byPlugin);
    }

    ControlKnob& knobForEdit()
    {
        makeOwn();
        page = jlimit (0, jmax (0, (int) edit.pages.size() - 1), page);
        if (edit.pages.empty()) edit.pages.push_back ({ "Sound", {} });
        auto& knobs = edit.pages[(size_t) page].knobs;
        while ((int) knobs.size() <= selected) knobs.push_back ({});
        return knobs[(size_t) selected];
    }

    void trimPage()
    {
        if (page >= (int) edit.pages.size()) return;
        auto& knobs = edit.pages[(size_t) page].knobs;
        while (! knobs.empty() && knobs.back().isEmpty() && knobs.back().label.isEmpty()) knobs.pop_back();
    }

    void pickParam (int idx)
    {
        auto& knob = knobForEdit();
        if (idx >= 0 && idx < (int) params.size()) knob = { params[(size_t) idx].id, params[(size_t) idx].name, knob.label };
        else knob = {};
        waitingForWindow = false;
        trimPage();
        saveAndShow();
    }

    void renameKnob()
    {
        const ControlPage* pg = page < (int) edit.pages.size() ? &edit.pages[(size_t) page] : nullptr;
        const auto now = pg != nullptr && selected < (int) pg->knobs.size() ? pg->knobs[(size_t) selected].label : String();
        const auto text = labelEd.getText().trim();
        if (text == now) return;
        knobForEdit().label = text;
        trimPage();
        saveAndShow();
    }

    void renamePage()
    {
        const auto text = pageNameEd.getText().trim();
        if (page >= (int) edit.pages.size() || text.isEmpty() || text == edit.pages[(size_t) page].name
            || text == shownPageName (edit.pages[(size_t) page].name, page)) return;
        makeOwn();
        edit.pages[(size_t) page].name = text;
        saveAndShow();
    }

    void pickFromWindow()
    {
        if (! stillHere()) return;
        auto* p = livePlugin();
        if (p == nullptr) return;
        waitingForWindow = ! waitingForWindow;
        if (waitingForWindow)
            if (const auto problem = engine.openPluginWindow (input, program, slot, -1); problem.isNotEmpty())
            { status.setText (problem, dontSendNotification); waitingForWindow = false; }
        showSelected();
    }

    // Engine::Listener: a control moved in the plugin's window, while one is waited for.
    void parameterTouched (int in, int prog, int sl, int effect, int paramIndex) override
    {
        if (waitingForButton && in == input && prog == program && sl == slot && effect < 0)
        {
            MessageManager::callAsync ([sp = SafePointer<ControlMapEditor> (this), paramIndex] { if (sp != nullptr && sp->waitingForButton) sp->addButton (paramIndex); });
            return;
        }
        if (! waitingForWindow || in != input || prog != program || sl != slot || effect >= 0) return;
        pickParam (paramIndex);
        status.setText (paramIndex >= 0 && paramIndex < (int) params.size()
                            ? tr ("Knob {n} turns {parameter}.", { { "n", String (selected + 1) }, { "parameter", params[(size_t) paramIndex].name } })
                            : tr ("Knob {n} turns it.", { { "n", String (selected + 1) } }),
                        dontSendNotification);
    }

    void timerCallback() override
    {
        if (! stillHere()) return;
        // A plugin that has just come up: list its parameters, and show them once there are some
        // (reloading every tick for a plugin with none would remake the page tabs under the mouse).
        if (params.empty() && livePlugin() != nullptr) { fillParams(); if (! params.empty()) load(); }
        // The knob just turned on the keyboard lights up; the values follow the plugin.
        const auto turn = hub.getLastTurn (input);
        const bool recent = turn.knob >= 0 && Time::getMillisecondCounter() - turn.at < 700;
        for (int k = 0; k < ControlPage::numKnobs; ++k)
            tiles[(size_t) k].lit = recent && turn.knob == k;
        if (knobsTab.getToggleState()) showTiles();
    }

    void showTab()
    {
        const bool knobs = knobsTab.getToggleState();
        for (auto* c : std::initializer_list<Component*> { &addPageBtn, &removePageBtn, &pageNameEd, &editCap, &paramPicker, &labelEd, &shownAs, &asKnobBtn, &asButtonBtn, &fromWindowBtn, &clearBtn })
            c->setVisible (knobs);
        for (auto& t : tiles) t.setVisible (knobs);
        layoutPageTabs();
        const bool buttons = buttonsTab.getToggleState();
        for (auto* c : std::initializer_list<Component*> { &keysCap, &keysView, &addKeysBtn }) c->setVisible (! knobs && ! buttons);
        for (auto* c : std::initializer_list<Component*> { &buttonsCap, &buttonsList, &buttonsHelp, &buttonPicker, &buttonFromWindow, &buttonNameEd,
                                                           &buttonEarlier, &buttonLater, &buttonRemove }) c->setVisible (buttons);
        if (buttons) { buttonsList.updateContent(); buttonsList.repaint(); showButtonSelected(); }
    }

    void showButtonSelected()
    {
        const int row = buttonsList.getSelectedRow(), n = (int) edit.buttons.size();
        const bool have = row >= 0 && row < n;
        buttonNameEd.setEnabled (have);
        buttonNameEd.setText (have ? edit.buttons[(size_t) row].label : String(), dontSendNotification);
        buttonEarlier.setEnabled (have && row > 0);
        buttonLater.setEnabled (have && row < n - 1);
        buttonRemove.setEnabled (have);
        const bool running = livePlugin() != nullptr;
        buttonPicker.setEnabled (running);
        buttonFromWindow.setEnabled (running);
        buttonFromWindow.setButtonText (tr (waitingForButton ? "Press it in the plugin now..." : "Pick it in the plugin's window"));
        buttonsTab.setButtonText (n > 0 ? tr ("Buttons ({n})", { { "n", String (n) } }) : tr ("Buttons"));
    }

    void addButton (int idx)
    {
        buttonPicker.setSelectedId (1, dontSendNotification);
        waitingForButton = false;
        if (idx < 0 || idx >= (int) params.size()) { showButtonSelected(); return; }
        const auto& prm = params[(size_t) idx];
        for (size_t i = 0; i < edit.buttons.size(); ++i)
            if (paramIndexOf (edit.buttons[i]) == idx)
            {
                buttonsList.selectRow ((int) i);
                status.setText (tr ("{name} is a button already.", { { "name", prm.name } }), dontSendNotification);
                showButtonSelected();
                return;
            }
        if ((int) edit.buttons.size() >= ControlMap::maxButtons) { status.setText (tr ("There is no room for another button."), dontSendNotification); return; }
        makeOwn();
        edit.buttons.push_back ({ prm.id, prm.name, {}, true });
        saveAndShow();
        buttonsList.selectRow ((int) edit.buttons.size() - 1);
    }

    void moveButton (int delta)
    {
        const int row = buttonsList.getSelectedRow(), to = row + delta;
        if (row < 0 || row >= (int) edit.buttons.size() || to < 0 || to >= (int) edit.buttons.size()) return;
        makeOwn();
        std::swap (edit.buttons[(size_t) row], edit.buttons[(size_t) to]);
        saveAndShow();
        buttonsList.selectRow (to);
    }

    void showKeys()
    {
        keyRows.clear();
        for (const auto& z : edit.keys)
        {
            auto row = std::make_unique<KeyRow>();
            row->low.setText (noteName (z.low), dontSendNotification);
            row->high.setText (noteName (z.high), dontSendNotification);
            row->label.setText (z.label, dontSendNotification);
            int pick = 1;
            for (int i = 0; i < (int) std::size (keyColourChoices); ++i) if (keyColourChoices[i].rgb == z.colour) pick = i + 1;
            row->colour.setSelectedId (pick, dontSendNotification);
            auto* raw = row.get();
            row->low.onFocusLost = row->high.onFocusLost = row->label.onFocusLost = row->low.onReturnKey = row->high.onReturnKey = row->label.onReturnKey
                = [this] { keysEdited(); };
            row->colour.onChange = [this] { keysEdited(); };
            row->remove.onClick = [this, raw]
            {
                storeKeys();
                for (size_t i = 0; i < keyRows.size(); ++i)
                    if (keyRows[i].get() == raw) { makeOwn(); edit.keys.erase (edit.keys.begin() + (long) i); break; }
                MessageManager::callAsync ([sp = SafePointer<ControlMapEditor> (this)] { if (sp != nullptr) sp->saveAndShow(); });
            };
            keysList.addAndMakeVisible (*row);
            keyRows.push_back (std::move (row));
        }
        layoutKeys();
    }

    void keysEdited()
    {
        const auto before = edit.keys;
        storeKeys();
        bool same = before.size() == edit.keys.size();
        for (size_t i = 0; same && i < before.size(); ++i)
            same = before[i].low == edit.keys[i].low && before[i].high == edit.keys[i].high && before[i].colour == edit.keys[i].colour && before[i].label == edit.keys[i].label;
        if (same) return;
        const auto keys = edit.keys;
        makeOwn();
        edit.keys = keys;
        saveAndShow();
    }

    void storeKeys()
    {
        for (size_t i = 0; i < keyRows.size() && i < edit.keys.size(); ++i)
        {
            auto& z = edit.keys[i];
            const int lo = parseNoteName (keyRows[i]->low.getText()), hi = parseNoteName (keyRows[i]->high.getText());
            if (lo >= 0) z.low = lo;
            if (hi >= 0) z.high = hi;
            if (z.high < z.low) std::swap (z.low, z.high);
            const int c = keyRows[i]->colour.getSelectedId() - 1;
            if (c >= 0 && c < (int) std::size (keyColourChoices)) z.colour = keyColourChoices[c].rgb;
            z.label = keyRows[i]->label.getText().trim();
        }
    }

    void layoutKeys()
    {
        const int w = jmax (200, keysView.getWidth() - keysView.getScrollBarThickness());
        keysList.setSize (w, jmax (30, (int) keyRows.size() * 30));
        for (size_t i = 0; i < keyRows.size(); ++i) keyRows[i]->setBounds (0, (int) i * 30, w, 30);
    }

    void shareMenu()
    {
        PopupMenu m;
        m.addItem (1, tr ("Import a layout someone shared..."));
        m.addItem (2, tr ("Export this layout, to share..."), own);
        m.addSeparator();
        m.addItem (3, tr ("Rename this layout..."), own);
        m.addItem (4, tr ("Delete this layout"), own);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (shareBtn), [sp = SafePointer<ControlMapEditor> (this)] (int r)
        {
            if (sp == nullptr) return;
            if (r == 1) sp->importLayout();
            if (r == 2) sp->exportLayout();
            if (r == 3) sp->renameLayout();
            if (r == 4) sp->deleteLayout();
        });
    }

    void renameLayout()
    {
        auto* w = new AlertWindow (tr ("Rename the layout"), tr ("What it is for: the plugin, or the instrument inside it (\"Alicia's Keys\")."), MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", edit.name);
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (tr ("Rename"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([sp = SafePointer<ControlMapEditor> (this), w] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (sp == nullptr || r == 0) return;
            const auto name = w->getTextEditorContents ("name").trim();
            if (name.isEmpty() || name.equalsIgnoreCase (sp->edit.name)) return;
            if (sp->library.find (sp->plugin, name) != nullptr) { sp->status.setText (tr ("There is already a layout called {name}.", { { "name", name } }), dontSendNotification); return; }
            const auto old = sp->edit;
            sp->edit.name = name;
            sp->library.remove (old);
            sp->saveAndShow();
        }), false);
    }

    void deleteLayout()
    {
        const auto doomed = edit;
        AlertWindow::showOkCancelBox (AlertWindow::WarningIcon, tr ("Delete the layout"), tr ("Delete your layout {name} for {plugin}? The knobs go back to automatic. There is no undo.",
                                                                                                             { { "name", doomed.name }, { "plugin", plugin.name } }), tr ("Delete"), tr ("Keep"), nullptr,
                                      ModalCallbackFunction::create ([sp = SafePointer<ControlMapEditor> (this), doomed] (int r)
        {
            if (sp == nullptr || r == 0) return;
            sp->library.remove (doomed);
            sp->engine.setSlotControlMap (sp->input, sp->program, sp->slot, {});
            sp->hub.libraryChanged();
            if (sp->changed) sp->changed();
            sp->load();
        }));
    }

    void importLayout()
    {
        chooser = std::make_unique<FileChooser> (tr ("Import a layout"), File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"),
                                                 String ("*") + ControlMap::fileExtension + ";*.json");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [sp = SafePointer<ControlMapEditor> (this)] (const FileChooser& fc)
        {
            if (sp == nullptr || fc.getResult() == File()) return;
            ControlMap m;
            if (const auto r = sp->library.importFile (fc.getResult(), &m); r.failed()) { sp->status.setText (r.getErrorMessage(), dontSendNotification); return; }
            sp->hub.libraryChanged();
            if (! m.appliesTo (sp->plugin))
            {
                sp->status.setText (tr ("Imported {name}, a layout for {plugin}: it is there for that plugin.", { { "name", m.name }, { "plugin", m.pluginName } }), dontSendNotification);
                return;
            }
            sp->engine.setSlotControlMap (sp->input, sp->program, sp->slot, m.name);
            if (sp->changed) sp->changed();
            sp->load();
            sp->status.setText (m.author.isNotEmpty() ? tr ("Imported {name}, made by {author}.", { { "name", m.name }, { "author", m.author } }) : tr ("Imported {name}.", { { "name", m.name } }), dontSendNotification);
        });
    }

    void exportLayout()
    {
        if (! own) return;
        chooser = std::make_unique<FileChooser> (tr ("Export the layout"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (library.fileFor (edit).getFileName()),
                                                 String ("*") + ControlMap::fileExtension);
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [sp = SafePointer<ControlMapEditor> (this)] (const FileChooser& fc)
        {
            if (sp == nullptr || fc.getResult() == File()) return;
            auto f = fc.getResult();
            if (! f.hasFileExtension (ControlMap::fileExtension)) f = f.withFileExtension (ControlMap::fileExtension);
            const auto r = sp->edit.saveToFile (f);
            sp->status.setText (r.wasOk() ? tr ("Exported to {file}. Whoever has {plugin} can import it.", { { "file", f.getFullPathName() }, { "plugin", sp->plugin.name } }) : r.getErrorMessage(), dontSendNotification);
        });
    }

    Engine& engine;
    SurfaceHub& hub;
    ControlMapLibrary& library;
    const int input, program, slot;
    std::function<void()> changed;
    PluginDescription plugin;
    ParamInfoList params;
    StringArray names;
    ControlMap edit;
    bool own = false, madeOwn = false, waitingForWindow = false, closing = false;
    int page = 0, selected = 0;

    Label title, subtitle, layoutCap, editCap, keysCap, where, status;
    TextButton knobsTab { tr ("Knobs") }, buttonsTab { tr ("Buttons") }, keysTab { tr ("Key colours") };

    /** The Buttons tab: the instrument's on/off controls, in the order they are shown. */
    struct ButtonsModel : public ListBoxModel
    {
        explicit ButtonsModel (ControlMapEditor& o) : owner (o) {}
        int getNumRows() override { return (int) owner.edit.buttons.size(); }
        void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= (int) owner.edit.buttons.size()) return;
            const auto& b = owner.edit.buttons[(size_t) row];
            g.fillAll (selected ? perf::theme::selected : (row % 2 == 0 ? bgRow : bgRow.brighter (0.03f)));
            const int idx = owner.paramIndexOf (b);
            const auto param = idx >= 0 ? owner.params[(size_t) idx].name : b.paramName;
            g.setColour (Colours::white);
            g.setFont (FontOptions (14.0f, Font::bold));
            g.drawText (String (row + 1) + ".   " + (b.label.isNotEmpty() ? b.label : param), 10, 0, w / 2, h, Justification::centredLeft);
            g.setColour (idx >= 0 ? textDim : Colours::orange);
            g.setFont (FontOptions (12.0f));
            g.drawText (idx >= 0 ? (b.label.isNotEmpty() ? tr ("presses {parameter}", { { "parameter", param } }) : String()) : tr ("not in this plugin: {parameter}", { { "parameter", param } }), w / 2, 0, w / 2 - 10, h, Justification::centredRight);
        }
        void selectedRowsChanged (int) override { owner.showButtonSelected(); }
        ControlMapEditor& owner;
    };
    ButtonsModel buttonsModel { *this };
    ListBox buttonsList;
    Label buttonsCap, buttonsHelp;
    ParamPicker buttonPicker;
    TextEditor buttonNameEd;
    TextButton buttonEarlier { tr ("Earlier") }, buttonLater { tr ("Later") }, buttonRemove { tr ("Remove") }, buttonFromWindow { tr ("Pick it in the plugin's window") };
    bool waitingForButton = false;
    ComboBox layoutBox, pageBox;
    TextButton shareBtn { tr ("Share...") }, addPageBtn { tr ("+ Page") }, removePageBtn { tr ("Remove page") }, fromWindowBtn, clearBtn { tr ("Clear") }, addKeysBtn { tr ("+ Keys") };
    TextEditor pageNameEd, labelEd;
    Label shownAs;
    TextButton asKnobBtn { tr ("Knob") }, asButtonBtn { tr ("Make it a button") };
    std::vector<std::unique_ptr<TextButton>> pageTabs;
    Rectangle<int> pageTabsArea;
    std::array<Tile, ControlPage::numKnobs> tiles;
    ParamPicker paramPicker;
    Viewport keysView;
    Component keysList;
    std::vector<std::unique_ptr<KeyRow>> keyRows;
    std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
/** Your keyboards: each keyboard an input plays from, how StageRig talks to
    it, and the two switches that are about the device rather than a program:
    Plain MIDI, and for one that speaks MIDI 2.0, hearing it as MIDI 1.0. What
    its knobs and buttons do is elsewhere, on purpose: the rig's and the
    keyboard's own jobs in the Controls panel, what the knobs turn in each
    instrument's Knobs window. */
class ControllersView : public Component, private Timer
{
public:
    ControllersView (Engine& e, SurfaceHub& h, std::function<void()> ch) : engine (e), hub (h), changed (std::move (ch))
    {
        addAndMakeVisible (caption (foundCap, tr ("YOUR KEYBOARDS")));
        addAndMakeVisible (keyboardsView);
        keyboardsView.setViewedComponent (&keyboardsList, false);
        keyboardsView.setScrollBarsShown (true, false);
        addAndMakeVisible (none);
        none.setColour (Label::textColourId, textDim);
        none.setJustificationType (Justification::topLeft);
        addAndMakeVisible (reportBtn);
        reportBtn.setTooltip (tr ("Copies what StageRig knows about your keyboards and MIDI ports, and what they have said to it lately, "
                              "to paste into a message when something does not work."));
        reportBtn.onClick = [this]
        {
            SystemClipboard::copyTextToClipboard (hub.getReport());
            reportBtn.setButtonText (tr ("Copied"));
            Timer::callAfterDelay (1500, [sp = SafePointer<ControllersView> (this)] { if (sp != nullptr) sp->reportBtn.setButtonText (tr ("Copy report")); });
        };
        addAndMakeVisible (explain);
        explain.setColour (Label::textColourId, textDim);
        explain.setJustificationType (Justification::topLeft);
        explain.setText (tr ("StageRig talks to a keyboard the most standard way it knows -- MIDI-CI, else its maker's own protocol -- and plays any other "
                         "as plain MIDI. What a keyboard's pedals, buttons and knobs do is set in the Controls panel of the main window, where its own jobs "
                         "are listed under its name; what its knobs turn on an instrument is that instrument's Physical knobs window."), dontSendNotification);
        showKeyboards();
        startTimer (500);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto head = r.removeFromTop (22);
        reportBtn.setBounds (head.removeFromRight (roomForAny (reportBtn, { tr ("Copied"), tr ("Copy report") }, 110, 22)));
        foundCap.setBounds (head);
        r.removeFromTop (4);
        explain.setBounds (r.removeFromBottom (i18n::current() == "en" ? 52 : 68));
        r.removeFromBottom (8);
        keyboardsView.setBounds (r);
        none.setBounds (r);
        layoutKeyboards();
    }

private:
    static constexpr int rowHeight = 46;

    /** One keyboard: what it is, what it plays, how StageRig talks to it and what it does. */
    struct KeyboardRow : public Component
    {
        Label name, detail;
        ToggleButton plain { tr ("Plain MIDI") }, midi1 { tr ("Hear as MIDI 1.0") };
        KeyboardRow()
        {
            addAndMakeVisible (name);
            name.setFont (FontOptions (14.0f, Font::bold));
            addAndMakeVisible (detail);
            detail.setColour (Label::textColourId, textDim);
            addAndMakeVisible (plain);
            plain.setTooltip (tr ("Only a plain MIDI keyboard: its keys, pedals and taught knobs, and StageRig sends it nothing. "
                              "For a keyboard that misbehaves when StageRig talks to it."));
            addChildComponent (midi1);
            midi1.setTooltip (tr ("This keyboard speaks MIDI 2.0, so StageRig hears its knobs, pedals and pressure at full resolution "
                              "instead of in 128 steps: a slow sweep of a mapped knob moves the plugin smoothly. Tick this to hear it "
                              "as MIDI 1.0 instead, for a keyboard that misbehaves. The plugins get MIDI 1.0 either way."));
        }
        void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 2), 4.0f); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 4);
            plain.setBounds (r.removeFromRight (110));
            if (midi1.isVisible()) midi1.setBounds (r.removeFromRight (150));
            name.setBounds (r.removeFromTop (r.getHeight() / 2));
            detail.setBounds (r);
        }
    };

    void showKeyboards()
    {
        const auto list = hub.getKeyboards();
        const auto& inputs = engine.getSetup().inputs;
        // A keyboard that speaks MIDI 2.0 is heard as one device, whatever inputs play from it (Engine hears it per device).
        auto midi2 = [&] (const SurfaceHub::KeyboardInfo& k, bool& heardAsMidi1)
        {
            bool is = false;
            heardAsMidi1 = false;
            for (int i : k.inputs)
                if (i >= 0 && i < (int) inputs.size())
                {
                    if (inputs[(size_t) i].midi1Only) heardAsMidi1 = true;
                    if (inputs[(size_t) i].midi1Only || Engine::isMidi2Device (inputs[(size_t) i].midiDeviceIdentifier)) is = true;
                }
            return is;
        };
        String signature;
        for (const auto& k : list)
        {
            bool asMidi1 = false;
            const bool is2 = midi2 (k, asMidi1);
            signature << k.name << k.port << k.input << k.language << (int) k.screen << (int) k.lights << (int) k.knobsByThemselves << (int) k.plain << (int) is2 << (int) asMidi1 << "|";
        }
        for (const auto& p : hub.getProblems()) signature << p;
        if (signature == shownKeyboards) return;
        shownKeyboards = signature;

        keyboardRows.clear();
        for (const auto& k : list)
        {
            auto row = std::make_unique<KeyboardRow>();
            StringArray playing;
            for (int i : k.inputs) if (i >= 0 && i < (int) inputs.size()) playing.add (inputs[(size_t) i].name);
            if (playing.isEmpty() && k.input >= 0 && k.input < (int) inputs.size()) playing.add (inputs[(size_t) k.input].name);
            const auto plays = playing.isEmpty() ? tr ("plays no input") : tr ("plays {inputs}", { { "inputs", playing.joinIntoString (" " + tr ("and") + " ") } });
            row->name.setText (k.name + "   " + plays, dontSendNotification);
            StringArray what;
            if (k.plain) what.add (tr (k.more.isNotEmpty() ? "plain MIDI" : "plain MIDI, as set here"));
            else         what.add (shownLanguage (k.language));
            if (k.screen) what.add (tr ("names on its screen"));
            if (k.lights) what.add (tr ("its keys lit"));
            what.add (k.knobsByThemselves && k.language == "plain MIDI" ? tr ("its knobs taught in the Controls panel")
                      : k.knobsByThemselves ? tr ("its knobs work by themselves")
                      : k.knobsSilent    ? tr ("its knobs send no MIDI, so they cannot be taught")
                                         : tr ("teach its knobs in the Controls panel"));
            if (k.plain && k.more.isNotEmpty()) what.add (tr ("untick Plain MIDI for {what}", { { "what", k.more } }));
            row->detail.setText (what.joinIntoString ("  -  "), dontSendNotification);
            row->plain.setToggleState (k.plain, dontSendNotification);
            row->plain.setEnabled (k.port.isNotEmpty());
            row->plain.onClick = [this, port = k.port, raw = row.get()]
            {
                hub.setPlainMidi (port, raw->plain.getToggleState());
                shownKeyboards.clear();
            };
            bool asMidi1 = false;
            row->midi1.setVisible (midi2 (k, asMidi1));
            row->midi1.setToggleState (asMidi1, dontSendNotification);
            row->midi1.onClick = [this, ins = k.inputs, raw = row.get()]
            {
                for (int i : ins) engine.setInputMidi1Only (i, raw->midi1.getToggleState());
                if (changed) changed();
                shownKeyboards.clear();
            };
            keyboardsList.addAndMakeVisible (*row);
            keyboardRows.push_back (std::move (row));
        }
        String text;
        for (const auto& p : hub.getProblems()) text << p << "\n";
        if (keyboardRows.empty())
            text = tr ("No keyboard an input plays from is plugged in. Choose each input's MIDI device in the Inputs list; any keyboard plays, "
                   "and StageRig talks to one that can show names or light its keys by itself.") + "\n" + text;
        none.setText (text.trimEnd(), dontSendNotification);
        none.setVisible (keyboardRows.empty());
        layoutKeyboards();
    }

    void layoutKeyboards()
    {
        const int w = jmax (200, keyboardsView.getWidth() - keyboardsView.getScrollBarThickness());
        keyboardsList.setSize (w, jmax (rowHeight, (int) keyboardRows.size() * rowHeight));
        for (size_t i = 0; i < keyboardRows.size(); ++i) keyboardRows[i]->setBounds (0, (int) i * rowHeight, w, rowHeight);
    }

    void timerCallback() override { showKeyboards(); }

    Engine& engine;
    SurfaceHub& hub;
    std::function<void()> changed;
    Label foundCap, none, explain;
    TextButton reportBtn { tr ("Copy report") };
    Viewport keyboardsView;
    Component keyboardsList;
    std::vector<std::unique_ptr<KeyboardRow>> keyboardRows;
    String shownKeyboards { "(nothing shown yet)" };     // not empty: no keyboard at all is something to show too
};

//==============================================================================
/** Every pedal and button of the rig in one list, so there is one place to
    look. Rig-wide jobs (the set list, the backing track, the tempo, the loop,
    an output's volume) work from a pedal on any keyboard; a keyboard's own
    jobs (programs, pages, instruments) are per keyboard, and can be one of
    its own buttons on a keyboard StageRig talks to. MIDI mappings are the
    other kind -- one program only -- and are not here. */
class PedalsView : public Component, private Timer
{
public:
    PedalsView (Engine& e, SurfaceHub& h, std::function<void()> ch) : engine (e), hub (h), changed (std::move (ch))
    {
        addAndMakeVisible (explain);
        explain.setColour (Label::textColourId, textDim);
        explain.setJustificationType (Justification::topLeft);
        explain.setText (tr ("Press Learn, then press the pedal or button. The jobs at the top work from any keyboard, in every sound; "
                         "a keyboard's own jobs are under its name, and on a keyboard StageRig talks to can be one of its buttons."), dontSendNotification);
        addAndMakeVisible (view);
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);
        build();
        startTimer (250);
    }

    ~PedalsView() override { cancelAll(); }

    /** Out of sight (the panel's other tab, Perform), nothing waits either: a
        learn left armed takes the next pedal pressed in the middle of a song. */
    void visibilityChanged() override { if (! isShowing()) cancelAll(); }
    void parentHierarchyChanged() override { if (! isShowing()) cancelAll(); }

    /** Nothing waits once the window is closed, or when another row starts: the engine's pedal learns and the hub's. */
    void cancelAll()
    {
        engine.cancelPedalLearns();
        hub.cancelLearn();
        for (auto& o : rows) o->learning = false;
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        explain.setBounds (r.removeFromTop (i18n::current() == "en" ? 34 : 66));     // longer words take more lines in the narrow panel
        r.removeFromTop (4);
        view.setBounds (r);
        layoutRows();
    }

private:
    struct Row : public Component
    {
        enum Kind { job, header, note, toggle, choice } kind = job;   // a Learn/Forget row; a section heading; a line of text; a tick; a list to pick from
        std::function<int()> get;                     // the controller taught, 0 for none (rig-wide jobs)
        std::function<String()> describe;             // a keyboard's own job: what it is, in words, or empty
        std::function<void()> arm, forget;
        std::function<bool()> armed;
        std::function<bool()> getTick;                // a toggle row: its state
        std::function<void (bool)> setTick;
        std::function<int()> getChoice;               // a choice row: the item id chosen
        std::function<void (int)> setChoice;
        bool learning = false;
        Label name, what;
        TextButton learn { tr ("Learn") }, forgetBtn { tr ("Forget") };
        ToggleButton tick;
        ComboBox box;

        Row()
        {
            addAndMakeVisible (name);
            addAndMakeVisible (what);
            what.setColour (Label::textColourId, textDim);
            addAndMakeVisible (learn);
            addAndMakeVisible (forgetBtn);
            addChildComponent (tick);
            tick.onClick = [this] { if (setTick) setTick (tick.getToggleState()); };
            addChildComponent (box);
            box.onChange = [this] { if (setChoice && box.getSelectedId() > 0) setChoice (box.getSelectedId()); };
        }
        void resized() override
        {
            // Only what this kind of row has is seen.
            what.setVisible (kind == job);
            learn.setVisible (kind == job);
            forgetBtn.setVisible (kind == job);
            tick.setVisible (kind == toggle);
            box.setVisible (kind == choice);
            name.setVisible (kind != toggle);
            auto r = getLocalBounds().reduced (6, 2);
            if (kind == header || kind == note) { name.setBounds (r); return; }
            if (kind == toggle) { tick.setBounds (r); return; }
            if (kind == choice)
            {
                box.setBounds (r.removeFromRight (jmin (260, r.getWidth() / 2)));
                name.setBounds (r);
                return;
            }
            forgetBtn.setBounds (r.removeFromRight (roomFor (forgetBtn, 64, 26))); r.removeFromRight (4);
            learn.setBounds (r.removeFromRight (roomForAny (learn, { tr ("Learn"), tr ("Cancel") }, 70, 26))); r.removeFromRight (8);
            name.setBounds (r.removeFromLeft (jmin (300, i18n::current() == "en" ? r.getWidth() / 2 : r.getWidth() * 5 / 8)));
            what.setBounds (r);
        }
        void paint (Graphics& g) override
        {
            if (kind != job) return;
            g.setColour (bgRow);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 1), 3.0f);
        }
        String taught() const
        {
            if (describe) return describe();
            const int cc = get ? get() : 0;
            return cc > 0 ? tr ("CC {cc}, on any keyboard", { { "cc", String (cc) } }) : String();
        }
        void show()
        {
            if (kind == toggle) { tick.setToggleState (getTick ? getTick() : false, dontSendNotification); return; }
            if (kind == choice) { if (getChoice) box.setSelectedId (getChoice(), dontSendNotification); return; }
            if (kind != job) return;
            const auto t = taught();
            what.setText (learning ? tr ("Waiting: press it now...") : t.isNotEmpty() ? t : tr ("not taught"), dontSendNotification);
            what.setColour (Label::textColourId, learning ? Colours::orange : textDim);
            learn.setButtonText (tr (learning ? "Cancel" : "Learn"));
            forgetBtn.setEnabled (t.isNotEmpty());
        }
    };

    Row& add (const String& job)
    {
        auto r = std::make_unique<Row>();
        r->name.setText (job, dontSendNotification);
        list.addAndMakeVisible (*r);
        rows.push_back (std::move (r));
        return *rows.back();
    }
    void addHeader (const String& text)
    {
        auto& r = add (text);
        r.kind = Row::header;
        caption (r.name, text);
    }
    void addNote (const String& text)
    {
        auto& r = add (text);
        r.kind = Row::note;
        r.name.setColour (Label::textColourId, textDim);
    }

    void build()
    {
        rows.clear();
        auto rig = [this] (const String& job, std::function<int()> get, std::function<void()> arm, std::function<void()> forget, std::function<bool()> armed)
        {
            auto& r = add (job);
            r.get = std::move (get); r.arm = std::move (arm); r.forget = std::move (forget); r.armed = std::move (armed);
            wire (r);
        };
        auto& e = engine;
        addHeader (tr ("SET LIST"));
        rig (tr ("Next song"),     [&e] { return e.getNextSongCC(); }, [&e] { e.armSongLearn (true); },  [&e] { e.setNextSongCC (0); }, [&e] { return e.isSongLearnArmed (true); });
        rig (tr ("Previous song"), [&e] { return e.getPrevSongCC(); }, [&e] { e.armSongLearn (false); }, [&e] { e.setPrevSongCC (0); }, [&e] { return e.isSongLearnArmed (false); });
        addHeader (tr ("SONG"));
        rig (tr ("Next part, or end a vamp"), [&e] { return e.getSectionCC(); }, [&e] { e.armSectionLearn(); }, [&e] { e.setSectionCC (0); }, [&e] { return e.isSectionLearnArmed(); });
        rig (tr ("Start / stop the backing track"), [&e] { return e.getTransportCC(); }, [&e] { e.armTransportLearn(); }, [&e] { e.setTransportCC (0); }, [&e] { return e.isTransportLearnArmed(); });
        addHeader (tr ("TEMPO"));
        rig (tr ("Tap tempo"), [&e] { return e.getTapTempoCC(); }, [&e] { e.armTapTempoLearn (true); }, [&e] { e.setTapTempoCC (0); }, [&e] { return e.isTapTempoLearnArmed(); });
        addHeader (tr ("LOOP A PASSAGE  (on the keyboard the pedal is pressed on)"));
        rig (tr ("Record, play, stop"), [&e] { return e.getLooperCC(); }, [&e] { e.armLooperLearn (false); }, [&e] { e.setLooperCC (0); }, [&e] { return e.isLooperLearnArmed (false); });
        rig (tr ("Clear the loop"),     [&e] { return e.getLooperClearCC(); }, [&e] { e.armLooperLearn (true); }, [&e] { e.setLooperClearCC (0); }, [&e] { return e.isLooperLearnArmed (true); });
        addHeader (tr ("TUNER  (an audio input's: the one the pedal is pressed on, or the first)"));
        rig (tr ("Tuner on / off"), [&e] { return e.getPedalCC (Engine::Pedal::tuner); }, [&e] { e.armPedalLearn (Engine::Pedal::tuner); },
             [&e] { e.setPedalCC (Engine::Pedal::tuner, 0); }, [&e] { return e.isPedalLearnArmed (Engine::Pedal::tuner); });
        const auto& outputs = engine.getSetup().outputs;
        if (! outputs.empty())
        {
            addHeader (tr ("OUTPUT VOLUME  (a pedal or knob)"));
            for (int o = 0; o < (int) outputs.size(); ++o)
                rig (tr ("{name} volume", { { "name", outputs[(size_t) o].name } }),
                     [&e, o] { const auto& outs = e.getSetup().outputs; return o < (int) outs.size() ? outs[(size_t) o].volumeCC : 0; },
                     [&e, o] { e.armOutputVolumeLearn (o); }, [&e, o] { e.setOutputVolumeCC (o, 0); }, [&e] { return e.isOutputVolumeLearnArmed(); });
        }
        /* A knob or fader that reports where it is, when the value it turns is
           somewhere else: after a change of sound or page, or a move on the screen. */
        addHeader (tr ("KNOBS AND FADERS  (that send where they are)"));
        auto takeoverRow = [this] (const String& job, bool rigs, std::function<int()> get, std::function<void (int)> set)
        {
            auto& r = add (job);
            r.kind = Row::choice;
            if (rigs) r.box.addItem (tr ("As the rig's"), 1);
            r.box.addItem (tr ("Pickup: wait until the knob reaches the value"), 2);
            r.box.addItem (tr ("Scale: the gap closes as the knob turns"), 3);
            r.box.addItem (tr ("Jump: the value goes where the knob is"), 4);
            r.getChoice = std::move (get);
            r.setChoice = [this, set = std::move (set)] (int id) { set (id); if (changed) changed(); };
        };
        takeoverRow (tr ("When a knob is not where the value is"), false,
                     [&e] { return e.getKnobTakeover() + 2; }, [&e] (int id) { e.setKnobTakeover (id - 2); });

        // Each keyboard's own jobs.
        const auto& inputs = engine.getSetup().inputs;
        for (int i = 0; i < (int) inputs.size(); ++i)
        {
            if (inputs[(size_t) i].kind != InputDef::Kind::midi) continue;
            addHeader (tr ("ON {keyboard}  ({device})", { { "keyboard", i18n::upper (inputs[(size_t) i].name) },
                                                            { "device", inputs[(size_t) i].midiDeviceName.isNotEmpty() ? inputs[(size_t) i].midiDeviceName : tr ("no MIDI device yet") } }));

            /* Its eight knobs. Taught here only for a plain MIDI keyboard whose knobs send controllers: a keyboard
               StageRig talks to needs no teaching, and a Komplete Kontrol MK1 left as plain MIDI sends nothing from
               them at all. Either way the rows go, and one line says why. */
            String silent, byItself;
            for (const auto& k : hub.getKeyboards())
                if (std::find (k.inputs.begin(), k.inputs.end(), i) != k.inputs.end())
                {
                    if (k.knobsSilent && k.plain) silent = k.name;
                    // A plain MIDI keyboard with knobs taught here is not one whose knobs work by themselves.
                    else if (! k.plain && k.knobsByThemselves && k.language != "plain MIDI") byItself = k.name;
                }
            bool anyTaught = false;
            for (int cc : inputs[(size_t) i].controls.knobCC) if (cc > 0) anyTaught = true;
            if (byItself.isNotEmpty())    addNote (tr ("Its knobs work by themselves: what they turn is each instrument's Physical knobs window."));
            else if (silent.isNotEmpty()) addNote (tr ("Its knobs send no MIDI while it is plain MIDI: untick Plain MIDI in Options > Inputs > Your keyboards and they work by themselves."));
            if ((silent.isEmpty() && byItself.isEmpty()) || anyTaught)
            {
                for (int k = 0; k < SurfaceControls::numKnobs; ++k)
                {
                    auto& r = add (tr ("Knob {n}", { { "n", String (k + 1) } }));
                    r.describe = [&e, i, k]
                    {
                        const auto& ins = e.getSetup().inputs;
                        const int cc = i < (int) ins.size() ? ins[(size_t) i].controls.knobCC[(size_t) k] : 0;
                        return cc > 0 ? "CC " + String (cc) : String();
                    };
                    r.arm = [this, i, k, raw = &r]
                    {
                        hub.learn (i, k, [sp = SafePointer<PedalsView> (this), raw] (const String&)
                        {
                            if (sp == nullptr) return;
                            raw->learning = false;
                            sp->refresh();
                            if (sp->changed) sp->changed();
                        });
                    };
                    r.armed = [this] { return hub.isLearning(); };
                    r.forget = [&e, i, k]
                    {
                        auto c = e.getSetup().inputs[(size_t) i].controls;
                        c.knobCC[(size_t) k] = 0;
                        e.setInputControls (i, c);
                    };
                    wire (r);
                }
                auto& t = add (tr ("The knobs are endless: they send steps around 64, not where they are"));
                t.kind = Row::toggle;
                t.tick.setButtonText (t.name.getText());
                t.getTick = [&e, i] { const auto& ins = e.getSetup().inputs; return i < (int) ins.size() && ins[(size_t) i].controls.knobsRelative; };
                t.setTick = [this, &e, i] (bool on)
                {
                    auto c = e.getSetup().inputs[(size_t) i].controls;
                    c.knobsRelative = on;
                    e.setInputControls (i, c);
                    if (changed) changed();
                };
            }
            takeoverRow (tr ("When its knob is not where the value is"), true,
                         [&e, i] { const auto& ins = e.getSetup().inputs; return i < (int) ins.size() ? ins[(size_t) i].controls.takeover + 2 : 1; },
                         [&e, i] (int id)
                         {
                             if (i >= (int) e.getSetup().inputs.size()) return;
                             auto c = e.getSetup().inputs[(size_t) i].controls;
                             c.takeover = id - 2;
                             e.setInputControls (i, c);
                         });
            for (int a = 0; a < SurfaceControls::numActions; ++a)
            {
                auto& r = add (SurfaceControls::actionName (a));
                r.describe = [&e, i, a]
                {
                    const auto& ins = e.getSetup().inputs;
                    if (i >= (int) ins.size()) return String();
                    const auto& id = ins[(size_t) i].controls.buttons[(size_t) a];
                    return id.isNotEmpty() ? SurfaceHub::describeControl (id) : String();
                };
                r.arm = [this, i, a, raw = &r]
                {
                    hub.learn (i, 100 + a, [sp = SafePointer<PedalsView> (this), raw] (const String&)
                    {
                        if (sp == nullptr) return;
                        raw->learning = false;
                        sp->refresh();
                        if (sp->changed) sp->changed();
                    });
                };
                r.armed = [this] { return hub.isLearning(); };
                r.forget = [&e, i, a]
                {
                    auto c = e.getSetup().inputs[(size_t) i].controls;
                    c.buttons[(size_t) a].clear();
                    e.setInputControls (i, c);
                };
                wire (r);
            }
        }
        refresh();
        layoutRows();
    }

    void wire (Row& r)
    {
        r.learn.onClick = [this, raw = &r]
        {
            // Click again to stop waiting. One learn at a time: another row waiting is let go.
            const bool stop = raw->learning;
            cancelAll();
            if (! stop) { raw->learning = true; raw->arm(); }
            refresh();
        };
        r.forgetBtn.onClick = [this, raw = &r]
        {
            raw->forget();
            raw->learning = false;
            refresh();
            if (changed) changed();
        };
    }

    void refresh()
    {
        for (auto& r : rows) r->show();
    }

    void layoutRows()
    {
        const int w = jmax (300, view.getWidth() - view.getScrollBarThickness());
        int y = 0;
        for (auto& r : rows)
        {
            const int h = r->kind == Row::header ? 26 : r->kind == Row::note ? 22 : 30;
            r->setBounds (0, y, w, h);
            y += h;
        }
        list.setSize (w, jmax (30, y));
    }

    void timerCallback() override
    {
        // A learn is over when the engine is no longer waiting (its controller then shows), or the hub's finished.
        bool any = false;
        for (auto& r : rows)
            if (r->learning && r->armed && ! r->armed()) { r->learning = false; any = true; }
        if (any && changed) changed();
        // Outputs and inputs come and go: the list follows.
        String sig;
        for (const auto& o : engine.getSetup().outputs) sig << o.name << "|";
        for (const auto& in : engine.getSetup().inputs) sig << in.name << "/" << in.midiDeviceName << "|";
        for (const auto& k : hub.getKeyboards()) sig << k.name << (int) k.plain << (int) k.knobsByThemselves << (int) k.knobsSilent << "|";
        if (sig != shape) { shape = sig; build(); return; }
        refresh();
    }

    Engine& engine;
    SurfaceHub& hub;
    std::function<void()> changed;
    Label explain;
    Viewport view;
    Component list;
    std::vector<std::unique_ptr<Row>> rows;
    String shape;
};
}

Component* showControlMapEditor (Engine& engine, SurfaceHub& hub, ControlMapLibrary& library, int input, int program, int slot, std::function<void()> changed)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return nullptr;
    const auto& prog = inputs[(size_t) input].programs[(size_t) program];
    if (slot < 0 || slot >= (int) prog.slots.size() || ! prog.slots[(size_t) slot].isPlugin()) return nullptr;
    return launch (new ControlMapEditor (engine, hub, library, input, program, slot, std::move (changed)),
            tr ("Physical knobs: {name}  (every sound with it)", { { "name", prog.slots[(size_t) slot].plugin.name } }), 900, i18n::current() == "en" ? 502 : 518);
}

Component* showControllers (Engine& engine, SurfaceHub& hub, std::function<void()> changed)
{
    return launch (new ControllersView (engine, hub, std::move (changed)), tr ("Your keyboards"), 860, i18n::current() == "en" ? 340 : 356);
}

Component* createPedalsView (Engine& engine, SurfaceHub& hub, std::function<void()> changed)
{
    return new PedalsView (engine, hub, std::move (changed));
}

} // namespace perf
