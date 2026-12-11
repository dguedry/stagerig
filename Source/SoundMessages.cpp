#include "SoundMessages.h"
#include "Theme.h"
#include <memory>
#include <optional>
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

    /** One message, added or changed: the boxes follow what is to be sent, and a line says
        exactly what will go out. */
    class MessageEditor : public Component
    {
    public:
        MessageEditor (Engine& e, int in, int prog, std::vector<Engine::OwnDevice> ownDevices, Array<MidiDeviceInfo> otherPorts,
                       const SoundMessage& was, int pick, bool editing, std::function<void (SoundMessage)> onDone)
            : engine (e), input (in), program (prog), own (std::move (ownDevices)), ports (std::move (otherPorts)), done (std::move (onDone))
        {
            // What each kind starts with; what is typed is kept per kind while switching.
            auto blank = [] (int v) { return v >= 0 ? String (v) : String(); };
            texts[0] = StringArray ("1", "", "");
            texts[1] = StringArray ("7", "127", "");
            texts[2] = StringArray ("60", "100", "");
            if (editing)
            {
                if (was.type == SoundMessage::Type::patch)
                    texts[0] = StringArray (was.data1 >= 0 ? String (was.data1 + 1) : String(), blank (was.bankMsb), blank (was.bankLsb));
                else texts[was.type == SoundMessage::Type::note ? 2 : 1] = StringArray (String (was.data1), String (was.data2), String());
            }

            setupLabel (deviceL, "Send to");
            for (const auto& d : own) device.addItem (d.name, device.getNumItems() + 1);
            if (! own.empty() && ! ports.isEmpty()) device.addSeparator();
            for (int i = 0; i < ports.size(); ++i) device.addItem (ports[i].name, (int) own.size() + i + 1);
            device.setSelectedId (pick + 1, dontSendNotification);
            device.onChange = [this] { refresh(); };
            addAndMakeVisible (device);

            setupLabel (channelL, "Channel");
            setupBox (channel, 2);
            channel.setText (String (was.ownDevice() ? 1 : was.channel), dontSendNotification);
            setupHint (channelHint);

            setupLabel (typeL, "What to send");
            type.addItem ("Choose a sound on it (program change)", 1);
            type.addItem ("Set a knob, slider or switch (controller)", 2);
            type.addItem ("Play a note", 3);
            type.setSelectedId ((int) was.type + 1, dontSendNotification);
            shownType = (int) was.type;
            type.onChange = [this] { switchType(); };
            addAndMakeVisible (type);

            for (int i = 0; i < 3; ++i)
            {
                setupLabel (fieldL[i], {});
                setupBox (field[i], 3);
                setupHint (fieldHint[i]);
            }

            addAndMakeVisible (preview);
            preview.setFont (FontOptions (14.0f, Font::bold));
            preview.setColour (Label::textColourId, accent);
            preview.setMinimumHorizontalScale (0.7f);

            addAndMakeVisible (tryBtn);
            tryBtn.setTooltip ("Send it to the device now, to check it answers");
            tryBtn.onClick = [this] { if (auto m = current()) engine.sendSoundMessageNow (input, program, *m); };
            addAndMakeVisible (okBtn);
            okBtn.setButtonText (editing ? "OK" : "Add");
            okBtn.addShortcut (KeyPress (KeyPress::returnKey));
            okBtn.onClick = [this]
            {
                const auto m = current();
                if (! m) return;
                if (done) done (*m);
                close();
            };
            addAndMakeVisible (cancelBtn);
            cancelBtn.onClick = [this] { close(); };

            loadTexts();
            refresh();
            setSize (620, 330);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 14);
            auto row = [&r] (Label& l) { auto a = r.removeFromTop (28); r.removeFromTop (8); l.setBounds (a.removeFromLeft (120)); return a; };
            device.setBounds (row (deviceL));
            {
                auto a = row (channelL);
                if (channel.isVisible()) { channel.setBounds (a.removeFromLeft (60)); a.removeFromLeft (10); }
                channelHint.setBounds (a);
            }
            type.setBounds (row (typeL));
            r.removeFromTop (4);
            for (int i = 0; i < 3; ++i)
            {
                auto a = row (fieldL[i]);
                field[i].setBounds (a.removeFromLeft (60));
                a.removeFromLeft (10);
                fieldHint[i].setBounds (a);
            }
            auto bottom = getLocalBounds().reduced (16, 14).removeFromBottom (30);
            cancelBtn.setBounds (bottom.removeFromRight (90));
            bottom.removeFromRight (8);
            okBtn.setBounds (bottom.removeFromRight (90));
            bottom.removeFromRight (8);
            tryBtn.setBounds (bottom.removeFromRight (110));
            bottom.removeFromRight (12);
            preview.setBounds (getLocalBounds().reduced (16, 14).removeFromBottom (30 + 8 + 24).removeFromTop (24));
        }

    private:
        void setupLabel (Label& l, const String& t)
        {
            l.setText (t, dontSendNotification);
            l.setColour (Label::textColourId, Colours::white);
            addAndMakeVisible (l);
        }
        void setupBox (TextEditor& t, int digits)
        {
            t.setInputRestrictions (digits, "0123456789");
            t.setJustification (Justification::centred);
            t.onTextChange = [this] { refresh(); };
            t.onReturnKey = [this] { okBtn.triggerClick(); };
            addAndMakeVisible (t);
        }
        void setupHint (Label& l)
        {
            l.setColour (Label::textColourId, textDim);
            l.setFont (FontOptions (12.5f));
            l.setMinimumHorizontalScale (0.8f);
            addAndMakeVisible (l);
        }

        bool ownPicked() const { const int d = device.getSelectedId() - 1; return d >= 0 && d < (int) own.size(); }

        void saveTexts() { for (int i = 0; i < 3; ++i) texts[shownType].set (i, field[i].getText()); }
        void loadTexts() { for (int i = 0; i < 3; ++i) field[i].setText (texts[shownType][i], dontSendNotification); }

        void switchType()
        {
            saveTexts();
            shownType = jlimit (0, 2, type.getSelectedId() - 1);
            loadTexts();
            refresh();
        }

        /** Labels and boxes for the kind chosen, and the line saying what goes out. */
        void refresh()
        {
            const bool mine = ownPicked();
            channel.setVisible (! mine);
            if (mine)
            {
                const auto& d = own[(size_t) (device.getSelectedId() - 1)];
                channelHint.setText ("Channel " + String (d.channel) + ", the one this instrument plays on", dontSendNotification);
            }
            else channelHint.setText ("1-16", dontSendNotification);

            struct Field { const char* label; const char* hint; };
            static const Field fields[3][3] = {
                { { "Program",   "1-128, the number your device shows for the sound" },
                  { "Bank MSB",  "0-127, or empty: only if your device has banks (sent as CC 0)" },
                  { "Bank LSB",  "0-127, or empty: some devices need this one too (CC 32)" } },
                { { "Controller", "0-127: 1 mod wheel, 7 volume, 11 expression, 64 sustain" },
                  { "Value",      "0-127: for a switch, 0 is off and 127 on" },
                  { "", "" } },
                { { "Note",      "0-127: 60 is middle C. Held for a moment, then let go" },
                  { "Velocity",  "1-127" },
                  { "", "" } } };
            for (int i = 0; i < 3; ++i)
            {
                const auto& f = fields[shownType][i];
                const bool used = *f.label != 0;
                fieldL[i].setText (f.label, dontSendNotification);
                fieldHint[i].setText (f.hint, dontSendNotification);
                fieldL[i].setVisible (used);
                field[i].setVisible (used);
                fieldHint[i].setVisible (used);
            }

            const auto m = current();
            preview.setText (m ? "Sends: " + engine.describeSoundMessage (input, program, *m)
                               : String (shownType == 0 ? "Type a program, or a bank" : "Type a number"), dontSendNotification);
            okBtn.setEnabled (m.has_value());
            tryBtn.setEnabled (m.has_value());
            resized();
        }

        /** The message as the boxes have it, or nothing while they don't make one. */
        std::optional<SoundMessage> current() const
        {
            SoundMessage m;
            const int d = device.getSelectedId() - 1;
            if (d >= 0 && d < (int) own.size()) { m.slot = own[(size_t) d].slot; m.effect = own[(size_t) d].effect; }
            else if (const int p = d - (int) own.size(); p >= 0 && p < ports.size())
            {
                m.portIdentifier = ports[p].identifier;
                m.portName = ports[p].name;
                m.channel = jlimit (1, 16, channel.getText().getIntValue());
            }
            else return std::nullopt;
            auto num = [this] (int i, int lo, int hi) { const auto s = field[i].getText().trim();
                                                        return s.isEmpty() ? -1 : jlimit (lo, hi, s.getIntValue()); };
            m.type = shownType == 0 ? SoundMessage::Type::patch : shownType == 2 ? SoundMessage::Type::note : SoundMessage::Type::controller;
            if (m.type == SoundMessage::Type::patch)
            {
                const int prog = num (0, 1, 128);
                m.data1 = prog < 0 ? -1 : prog - 1;
                m.bankMsb = num (1, 0, 127);
                m.bankLsb = num (2, 0, 127);
                if (m.bankMsb < 0 && m.bankLsb < 0 && m.data1 < 0) return std::nullopt;
            }
            else
            {
                m.data1 = num (0, 0, 127);
                m.data2 = num (1, 0, 127);
                if (m.data1 < 0 || m.data2 < 0) return std::nullopt;
                if (m.type == SoundMessage::Type::note && m.data2 == 0) m.data2 = 100;   // velocity 0 is a note-off
            }
            return m;
        }

        void close()
        {
            if (auto* w = findParentComponentOfClass<DialogWindow>()) w->exitModalState (0);
        }

        Engine& engine;
        const int input, program;
        const std::vector<Engine::OwnDevice> own;
        const Array<MidiDeviceInfo> ports;
        std::function<void (SoundMessage)> done;
        StringArray texts[3];
        int shownType = 0;
        Label deviceL, channelL, channelHint, typeL, fieldL[3], fieldHint[3], preview;
        ComboBox device, type;
        TextEditor channel, field[3];
        TextButton tryBtn { "Send now" }, okBtn, cancelBtn { "Cancel" };
    };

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
            if (own.empty() && ports.isEmpty())
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, "No MIDI devices found",
                                                  "Connect a MIDI device, or add one to this sound under + Add instrument > MIDI device.");
                return;
            }
            SoundMessage start = was;
            if (index < 0) start.type = own.empty() ? SoundMessage::Type::controller : SoundMessage::Type::patch;
            SafePointer<MessagesComponent> self (this);
            auto* editor = new MessageEditor (engine, input, program, own, ports, start, pick, index >= 0,
                                              [self, index, whenLeft, was] (SoundMessage m)
            {
                if (self == nullptr) return;
                m.whenLeft = index >= 0 ? was.whenLeft : whenLeft;
                auto next = self->list;
                if (index >= 0 && index < (int) next.size()) next[(size_t) index] = m;
                else next.push_back (m);
                self->store (std::move (next));
            });
            perf::theme::launchDialog (editor, index >= 0 ? "Change a MIDI message"
                                                         : (whenLeft ? "Send MIDI when another sound takes over" : "Send MIDI when this sound is chosen"),
                                       0, 0, false);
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
