#include "SoundMessages.h"
#include "Theme.h"
#include <memory>
#include <vector>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;

    void styleHeader (Label& l)
    {
        l.setFont (FontOptions (14.0f, Font::bold));
        l.setColour (Label::textColourId, Colours::white);
    }

    class MessagesComponent : public Component
    {
    public:
        MessagesComponent (Engine& e, int in, int prog, std::function<void()> ch, int slot, int effect)
            : engine (e), input (in), program (prog), changed (std::move (ch)), startSlot (slot), startEffect (effect)
        {
            addAndMakeVisible (intro);
            intro.setColour (Label::textColourId, textDim);
            intro.setFont (FontOptions (12.5f));
            intro.setJustificationType (Justification::topLeft);
            intro.setText ("MIDI this sound sends to devices: switch a hardware synth to its patch and set its volume as the sound is chosen, "
                           "or turn a pedal board's effect on with it and off again when another sound takes over. However the sound is "
                           "changed: the keyboard, a footswitch, the tablet, a song or the set list. To play a device, add it under "
                           "+ Add instrument > MIDI device; its bank and program, and anything else it is sent, are set here.", dontSendNotification);
            for (int w = 0; w < 2; ++w)
            {
                auto& s = sections[w];
                styleHeader (s.header);
                s.header.setText (w == 0 ? "WHEN THIS SOUND IS CHOSEN" : "WHEN ANOTHER SOUND TAKES OVER", dontSendNotification);
                addAndMakeVisible (s.header);
                s.empty.setColour (Label::textColourId, textDim);
                s.empty.setText (w == 0 ? "Nothing yet. A MIDI device's bank and program go here, and anything sent after them." : "Nothing yet.", dontSendNotification);
                addAndMakeVisible (s.empty);
                s.add.setButtonText ("+ Add...");
                s.add.onClick = [this, w] { ask (-1, w == 1); };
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
                auto row = std::make_unique<Row> (*this, i, list[(size_t) i]);
                addAndMakeVisible (row.get());
                sections[list[(size_t) i].whenLeft ? 1 : 0].rows.push_back (std::move (row));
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
            intro.setBounds (r.removeFromTop (72));
            for (auto& s : sections)
            {
                r.removeFromTop (8);
                auto top = r.removeFromTop (24);
                s.add.setBounds (top.removeFromRight (90));
                s.header.setBounds (top);
                r.removeFromTop (4);
                for (auto& row : s.rows) { row->setBounds (r.removeFromTop (30)); r.removeFromTop (4); }
                if (s.rows.empty()) s.empty.setBounds (r.removeFromTop (26));
            }
        }

        int preferredHeight() const
        {
            int h = 12 + 72 + 12;
            for (auto& s : sections) h += 8 + 24 + 4 + (s.rows.empty() ? 26 : (int) s.rows.size() * 34);
            return h;
        }

    private:
        struct Row : public Component
        {
            Row (MessagesComponent& o, int i, const SoundMessage& m) : owner (o), index (i), msg (m)
            {
                addAndMakeVisible (text);
                text.setText (owner.engine.describeSoundMessage (owner.input, owner.program, m), dontSendNotification);
                text.setMinimumHorizontalScale (0.8f);
                addAndMakeVisible (sendBtn);
                sendBtn.setTooltip ("Send this to the device now, to check it answers");
                sendBtn.onClick = [this] { owner.engine.sendSoundMessageNow (owner.input, owner.program, msg); };
                addAndMakeVisible (editBtn);
                editBtn.onClick = [this] { owner.ask (index, msg.whenLeft); };
                addAndMakeVisible (remove);
                remove.setTooltip ("Take this off the sound");
                remove.onClick = [this] { owner.removeAt (index); };
            }
            void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f); }
            void resized() override
            {
                auto r = getLocalBounds().reduced (6, 2);
                remove.setBounds (r.removeFromRight (28));  r.removeFromRight (6);
                editBtn.setBounds (r.removeFromRight (56)); r.removeFromRight (6);
                sendBtn.setBounds (r.removeFromRight (50)); r.removeFromRight (8);
                text.setBounds (r);
            }
            MessagesComponent& owner;
            int index;
            SoundMessage msg;
            Label text;
            TextButton sendBtn { "Send" }, editBtn { "Edit..." }, remove { "X" };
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
            SafePointer<MessagesComponent> self (this);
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

        /** Adds a message (index -1), or edits the one at `index`. */
        void ask (int index, bool whenLeft)
        {
            const SoundMessage was = index >= 0 && index < (int) list.size() ? list[(size_t) index] : SoundMessage();
            const auto own = engine.ownMidiDevices (input, program);
            // A port the sound's own instruments play through is reached through the instrument, not twice.
            Array<MidiDeviceInfo> ports;
            {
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
                    if (! ownPort (p)) ports.add (p);
            }

            auto* w = new AlertWindow (index >= 0 ? "Edit a MIDI message" : (whenLeft ? "Send MIDI when another sound takes over" : "Send MIDI when this sound is chosen"),
                                       "A device of this sound's plays it on its own port and channel. Leave a bank box empty to send no bank. "
                                       "Use the numbers your device's display shows (sounds 1-128).", MessageBoxIconType::NoIcon);
            StringArray names;
            for (const auto& d : own) names.add (d.name);
            for (const auto& p : ports) names.add (p.name);
            if (names.isEmpty()) names.add ("(no MIDI devices found)");
            w->addComboBox ("device", names, "Device");
            w->addComboBox ("type", { "Bank and program", "Controller", "Note" }, "What to send");
            w->addTextEditor ("channel", String (was.ownDevice() ? 1 : was.channel), "Channel (1-16), for a device that is not this sound's");
            auto blank = [] (int v) { return v >= 0 ? String (v) : String(); };
            const bool patch = was.type == SoundMessage::Type::patch;
            w->addTextEditor ("msb", patch ? blank (was.bankMsb) : String(), "Bank, coarse (MSB, CC 0): 0-127, or empty");
            w->addTextEditor ("lsb", patch ? blank (was.bankLsb) : String(), "Bank, fine (LSB, CC 32): 0-127, or empty");
            w->addTextEditor ("data1", patch ? (was.data1 >= 0 ? String (was.data1 + 1) : String()) : String (was.data1),
                              "Program (1-128), or the controller or note number (0-127)");
            w->addTextEditor ("data2", String (was.data2), "Value, or the note's velocity (0-127)");

            // Where it went before; a new one goes to the device the window was opened from, else the sound's first.
            int pick = 0;
            for (int i = 0; i < (int) own.size(); ++i)
                if (own[(size_t) i].slot == startSlot && own[(size_t) i].effect == startEffect) pick = i;
            if (index >= 0)
            {
                pick = -1;
                for (int i = 0; i < (int) own.size(); ++i)
                    if (was.ownDevice() && own[(size_t) i].slot == was.slot && own[(size_t) i].effect == was.effect) pick = i;
                for (int i = 0; i < ports.size() && pick < 0; ++i)
                    if (! was.ownDevice() && (ports[i].identifier == was.portIdentifier || ports[i].name == was.portName)) pick = (int) own.size() + i;
                if (pick < 0) pick = 0;
            }
            w->getComboBoxComponent ("device")->setSelectedItemIndex (pick, dontSendNotification);
            w->getComboBoxComponent ("type")->setSelectedItemIndex (index < 0 ? (own.empty() ? 1 : 0) : (int) was.type, dontSendNotification);
            perf::theme::focusTypingBox (*w);
            w->addButton (index >= 0 ? "OK" : "Add", 1, KeyPress (KeyPress::returnKey));
            w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
            SafePointer<MessagesComponent> self (this);
            w->enterModalState (true, ModalCallbackFunction::create ([self, w, own, ports, index, whenLeft, was] (int r)
            {
                std::unique_ptr<AlertWindow> owned (w);
                if (r == 0 || self == nullptr || (own.empty() && ports.isEmpty())) return;
                SoundMessage m;
                m.whenLeft = index >= 0 ? was.whenLeft : whenLeft;
                const int d = w->getComboBoxComponent ("device")->getSelectedItemIndex();
                if (d >= 0 && d < (int) own.size()) { m.slot = own[(size_t) d].slot; m.effect = own[(size_t) d].effect; }
                else if (const int p = d - (int) own.size(); p >= 0 && p < ports.size())
                {
                    m.portIdentifier = ports[p].identifier;
                    m.portName = ports[p].name;
                    m.channel = jlimit (1, 16, w->getTextEditorContents ("channel").getIntValue());
                }
                else return;
                const int t = w->getComboBoxComponent ("type")->getSelectedItemIndex();
                m.type = t == 0 ? SoundMessage::Type::patch : t == 2 ? SoundMessage::Type::note : SoundMessage::Type::controller;
                auto num = [w] (const char* id, int lo, int hi) { const auto s = w->getTextEditorContents (id).trim();
                                                                  return s.isEmpty() ? -1 : jlimit (lo, hi, s.getIntValue()); };
                if (m.type == SoundMessage::Type::patch)
                {
                    m.bankMsb = num ("msb", 0, 127);
                    m.bankLsb = num ("lsb", 0, 127);
                    const int prog = num ("data1", 1, 128);
                    m.data1 = prog < 0 ? -1 : prog - 1;
                    if (m.bankMsb < 0 && m.bankLsb < 0 && m.data1 < 0) return;      // nothing to send
                }
                else
                {
                    m.data1 = jmax (0, num ("data1", 0, 127));
                    m.data2 = jmax (0, num ("data2", 0, 127));
                    if (m.type == SoundMessage::Type::note && m.data2 == 0) m.data2 = 100;   // velocity 0 is a note-off
                }
                auto next = self->list;
                if (index >= 0 && index < (int) next.size()) next[(size_t) index] = m;
                else next.push_back (m);
                self->store (std::move (next));
            }), true);
        }

        Engine& engine;
        const int input, program;
        std::function<void()> changed;
        const int startSlot, startEffect;
        std::vector<SoundMessage> list;
        Label intro;
        Section sections[2];
    };
}

void showSoundMessages (Engine& engine, int inputIndex, int program, std::function<void()> changed, int slot, int effect)
{
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return;
    const auto& pd = inputs[(size_t) inputIndex].programs[(size_t) program];
    auto* content = new MessagesComponent (engine, inputIndex, program, std::move (changed), slot, effect);
    content->setSize (680, jmax (300, content->preferredHeight()));
    perf::theme::launchDialog (content, "MIDI messages: " + String (program).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " " + pd.name : String()), 0, 0);
}

} // namespace perf
