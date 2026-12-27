#include "SoundMessages.h"
#include "MidiMessageEditor.h"
#include "Theme.h"
#include "FitRow.h"
#include <memory>
#include <vector>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;

    /** A sound's actions: the same window as a song part's, with two lists -- as the
        sound is chosen, and as another sound takes over. */
    class SoundActionsComponent : public Component
    {
    public:
        SoundActionsComponent (Engine& e, int in, int prog, std::function<void()> ch)
            : engine (e), input (in), program (prog), changed (std::move (ch))
        {
            addAndMakeVisible (intro);
            intro.setColour (Label::textColourId, textDim);
            intro.setFont (FontOptions (12.5f));
            intro.setJustificationType (Justification::topLeft);
            intro.setText (tr ("These happen as the sound changes -- from the keyboard, a footswitch, the tablet, a song or the set list: "
                           "a pedal board's effect on, and off again as you move on; a lighting cue; a hardware synth's volume after its patch. "
                           "Send sends one now, to check the device answers."), dontSendNotification);
            for (int w = 0; w < 2; ++w)
            {
                auto& s = sections[w];
                s.header.setFont (FontOptions (14.0f, Font::bold));
                s.header.setColour (Label::textColourId, Colours::white);
                s.header.setText (tr (w == 0 ? "WHEN THIS SOUND IS CHOSEN" : "WHEN ANOTHER SOUND TAKES OVER"), dontSendNotification);
                addAndMakeVisible (s.header);
                s.empty.setColour (Label::textColourId, textDim);
                s.empty.setText (tr ("Nothing yet."), dontSendNotification);
                addAndMakeVisible (s.empty);
                s.add.setButtonText (tr ("+ Add..."));
                s.add.onClick = [this, w] { showAddMenu (w == 1); };
                addAndMakeVisible (s.add);
            }
            rebuild();
        }

        void rebuild()
        {
            list = engine.soundMessages (input, program);
            for (auto& s : sections) s.rows.clear();
            for (int i = 0; i < (int) list.size(); ++i)
            {
                auto& s = sections[list[(size_t) i].whenLeft ? 1 : 0];
                auto row = std::make_unique<Row> (*this, i, (int) s.rows.size() + 1, list[(size_t) i]);
                addAndMakeVisible (row.get());
                s.rows.push_back (std::move (row));
            }
            for (auto& s : sections) s.empty.setVisible (s.rows.empty());
            // The window grows with its lists (its dialog follows its content's size).
            if (getWidth() > 0 && getHeight() < preferredHeight()) setSize (getWidth(), preferredHeight());
            resized();
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            intro.setBounds (r.removeFromTop (introHeight()));
            for (auto& s : sections)
            {
                r.removeFromTop (10);
                s.header.setBounds (r.removeFromTop (22));
                r.removeFromTop (4);
                for (auto& row : s.rows) { row->setBounds (r.removeFromTop (30)); r.removeFromTop (4); }
                if (s.rows.empty()) s.empty.setBounds (r.removeFromTop (24));
                r.removeFromTop (2);
                s.add.setBounds (r.removeFromTop (26).removeFromLeft (roomFor (s.add, 120, 26)));
            }
        }

        int preferredHeight() const
        {
            int h = 12 + introHeight() + 12;
            for (auto& s : sections) h += 10 + 22 + 4 + (s.rows.empty() ? 24 : (int) s.rows.size() * 34) + 2 + 26;
            return h;
        }

        static int introHeight() { return i18n::current() == "en" ? 48 : 64; }     // a line more where words are longer

    private:
        struct Row : public Component
        {
            Row (SoundActionsComponent& o, int i, int number, const SoundMessage& m) : owner (o), index (i), msg (m)
            {
                addAndMakeVisible (num);
                num.setText (String (number) + ".", dontSendNotification);
                num.setColour (Label::textColourId, textDim);
                addAndMakeVisible (text);
                text.setText (owner.engine.describeSoundMessage (owner.input, owner.program, m), dontSendNotification);
                text.setMinimumHorizontalScale (0.8f);
                addAndMakeVisible (tryBtn);
                tryBtn.setTooltip (tr ("Send this to the device now, to check it answers"));
                tryBtn.onClick = [this] { owner.engine.sendSoundMessageNow (owner.input, owner.program, msg); };
                addAndMakeVisible (editBtn);
                editBtn.onClick = [this] { owner.edit (index, msg.whenLeft); };
                addAndMakeVisible (remove);
                remove.setTooltip (tr ("Take this off the sound"));
                remove.onClick = [this] { owner.removeAt (index); };
            }
            void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f); }
            void resized() override
            {
                auto r = getLocalBounds().reduced (6, 2);
                num.setBounds (r.removeFromLeft (26));
                remove.setBounds (r.removeFromRight (28));  r.removeFromRight (6);
                editBtn.setBounds (r.removeFromRight (roomFor (editBtn, 56, 26))); r.removeFromRight (6);
                tryBtn.setBounds (r.removeFromRight (roomFor (tryBtn, 50, 26)));  r.removeFromRight (8);
                text.setBounds (r);
            }
            SoundActionsComponent& owner;
            int index;
            SoundMessage msg;
            Label num, text;
            TextButton tryBtn { tr ("Send") }, editBtn { tr ("Edit...") }, remove { "X" };
        };

        struct Section
        {
            Label header, empty;
            TextButton add;
            std::vector<std::unique_ptr<Row>> rows;
        };

        void store (std::vector<SoundMessage> next)
        {
            engine.setSoundMessages (input, program, next);
            if (changed) changed();
            SafePointer<SoundActionsComponent> self (this);
            // The row that was clicked is among those rebuilt: after its click has returned.
            MessageManager::callAsync ([self] { if (self != nullptr) self->rebuild(); });
        }

        void removeAt (int index)
        {
            if (index < 0 || index >= (int) list.size()) return;
            auto next = list;
            next.erase (next.begin() + index);
            store (std::move (next));
        }

        /** The same menu as a song part's + Add...; a sound's actions are MIDI for now. */
        void showAddMenu (bool whenLeft)
        {
            PopupMenu menu;
            menu.addItem (1, tr ("Send MIDI to a device (a pedal board, lights, a hardware synth)..."));
            SafePointer<SoundActionsComponent> self (this);
            menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&sections[whenLeft ? 1 : 0].add), [self, whenLeft] (int r)
            {
                if (self != nullptr && r == 1) self->edit (-1, whenLeft);
            });
        }

        /** Where a line can go: the sound's own MIDI devices, then the ports none of them plays through. */
        struct Targets
        {
            std::vector<Engine::OwnDevice> own;
            Array<MidiDeviceInfo> ports;
        };

        Targets targets() const
        {
            Targets t;
            t.own = engine.ownMidiDevices (input, program);
            const auto& pd = engine.getSetup().inputs[(size_t) input].programs[(size_t) program];
            auto ownPort = [&pd] (const MidiDeviceInfo& p)
            {
                auto same = [&p] (const String& id, const String& name) { return (id.isNotEmpty() && id == p.identifier) || (name.isNotEmpty() && name == p.name); };
                for (const auto& sd : pd.slots)
                {
                    if (sd.isExternal() && same (sd.midiOutIdentifier, sd.midiOutName)) return true;
                    for (const auto& md : sd.midiEffects)
                        if (md.isSend() && same (md.portIdentifier, md.portName)) return true;
                }
                return false;
            };
            for (const auto& p : Engine::midiOutputDevices())
                if (! ownPort (p)) t.ports.add (p);
            return t;
        }

        /** The message with target `t` (an index into own, then ports) put in. */
        static SoundMessage aimed (const Targets& ts, int t, SoundMessage m)
        {
            m.slot = m.effect = -1;
            m.portIdentifier = m.portName = {};
            if (t >= 0 && t < (int) ts.own.size()) { m.slot = ts.own[(size_t) t].slot; m.effect = ts.own[(size_t) t].effect; }
            else if (const int p = t - (int) ts.own.size(); p >= 0 && p < ts.ports.size())
            {
                m.portIdentifier = ts.ports[p].identifier;
                m.portName = ts.ports[p].name;
            }
            return m;
        }

        /** Adds a line (index -1), or changes the one at `index`. */
        void edit (int index, bool whenLeft)
        {
            const SoundMessage was = index >= 0 && index < (int) list.size() ? list[(size_t) index] : SoundMessage();
            const auto ts = targets();

            MidiEditorOptions o;
            o.title = tr (index >= 0 ? "Change what is sent" : whenLeft ? "Send MIDI when another sound takes over" : "Send MIDI when this sound is chosen");
            for (const auto& d : ts.own) o.targets.push_back ({ d.name, jmax (1, d.channel) });
            for (const auto& p : ts.ports) o.targets.push_back ({ p.name, 0 });
            o.start = was;
            o.editing = index >= 0;
            if (index < 0) o.start.type = SoundMessage::Type::controller;    // an instrument's patch is its own Patch recall...
            o.target = 0;
            if (index >= 0)
                for (int i = 0; i < (int) o.targets.size(); ++i)
                {
                    const auto m = aimed (ts, i, {});
                    if (was.ownDevice() ? (m.slot == was.slot && m.effect == was.effect)
                                        : (! m.ownDevice() && (m.portIdentifier == was.portIdentifier || m.portName == was.portName)))
                        o.target = i;
                }
            Engine* e = &engine;
            const int in = input, prog = program;
            o.describe = [e, in, prog, ts] (int t, const SoundMessage& m) { return e->describeSoundMessage (in, prog, aimed (ts, t, m)); };
            o.tryIt = [e, in, prog, ts] (int t, const SoundMessage& m) { e->sendSoundMessageNow (in, prog, aimed (ts, t, m)); };
            SafePointer<SoundActionsComponent> self (this);
            o.done = [self, ts, index, whenLeft, was] (int t, const SoundMessage& edited)
            {
                if (self == nullptr) return;
                auto m = aimed (ts, t, edited);
                m.whenLeft = index >= 0 ? was.whenLeft : whenLeft;
                auto next = self->list;
                if (index >= 0 && index < (int) next.size()) next[(size_t) index] = m;
                else next.push_back (m);
                self->store (std::move (next));
            };
            showMidiMessageEditor (std::move (o));
        }

        Engine& engine;
        const int input, program;
        std::function<void()> changed;
        std::vector<SoundMessage> list;
        Label intro;
        Section sections[2];
    };
}

void showSoundMessages (Engine& engine, int inputIndex, int program, std::function<void()> changed)
{
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return;
    const auto& pd = inputs[(size_t) inputIndex].programs[(size_t) program];
    auto* content = new SoundActionsComponent (engine, inputIndex, program, std::move (changed));
    content->setSize (680, jmax (300, content->preferredHeight()));
    perf::theme::launchDialog (content, tr ("On choosing {sound}", { { "sound", String (program).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " " + pd.name : String()) } }), 0, 0);
}

} // namespace perf
