#include "MidiMessageEditor.h"
#include "Theme.h"
#include "FitRow.h"
#include <optional>

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;

    class MidiMessageEditor : public Component
    {
    public:
        explicit MidiMessageEditor (MidiEditorOptions o) : opts (std::move (o))
        {
            const auto& was = opts.start;
            // What each kind starts with; what is typed is kept per kind while switching.
            auto blank = [] (int v) { return v >= 0 ? String (v) : String(); };
            texts[0] = StringArray ("1", "", "");
            texts[1] = StringArray ("7", "127", "");
            texts[2] = StringArray ("60", "100", "");
            if (opts.editing)
            {
                if (was.type == SoundMessage::Type::patch)
                    texts[0] = StringArray (was.data1 >= 0 ? String (was.data1 + 1) : String(), blank (was.bankMsb), blank (was.bankLsb));
                else texts[was.type == SoundMessage::Type::note ? 2 : 1] = StringArray (String (was.data1), String (was.data2), String());
            }

            setupLabel (deviceL, tr ("Send to"));
            bool fixedBefore = false;
            for (int i = 0; i < (int) opts.targets.size(); ++i)
            {
                const bool fixed = opts.targets[(size_t) i].fixedChannel > 0;
                if (i > 0 && fixedBefore && ! fixed) device.addSeparator();
                fixedBefore = fixed;
                device.addItem (opts.targets[(size_t) i].name, i + 1);
            }
            device.setSelectedId (jlimit (0, (int) opts.targets.size() - 1, opts.target) + 1, dontSendNotification);
            device.onChange = [this] { refresh(); };
            addAndMakeVisible (device);

            setupLabel (channelL, tr ("Channel"));
            setupBox (channel, 2);
            channel.setText (String (jlimit (1, 16, was.channel)), dontSendNotification);
            setupHint (channelHint);

            setupLabel (typeL, tr ("What to send"));
            type.addItem (tr ("Choose a sound on it (program change)"), 1);
            type.addItem (tr ("Set a knob, slider or switch (controller)"), 2);
            type.addItem (tr ("Play a note"), 3);
            shownType = (int) was.type;
            type.setSelectedId (shownType + 1, dontSendNotification);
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
            tryBtn.setTooltip (tr ("Send it to the device now, to check it answers"));
            tryBtn.onClick = [this] { if (auto m = current(); m && opts.tryIt) opts.tryIt (target(), *m); };
            addAndMakeVisible (okBtn);
            okBtn.setButtonText (tr (opts.editing ? "OK" : "Add"));
            okBtn.onClick = [this]
            {
                const auto m = current();
                if (! m) return;
                const auto done = opts.done;
                const int t = target();
                close();
                if (done) done (t, *m);
            };
            addAndMakeVisible (cancelBtn);
            cancelBtn.onClick = [this] { close(); };

            loadTexts();
            refresh();
            setSize (640, 340);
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
            auto bottom = getLocalBounds().reduced (16, 14);
            auto buttons = bottom.removeFromBottom (30);
            bottom.removeFromBottom (8);
            preview.setBounds (bottom.removeFromBottom (24));
            cancelBtn.setBounds (buttons.removeFromRight (roomFor (cancelBtn, 90, 30)));
            buttons.removeFromRight (8);
            okBtn.setBounds (buttons.removeFromRight (roomFor (okBtn, 90, 30)));
            buttons.removeFromRight (8);
            tryBtn.setBounds (buttons.removeFromRight (roomFor (tryBtn, 110, 30)));
        }

        bool keyPressed (const KeyPress& k) override
        {
            if (k == KeyPress::returnKey) { okBtn.triggerClick(); return true; }
            return false;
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

        int target() const { return device.getSelectedId() - 1; }
        int fixedChannel() const
        {
            const int t = target();
            return t >= 0 && t < (int) opts.targets.size() ? opts.targets[(size_t) t].fixedChannel : 0;
        }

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
            const int fixed = fixedChannel();
            channel.setVisible (fixed == 0);
            channelHint.setText (fixed > 0 ? tr ("Channel {n}, the one this instrument plays on", { { "n", String (fixed) } }) : String ("1-16"), dontSendNotification);

            struct Field { String label, hint; };
            const Field fields[3][3] = {
                { { tr ("Program"),    tr ("1-128, the number your device shows for the sound") },
                  { tr ("Bank MSB"),   tr ("0-127, or empty: only if your device has banks (sent as CC 0)") },
                  { tr ("Bank LSB"),   tr ("0-127, or empty: some devices need this one too (CC 32)") } },
                { { tr ("Controller"), tr ("0-127: 1 mod wheel, 7 volume, 11 expression, 64 sustain") },
                  { tr ("Value"),      tr ("0-127: for a switch, 0 is off and 127 on") },
                  { {}, {} } },
                { { tr ("Note"),       tr ("0-127: 60 is middle C. Held for a moment, then let go") },
                  { tr ("Velocity"),   "1-127" },
                  { {}, {} } } };
            for (int i = 0; i < 3; ++i)
            {
                const auto& f = fields[shownType][i];
                const bool used = f.label.isNotEmpty() && (opts.banks || shownType != 0 || i == 0);
                fieldL[i].setText (f.label, dontSendNotification);
                fieldHint[i].setText (f.hint, dontSendNotification);
                fieldL[i].setVisible (used);
                field[i].setVisible (used);
                fieldHint[i].setVisible (used);
            }

            const auto m = current();
            preview.setText (m ? (opts.describe ? opts.describe (target(), *m) : String())
                               : tr (shownType == 0 ? "Type a program number" : "Type a number in each box"), dontSendNotification);
            okBtn.setEnabled (m.has_value());
            tryBtn.setEnabled (m.has_value());
            resized();
        }

        /** The message as the boxes have it, or nothing while they don't make one. */
        std::optional<SoundMessage> current() const
        {
            const int t = target();
            if (t < 0 || t >= (int) opts.targets.size()) return std::nullopt;
            SoundMessage m;
            const int fixed = fixedChannel();
            m.channel = fixed > 0 ? fixed : jlimit (1, 16, channel.getText().getIntValue());
            auto num = [this] (int i, int lo, int hi) { const auto s = field[i].getText().trim();
                                                        return s.isEmpty() || ! field[i].isVisible() ? -1 : jlimit (lo, hi, s.getIntValue()); };
            m.type = shownType == 0 ? SoundMessage::Type::patch : shownType == 2 ? SoundMessage::Type::note : SoundMessage::Type::controller;
            if (m.type == SoundMessage::Type::patch)
            {
                const int prog = num (0, 1, 128);
                m.data1 = prog < 0 ? -1 : prog - 1;
                m.bankMsb = num (1, 0, 127);
                m.bankLsb = num (2, 0, 127);
                if (m.data1 < 0 && (! opts.banks || (m.bankMsb < 0 && m.bankLsb < 0))) return std::nullopt;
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

        MidiEditorOptions opts;
        StringArray texts[3];
        int shownType = 0;
        Label deviceL, channelL, channelHint, typeL, fieldL[3], fieldHint[3], preview;
        ComboBox device, type;
        TextEditor channel, field[3];
        TextButton tryBtn { tr ("Send now") }, okBtn, cancelBtn { tr ("Cancel") };
    };
}

void showMidiMessageEditor (MidiEditorOptions o)
{
    if (o.targets.empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, tr ("No MIDI devices found"),
                                          tr ("Connect a MIDI device to this computer, and it is offered here."));
        return;
    }
    const auto title = o.title;
    auto* editor = new MidiMessageEditor (std::move (o));
    perf::theme::launchDialog (editor, title, 0, 0, false);
}

} // namespace perf
