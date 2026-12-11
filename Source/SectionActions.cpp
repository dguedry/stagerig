#include "SectionActions.h"
#include "MidiMessageEditor.h"
#include "Theme.h"
#include <memory>
#include <vector>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;

    class ActionsComponent : public Component
    {
    public:
        ActionsComponent (Engine& e, int song, int marker, std::function<void()> ch)
            : engine (e), songIndex (song), markerIndex (marker), changed (std::move (ch))
        {
            addAndMakeVisible (intro);
            intro.setColour (Label::textColourId, textDim);
            intro.setFont (FontOptions (12.5f));
            intro.setJustificationType (Justification::topLeft);
            intro.setText ("On going to this part -- with Next part, Go, a jump, or the backing track playing into it -- these happen, "
                           "in this order. A vamp going round does not fire them again. Go on the part does them all now; Send sends one cue to its device.", dontSendNotification);
            addAndMakeVisible (addBtn);
            addBtn.onClick = [this] { showAddMenu(); };
            addAndMakeVisible (empty);
            empty.setColour (Label::textColourId, textDim);
            empty.setJustificationType (Justification::centred);
            empty.setText ("Nothing yet. + Add... puts a keyboard on a sound, turns an instrument off or on, mutes a backing-track part, bypasses an effect, or cues a lighting desk.", dontSendNotification);
            rebuild();
        }

        void rebuild()
        {
            rows.clear();
            const auto* m = marker();
            if (m == nullptr) return;
            for (int i = 0; i < (int) m->actions.size(); ++i)
            {
                auto row = std::make_unique<Row> (*this, i, m->actions[(size_t) i]);
                addAndMakeVisible (row.get());
                rows.push_back (std::move (row));
            }
            empty.setVisible (rows.empty());
            resized();
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            intro.setBounds (r.removeFromTop (44));
            r.removeFromTop (6);
            for (auto& row : rows) { row->setBounds (r.removeFromTop (30)); r.removeFromTop (4); }
            if (rows.empty()) empty.setBounds (r.removeFromTop (60));
            r.removeFromTop (6);
            addBtn.setBounds (r.removeFromTop (28).removeFromLeft (120));
        }

        int preferredHeight() const { return 12 + 44 + 6 + (rows.empty() ? 60 : (int) rows.size() * 34) + 6 + 28 + 12; }

    private:
        struct Row : public Component
        {
            Row (ActionsComponent& o, int i, const ActionDef& a) : owner (o), index (i), def (a)
            {
                addAndMakeVisible (num);
                num.setText (String (i + 1) + ".", dontSendNotification);
                num.setColour (Label::textColourId, textDim);
                addAndMakeVisible (text);
                text.setText (owner.engine.describeAction (a), dontSendNotification);
                text.setMinimumHorizontalScale (0.8f);
                // Go on the part does the rest; a cue to a device is worth sending alone, to check it answers.
                addChildComponent (tryBtn);
                tryBtn.setVisible (a.kind == ActionDef::Kind::midi);
                tryBtn.setTooltip ("Send this to the device now, to check the lighting desk or synth answers");
                tryBtn.onClick = [this] { owner.engine.performAction (owner.songIndex, def); };
                addChildComponent (editBtn);
                editBtn.setVisible (a.kind == ActionDef::Kind::midi);
                editBtn.onClick = [this] { owner.askMidiAction (index); };
                addAndMakeVisible (remove);
                remove.setTooltip ("Take this off the part");
                remove.onClick = [this] { owner.removeAction (index); };
            }
            void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f); }
            void resized() override
            {
                auto r = getLocalBounds().reduced (6, 2);
                num.setBounds (r.removeFromLeft (26));
                remove.setBounds (r.removeFromRight (28));  r.removeFromRight (6);
                if (editBtn.isVisible()) { editBtn.setBounds (r.removeFromRight (56)); r.removeFromRight (6); }
                tryBtn.setBounds (r.removeFromRight (50));  r.removeFromRight (8);
                text.setBounds (r);
            }
            ActionsComponent& owner;
            int index;
            ActionDef def;
            Label num, text;
            TextButton tryBtn { "Send" }, editBtn { "Edit..." }, remove { "X" };
        };

        const MarkerDef* marker() const
        {
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size()) return nullptr;
            const auto& m = songs[(size_t) songIndex].markers;
            return markerIndex >= 0 && markerIndex < (int) m.size() ? &m[(size_t) markerIndex] : nullptr;
        }

        void store (std::vector<ActionDef> actions)
        {
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size()) return;
            auto markers = songs[(size_t) songIndex].markers;
            if (markerIndex < 0 || markerIndex >= (int) markers.size()) return;
            markers[(size_t) markerIndex].actions = std::move (actions);
            engine.setSongMarkers (songIndex, markers);
            if (changed) changed();
            rebuild();
        }

        void addAction (const ActionDef& a)
        {
            const auto* m = marker();
            if (m == nullptr) return;
            auto actions = m->actions;
            actions.push_back (a);
            store (std::move (actions));
        }

        void removeAction (int index)
        {
            const auto* m = marker();
            if (m == nullptr || index < 0 || index >= (int) m->actions.size()) return;
            auto actions = m->actions;
            actions.erase (actions.begin() + index);
            SafePointer<ActionsComponent> self (this);
            MessageManager::callAsync ([self, actions] { if (self != nullptr) self->store (actions); });
        }

        void showAddMenu()
        {
            const auto& setup = engine.getSetup();
            const auto& songs = engine.getSongs();
            if (songIndex < 0 || songIndex >= (int) songs.size()) return;
            const auto& song = songs[(size_t) songIndex];
            PopupMenu menu;
            std::vector<ActionDef> choices;        // id = 1 + index
            auto add = [&choices] (PopupMenu& m, const String& text, const ActionDef& a, bool ticked = false)
            {
                choices.push_back (a);
                m.addItem ((int) choices.size(), text, true, ticked);
            };

            // Programs: each keyboard, its named programs.
            PopupMenu programs;
            for (int i = 0; i < (int) setup.inputs.size(); ++i)
            {
                const auto& in = setup.inputs[(size_t) i];
                if (in.isTrack()) continue;
                PopupMenu progs;
                for (int p = 0; p < InputDef::numPrograms; ++p)
                {
                    const auto& pd = in.programs[(size_t) p];
                    if (pd.name.isEmpty() && pd.slots.empty() && pd.effects.empty()) continue;
                    ActionDef a; a.kind = ActionDef::Kind::program; a.input = i; a.program = p;
                    add (progs, String (p).paddedLeft ('0', 3) + "  " + (pd.name.isNotEmpty() ? pd.name : String ("(unnamed)")), a, p == in.currentProgram);
                }
                if (progs.getNumItems() == 0) progs.addItem (-1, "No sounds yet", false);
                programs.addSubMenu (in.name, progs);
            }
            menu.addSubMenu ("Put a keyboard on a sound", programs);

            // Parts of the MIDI files, by channel.
            {
                const int track = engine.getTrackInput();
                const int prog = track >= 0 ? song.programFor (track) : -1;
                PopupMenu mute, unmute;
                for (int ch = 1; ch <= 16; ++ch)
                {
                    String label = "Channel " + String (ch);
                    if (track >= 0 && prog >= 0)
                        if (const int sl = engine.partInstrument (track, prog, ch); sl >= 0)
                            label += "   " + setup.inputs[(size_t) track].programs[(size_t) prog].slots[(size_t) sl].displayName();
                    ActionDef a; a.kind = ActionDef::Kind::part; a.channel = ch;
                    a.on = false; add (mute, label, a);
                    a.on = true;  add (unmute, label, a);
                }
                menu.addSubMenu ("Mute a part of the MIDI files", mute, song.stems.size() > 0);
                menu.addSubMenu ("Unmute a part of the MIDI files", unmute, song.stems.size() > 0);
            }

            // Effects of each keyboard's current program.
            {
                PopupMenu bypass, enable;
                for (int i = 0; i < (int) setup.inputs.size(); ++i)
                {
                    const auto& in = setup.inputs[(size_t) i];
                    const auto& prog = in.programs[(size_t) in.currentProgram];
                    PopupMenu offs, ons;
                    auto chainItems = [&] (int chain, const String& where)
                    {
                        if (auto* c = prog.chainFor (chain))
                            for (int e = 0; e < (int) c->size(); ++e)
                            {
                                ActionDef a; a.kind = ActionDef::Kind::effect; a.input = i; a.program = in.currentProgram; a.chain = chain; a.effect = e;
                                const String label = (*c)[(size_t) e].displayName() + "   (" + where + ")";
                                a.on = false; add (offs, label, a);
                                a.on = true;  add (ons, label, a);
                            }
                    };
                    chainItems (-1, "whole sound");
                    for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
                    {
                        chainItems (sl, prog.slots[(size_t) sl].displayName());
                        chainItems (ProgramDef::midiChainOf (sl), "MIDI chain of " + prog.slots[(size_t) sl].displayName());
                    }
                    if (offs.getNumItems() == 0) continue;
                    const String title = in.name + "  (its sound now: " + String (in.currentProgram).paddedLeft ('0', 3) + " " + prog.name + ")";
                    bypass.addSubMenu (title, offs);
                    enable.addSubMenu (title, ons);
                }
                menu.addSubMenu ("Bypass an effect", bypass, bypass.getNumItems() > 0);
                menu.addSubMenu ("Turn an effect on", enable, enable.getNumItems() > 0);
            }

            // Instruments of each keyboard's current program: off, or on at the level they play at now.
            {
                PopupMenu offMenu, onMenu;
                for (int i = 0; i < (int) setup.inputs.size(); ++i)
                {
                    const auto& in = setup.inputs[(size_t) i];
                    if (in.isTrack()) continue;
                    const auto& prog = in.programs[(size_t) in.currentProgram];
                    PopupMenu offs, ons;
                    for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
                    {
                        ActionDef a; a.kind = ActionDef::Kind::instrument; a.input = i; a.program = in.currentProgram; a.slot = sl;
                        a.gainDb = engine.slotGainDbNow (i, in.currentProgram, sl);
                        const String name = prog.slots[(size_t) sl].displayName();
                        a.on = false; add (offs, name, a);
                        a.on = true;  add (ons, name + "   (at " + String (a.gainDb, 1) + " dB, as it plays now)", a);
                    }
                    if (offs.getNumItems() == 0) continue;
                    const String title = in.name + "  (its sound now: " + String (in.currentProgram).paddedLeft ('0', 3) + " " + prog.name + ")";
                    offMenu.addSubMenu (title, offs);
                    onMenu.addSubMenu (title, ons);
                }
                menu.addSubMenu ("Turn an instrument off", offMenu, offMenu.getNumItems() > 0);
                menu.addSubMenu ("Turn an instrument on", onMenu, onMenu.getNumItems() > 0);
            }

            // An instrument's level, typed in; and a plugin's own presets.
            std::vector<ActionDef> levels;          // id = 20000 + index
            {
                PopupMenu levelMenu, presetMenu;
                for (int i = 0; i < (int) setup.inputs.size(); ++i)
                {
                    const auto& in = setup.inputs[(size_t) i];
                    if (in.isTrack()) continue;
                    const auto& prog = in.programs[(size_t) in.currentProgram];
                    PopupMenu lv, pr;
                    for (int sl = 0; sl < (int) prog.slots.size(); ++sl)
                    {
                        ActionDef a; a.kind = ActionDef::Kind::instrument; a.input = i; a.program = in.currentProgram; a.slot = sl; a.on = true;
                        a.gainDb = engine.slotGainDbNow (i, in.currentProgram, sl);
                        levels.push_back (a);
                        const String name = prog.slots[(size_t) sl].displayName();
                        lv.addItem (20000 + (int) levels.size() - 1, name + "   (now " + String (a.gainDb, 1) + " dB)...");

                        auto* plugin = engine.getPlugin (i, in.currentProgram, sl);
                        if (plugin == nullptr || ! plugin->isAlive()) continue;
                        const auto names = plugin->getProgramNames();
                        PopupMenu presets;
                        for (int n = 0; n < names.size(); ++n)
                        {
                            if (names[n].isEmpty()) continue;
                            ActionDef p; p.kind = ActionDef::Kind::preset; p.input = i; p.program = in.currentProgram; p.slot = sl;
                            p.data1 = n; p.presetName = names[n];
                            add (presets, String (n + 1) + "  " + names[n], p);
                        }
                        if (presets.getNumItems() > 1) pr.addSubMenu (name, presets);   // one is the plugin's only sound: nothing to switch to
                    }
                    const String title = in.name + "  (its sound now: " + String (in.currentProgram).paddedLeft ('0', 3) + " " + prog.name + ")";
                    if (lv.getNumItems() > 0) levelMenu.addSubMenu (title, lv);
                    if (pr.getNumItems() > 0) presetMenu.addSubMenu (title, pr);
                }
                menu.addSubMenu ("Set an instrument's level", levelMenu, levelMenu.getNumItems() > 0);
                menu.addSubMenu ("Switch an instrument to one of its presets", presetMenu, presetMenu.getNumItems() > 0);
            }

            menu.addItem (10001, "Change the tempo...");
            menu.addSeparator();
            menu.addItem (10000, "Send MIDI to a device (lights, a hardware synth)...");

            SafePointer<ActionsComponent> self (this);
            menu.showMenuAsync (PopupMenu::Options().withTargetComponent (addBtn), [self, choices, levels] (int r)
            {
                if (self == nullptr || r <= 0) return;
                if (r == 10000) { self->askMidiAction(); return; }
                if (r == 10001) { self->askTempoAction(); return; }
                if (r >= 20000 && r - 20000 < (int) levels.size()) { self->askLevelAction (levels[(size_t) r - 20000]); return; }
                if (r <= (int) choices.size()) self->addAction (choices[(size_t) r - 1]);
            });
        }

        /** Asks for a number (a level, a tempo) and adds the action made with it. */
        void askNumber (const String& title, const String& message, const String& label, double now, int decimals,
                        std::function<void (ActionDef&, double)> fill, ActionDef a)
        {
            auto* w = new AlertWindow (title, message, MessageBoxIconType::NoIcon);
            w->addTextEditor ("value", String (now, decimals), label);
            perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
            w->addButton ("Add", 1, KeyPress (KeyPress::returnKey));
            w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
            SafePointer<ActionsComponent> self (this);
            w->enterModalState (true, ModalCallbackFunction::create ([self, w, fill, a] (int r) mutable
            {
                std::unique_ptr<AlertWindow> owned (w);
                const auto text = w->getTextEditorContents ("value").trim();
                if (r == 0 || self == nullptr || text.isEmpty()) return;
                fill (a, text.getDoubleValue());
                self->addAction (a);
            }));
        }

        void askLevelAction (const ActionDef& a)
        {
            askNumber ("Set an instrument's level",
                       "The level it plays at in this part, in dB: 0 is as loud as it comes, -6 about half as loud, -60 silent. "
                       "It is turned on, too.",
                       "Level in dB (-60 to +12)", a.gainDb, 1,
                       [] (ActionDef& d, double v) { d.gainDb = (float) jlimit (-60.0, 12.0, v); d.on = true; }, a);
        }

        void askTempoAction()
        {
            ActionDef a; a.kind = ActionDef::Kind::tempo;
            askNumber ("Change the tempo",
                       "The tempo from this part on, in beats per minute: for delays, arpeggios and anything else that follows the tempo. "
                       "Parts without a tempo of their own go back to the song's.",
                       "Tempo in BPM (20 to 300)", engine.getTempoBpm(), 0,
                       [] (ActionDef& d, double v) { d.bpm = jlimit (20.0, 300.0, v); }, a);
        }

        /** Adds a MIDI cue (index -1), or changes the one at `index`: the same editor as a sound's actions. */
        void askMidiAction (int index = -1)
        {
            const auto* mk = marker();
            const ActionDef was = mk != nullptr && index >= 0 && index < (int) mk->actions.size() ? mk->actions[(size_t) index] : ActionDef();
            const auto devices = engine.midiOutputDevices();

            MidiEditorOptions o;
            o.title = index >= 0 ? "Change what is sent" : "Send MIDI to a device";
            for (const auto& d : devices) o.targets.push_back ({ d.name, 0 });
            o.banks = false;
            o.editing = index >= 0;
            if (index >= 0)
            {
                o.start.type = was.midiType == ActionDef::MidiType::controller ? SoundMessage::Type::controller
                             : was.midiType == ActionDef::MidiType::noteOn     ? SoundMessage::Type::note
                                                                               : SoundMessage::Type::patch;
                o.start.channel = was.channel;
                o.start.data1 = was.data1;
                o.start.data2 = was.data2;
                for (int i = 0; i < devices.size(); ++i)
                    if (devices[i].identifier == was.portIdentifier || devices[i].name == was.portName) o.target = i;
            }
            else o.start.type = SoundMessage::Type::patch;

            auto toAction = [devices] (int t, const SoundMessage& m)
            {
                ActionDef a;
                a.kind = ActionDef::Kind::midi;
                if (t >= 0 && t < devices.size()) { a.portIdentifier = devices[t].identifier; a.portName = devices[t].name; }
                a.midiType = m.type == SoundMessage::Type::controller ? ActionDef::MidiType::controller
                           : m.type == SoundMessage::Type::note       ? ActionDef::MidiType::noteOn
                                                                      : ActionDef::MidiType::programChange;
                a.channel = jlimit (1, 16, m.channel);
                a.data1 = jlimit (0, 127, m.data1);
                a.data2 = jlimit (0, 127, m.data2);
                return a;
            };
            Engine* e = &engine;
            const int song = songIndex;
            o.describe = [e, toAction] (int t, const SoundMessage& m) { return e->describeAction (toAction (t, m)); };
            o.tryIt = [e, song, toAction] (int t, const SoundMessage& m) { e->performAction (song, toAction (t, m)); };
            SafePointer<ActionsComponent> self (this);
            o.done = [self, index, toAction] (int t, const SoundMessage& m)
            {
                if (self == nullptr) return;
                if (index < 0) { self->addAction (toAction (t, m)); return; }
                const auto* mk2 = self->marker();
                if (mk2 == nullptr || index >= (int) mk2->actions.size()) return;
                auto actions = mk2->actions;
                actions[(size_t) index] = toAction (t, m);
                self->store (std::move (actions));
            };
            showMidiMessageEditor (std::move (o));
        }

        Engine& engine;
        const int songIndex, markerIndex;
        std::function<void()> changed;
        Label intro, empty;
        TextButton addBtn { "+ Add..." };
        std::vector<std::unique_ptr<Row>> rows;
    };
}

void showSectionActions (Engine& engine, int songIndex, int markerIndex, std::function<void()> changed)
{
    const auto& songs = engine.getSongs();
    if (songIndex < 0 || songIndex >= (int) songs.size()) return;
    const auto& markers = songs[(size_t) songIndex].markers;
    if (markerIndex < 0 || markerIndex >= (int) markers.size()) return;

    auto* content = new ActionsComponent (engine, songIndex, markerIndex, std::move (changed));
    content->setSize (640, jmax (260, content->preferredHeight()));
    perf::theme::launchDialog (content, "On going to " + (markers[(size_t) markerIndex].name.isNotEmpty() ? markers[(size_t) markerIndex].name : "this part"), 0, 0);
}

} // namespace perf
