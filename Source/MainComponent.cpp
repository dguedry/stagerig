#include "MainComponent.h"
#include "ColumnScroll.h"
#include "FitRow.h"
#include "OpenOutside.h"
#include "VelocityCurveEditor.h"
#include "OptionsWindow.h"
#include "VstenvFlow.h"
#include "SystemVolume.h"
#include "Confirm.h"
#include <map>
#include <set>
#include "TimeText.h"
#include "Theme.h"
#include "GmSynth.h"
#include "SfzSynth.h"
#include "SoundFiles.h"
#include "LibraryWindow.h"
#include "SongFiles.h"
#include "PluginInstall.h"
#include "DecentSampler.h"
#include "SamplerPluginFormat.h"
#include "PatchDialog.h"
#include "SoundMessages.h"
#include "GmMixer.h"
#include "Confirm.h"
#include "LevelMeter.h"
#include "MidiMonitor.h"
#include "PluginView.h"
#include "QrCode.h"
#include "MappingSuggestions.h"
#include "PluginManagerComponent.h"
#include "AudioSettingsComponent.h"
#include "ProgramMap.h"
#include "ParamPicker.h"
#include "ControllerWindows.h"
#include "LearnWindow.h"
#include "SoundBrowser.h"
#include "SoundFinder.h"
#include "PluginFinder.h"
#include "SoundIndex.h"
#include "UpdateCheck.h"
#include "Liveness.h"
#include "Autostart.h"
#include "SendWet.h"
#include "SoundsDownload.h"
#include "VoiceEffects.h"
#include <thread>
#include "SoundsPacks.h"
#include <optional>

using namespace juce;

/** An interface channel as a player knows it: by the number on its socket, with the interface's
    own name for it only where that says more ("playback_AUX4" is just socket 5). */
static String channelText (const StringArray& names, int c, bool pair)
{
    const auto plain = [&names] (int k)
    {
        const auto n = names[k], number = n.retainCharacters ("0123456789");
        const auto word = n.upToFirstOccurrenceOf (number, false, false);
        return number.isNotEmpty() && n == word + number
            && ((word.endsWith ("_AUX") && number.getIntValue() == k) || ((word == "playback_" || word == "capture_") && number.getIntValue() == k + 1));
    };
    const auto number = String (c + 1) + (pair ? " + " + String (c + 2) : String());
    if (plain (c) && (! pair || plain (c + 1))) return number;
    return number + ": " + names[c] + (pair ? " / " + names[c + 1] : String());
}

namespace perf
{

namespace
{
    using namespace perf::theme;

    String programTitle (int index, const ProgramDef& p)
    {
        String s = String (index).paddedLeft ('0', 3);
        if (p.name.isNotEmpty()) s << "  " << p.name;
        return s;
    }

    String noteName (int n) { return MidiMessage::getMidiNoteName (n, true, true, 4); }

    String araWarning (const String& name)
    {
        return tr ("{name} looks like an ARA-only plugin. ARA plugins need a DAW that supports ARA (Reaper, Logic...); here the window may be empty and can freeze StageRig. Prefer the non-ARA version.", { { "name", name } });
    }

    void styleHeader (Label& l)
    {
        l.setFont (FontOptions (14.0f, Font::bold));
        l.setColour (Label::textColourId, Colours::white);
    }
}

//==============================================================================
//  InputsPanel
//==============================================================================
class InputsPanel : public Component,
                    private ListBoxModel,
                    private Timer
{
public:
    /** A new input, chosen here for its device or its channels to be set: from the + under the list, or the mixer's. */
    void addNew (bool audio)
    {
        const auto n = String (engine.getSetup().inputs.size() + 1);
        const auto idx = engine.addInput (audio ? tr ("Audio {n}", { { "n", n } }) : tr ("Input {n}", { { "n", n } }),
                                          audio ? InputDef::Kind::audio : InputDef::Kind::midi);
        lastNotified = -1; setSelected (idx);
        if (audio && engine.getAudioInputChannelNames().isEmpty())
            owner.showStatus (tr ("No audio input is open. Open Audio... and choose an input device and channels."));
    }

    InputsPanel (Engine& e, MainComponent& o) : engine (e), owner (o)
    {
        startTimerHz (30);      // audio inputs show their level in the list
        styleHeader (header);
        addAndMakeVisible (header);
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (44);
        list.setColour (ListBox::backgroundColourId, bgPanel);

        addAndMakeVisible (addBtn);
        addAndMakeVisible (removeBtn);
        addBtn.setTooltip (tr ("Add a keyboard or an audio input"));
        removeBtn.setTooltip (tr ("Remove this input and all its sounds"));
        addBtn.onClick = [this]
        {
            PopupMenu m;
            m.addItem (1, tr ("Keyboard (MIDI)"));
            m.addItem (2, tr ("Audio input (microphone, guitar, hardware synth)"));
            // The songs' MIDI files play through an input of their own, set from each song's Backing track window: only shown when asked for.
            if (engine.getTrackInput() >= 0)
            {
                m.addSeparator();
                m.addItem (3, tr ("Show the backing track's instruments here"), true, showsTrack());
            }
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&addBtn), [this] (int r)
            {
                if (r == 0) return;
                if (r == 3)
                {
                    const bool show = ! showsTrack();
                    owner.getSettings().setValue ("showTrackInput", show);
                    refresh();
                    lastNotified = -1; setSelected (show ? engine.getTrackInput() : 0);
                    if (show) owner.showStatus (tr ("The backing track's instruments for the song in play: what plays each part is chosen in the song's window (Parts and backing track...)"));
                    return;
                }
                addNew (r == 2);
            });
        };
        removeBtn.onClick = [this]
        {
            const int sel = selectedInput();
            if (sel < 0 || sel >= (int) engine.getSetup().inputs.size()) return;
            const auto& in = engine.getSetup().inputs[(size_t) sel];
            // The backing track's row is put away, not thrown away with what plays every song's parts.
            if (in.isTrack()) { owner.getSettings().setValue ("showTrackInput", false); refresh(); lastNotified = -1; setSelected (0); return; }
            confirm (tr ("Remove input"), tr (in.isAudio() || in.isTrack() ? "Remove \"{name}\" and its sounds?" : "Remove \"{name}\" and all of its sounds?", { { "name", in.name } })
                       + "\n\n" + tr ("The songs that used it forget it. There is no undo."), tr ("Remove"), [this, sel]
            {
                engine.removeInput (sel); lastNotified = -1; setSelected (jmax (0, sel - 1));
            });
        };

        addAndMakeVisible (nameEditor);
        nameEditor.setTextToShowWhenEmpty (tr ("Name"), textDim);
        nameEditor.onTextChange = [this]
        {
            int sel = selectedInput();
            if (sel >= 0) { engine.setInputName (sel, nameEditor.getText()); list.repaint(); }
        };

        addAndMakeVisible (deviceBox);
        deviceBox.setTooltip (tr ("The MIDI device this keyboard is plugged in as. Missing? Plug it in, then Options > Inputs > Rescan MIDI devices."));
        deviceBox.onChange = [this]
        {
            int sel = selectedInput();
            if (sel < 0) return;
            int id = deviceBox.getSelectedId();
            MidiDeviceInfo info;
            if (id >= 2 && id - 2 < devices.size()) info = devices[id - 2];
            engine.setInputMidiDevice (sel, info);
            list.repaint();
        };

        addAndMakeVisible (findBtn);
        findBtn.setTooltip (tr ("Finds this keyboard for you: press this, then play any key on it. A keyboard often shows up as "
                            "several MIDI devices (SL CTRL, SL DAW, SL LINK...) and only one of them carries the keys."));
        findBtn.onClick = [this]
        {
            if (finder != nullptr) { stopFinding ({}); return; }
            if (selectedInput() < 0) return;
            devices = MidiInput::getAvailableDevices();
            finder = std::make_unique<KeyFinder>();
            finder->forInput = selectedInput();
            finder->until = Time::getMillisecondCounter() + 20000;
            for (const auto& d : devices)
                if (auto in = MidiInput::openDevice (d.identifier, finder.get()))
                {
                    in->start();
                    finder->inputs.push_back (std::move (in));
                }
            if (finder->inputs.empty()) { stopFinding (tr ("No MIDI device is connected: plug the keyboard in first.")); return; }
            findBtn.setButtonText (tr ("Listening: play a key (click to stop)"));
            owner.showStatus (tr ("Play a key on the keyboard for this input..."));
        };

        addAndMakeVisible (extrasBtn);
        extrasBtn.setTooltip (tr ("Other MIDI devices that belong with this keyboard: a pad or knob box (an Akai LPD8), a footswitch. "
                              "What they send arrives as if this keyboard sent it, on its channel, so MIDI learn, mappings, "
                              "the knobs and the pedal jobs work from them."));
        extrasBtn.onClick = [this] { showExtrasMenu(); };
        addAndMakeVisible (controlsBtn);
        controlsBtn.setTooltip (tr ("The pedals, knobs and buttons the setup uses on this keyboard, with names. "
                                "Another keyboard whose pedal or knob sends another number: teach it here once, and every sound works as before."));
        controlsBtn.onClick = [this] { owner.showKeyboardControls (selectedInput()); };

        addAndMakeVisible (pcChannelBox);
        // Ids: 1 = same as notes, 2 = any, 3.. = channel 1..16
        pcChannelBox.addItem (tr ("Same as notes"), 1);
        pcChannelBox.addItem (tr ("Any channel"), 2);
        for (int c = 1; c <= 16; ++c) pcChannelBox.addItem (tr ("Ch {c}", { { "c", String (c) } }), c + 2);
        pcChannelBox.setTooltip (tr ("Which channel this input's Program Change messages arrive on. Most keyboards use the channel they play on (Same as notes). "
                                 "Some workstations send them on a fixed channel instead: a Roland Jupiter-50 sends registrations on channel 16 while playing on 1, 3 and 4. "
                                 "Any channel accepts them from anywhere on this MIDI port, which is the setting to try if program changes are not getting through."));
        pcChannelBox.onChange = [this]
        {
            int sel = selectedInput();
            if (sel < 0) return;
            const int id = pcChannelBox.getSelectedId();
            engine.setInputProgramChangeChannel (sel, id == 1 ? InputDef::pcChannelSameAsNotes
                                                             : (id == 2 ? InputDef::pcChannelAny : id - 2));
            owner.markDirty();
        };

        addAndMakeVisible (channelBox);
        channelBox.setTooltip (tr ("Only notes on this channel reach this input. All channels takes everything the device sends; use that for a keyboard whose zones send on several channels."));
        channelBox.addItem (tr ("All channels"), 1);
        for (int c = 1; c <= 16; ++c) channelBox.addItem (tr ("Ch {c}", { { "c", String (c) } }), c + 1);
        channelBox.onChange = [this]
        {
            int sel = selectedInput();
            if (sel >= 0) { engine.setInputChannel (sel, channelBox.getSelectedId() - 1); list.repaint(); }
        };

        addAndMakeVisible (pcToggle);
        pcToggle.setTooltip (tr ("When your keyboard sends a program change, switch this input to that sound"));
        pcToggle.onClick = [this]
        {
            int sel = selectedInput();
            if (sel >= 0) engine.setInputRespondToProgramChange (sel, pcToggle.getToggleState());
            pcChannelBox.setEnabled (pcToggle.getToggleState());
        };

        addAndMakeVisible (muteToggle);
        muteToggle.setTooltip (tr ("This keyboard's notes are not played, for when you are using the keyboard's own sounds. "
                               "Its pedals, knobs and program changes go on working."));
        muteToggle.onClick = [this]
        {
            int sel = selectedInput();
            if (sel >= 0) { engine.setInputNotesMuted (sel, muteToggle.getToggleState()); owner.markDirty(); list.repaint(); }
        };
        addAndMakeVisible (hideToggle);
        hideToggle.setTooltip (tr ("Leave this input out of the Stage and Perform views and the tablet: for one that only passes "
                               "something on, such as program changes to a pedal board. It keeps working."));
        hideToggle.onClick = [this]
        {
            int sel = selectedInput();
            if (sel >= 0) { engine.setInputHiddenOnStage (sel, hideToggle.getToggleState()); owner.markDirty(); list.repaint(); }
        };

        addAndMakeVisible (outputBox);
        outputBox.setTooltip (tr ("Which output this input's sound goes to. An output is a pair of interface channels with its own master effects and volume. Set them up under Options > Audio and sync > Outputs and master effects."));
        outputBox.onChange = [this]
        {
            int sel = selectedInput();
            if (sel >= 0 && outputBox.getSelectedId() > 0) { engine.setInputOutput (sel, outputBox.getSelectedId() - 1); owner.markDirty(); }
        };

        addAndMakeVisible (audioBox);
        audioBox.setTooltip (tr ("Which interface channels this audio input takes its sound from: one channel (mono, heard left and right) "
                             "or a pair. Only channels ticked in Audio... are offered."));
        audioBox.onChange = [this]
        {
            int sel = selectedInput();
            const int id = audioBox.getSelectedId();
            if (sel < 0 || id <= 0) return;
            if (id >= 2000) engine.setInputAudioChannels (sel, id - 2000, id - 2000 + 1);
            else            engine.setInputAudioChannels (sel, id - 1000, -1);
            owner.markDirty();
            list.repaint();
        };

        addAndMakeVisible (notesBox);
        notesBox.setTooltip (tr ("The keyboard whose keys this audio input hears, or another audio input -- a guitar -- whose chords it hears. "
                             "Its Harmony and Vocoder play those notes, so a singer's voice follows the chords. "
                             "The keyboard or guitar still plays its own sound as well. A guitar's chord is heard 0.1 to 0.3 s after the strum."));
        notesBox.onChange = [this]
        {
            const int sel = selectedInput();
            if (sel < 0) return;
            const int id = notesBox.getSelectedId();
            const auto& inputs = engine.getSetup().inputs;
            engine.setInputNotesFrom (sel, id >= 2 && id - 2 < (int) inputs.size() ? inputs[(size_t) (id - 2)].name : String());
            owner.markDirty();
        };

        addAndMakeVisible (effectsBtn);
        effectsBtn.setTooltip (tr ("Effects that belong to this input, not to a sound: they stay the same whatever sound it is on, "
                               "and a pedal can switch them. On an audio input they come first (a gate before the amp); "
                               "on a keyboard, after its sounds."));
        effectsBtn.onClick = [this] { owner.showInputEffects (selectedInput()); };

        for (auto* l : { &deviceLabel, &channelLabel, &pcChannelLabel, &audioLabel, &outputLabel, &notesLabel })
        {
            addAndMakeVisible (l);
            l->setColour (Label::textColourId, textDim);
            l->setFont (FontOptions (12.0f));
        }
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { if (! scroll.wheel (w)) Component::mouseWheelMove (e, w); }

    void setSelected (int idx)
    {
        rebuildShown();
        // An input that has no row (the backing track, put away): the first that has one.
        if (rowOf (idx) < 0 && ! shown.empty()) { owner.selectInput (shown.front()); return; }
        list.selectRow (rowOf (idx), false, true);
        refreshEditor();
    }

    void refresh()
    {
        devices = MidiInput::getAvailableDevices();
        rebuildShown();
        list.updateContent();
        list.repaint();
        refreshEditor();
    }

    void refreshEditor()
    {
        int sel = selectedInput();
        auto& inputs = engine.getSetup().inputs;
        const bool valid = sel >= 0 && sel < (int) inputs.size();
        for (auto* c : std::initializer_list<Component*> { &nameEditor, &deviceBox, &channelBox, &pcToggle, &hideToggle, &removeBtn })
            c->setEnabled (valid);
        if (! valid) return;

        auto& def = inputs[(size_t) sel];
        nameEditor.setText (def.name, dontSendNotification);

        outputBox.clear (dontSendNotification);
        for (int o = 0; o < (int) engine.getSetup().outputs.size(); ++o)
        {
            const auto& od = engine.getSetup().outputs[(size_t) o];
            outputBox.addItem (od.name + "  (" + String (od.left + 1) + (od.right >= 0 ? "+" + String (od.right + 1) : String()) + ")", o + 1);
        }
        outputBox.setSelectedId (def.output + 1, dontSendNotification);

        // The audio channel row only means something for an audio input; the
        // backing track has no device, channel or program changes at all.
        audioLabel.setVisible (def.isAudio());
        audioBox.setVisible (def.isAudio());
        notesLabel.setVisible (def.isAudio());
        notesBox.setVisible (def.isAudio());
        if (def.isAudio())
        {
            notesBox.clear (dontSendNotification);
            notesBox.addItem (tr ("(none)"), 1);
            for (int k = 0; k < (int) inputs.size(); ++k)
                if (k != sel && ! inputs[(size_t) k].isTrack())
                    notesBox.addItem (inputs[(size_t) k].isAudio() ? tr ("{name}  (the chords it plays)", { { "name", inputs[(size_t) k].name } }) : inputs[(size_t) k].name, k + 2);
            int want = 1;
            for (int k = 0; k < (int) inputs.size() && def.notesFromName.isNotEmpty(); ++k)
                if (k != sel && ! inputs[(size_t) k].isTrack() && inputs[(size_t) k].name == def.notesFromName) { want = k + 2; break; }
            if (want == 1 && def.notesFromName.isNotEmpty()) notesBox.setText (tr ("{notesFromName} (not here)", { { "notesFromName", def.notesFromName } }), dontSendNotification);
            else notesBox.setSelectedId (want, dontSendNotification);
        }
        for (auto* c : std::initializer_list<Component*> { &deviceLabel, &deviceBox, &channelLabel, &channelBox, &pcToggle, &pcChannelLabel, &pcChannelBox })
            c->setVisible (! def.isTrack());
        findBtn.setVisible (! def.isTrack());
        extrasBtn.setVisible (! def.isTrack());
        controlsBtn.setVisible (! def.isTrack());
        effectsBtn.setVisible (! def.isTrack());
        effectsBtn.setButtonText (def.rack.effects.empty() ? String (tr ("Input effects..."))
                                  : tr ("Input effects ({effects})...", { { "effects", String ((int) def.rack.effects.size()) } }));
        {
            // The controllers, the ones not plugged in marked so.
            const auto heard = engine.getInputExtraDevicesHeard (sel);
            StringArray shownNames;
            for (const auto& n : def.extraDeviceNames) shownNames.add (heard.contains (n) ? n : tr ("{n} (unplugged)", { { "n", n } }));
            extrasBtn.setButtonText (shownNames.isEmpty() ? String (tr ("Add a controller..."))
                                                          : tr ("Also: {joinIntoString}", { { "joinIntoString", shownNames.joinIntoString (", ") } }));
        }
        deviceLabel.setText (def.isAudio() ? tr ("Control MIDI device (program changes, pedals)") : tr ("MIDI device"), dontSendNotification);
        if (def.isAudio())
        {
            const auto names = engine.getAudioInputChannelNames();
            audioBox.clear (dontSendNotification);
            if (names.isEmpty())
                audioBox.addItem (tr ("(no audio input open: see Audio...)"), 1);
            for (int c = 0; c < names.size(); ++c)
                audioBox.addItem (channelText (names, c, false), 1000 + c);
            for (int c = 0; c + 1 < names.size(); ++c)
                audioBox.addItem (channelText (names, c, true), 2000 + c);
            const int want = def.audioRight >= 0 ? 2000 + def.audioLeft : 1000 + def.audioLeft;
            if (audioBox.indexOfItemId (want) >= 0) audioBox.setSelectedId (want, dontSendNotification);
            else audioBox.setText (def.audioRight >= 0 ? tr ("{audioLeft}+{audioRight} (not open)", { { "audioLeft", String (def.audioLeft + 1) }, { "audioRight", String (def.audioRight + 1) } })
                                                      : tr ("{audioLeft} (not open)", { { "audioLeft", String (def.audioLeft + 1) } }), dontSendNotification);
        }

        deviceBox.clear (dontSendNotification);
        deviceBox.addItem (tr ("(no MIDI device)"), 1);
        if (devices.isEmpty())
        {
            deviceBox.addItem (tr ("No MIDI device connected: plug one in, then Options > Inputs > Rescan MIDI devices"), 999);
            deviceBox.setItemEnabled (999, false);
        }
        /* Shown the way the engine opens it (Engine::openMidiDevices): the name says
           which keyboard, the port number only separates two of the same name. A port
           number now taken by another keyboard must not show that keyboard as chosen. */
        int selectedId = 1;
        for (int i = 0; i < devices.size(); ++i)
        {
            deviceBox.addItem (devices[i].name, i + 2);
            if (devices[i].identifier == def.midiDeviceIdentifier && def.midiDeviceIdentifier.isNotEmpty()
                && (devices[i].name == def.midiDeviceName || def.midiDeviceName.isEmpty()))
                selectedId = i + 2;
        }
        if (selectedId == 1 && def.midiDeviceName.isNotEmpty())
            for (int i = 0; i < devices.size(); ++i)
                if (devices[i].name == def.midiDeviceName) { selectedId = i + 2; break; }
        if (selectedId == 1 && def.midiDeviceName.isNotEmpty())
        {
            deviceBox.addItem (tr ("{midiDeviceName} (disconnected)", { { "midiDeviceName", def.midiDeviceName } }), 1000);
            selectedId = 1000;
        }
        deviceBox.setSelectedId (selectedId, dontSendNotification);
        channelBox.setSelectedId (def.channel + 1, dontSendNotification);
        pcToggle.setToggleState (def.respondToProgramChange, dontSendNotification);
        hideToggle.setToggleState (def.hiddenOnStage, dontSendNotification);
        hideToggle.setVisible (! def.isTrack());
        muteToggle.setToggleState (def.notesMuted, dontSendNotification);
        muteToggle.setVisible (! def.isTrack() && ! def.isAudio());
        pcChannelBox.setSelectedId (def.programChangeChannel == InputDef::pcChannelSameAsNotes ? 1
                                    : (def.programChangeChannel == InputDef::pcChannelAny ? 2 : def.programChangeChannel + 2),
                                    dontSendNotification);
        pcChannelBox.setEnabled (def.respondToProgramChange);
        // Only for a keyboard speaking MIDI 2.0 (or one already set to MIDI 1.0, so it can be unset).
        resized();      // the editor is taller for an audio input
    }

    void resized() override
    {
        const bool audio = audioBox.isVisible();
        const int editorHeight = (audio ? 308 : 216) + (findBtn.isVisible() ? 25 : 0) + (extrasBtn.isVisible() ? 25 : 0)
                                 + (effectsBtn.isVisible() ? 30 : 0) + (muteToggle.isVisible() ? 36 : 0);
        // Too short a window for all of it: the column scrolls, with up to three inputs in the list
        auto r = scroll.area (12 + 22 + jlimit (1, 3, (int) shown.size()) * list.getRowHeight() + 4 + 26 + editorHeight).reduced (6);
        header.setBounds (r.removeFromTop (22));
        /* Tall enough for what is actually in it: name, device, channel, the
           Program Change toggle and its channel -- 164px of rows and padding.
           It was 150, so the last row was being clipped, which is why the PC
           channel selector looked squeezed. */
        auto editor = r.removeFromBottom (editorHeight);
        auto buttons = r.removeFromBottom (26);
        r.removeFromBottom (4);
        list.setBounds (r);

        addBtn.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
        removeBtn.setBounds (buttons.reduced (2, 0));

        editor.removeFromTop (6);
        nameEditor.setBounds (editor.removeFromTop (24));
        editor.removeFromTop (6);
        if (audio)
        {
            audioLabel.setBounds (editor.removeFromTop (16));
            audioBox.setBounds (editor.removeFromTop (24));
            editor.removeFromTop (6);
            notesLabel.setBounds (editor.removeFromTop (16));
            notesBox.setBounds (editor.removeFromTop (24));
            editor.removeFromTop (6);
        }
        deviceLabel.setBounds (editor.removeFromTop (16));
        deviceBox.setBounds (editor.removeFromTop (24));
        // Under the list, not beside it: beside, it left the list too narrow to read a device's name.
        if (findBtn.isVisible()) { editor.removeFromTop (3); findBtn.setBounds (editor.removeFromTop (22)); }
        if (extrasBtn.isVisible())
        {
            editor.removeFromTop (3);
            auto row = editor.removeFromTop (22);
            controlsBtn.setBounds (row.removeFromRight (jmin (110, row.getWidth() / 3)));
            row.removeFromRight (4);
            extrasBtn.setBounds (row);
        }
        editor.removeFromTop (6);
        auto chRow = editor.removeFromTop (24);
        channelLabel.setBounds (chRow.removeFromLeft (56));
        channelBox.setBounds (chRow);      // the row's whole width, as Output below: 90 across cut "All channels" short
        editor.removeFromTop (6);
        pcToggle.setBounds (editor.removeFromTop (22));
        editor.removeFromTop (6);
        /* The same height and label column as the Channel row above: this is
           the same kind of control, and it was the only one a size smaller. */
        auto pcRow = editor.removeFromTop (24);
        pcChannelLabel.setBounds (pcRow.removeFromLeft (56));
        pcChannelBox.setBounds (pcRow);
        editor.removeFromTop (6);
        auto outRow = editor.removeFromTop (24);
        outputLabel.setBounds (outRow.removeFromLeft (56));
        outputBox.setBounds (outRow);
        if (effectsBtn.isVisible()) { editor.removeFromTop (6); effectsBtn.setBounds (editor.removeFromTop (24)); }
        if (hideToggle.isVisible()) { editor.removeFromTop (6); hideToggle.setBounds (editor.removeFromTop (22)); }
        if (muteToggle.isVisible()) { editor.removeFromTop (6); muteToggle.setBounds (editor.removeFromTop (22)); }
    }

    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, Graphics& g, int w, int, bool selected) override
    {
        auto& inputs = engine.getSetup().inputs;
        if (row < 0 || row >= (int) shown.size() || shown[(size_t) row] >= (int) inputs.size()) return;
        row = shown[(size_t) row];
        auto& def = inputs[(size_t) row];

        g.fillAll (selected ? perf::theme::selected : bgRow);
        g.setColour (Colours::white);
        g.setFont (FontOptions (15.0f, Font::bold));
        g.drawText (def.name, 8, 4, w - 16, 18, Justification::centredLeft, true);

        g.setFont (FontOptions (12.0f));
        g.setColour (textDim);
        String info;
        if (def.isTrack())
        {
            // What it is doing for the song in play, which is all it ever does.
            const auto& songs = engine.getSongs();
            const int song = engine.currentSongIndex();
            int parts = 0;
            if (song >= 0 && song < (int) songs.size())
                if (const int p = songs[(size_t) song].programFor (row); p >= 0 && p < InputDef::numPrograms)
                    parts = (int) def.programs[(size_t) p].slots.size();
            info = song < 0 || song >= (int) songs.size() ? String (tr ("plays the MIDI files of the song in play"))
                 : parts == 0 ? tr ("{name}: no MIDI parts", { { "name", songs[(size_t) song].name } })
                              : songs[(size_t) song].name + ": " + trn (parts, "{n} instrument", "{n} instruments");
        }
        else if (def.isAudio())
        {
            info << tr ("audio in {channels}", { { "channels", String (def.audioLeft + 1) + (def.audioRight >= 0 ? "+" + String (def.audioRight + 1) : String()) } });
            if (def.midiDeviceName.isNotEmpty()) info << "  \xc2\xb7  " << def.midiDeviceName;
        }
        else
            info = def.midiDeviceName.isNotEmpty() ? def.midiDeviceName : tr ("no MIDI device");
        if (def.channel > 0 && ! def.isTrack()) info << "  " << tr ("ch {channel}", { { "channel", String (def.channel) } });
        if (def.hiddenOnStage) info << "  \xc2\xb7  " << tr ("not on stage");
        if (def.notesMuted) info << "  \xc2\xb7  " << tr ("muted");
        g.drawText (info, 8, 22, def.isTrack() ? w - 16 : w - 80, 16, Justification::centredLeft, true);

        if (! def.isTrack())      // its program follows the song, not a number anyone sends
        {
            g.setColour (selected ? text : amber);
            g.setFont (FontOptions (13.0f, Font::bold));
            g.drawText (String (def.currentProgram).paddedLeft ('0', 3), w - 72, 22, 64, 16, Justification::centredRight, true);
        }

        if (def.isAudio())
            LevelMeterPainter::paint (g, { w - 104, 6, 96, 12 }, engine.getInputLevel (row));

        /* A light that blinks when MIDI arrives, from the keyboard or a controller
           added to it: the answer to "is it reaching StageRig at all?". */
        if (! def.isTrack())
        {
            const bool lit = (size_t) row < midiLitUntil.size() && Time::getMillisecondCounterHiRes() < midiLitUntil[(size_t) row];
            const Rectangle<float> dot ((float) (def.isAudio() ? w - 120 : w - 20), 8.0f, 8.0f, 8.0f);
            g.setColour (lit ? amber : textDim.withAlpha (0.35f));
            g.fillEllipse (dot);
        }
    }

    void selectedRowsChanged (int row) override { if (row >= 0 && row < (int) shown.size()) owner_select (shown[(size_t) row]); }

private:
    void timerCallback() override
    {
        lookForKey();
        // The MIDI lights: lit for a moment after each message, repainted only when one changes.
        {
            const int n = (int) engine.getSetup().inputs.size();
            const double now = Time::getMillisecondCounterHiRes();
            midiCounts.resize ((size_t) n, 0); midiLitUntil.resize ((size_t) n, 0.0); midiShownLit.resize ((size_t) n, false);
            for (int i = 0; i < n; ++i)
            {
                const auto count = engine.getInputMidiCount (i);
                if (count != midiCounts[(size_t) i]) { midiCounts[(size_t) i] = count; midiLitUntil[(size_t) i] = now + 120.0; }
                const bool lit = now < midiLitUntil[(size_t) i];
                if (lit != midiShownLit[(size_t) i]) { midiShownLit[(size_t) i] = lit; list.repaint(); }
            }
        }
        // Repaint only the audio rows, and only when their meter would look different.
        const auto& inputs = engine.getSetup().inputs;
        for (int i = 0; i < (int) inputs.size(); ++i)
        {
            if (! inputs[(size_t) i].isAudio()) continue;
            const auto l = engine.getInputLevel (i);
            const int key = (int) (LevelMeterPainter::position (l.left) * 100) * 1000
                          + (int) (LevelMeterPainter::position (l.right) * 100) * 2 + (l.clipped ? 1 : 0);
            if (meterKeys.size() <= (size_t) i) meterKeys.resize ((size_t) i + 1, -1);
            if (meterKeys[(size_t) i] != key) { meterKeys[(size_t) i] = key; list.repaint(); }
        }
    }
    std::vector<int> meterKeys;
    std::vector<uint32> midiCounts;
    std::vector<double> midiLitUntil;
    std::vector<bool> midiShownLit;

public:
    /** The first steps' button for it: as if Find it had been pressed here. */
    void findKeyboard() { findBtn.triggerClick(); }

    /** The input was chosen elsewhere (the Stage view's readout): the list and its editor show that one too. */
    void followSelection (int row)
    {
        lastNotified = row;
        rebuildShown();
        if (rowOf (row) >= 0) list.selectRow (rowOf (row)); else list.deselectAllRows();
        refreshEditor();
    }

private:
    /* The rows: every input but the backing track's, which is how the
       songs' MIDI files reach instruments and has nothing of its own to
       set. It gets a row when asked for (+ Add), for the tweaks the song's
       Backing track window does not have: effects, pan, the output. */
    bool showsTrack() const { return owner.getSettings().getBoolValue ("showTrackInput", false); }
    void rebuildShown()
    {
        shown.clear();
        const auto& inputs = engine.getSetup().inputs;
        const bool track = showsTrack();
        for (int i = 0; i < (int) inputs.size(); ++i) if (track || ! inputs[(size_t) i].isTrack()) shown.push_back (i);
    }
    int rowOf (int input) const { for (size_t r = 0; r < shown.size(); ++r) if (shown[r] == input) return (int) r; return -1; }
    ColumnScroll scroll { *this };
    int selectedInput() const { const int r = list.getSelectedRow(); return r >= 0 && r < (int) shown.size() ? shown[(size_t) r] : -1; }
    std::vector<int> shown;

    void owner_select (int row)
    {
        if (row < 0 || row == lastNotified) return;
        lastNotified = row;
        owner.selectInput (row);
        refreshEditor();
    }

    Engine& engine;
    MainComponent& owner;
    Label header { {}, tr ("INPUTS") };
    ListBox list;
    TextButton addBtn { tr ("+ Add") }, removeBtn { tr ("- Remove") };
    TextEditor nameEditor;
    Label deviceLabel { {}, tr ("MIDI device") }, channelLabel { {}, tr ("Channel") };
    ComboBox deviceBox, channelBox;
    ToggleButton pcToggle { tr ("Respond to Program Change") };
    ToggleButton hideToggle { tr ("Hide on Stage, Perform and tablet") };
    ToggleButton muteToggle { tr ("Mute its notes") };
    Label pcChannelLabel { {}, tr ("Arrive on") };
    ComboBox pcChannelBox;
    Label audioLabel { {}, tr ("Audio channels") };
    ComboBox audioBox;
    Label notesLabel { {}, tr ("Follows (for Harmony, Vocoder)") };
    ComboBox notesBox;
    Label outputLabel { {}, tr ("Output") };
    ComboBox outputBox;
    Array<MidiDeviceInfo> devices;
    int lastNotified = -1;

    /* Play a key...: every MIDI input is listened to for a moment, and the one
       a note comes from is the keyboard. Its ports are let go of at once
       after, heard or not. */
    struct KeyFinder : MidiInputCallback
    {
        void handleIncomingMidiMessage (MidiInput* source, const MidiMessage& m) override
        {
            // The first note-on from any of them: one writer, then said.
            if (m.isNoteOn() && source != nullptr && ! claimed.exchange (true))
            {
                { const ScopedLock sl (lock); heard = source->getIdentifier(); }
                gotOne.store (true);
            }
        }
        std::vector<std::unique_ptr<MidiInput>> inputs;
        CriticalSection lock;
        String heard;
        std::atomic<bool> claimed { false }, gotOne { false };
        int forInput = -1;
        uint32 until = 0;
    };
    std::unique_ptr<KeyFinder> finder;
    TextButton findBtn { tr ("Find it: play a key...") };
    TextButton effectsBtn { tr ("Input effects...") };
    TextButton extrasBtn, controlsBtn { tr ("Controls...") };

    /* The devices that could be this keyboard's controllers, each ticked if it
       is one; a choice ticks or unticks it. Ones saved but not plugged in stay
       listed, so they can be taken off. */
    void showExtrasMenu()
    {
        const int sel = selectedInput();
        if (sel < 0 || sel >= (int) engine.getSetup().inputs.size()) return;
        const auto& def = engine.getSetup().inputs[(size_t) sel];
        StringArray names;
        for (const auto& d : MidiInput::getAvailableDevices())
            if (d.name != def.midiDeviceName && ! d.name.containsIgnoreCase ("Midi Through") && ! d.name.startsWith ("StageRig"))
                names.addIfNotAlreadyThere (d.name);
        for (const auto& n : def.extraDeviceNames) names.addIfNotAlreadyThere (n);
        PopupMenu m;
        m.addSectionHeader (tr ("Also listen to these, as part of {name}", { { "name", def.name } }));
        if (names.isEmpty())
            m.addItem (-1, tr ("No other MIDI device is plugged in"), false);
        for (int i = 0; i < names.size(); ++i)
        {
            const bool plugged = engine.getInputExtraDevicesHeard (sel).contains (names[i]) || ! def.extraDeviceNames.contains (names[i]);
            m.addItem (i + 1, names[i] + (plugged ? String() : String (tr ("  (unplugged)"))), true, def.extraDeviceNames.contains (names[i]));
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&extrasBtn), [this, sel, names] (int r)
        {
            if (r <= 0 || r > names.size() || sel >= (int) engine.getSetup().inputs.size()) return;
            auto now = engine.getSetup().inputs[(size_t) sel].extraDeviceNames;
            const auto& name = names[r - 1];
            if (now.contains (name)) now.removeString (name); else now.add (name);
            engine.setInputExtraDevices (sel, now);
            owner.markDirty();
            owner.showStatus (now.contains (name) ? tr ("{name} now counts as part of {name2}: what it sends arrives there, on its channel.", { { "name", name }, { "name2", engine.getSetup().inputs[(size_t) sel].name } })
                                                  : tr ("{name} is no longer part of {name2}.", { { "name", name }, { "name2", engine.getSetup().inputs[(size_t) sel].name } }));
            refreshEditor();
        });
    }

    void stopFinding (const String& say)
    {
        if (finder != nullptr)
        {
            for (auto& in : finder->inputs) in->stop();
            finder.reset();
        }
        findBtn.setButtonText (tr ("Find it: play a key..."));
        if (say.isNotEmpty()) owner.showStatus (say);
    }

    void lookForKey()
    {
        if (finder == nullptr) return;
        if (finder->gotOne.load())
        {
            String id;
            { const ScopedLock sl (finder->lock); id = finder->heard; }
            const int input = finder->forInput;
            MidiDeviceInfo found;
            for (const auto& d : devices) if (d.identifier == id) found = d;
            stopFinding ({});
            if (found.identifier.isNotEmpty() && input >= 0 && input < (int) engine.getSetup().inputs.size())
            {
                engine.setInputMidiDevice (input, found);
                owner.markDirty();
                refresh();
                owner.showStatus (tr ("{name} is the keyboard on {name2}.", { { "name", engine.getSetup().inputs[(size_t) input].name }, { "name2", found.name } }));
            }
        }
        else if ((int32) (Time::getMillisecondCounter() - finder->until) > 0)
            stopFinding (tr ("No key was heard. Is the keyboard switched on and plugged in?"));
    }
};

//==============================================================================
//  ProgramsPanel
//==============================================================================
class ProgramsPanel : public Component,
                      private ListBoxModel
{
public:
    ProgramsPanel (Engine& e, MainComponent& o) : engine (e), owner (o)
    {
        styleHeader (header);
        addAndMakeVisible (header);
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (24);
        list.setColour (ListBox::backgroundColourId, bgPanel);

        addAndMakeVisible (nameEditor);
        nameEditor.setTextToShowWhenEmpty (tr ("Sound name"), textDim);
        nameEditor.onTextChange = [this]
        {
            engine.setProgramName (owner.getSelectedInput(), owner.getEditedProgram(), nameEditor.getText());
            list.repaintRow (owner.getEditedProgram());
        };

        /* Groups are a label, never a container: a program's number is fixed by
           MIDI Program Change, so a group cannot move or renumber anything. It
           exists to make 128 rows findable. */
        addAndMakeVisible (groupEditor);
        groupEditor.setTextToShowWhenEmpty (tr ("Group"), textDim);
        groupEditor.setTooltip (tr ("Optional category -- Organs, Strings, Brass. Used to group this list "
                                "and the tablet app; it never changes a sound's number."));
        groupEditor.onTextChange = [this]
        {
            engine.setProgramGroup (owner.getSelectedInput(), owner.getEditedProgram(), groupEditor.getText());
            list.repaint();
        };
        // Offer the groups already in use, so "Organ", "organs" and "Organ " do
        // not become three different groups through typing alone.
        groupEditor.onFocusLost = [this] { groupEditor.setText (groupEditor.getText().trim(), false); };
        addAndMakeVisible (groupBtn);
        groupBtn.setTooltip (tr ("Pick a group already used on this input"));
        groupBtn.onClick = [this]
        {
            PopupMenu m;
            const auto used = engine.getProgramGroups (owner.getSelectedInput());
            const auto current = groupEditor.getText().trim();
            m.addItem (1, tr ("(no group)"), true, current.isEmpty());
            int id = 2;
            for (const auto& gname : used) m.addItem (id++, gname, true, gname == current);
            if (used.isEmpty()) m.addItem (-1, tr ("No groups yet -- type one"), false);

            m.showMenuAsync (PopupMenu::Options().withTargetComponent (groupBtn),
                             [this, used] (int choice)
            {
                if (choice <= 0) return;
                const auto text = choice == 1 ? String() : used[choice - 2];
                groupEditor.setText (text, true);
            });
        };

        addAndMakeVisible (copyBtn);
        addAndMakeVisible (pasteBtn);
        addAndMakeVisible (clearBtn);
        copyBtn.setTooltip (tr ("Copy this sound (instruments, effects, mappings)"));
        pasteBtn.setTooltip (tr ("Paste the copied sound here, replacing this one"));
        clearBtn.setTooltip (tr ("Empty this sound"));
        copyBtn.onClick  = [this] { clipboard = owner.getEditedProgram(); pasteBtn.setEnabled (true); owner.showStatus (tr ("Copied sound {clipboard}", { { "clipboard", String (clipboard) } })); };
        pasteBtn.onClick = [this] { if (clipboard >= 0) engine.copyProgram (owner.getSelectedInput(), clipboard, owner.getEditedProgram()); };
        clearBtn.onClick = [this]
        {
            const int in = owner.getSelectedInput(), p = owner.getEditedProgram();
            const auto& inputs = engine.getSetup().inputs;
            if (in < 0 || in >= (int) inputs.size()) return;
            const auto& pd = inputs[(size_t) in].programs[(size_t) p];
            if (pd.isEmpty() && pd.name.isEmpty()) return;
            confirm (tr ("Empty sound"), tr ("Empty sound {paddedLeft}{name}?\n\nIts instruments, effects and mappings go. There is no undo.", { { "paddedLeft", String (p).paddedLeft ('0', 3) }, { "name", (pd.name.isNotEmpty() ? " " + pd.name : String()) } }), tr ("Empty"), [this, in, p] { engine.clearProgram (in, p); });
        };
        pasteBtn.setEnabled (false);

        addAndMakeVisible (moveBtn);
        moveBtn.setTooltip (tr ("Move this sound to another number; a sound already there takes this one's place. Songs and their parts follow it."));
        moveBtn.onClick = [this] { askMove(); };
    }

    /** Where to move the sound being edited: every number, with what is there. */
    void askMove()
    {
        const int in = owner.getSelectedInput(), from = owner.getEditedProgram();
        const auto& inputs = engine.getSetup().inputs;
        if (in < 0 || in >= (int) inputs.size() || from < 0 || from >= InputDef::numPrograms) return;
        const auto& progs = inputs[(size_t) in].programs;
        auto* w = new AlertWindow (tr ("Move sound"),
                                   tr ("Move {from} to number:\n\nA sound already there swaps places with it. Songs and their parts follow both, but a program change from a keyboard or a sheet-music app picks by number: send the new number to get it.", { { "from", programTitle (from, progs[(size_t) from]) } }),
                                   MessageBoxIconType::NoIcon);
        StringArray choices;
        int firstEmpty = -1;
        for (int p = 0; p < InputDef::numPrograms; ++p)
        {
            const bool empty = progs[(size_t) p].isEmpty() && progs[(size_t) p].name.isEmpty();
            if (empty && firstEmpty < 0 && p > from) firstEmpty = p;
            choices.add (String (p).paddedLeft ('0', 3) + (p == from ? tr ("  (this one)") : empty ? tr ("  (empty)") : tr ("  {name}  (swaps)", { { "name", progs[(size_t) p].name } })));
        }
        w->addComboBox ("to", choices, tr ("Number"));
        if (auto* box = w->getComboBoxComponent ("to")) box->setSelectedItemIndex (firstEmpty >= 0 ? firstEmpty : from);
        w->addButton (tr ("Move"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([&engine = engine, &owner = owner, w, in, from] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (r == 0) return;
            const int to = w->getComboBoxComponent ("to") != nullptr ? w->getComboBoxComponent ("to")->getSelectedItemIndex() : -1;
            if (to < 0 || to == from || in >= (int) engine.getSetup().inputs.size()) return;
            engine.moveProgram (in, from, to);
            owner.markDirty();
            owner.showStatus (tr ("Sound {paddedLeft} is now {paddedLeft2}.", { { "paddedLeft", String (from).paddedLeft ('0', 3) }, { "paddedLeft2", String (to).paddedLeft ('0', 3) } }));
        }));
    }

    void refresh()
    {
        const auto& inputs = engine.getSetup().inputs;
        const int in = owner.getSelectedInput();
        const bool valid = in >= 0 && in < (int) inputs.size();
        list.setEnabled (valid);
        moveBtn.setEnabled (valid && ! inputs[(size_t) in].isTrack());
        nameEditor.setEnabled (valid);
        header.setText (valid && inputs[(size_t) in].isTrack() ? tr ("SOUNDS  (the backing track gets one per song; the song chooses it)") : tr ("SOUNDS  (click one to switch)"), dontSendNotification);
        if (valid)
        {
            const int p = inputs[(size_t) in].currentProgram;
            list.selectRow (p, false, true);
            nameEditor.setText (inputs[(size_t) in].programs[(size_t) p].name, dontSendNotification);
            groupEditor.setText (inputs[(size_t) in].programs[(size_t) p].group, dontSendNotification);
        }
        groupEditor.setEnabled (valid);
        groupBtn.setEnabled (valid);
        list.updateContent();
        list.repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        header.setBounds (r.removeFromTop (22));
        auto bottom = r.removeFromBottom (26);
        r.removeFromBottom (4);
        auto groupRow = r.removeFromBottom (24);
        groupBtn.setBounds (groupRow.removeFromRight (28));
        groupRow.removeFromRight (4);
        groupEditor.setBounds (groupRow);
        r.removeFromBottom (4);
        nameEditor.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (4);
        list.setBounds (r);
        const int w = bottom.getWidth() / 4;
        copyBtn.setBounds (bottom.removeFromLeft (w).reduced (2, 0));
        pasteBtn.setBounds (bottom.removeFromLeft (w).reduced (2, 0));
        moveBtn.setBounds (bottom.removeFromLeft (w).reduced (2, 0));
        clearBtn.setBounds (bottom.reduced (2, 0));
        fitRow ({ &copyBtn, &pasteBtn, &moveBtn, &clearBtn });
    }

    int getNumRows() override { return InputDef::numPrograms; }

    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        const auto& inputs = engine.getSetup().inputs;
        const int in = owner.getSelectedInput();
        if (in < 0 || in >= (int) inputs.size()) return;
        const auto& prog = inputs[(size_t) in].programs[(size_t) row];
        /* An audio input's program is its effects; one with none but a name is
           a real program all the same -- the signal passing straight through. */
        const bool audio = inputs[(size_t) in].isAudio();
        const bool blank = audio ? prog.effects.empty() && prog.name.isEmpty() : prog.isEmpty();

        g.fillAll (selected ? perf::theme::selected : (row % 2 ? bgRow : bgPanel));
        g.setColour (blank ? textDim : Colours::white);
        g.setFont (FontOptions (13.0f, blank ? Font::plain : Font::bold));
        g.drawText (programTitle (row, prog), 8, 0, w - 60, h, Justification::centredLeft, true);

        if (! blank)
        {
            g.setColour (engine.isProgramLoaded (in, row) ? Colours::limegreen : textDim);
            if (engine.isProgramLoaded (in, row))
            {
                for (int sIdx = 0; sIdx < (int) prog.slots.size(); ++sIdx)
                    if (engine.isPluginLoading (in, row, sIdx)) { g.setColour (Colours::orange); break; }
                for (int e = 0; e < (int) prog.effects.size(); ++e)
                    if (engine.isPluginLoading (in, row, -1, e)) { g.setColour (Colours::orange); break; }
            }
            g.setFont (FontOptions (11.0f));
            const auto count = audio ? (prog.effects.empty() ? String (tr ("straight through"))
                                                             : trn ((int) prog.effects.size(), "{n} effect", "{n} effects"))
                                     : trn ((int) prog.slots.size(), "{n} instrument", "{n} instruments");
            g.drawText (count, w - 100, 0, 94, h, Justification::centredRight, true);
        }

        // The group, dimmed and to the right of the name: visible when scanning
        // the list, never competing with the program's own name.
        // Dropped when the pane is squeezed: the name is what the row is for.
        if (prog.group.isNotEmpty() && w >= 240)
        {
            // Only in the room the name leaves: a long name keeps it, and the group gives way.
            const int nameEnd = 8 + (int) std::ceil (GlyphArrangement::getStringWidth (FontOptions (13.0f, Font::bold), programTitle (row, prog))) + 10;
            const auto group = i18n::upper (prog.group);
            const Font groupFont (FontOptions (10.5f));
            const int groupWidth = (int) std::ceil (GlyphArrangement::getStringWidth (groupFont, group));
            if (nameEnd + groupWidth <= w - 104)
            {
                g.setColour (textDim.darker (0.2f));
                g.setFont (groupFont);
                g.drawText (group, nameEnd, 0, w - 104 - nameEnd, h, Justification::centredRight, true);
            }
        }
    }

    void listBoxItemClicked (int row, const MouseEvent&) override
    {
        engine.selectProgram (owner.getSelectedInput(), row);
    }

    void returnKeyPressed (int row) override { engine.selectProgram (owner.getSelectedInput(), row); }

private:
    Engine& engine;
    MainComponent& owner;
    Label header { {}, tr ("SOUNDS") };
    ListBox list;
    TextEditor nameEditor, groupEditor;
    TextButton groupBtn { "v" };
    TextButton copyBtn { tr ("Copy") }, pasteBtn { tr ("Paste") }, moveBtn { tr ("Move...") }, clearBtn { tr ("Clear") };
    int clipboard = -1;
};

//==============================================================================
//  EffectChainComponent -- an ordered list of insert effects (per slot or per program)
/** A level with Learn on a right click, which does not move it. */
class LearnSlider : public Slider
{
public:
    std::function<void()> onLearn;
    void mouseDown (const MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() || ! onLearn) { Slider::mouseDown (e); return; }
        if (! isEnabled()) return;
        PopupMenu m;
        m.addItem (1, tr ("Learn..."));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [self = SafePointer<LearnSlider> (this)] (int r) { if (self != nullptr && r == 1) self->onLearn(); });
    }
    void mouseDrag (const MouseEvent& e) override { if (! e.mods.isPopupMenu() || ! onLearn) Slider::mouseDrag (e); }
    void mouseUp   (const MouseEvent& e) override { if (! e.mods.isPopupMenu() || ! onLearn) Slider::mouseUp (e); }
};

//==============================================================================
/** "Add instrument/effect" menu: grouped by manufacturer like KnownPluginList::addToMenu,
    but every entry carries the plugin's icon. Item ids are idBase + index into `types`. */
/* Everyone's ratings (PluginRatings), for the Add menus: set while the main window is. */
static const PluginRatings* menuRatings = nullptr;

/** A plugin's line in an Add menu: its name, its format, and how players rate it. */
static String pluginMenuText (const PluginDescription& d)
{
    String t = d.name + "  [" + d.pluginFormatName + "]";
    if (menuRatings != nullptr)
        if (const auto r = PluginRatings::shortText (menuRatings->of (d)); r.isNotEmpty()) t << "  " << r;
    return t;
}

static void addPluginsToMenu (PopupMenu& menu, const Array<PluginDescription>& types, PluginIcons& icons, int idBase = 1, const StringArray& starred = {})
{
    // The ones starred in Find a plugin, first: by name, with no maker's menu to open.
    {
        Array<int> favorites;
        for (int i = 0; i < types.size(); ++i) if (starred.contains (pluginFavoriteKey (types[i]))) favorites.add (i);
        std::sort (favorites.begin(), favorites.end(), [&] (int a, int b) { return types[a].name.compareNatural (types[b].name) < 0; });
        if (! favorites.isEmpty())
        {
            menu.addSectionHeader (tr ("Favorites"));
            for (int i : favorites)
                menu.addItem (idBase + i, pluginMenuText (types[i]), true, false, icons.get (types[i], 32));
            menu.addSeparator();
        }
    }
    /* What players rate best, next: a short list, best first, for a menu long enough to need it.
       The makers' menus below stay by name, where a plugin is looked for by its name. */
    if (menuRatings != nullptr && types.size() > 12)
        if (const auto best = menuRatings->bestRated (types); ! best.empty())
        {
            menu.addSectionHeader (tr ("Best rated by players"));
            for (int i : best)
                menu.addItem (idBase + i, pluginMenuText (types[i]), true, false, icons.get (types[i], 32));
            menu.addSeparator();
        }
    StringArray makers;
    for (auto& d : types) makers.addIfNotAlreadyThere (d.manufacturerName.isNotEmpty() ? d.manufacturerName : "Other");
    makers.sortNatural();
    auto addItems = [&] (PopupMenu& target, const String& maker)
    {
        Array<int> order;
        for (int i = 0; i < types.size(); ++i)
            if ((types[i].manufacturerName.isNotEmpty() ? types[i].manufacturerName : "Other") == maker) order.add (i);
        std::sort (order.begin(), order.end(), [&] (int a, int b) { return types[a].name.compareNatural (types[b].name) < 0; });
        for (int i : order)
            target.addItem (idBase + i, pluginMenuText (types[i]), true, false, icons.get (types[i], 32));
    };
    if (makers.size() == 1) { addItems (menu, makers[0]); return; }
    for (auto& m : makers)
    {
        PopupMenu sub;
        addItems (sub, m);
        menu.addSubMenu (m, sub);
    }
}

/** The MIDI outputs worth offering (Engine::midiOutputDevices: the system's own "Midi Through" loopback left out). */
static Array<MidiDeviceInfo> midiOutputPorts() { return Engine::midiOutputDevices(); }

/** Fills a menu with ports as items idBase + index. The current port, if
    unplugged, is shown ticked and greyed; with none at all the menu says why. */
/** How many playing styles an instrument has: the files of its family, in its library. */
static int sampledStyles (const Array<SfzSynth::Instrument>& all, const SfzSynth::Instrument& one)
{
    int n = 0;
    for (const auto& i : all) if (i.family == one.family && i.library == one.library) ++n;
    return n;
}

/* Ready sounds' (and My sounds'), starred in Find a sound: a list of their own, each by its file. */
static const char* const readyFavorites = "Ready sounds";
/* Plugins starred in Find a plugin: one list, each by pluginFavoriteKey. */
static const char* const pluginFavorites = "Favorite plugins";

static StringArray favoriteSounds (PropertiesFile&, const String& listName);

/** The sampled instruments, by kind of sound: one entry an instrument,
    which plays its first style (the list is sorted so that comes first).
    Each id is idBase + its index in `all`. */
static PopupMenu sampledInstrumentsMenu (const Array<SfzSynth::Instrument>& all, int idBase)
{
    PopupMenu m;
    for (const auto& category : SfzSynth::categories())
    {
        PopupMenu sub;
        for (int i = 0; i < all.size(); ++i)
        {
            const auto& in = all.getReference (i);
            if (in.category != category) continue;
            if (i > 0 && all.getReference (i - 1).family == in.family && all.getReference (i - 1).library == in.library) continue;
            // Two libraries with a "Grand Piano" each: say whose.
            bool twin = false;
            for (const auto& o : all) twin = twin || (o.family == in.family && o.library != in.library);
            sub.addItem (idBase + i, in.family + (twin ? "  (" + in.library + ")" : String()));
        }
        if (sub.getNumItems() > 0) m.addSubMenu (tr (category), sub);
    }
    return m;
}

static void addPortItems (PopupMenu& m, const Array<MidiDeviceInfo>& ports, int idBase, const String& currentId = {}, const String& currentName = {})
{
    bool currentListed = currentId.isEmpty();
    for (int i = 0; i < ports.size(); ++i)
    {
        m.addItem (idBase + i, ports[i].name, true, ports[i].identifier == currentId);
        currentListed = currentListed || ports[i].identifier == currentId;
    }
    if (! currentListed) m.addItem (idBase - 1, tr ("{currentName}  (not connected)", { { "currentName", currentName } }), false, true);
    if (ports.isEmpty())
    {
        m.addItem (idBase - 2, tr ("No MIDI interface connected"), false);
        m.addItem (idBase - 3, tr ("Plug one in, then Options > Inputs > Rescan MIDI devices"), false);
    }
}

/** A chain of blocks, in order: the insert effects after a slot's sound, a
    program's or an output's chain -- or a slot's MIDI chain, the MIDI
    processors and sends its notes go through before the sound.

    A slot's effects chain carries the slot's "+": it offers what can go
    there, which is an audio effect after the sound or a MIDI block before
    it. The MIDI chain above it then has no button of its own. */
class EffectChainComponent : public Component
{
public:
    static constexpr int rowHeight = 26;

    EffectChainComponent (Engine& e, MainComponent& o, int slotIndex) : engine (e), owner (o), slot (slotIndex)
    {
        address = [this] { return std::make_pair (owner.getSelectedInput(), owner.getEditedProgram()); };
        addChildComponent (addBtn);
        addBtn.setVisible (! isMidi());
        addBtn.onClick = [this] { showAddMenu(); };
        // Keeping and sharing what is here, in plain sight beside Add: shown once there is an effect to keep
        addChildComponent (knobsBtn);
        addChildComponent (keepBtn);
        addChildComponent (shareBtn);
        knobsBtn.setTooltip (slot < 0 ? tr ("Make knobs and switches of your own: each turns settings of these effects, or of the sound's instruments")
                                      : tr ("Make knobs and switches of your own: each turns settings of this instrument or of its effects"));
        knobsBtn.onClick = [this] { const auto a = address(); owner.editPanel (a.first, a.second, slot); };
        keepBtn.setTooltip (tr ("Keep these effects as they are set, with their knobs, under a name: Add effect > Ready effects then puts them anywhere"));
        shareBtn.setTooltip (tr ("Share these effects, as they are set and with their knobs, with other players in the community library"));
        keepBtn.onClick  = [this] { const auto a = address(); owner.keepEffects (a.first, a.second, slot); };
        shareBtn.onClick = [this] { const auto a = address(); owner.showEffectsLibrary (a.first, a.second, slot, true); };
        if (slot >= 0) addBtn.setButtonText (tr ("+ Add..."));
        addBtn.setTooltip (slot < 0 ? tr ("Add an effect on everything in this sound, after the instruments")
                                    : tr ("Add to this instrument: an effect on its sound, or a MIDI effect or a send to a MIDI device for its notes before the sound"));
    }

    /** Whose chain this is: (input, program), or an output's master chain
        through Engine::outputAddress(). The program chains follow the
        selection; the Outputs window sets its own. */
    std::function<std::pair<int, int>()> address;
    /** A card's pedal was learned or forgotten. */
    std::function<void()> onLearned;

    void setSlot (int s) { slot = s; }
    /** The Add menu under something else than this chain's own button: a mixer strip's empty slot. */
    void askToAdd (Component& under, Rectangle<int> onScreen) { menuUnder = &under; menuArea = onScreen; showAddMenu(); menuUnder = nullptr; }

    /** In a window of its own (EffectsWindow): each effect a card to switch,
        open and drag into place, and the knobs across the whole width. */
    void showAsCards()
    {
        cards = true;
        panelHeight = 122;
        addBtn.setButtonText (tr ("+ Add effect..."));
    }
    static constexpr int cardHeight = 60, footHeight = 42, emptyHeight = 150;
    int rowH() const { return cards ? cardHeight : rowHeight; }

    bool isMidi() const  { return ProgramDef::isMidiChain (slot); }

    void rebuild (const std::vector<EffectDef>& effects, int inputIndex, int program)
    {
        rows.clear();
        for (int i = 0; i < (int) effects.size(); ++i)
        {
            auto row = std::make_unique<Row> (*this, i);
            auto shown = effects[(size_t) i];        // on or bypassed as it is now: a scene may have it for itself
            if (inputIndex >= 0) shown.bypassed = engine.effectBypassedNow (inputIndex, program, slot, i);   // a sound's: a part may have it otherwise
            row->update (shown,
                         engine.isPluginAlive (inputIndex, program, slot, i),
                         engine.isPluginLoading (inputIndex, program, slot, i),
                         engine.getPluginLoadError (inputIndex, program, slot, i),
                         i > 0, i + 1 < (int) effects.size());
            addAndMakeVisible (row.get());
            rows.push_back (std::move (row));
        }
        /* The chain's own panel: its knobs and switches, under its effects.
           Made again only when they are not the ones already drawn, so one
           being turned (which tells the listeners, who call this) stays in hand. */
        const auto knobs = isMidi() ? std::vector<PanelKnob>() : engine.getPanel (inputIndex, program, slot);
        bool same = knobs.size() == controls.size();
        for (size_t i = 0; same && i < knobs.size(); ++i)
            same = controls[i]->isSwitch == knobs[i].isSwitch && controls[i]->name == knobs[i].name;
        if (! same)
        {
            controls.clear();
            for (int i = 0; i < (int) knobs.size(); ++i)
            {
                controls.push_back (std::make_unique<PanelControl> (*this, i, knobs[(size_t) i]));
                addAndMakeVisible (controls.back().get());
            }
        }
        for (size_t i = 0; i < knobs.size(); ++i) controls[i]->show (knobs[i], effects);
        bool anyPlugin = false;
        for (const auto& e : effects) anyPlugin = anyPlugin || e.kind == EffectDef::Kind::plugin;
        // The sound's own row has it for its instruments too, effects or none
        bool anyInstrument = false;
        if (slot < 0 && ! isMidi())
            if (const auto* def = engine.programAt (inputIndex, program))
                for (const auto& sd : def->slots) anyInstrument = anyInstrument || sd.isPlugin();
        knobsBtn.setVisible (! isMidi() && (anyPlugin || anyInstrument));
        keepBtn.setVisible (anyPlugin && ! isMidi());
        shareBtn.setVisible (anyPlugin && ! isMidi());
        lit.clear();
        resized();
    }

    int panelHeight = 108;
    /** A sound with all its drawbars has more than fit side by side: two lines of them then. */
    int panelLines() const { return controls.empty() ? 0 : controls.size() > 10 ? 2 : 1; }
    int preferredHeight() const
    {
        if (cards) return rows.empty() ? emptyHeight : (int) rows.size() * cardHeight + panelLines() * panelHeight + footHeight;
        return (int) rows.size() * rowHeight + panelLines() * panelHeight + (addBtn.isVisible() ? rowHeight : 0);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (cards && rows.empty())
        {
            addBtn.setBounds (r.withHeight (emptyHeight).withTrimmedTop (84).withSizeKeepingCentre (180, 34));
            if (knobsBtn.isVisible()) knobsBtn.setVisible (false);
            return;
        }
        for (auto& row : rows)
            row->setBounds (r.removeFromTop (rowH()));
        if (! controls.empty())
        {
            const int lines = panelLines(), perLine = ((int) controls.size() + lines - 1) / lines;
            auto strip = r.removeFromTop (lines * panelHeight).reduced (0, 3);
            if (! cards) strip.removeFromLeft (18);
            const int each = jlimit (60, 150, (strip.getWidth() - 8) / jmax (1, perLine));
            panelBox = cards ? strip : strip.withWidth (jmin (strip.getWidth(), each * perLine + 8));
            strip = panelBox.reduced (4, 2);
            const int high = strip.getHeight() / lines;
            for (int i = 0; i < (int) controls.size(); ++i)
                controls[(size_t) i]->setBounds (strip.getX() + (i % perLine) * each, strip.getY() + (i / perLine) * high, each, high);
        }
        if (cards)
        {
            auto foot = r.removeFromTop (footHeight).withTrimmedTop (8).withHeight (30);
            addBtn.setBounds (foot.removeFromLeft (roomFor (addBtn, 130, 30)));
            for (auto* b : { &shareBtn, &keepBtn, &knobsBtn })
                if (b->isVisible()) { b->setBounds (foot.removeFromRight (roomFor (*b, 74, 30))); foot.removeFromRight (6); }
            return;
        }
        auto last = r.removeFromTop (rowHeight).reduced (0, 2);
        addBtn.setBounds (last.removeFromRight (110));
        last.removeFromRight (6);
        if (shareBtn.isVisible()) { shareBtn.setBounds (last.removeFromRight (70)); last.removeFromRight (6); }
        if (keepBtn.isVisible())  { keepBtn.setBounds (last.removeFromRight (70)); last.removeFromRight (6); }
        if (knobsBtn.isVisible()) knobsBtn.setBounds (last.removeFromRight (126));
    }

    void paint (Graphics& g) override
    {
        if (cards)
        {
            if (rows.empty())
            {
                auto r = getLocalBounds().withHeight (emptyHeight);
                g.setColour (perf::theme::text);
                g.setFont (FontOptions (16.0f, Font::bold));
                g.drawText (tr ("No effects yet"), r.withTrimmedTop (22).withHeight (22), Justification::centred, true);
                g.setColour (textDim);
                g.setFont (FontOptions (13.0f));
                g.drawText (tr ("An EQ, a compressor, a reverb... or a ready set of them"), r.withTrimmedTop (48).withHeight (20), Justification::centred, true);
            }
            if (controls.empty()) return;
            g.setColour (perf::theme::bgRow);
            g.fillRoundedRectangle (panelBox.toFloat(), 8.0f);
            g.setColour (perf::theme::border);
            g.drawRoundedRectangle (panelBox.toFloat().reduced (0.5f), 8.0f, 1.0f);
            return;
        }
        if (rows.empty()) return;
        g.setColour (isMidi() ? accent.withAlpha (0.55f) : textDim.withAlpha (0.35f));
        g.drawVerticalLine (10, 0.0f, (float) rows.size() * rowHeight);
        if (controls.empty()) return;
        /* The panel hangs off the same line as the effects it turns, in a box of its own. */
        const float mid = (float) panelBox.getCentreY();
        g.drawVerticalLine (10, (float) rows.size() * rowHeight, mid);
        g.drawHorizontalLine ((int) mid, 10.0f, (float) panelBox.getX());
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (panelBox.toFloat(), 6.0f);
        g.setColour (textDim.withAlpha (0.35f));
        g.drawRoundedRectangle (panelBox.toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    /** The effects a panel knob under the mouse turns: their rows light up. */
    void light (std::vector<int> effects)
    {
        if (effects == lit) return;
        lit = std::move (effects);
        for (auto& row : rows) row->repaint();
    }
    bool isLit (int effect) const { return std::find (lit.begin(), lit.end(), effect) != lit.end(); }

private:
    /** One knob or switch of the chain's panel (PanelKnob). */
    struct PanelControl : public Component
    {
        PanelControl (EffectChainComponent& c, int idx, const PanelKnob& k) : chain (c), index (idx), isSwitch (k.isSwitch), name (k.name)
        {
            label.setText (k.name, dontSendNotification);
            label.setJustificationType (Justification::centred);
            label.setFont (FontOptions (12.0f));
            label.setMinimumHorizontalScale (0.7f);
            label.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (label);
            caption.setJustificationType (Justification::centredTop);
            caption.setFont (FontOptions (10.5f));
            caption.setColour (Label::textColourId, textDim);
            caption.setMinimumHorizontalScale (0.6f);
            caption.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (caption);
            addMouseListener (this, true);
            ccTag.setJustificationType (Justification::topRight);
            ccTag.setFont (FontOptions (10.0f));
            ccTag.setColour (Label::textColourId, accent);
            ccTag.setInterceptsMouseClicks (false, false);
            ccTag.setBorderSize ({});
            addAndMakeVisible (ccTag);
            if (isSwitch)
            {
                addAndMakeVisible (toggle);
                toggle.onClick = [this] { turn (toggle.getToggleState() ? 1.0f : 0.0f); };
            }
            else
            {
                slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
                slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
                slider.setRange (0.0, 1.0);
                addAndMakeVisible (slider);
                slider.onValueChange = [this] { turn ((float) slider.getValue()); };
            }
        }

        void show (const PanelKnob& k, const std::vector<EffectDef>& effects)
        {
            if (! isSwitch) showPlace (k);
            /* What it turns, said under it: the effect by name and the setting, one a line. */
            StringArray what;
            turns.clear();
            for (const auto& t : k.targets)
            {
                const auto a = chain.address();
                const auto* def = t.instrument() >= 0 ? chain.engine.programAt (a.first, a.second) : nullptr;
                const auto effect = def != nullptr && t.instrument() < (int) def->slots.size() ? def->slots[(size_t) t.instrument()].displayName()
                                  : isPositiveAndBelow (t.effect, (int) effects.size()) ? effects[(size_t) t.effect].displayName() : String ("?");
                what.add (effect + ": " + (t.isOnOff() ? String (tr ("on / off")) : t.paramName));
                if (std::find (turns.begin(), turns.end(), t.effect) == turns.end()) turns.push_back (t.effect);
            }
            caption.setText (what.isEmpty() ? String (tr ("turns nothing yet"))
                             : what.size() <= 2 ? what.joinIntoString ("\n")
                             : what[0] + "\n" + tr ("and {n} more", { { "n", String (what.size() - 1) } }), dontSendNotification);
            const auto tip = (what.isEmpty() ? tr ("{name}: turns nothing yet (On-screen knobs... gives it something)", { { "name", k.name } })
                                              : tr ("{name} turns  {what}", { { "name", k.name }, { "what", what.joinIntoString (",  ") } }))
                             + (k.cc > 0 ? tr ("   [CC {cc}]", { { "cc", String (k.cc) } }) : String()) + "   " + tr ("Right-click: learn a physical knob or pedal for it");
            ccTag.setText (k.cc > 0 ? tr ("CC {cc}", { { "cc", String (k.cc) } }) : String(), dontSendNotification);
            if (isSwitch) label.setText (name, dontSendNotification);
            if (isSwitch) { toggle.setToggleState (k.value >= 0.5f, dontSendNotification); toggle.setTooltip (tip); }
            else          { if (! slider.isMouseButtonDown()) slider.setValue (k.value, dontSendNotification); slider.setTooltip (tip); }
        }

        /** A knob with a few places says which it is at, as the plugin names them: "Vibrato: C3". */
        void showPlace (const PanelKnob& k)
        {
            const auto a = chain.address();
            const auto place = chain.engine.panelTextNow (a.first, a.second, k);
            label.setText (place.isEmpty() ? name : name + ": " + place, dontSendNotification);
        }

        void turn (float v)
        {
            const auto a = chain.address();
            chain.engine.setPanelKnob (a.first, a.second, chain.slot, index, v);
            if (! isSwitch)
                if (const auto knobs = chain.engine.getPanel (a.first, a.second, chain.slot); index < (int) knobs.size()) showPlace (knobs[(size_t) index]);
            chain.owner.markDirty();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            ccTag.setBounds (r.withHeight (12).withTrimmedRight (3));
            caption.setBounds (r.removeFromBottom (26));
            label.setBounds (r.removeFromBottom (15));
            if (isSwitch) toggle.setBounds (r.withSizeKeepingCentre (24, 24));
            else          slider.setBounds (r);
        }

        /** Learn, and what goes with it, on a right click. */
        void mouseDown (const MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu() || e.eventTime == menuAt) return;      // its own listener as well: heard twice
            menuAt = e.eventTime;
            const auto a = chain.address();
            const auto knobs = chain.engine.getPanel (a.first, a.second, chain.slot);
            if (index >= (int) knobs.size()) return;
            const int cc = knobs[(size_t) index].cc;
            PopupMenu m;
            m.addSectionHeader (cc > 0 ? tr ("{name}: controlled by {control}", { { "name", name }, { "control", controlText (chain.engine, Engine::isInputRackAddress (a.first) ? Engine::inputFromRackAddress (a.first) : a.first, Engine::ControlJob::By::controller, cc) } }) : name);
            m.addItem (1, tr ("Learn..."));
            if (cc > 0) m.addItem (2, tr ("Forget CC {cc}", { { "cc", String (cc) } }));
            m.addSeparator();
            m.addItem (3, tr ("On-screen knobs..."));
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [self = SafePointer<PanelControl> (this), a] (int r)
            {
                if (self == nullptr || r <= 0) return;
                auto& ch = self->chain;
                if (r == 1) ch.owner.learnPanelKnob (a.first, a.second, ch.slot, self->index);
                else if (r == 2) { ch.owner.markDirty(); ch.engine.givePanelController (a.first, a.second, ch.slot, self->index, 0); }     // last: it may draw the panel anew
                else ch.owner.editPanel (a.first, a.second, ch.slot, self->index);
            });
        }

        void mouseEnter (const MouseEvent&) override { chain.light (turns); }
        void mouseExit (const MouseEvent& e) override { if (! getScreenBounds().contains (e.getScreenPosition())) chain.light ({}); }

        std::vector<int> turns;
        Label caption;

        EffectChainComponent& chain;
        int index;
        bool isSwitch;
        String name;
        Label label, ccTag;
        Time menuAt;
        /** A right click is for the menu: it neither turns the knob nor flips the switch. */
        template <typename Base> struct LeftOnly : public Base
        {
            void mouseDown (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) Base::mouseDown (e); }
            void mouseDrag (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) Base::mouseDrag (e); }
            void mouseUp   (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) Base::mouseUp (e); }
        };
        LeftOnly<Slider> slider;
        LeftOnly<ToggleButton> toggle;
    };

    struct Row : public Component,
                 public SettableTooltipClient
    {
        Row (EffectChainComponent& c, int idx) : chain (c), index (idx)
        {
            addAndMakeVisible (on);
            addAndMakeVisible (icon);
            addAndMakeVisible (name);
            addAndMakeVisible (guiBtn);
            if (chain.cards)
            {
                // The card is what is dragged: its words and picture let the mouse through to it
                name.setInterceptsMouseClicks (false, false);
                icon.setInterceptsMouseClicks (false, false);
                about.setInterceptsMouseClicks (false, false);
                about.setFont (FontOptions (12.0f));
                about.setColour (Label::textColourId, textDim);
                about.setMinimumHorizontalScale (0.8f);
                addAndMakeVisible (about);
                addAndMakeVisible (moreBtn);
                moreBtn.setTooltip (tr ("Move it, remove it, or switch it with a pedal"));
                moreBtn.onClick = [this] { showMore(); };
                on.addMouseListener (this, false);
            }
            addChildComponent (sideBtn);
            addAndMakeVisible (upBtn);
            addAndMakeVisible (downBtn);
            addAndMakeVisible (removeBtn);
            name.setFont (chain.cards ? FontOptions (15.0f, Font::bold) : FontOptions (13.0f));
            on.setTooltip (chain.isMidi() ? tr ("Active (off = bypassed: the notes go past it)") : tr ("Effect active (off = bypassed)"));
            upBtn.setTooltip (tr ("Move up: the signal reaches it sooner"));
            downBtn.setTooltip (tr ("Move down: the signal reaches it later"));
            removeBtn.setTooltip (tr ("Remove this effect"));

            auto& e = chain.engine;
            auto& o = chain.owner;
            on.onClick        = [this, &e, &o] { const auto a = chain.address(); e.setEffectBypassed (a.first, a.second, chain.slot, index, ! on.getToggleState()); o.markSlotEdited (a.first, a.second); };
            guiBtn.onClick    = [this, &e, &o] { const auto a = chain.address();
                                                 if (def.isSend()) chain.showSendMenu (index, def, guiBtn);
                                                 else if (def.isBuiltIn()) chain.showBuiltInMenu (index, def, guiBtn);
                                                 else if (alive)   o.openPluginEditor (a.first, a.second, chain.slot, index);
                                                 else              e.reloadPlugin (a.first, a.second, chain.slot, index); };
            upBtn.onClick     = [this, &e, &o] { const auto a = chain.address(); e.moveEffect (a.first, a.second, chain.slot, index, index - 1); o.markDirty(); };
            downBtn.onClick   = [this, &e, &o] { const auto a = chain.address(); e.moveEffect (a.first, a.second, chain.slot, index, index + 1); o.markDirty(); };
            removeBtn.onClick = [this, &e, &o] { const auto a = chain.address(); e.removeEffect (a.first, a.second, chain.slot, index); o.markDirty(); };
            sideBtn.setTooltip (tr ("Sidechain: what this plugin listens to besides the sound going through it -- "
                                "the backing track, or another input (a compressor ducking the pads under the kick, a gate opened by the drums)"));
            sideBtn.onClick   = [this] { showSidechainMenu(); };
        }

        /** The plugin's sidechain input: nothing, the backing track's audio, or another input's sound. */
        bool hasSidechain() const
        {
            const auto a = chain.address();
            return ! def.isSend() && ! def.isBuiltIn()
                   && (def.sidechain != EffectDef::sidechainNone || chain.engine.effectHasSidechain (a.first, a.second, chain.slot, index));
        }

        //---------------------------------------------------------------- as a card
        /** The pedal or button that switches it, as a place in its chain's mappings; -1: none. */
        int switchedBy() const
        {
            const auto a = chain.address();
            if (const auto* d = chain.engine.programAt (a.first, a.second))
                for (int i = 0; i < (int) d->mappings.size(); ++i)
                    if (const auto& m = d->mappings[(size_t) i]; m.slot == chain.slot && m.effect == index && (m.paramId == "#toggle" || m.paramId == "#on") && m.source == MappingDef::Source::CC) return i;
            return -1;
        }
        /** An output's and a send's effects have no mappings: only an input's hear its pedals. */
        bool canLearn() const { return Engine::isInputRackAddress (chain.address().first); }

        void learnSwitch()
        {
            const auto a = chain.address();
            MappingDef fresh;
            fresh.slot = chain.slot; fresh.effect = index;
            fresh.paramId = "#toggle";
            fresh.paramName = tr ("On / off, toggled by each press");
            Engine::ControlJob job;
            job.kind = Engine::ControlJob::Kind::mapping;
            job.a = a.first; job.b = a.second; job.c = switchedBy();
            job.what = tr ("{name}: on / off", { { "name", def.displayName() } });
            chain.owner.learn (std::move (job), [c = SafePointer<EffectChainComponent> (&chain)] { if (c != nullptr && c->onLearned) c->onLearned(); }, std::move (fresh));
        }

        void showMore()
        {
            PopupMenu m;
            m.addSectionHeader (def.displayName());
            if (canLearn()) m.addItem (1, tr ("Switch it with a pedal or button: Learn..."));
            if (hasSidechain()) m.addItem (2, tr ("Sidechain: what it listens to..."));
            if (canLearn() || hasSidechain()) m.addSeparator();
            m.addItem (3, tr ("Move up"), index > 0);
            m.addItem (4, tr ("Move down"), index + 1 < (int) chain.rows.size());
            m.addSeparator();
            m.addItem (5, tr ("Remove"));
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&moreBtn), [self = SafePointer<Row> (this)] (int r)
            {
                if (self == nullptr) return;
                if (r == 1) self->learnSwitch();
                else if (r == 2) self->showSidechainMenu();
                else if (r == 3) self->upBtn.onClick();
                else if (r == 4) self->downBtn.onClick();
                else if (r == 5) self->removeBtn.onClick();
            });
        }

        void mouseDown (const MouseEvent& e) override
        {
            if (! chain.cards) return;
            if (e.mods.isPopupMenu()) showMore();
        }
        void mouseDoubleClick (const MouseEvent& e) override
        {
            if (chain.cards && e.eventComponent == this && guiBtn.isEnabled()) guiBtn.onClick();
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (! chain.cards || e.eventComponent != this || e.mods.isPopupMenu() || (int) chain.rows.size() < 2) return;
            if (! dragged && std::abs (e.getDistanceFromDragStartY()) < 6) return;
            if (! dragged) { dragged = true; toFront (false); }
            const int last = ((int) chain.rows.size() - 1) * cardHeight;
            setTopLeftPosition (getX(), jlimit (0, last, index * cardHeight + e.getDistanceFromDragStartY()));
            // The others make room where it would land
            const int to = landing();
            for (auto& other : chain.rows)
                if (other.get() != this)
                {
                    int place = other->index;
                    if (index < to && place > index && place <= to) --place;
                    else if (to < index && place >= to && place < index) ++place;
                    other->setTopLeftPosition (other->getX(), place * cardHeight);
                }
            repaint();
        }
        void mouseUp (const MouseEvent&) override
        {
            if (! dragged) return;
            dragged = false;
            const int to = landing();
            if (to == index) { chain.resized(); repaint(); return; }
            const auto a = chain.address();
            auto& o = chain.owner;
            chain.engine.moveEffect (a.first, a.second, chain.slot, index, to);     // last: it may make the cards anew
            o.markDirty();
        }
        int landing() const { return jlimit (0, (int) chain.rows.size() - 1, (getY() + cardHeight / 2) / cardHeight); }

        void showAsCard (bool loading, const String& error)
        {
            name.setText (def.displayName(), dontSendNotification);
            name.setTooltip ({});
            name.setColour (Label::textColourId, def.bypassed || loading ? textDim : perf::theme::text);
            setTooltip (error);
            if (! loading && alive) guiBtn.setButtonText (tr ("Open"));
            String line;
            if (loading) line = tr ("loading...");
            else if (error.isNotEmpty()) line = error;
            else
            {
                line = def.plugin.manufacturerName.isNotEmpty() ? def.plugin.manufacturerName : def.plugin.pluginFormatName;
                if (def.bypassed) line = tr ("Off") + "  -  " + line;
                const auto a = chain.address();
                if (const int k = switchedBy(); k >= 0)
                    line << "  -  " << tr ("{control} switches it", { { "control", controlText (chain.engine, canLearn() ? Engine::inputFromRackAddress (a.first) : a.first,
                                                                          Engine::ControlJob::By::controller, chain.engine.programAt (a.first, a.second)->mappings[(size_t) k].number) } });
            }
            about.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : textDim);
            about.setText (line, dontSendNotification);
        }

        void showSidechainMenu()
        {
            auto& e = chain.engine;
            const auto a = chain.address();
            const auto& inputs = e.getSetup().inputs;
            PopupMenu m;
            m.addSectionHeader (tr ("Its sidechain hears"));
            m.addItem (1, tr ("Nothing"), true, def.sidechain == EffectDef::sidechainNone);
            m.addItem (2, tr ("The backing track's audio files"), true, def.sidechain == EffectDef::sidechainTrack);
            for (int i = 0; i < (int) inputs.size(); ++i)
                if (i != a.first)          // its own input is already what goes through it
                    m.addItem (10 + i, inputs[(size_t) i].name, true, def.sidechain == i);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (chain.cards ? &moreBtn : &sideBtn), [this, safe = SafePointer<Row> (this), a] (int r)
            {
                if (r <= 0 || safe == nullptr) return;
                const int source = r == 1 ? (int) EffectDef::sidechainNone : r == 2 ? (int) EffectDef::sidechainTrack : r - 10;
                chain.engine.setEffectSidechain (a.first, a.second, chain.slot, index, source);
                chain.owner.markDirty();
                def.sidechain = source;
                showSidechain();
                const auto& ins = chain.engine.getSetup().inputs;
                chain.owner.showStatus (source == EffectDef::sidechainNone ? tr ("{name}'s sidechain hears nothing now.", { { "name", def.plugin.name } })
                                       : tr ("{name}'s sidechain hears {name2}. Some plugins also need their own Sidechain switch turned on, in their window.", { { "name", def.plugin.name }, { "name2", (source == EffectDef::sidechainTrack ? String (tr ("the backing track"))
                                                                                     : source < (int) ins.size() ? ins[(size_t) source].name : String (tr ("that input"))) } }));
            });
        }

        void showSidechain()
        {
            const auto a = chain.address();
            const bool has = ! chain.cards && ! def.isSend() && ! def.isBuiltIn()
                             && (def.sidechain != EffectDef::sidechainNone || chain.engine.effectHasSidechain (a.first, a.second, chain.slot, index));
            sideBtn.setVisible (has);
            const auto& ins = chain.engine.getSetup().inputs;
            sideBtn.setButtonText (def.sidechain == EffectDef::sidechainNone ? String (tr ("Side"))
                                   : def.sidechain == EffectDef::sidechainTrack ? String (tr ("< Track"))
                                   : def.sidechain < (int) ins.size() ? "< " + ins[(size_t) def.sidechain].name : String ("< ?"));
            sideBtn.setColour (TextButton::buttonColourId, def.sidechain != EffectDef::sidechainNone ? accentDim : getLookAndFeel().findColour (TextButton::buttonColourId));
            resized();
        }

        void update (const EffectDef& d, bool loaded, bool loading, const String& error, bool canUp, bool canDown)
        {
            def = d;
            alive = loaded;
            if (const auto a = chain.address(); chain.engine.editIsForThePart (a.first, a.second))
                def.bypassed = chain.engine.effectBypassedNow (a.first, a.second, chain.slot, index);   // what the part has it on
            on.setToggleState (! def.bypassed, dontSendNotification);
            PluginDescription forIcon = def.plugin;
            if (def.isSend()) { forIcon = {}; forIcon.name = def.portName; forIcon.pluginFormatName = "MIDI"; }   // the port's initials
            if (def.isBuiltIn()) { forIcon = {}; forIcon.name = def.displayName(); forIcon.pluginFormatName = "MIDI"; }
            icon.setImage (chain.engine.getPluginHost().getIcons().get (forIcon, 40), RectanglePlacement::centred);
            icon.setAlpha (def.bypassed ? 0.45f : 1.0f);
            if (def.isBuiltIn())
            {
                int kr, km;
                const bool inSongKey = def.followSongKey && (def.kind == EffectDef::Kind::scale || def.kind == EffectDef::Kind::run || def.kind == EffectDef::Kind::bigBand) && chain.engine.keyInPlay (kr, km);
                name.setText (def.displayName() + "  [" + MidiFx::describe (chain.engine.effectiveEffectDef (def)) + (inSongKey ? tr (", the song's key") : "") + "]", dontSendNotification);
                name.setTooltip (def.kind == EffectDef::Kind::arpeggio ? tr ("Plays the notes you hold one at a time, in time with the rig's tempo")
                               : def.kind == EffectDef::Kind::chord    ? tr ("Every note you play becomes this chord")
                               : def.kind == EffectDef::Kind::run      ? tr ("Each key you press starts a run up (or down) the scale from it, in time; the last note holds while the key does. A chord is a run in each voice.")
                               : def.kind == EffectDef::Kind::bigBand  ? tr ("Each key plays the chord on that step of the key, as a big band section voices it: C6 on the tonic, Dm7 on the 2nd, G7 on the 5th. Chords... sets the notes of each.")
                               : def.kind == EffectDef::Kind::humanize ? tr ("Each note lands a little late and a little louder or softer, by a different amount every time: a player's unevenness on keyed or quantised notes")
                               : def.kind == EffectDef::Kind::controller ? tr ("One controller plays another: the mod wheel becomes the instrument's vibrato control, a pedal its filter. The one it listens for no longer arrives as itself.")
                               : def.kind == EffectDef::Kind::falls    ? tr ("A horn player's falls and shakes: pull the pitch wheel down and the note falls away, push it up and it shakes until you let the wheel back. Put it after Voice, on each horn.")
                               : def.kind == EffectDef::Kind::voice    ? tr ("This instrument plays one note of what you hold. Give each horn its own -- the top, the 2nd, the 3rd, the 4th -- and a chord is shared out, a note apiece.")
                               : def.kind == EffectDef::Kind::phrase   ? tr ("Each key plays a short MIDI file -- a lick, a fill, a riff -- moved to begin on the key pressed, at the rig's tempo and the key's velocity")
                                                                        : tr ("Notes off the scale are moved down to the nearest note on it"));
                guiBtn.setButtonText (tr ("Settings..."));
                guiBtn.setTooltip (tr ("Its settings"));
                guiBtn.setEnabled (true);
                guiBtn.setColour (TextButton::buttonColourId, getLookAndFeel().findColour (TextButton::buttonColourId));
            }
            else if (def.isSend())
            {
                String what = def.channel > 0 ? tr ("channel {channel}", { { "channel", String (def.channel) } }) : tr ("same channel");
                if (def.patch >= 0) what << ", " << tr ("patch {patch}", { { "patch", String (def.patch + 1) } });
                name.setText (tr ("Also plays {name}", { { "name", def.portName } }) + "  [" + what + "]", dontSendNotification);
                name.setTooltip (loaded ? tr ("A copy of the notes at this point also goes to this MIDI device; the notes carry on to what follows, unchanged")
                                        : error);
                guiBtn.setButtonText (tr ("Device..."));
                guiBtn.setTooltip (tr ("MIDI port, channel and patch recall"));
                guiBtn.setEnabled (true);
                guiBtn.setColour (TextButton::buttonColourId, getLookAndFeel().findColour (TextButton::buttonColourId));
            }
            else
            {
                name.setText (def.plugin.name + "  [" + def.plugin.pluginFormatName + (chain.isMidi() ? tr (", MIDI") : "") + "]"
                                + (loading ? "   " + tr ("loading...") : String()), dontSendNotification);
                name.setTooltip (error.isNotEmpty() ? error : tr ("File: {fileOrIdentifier}", { { "fileOrIdentifier", def.plugin.fileOrIdentifier } }));
                guiBtn.setButtonText (loading ? tr ("Loading") : loaded ? tr ("Window") : tr ("Reload"));
                guiBtn.setTooltip (loaded ? tr ("Open the plugin's own window") : tr ("The plugin stopped: load it again"));
                guiBtn.setEnabled (! loading);
                guiBtn.setColour (TextButton::buttonColourId, loaded || loading ? getLookAndFeel().findColour (TextButton::buttonColourId) : Colours::darkred);
            }
            name.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : (def.bypassed || loading ? textDim : Colours::white));
            upBtn.setEnabled (canUp);
            downBtn.setEnabled (canDown);
            showSidechain();
            if (chain.cards) showAsCard (loading, error);
        }

        void paint (Graphics& g) override
        {
            if (chain.cards)
            {
                const auto card = getLocalBounds().toFloat().withTrimmedBottom (6.0f).reduced (0.5f);
                g.setColour (dragged ? perf::theme::bgRaised : perf::theme::bgRow);
                g.fillRoundedRectangle (card, 8.0f);
                g.setColour (dragged || chain.isLit (index) ? accent : perf::theme::border);
                g.drawRoundedRectangle (card, 8.0f, 1.0f);
                if (chain.rows.size() > 1)      // what it is dragged by
                {
                    g.setColour (textDim.withAlpha (0.6f));
                    for (int x = 0; x < 2; ++x) for (int y = 0; y < 3; ++y)
                        g.fillEllipse (9.0f + 5.0f * (float) x, card.getCentreY() - 7.0f + 6.0f * (float) y, 2.5f, 2.5f);
                }
                return;
            }
            if (! chain.isLit (index)) return;
            auto r = getLocalBounds().toFloat().reduced (14.0f, 1.0f);
            g.setColour (accent.withAlpha (0.22f)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (accent.withAlpha (0.8f));  g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        }

        void resized() override
        {
            if (chain.cards)
            {
                auto r = getLocalBounds().withTrimmedBottom (6);
                r.removeFromLeft (26);
                on.setBounds (r.removeFromLeft (28).withSizeKeepingCentre (26, 26));
                r.removeFromLeft (6);
                icon.setBounds (r.removeFromLeft (34).withSizeKeepingCentre (34, 34));
                r.removeFromLeft (8); r.removeFromRight (10);
                moreBtn.setBounds (r.removeFromRight (36).withSizeKeepingCentre (36, 28)); r.removeFromRight (6);
                guiBtn.setBounds (r.removeFromRight (roomFor (guiBtn, 76, 28)).withSizeKeepingCentre (roomFor (guiBtn, 76, 28), 28)); r.removeFromRight (8);
                for (auto* b : { &upBtn, &downBtn, &removeBtn }) b->setVisible (false);
                r = r.withSizeKeepingCentre (r.getWidth(), 40);
                name.setBounds (r.removeFromTop (22));
                about.setBounds (r);
                return;
            }
            auto r = getLocalBounds().reduced (0, 2);
            r.removeFromLeft (18);   // indent under the chain line
            on.setBounds (r.removeFromLeft (24));
            icon.setBounds (r.removeFromLeft (18).reduced (0, 1)); r.removeFromLeft (6);
            removeBtn.setBounds (r.removeFromRight (28)); r.removeFromRight (4);
            downBtn.setBounds (r.removeFromRight (26));
            upBtn.setBounds (r.removeFromRight (26));     r.removeFromRight (4);
            guiBtn.setBounds (r.removeFromRight (i18n::current() == "en" ? 64 : jmin (92, roomFor (guiBtn, 64, r.getHeight())))); r.removeFromRight (4);
            if (sideBtn.isVisible()) { sideBtn.setBounds (r.removeFromRight (jmin (90, jmax (50, r.getWidth() / 3)))); r.removeFromRight (4); }
            name.setBounds (r);
        }

        EffectChainComponent& chain;
        int index;
        bool alive = false;
        EffectDef def;
        ToggleButton on;
        ImageComponent icon;
        Label name, about;
        bool dragged = false;
        TextButton moreBtn { "..." };
        TextButton guiBtn { tr ("Window") }, upBtn { String (CharPointer_UTF8 ("\xe2\x96\xb2")) }, downBtn { String (CharPointer_UTF8 ("\xe2\x96\xbc")) }, removeBtn { "X" }, sideBtn { tr ("Side") };
    };

    /** A send's port, channel and patch recall. */
    void showSendMenu (int index, const EffectDef& def, Component& target)
    {
        const auto ports = midiOutputPorts();
        PopupMenu portMenu;
        addPortItems (portMenu, ports, 100, def.portIdentifier, def.portName);
        PopupMenu chMenu;
        chMenu.addItem (300, tr ("Same channel as it arrives"), true, def.channel == 0);
        for (int c = 1; c <= 16; ++c) chMenu.addItem (300 + c, tr ("Channel {c}", { { "c", String (c) } }), true, def.channel == c);

        PopupMenu m;
        m.addSubMenu (tr ("MIDI port"), portMenu);
        m.addSubMenu (tr ("On channel"), chMenu);
        m.addItem (200, tr ("Patch recall..."));
        const auto a = address();
        const int s = ProgramDef::slotOfChain (slot);
        /* Engine and owner outlive this row; the row itself may not outlive the menu or the
           dialog (a refresh rebuilds the rows), so nothing here reaches it through `this`. */
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [&engine = engine, &owner = owner, a, s, index, ports, def] (int r)
        {
            if (r >= 100 && r < 100 + ports.size()) engine.setMidiSendPort (a.first, a.second, s, index, ports[r - 100]);
            else if (r >= 300 && r <= 316)        engine.setMidiSendChannel (a.first, a.second, s, index, r - 300);
            else if (r == 200)
            {
                showPatchRecallDialog (def.portName, def.bankMsb, def.bankLsb, def.patch, [&engine, &owner, a, s, index] (int msb, int lsb, int patch)
                {
                    engine.setMidiSendPatch (a.first, a.second, s, index, msb, lsb, patch);
                    owner.markDirty();
                });
                return;
            }
            else return;
            owner.markDirty();
        });
    }

    void showBuiltInMenu (int index, const EffectDef& def, Component& target)
    {
        /* Each setting a submenu with the choice ticked: few enough to read
           at a glance, and nothing to type. */
        PopupMenu m;
        const auto a = address();
        const int s = ProgramDef::slotOfChain (slot);
        if (def.kind == EffectDef::Kind::arpeggio)
        {
            PopupMenu rate, mode, oct, gate;
            for (int i = 0; i < MidiFx::numArpRates(); ++i) rate.addItem (100 + i, tr (MidiFx::arpRates[i]), true, def.arpRate == i);
            for (int i = 0; i < MidiFx::numArpModes(); ++i) mode.addItem (200 + i, tr (MidiFx::arpModes[i]), true, def.arpMode == i);
            for (int i = 1; i <= 4; ++i) oct.addItem (300 + i, trn (i, "{n} octave", "{n} octaves"), true, def.arpOctaves == i);
            for (int g : { 25, 50, 80, 100 }) gate.addItem (400 + g, String (g) + "%" + (g == 100 ? tr ("  (legato)") : g == 25 ? tr ("  (staccato)") : ""), true, def.arpGate == g);
            m.addSubMenu (tr ("Rate"), rate);
            m.addSubMenu (tr ("Pattern"), mode);
            m.addSubMenu (tr ("Octaves"), oct);
            m.addSubMenu (tr ("Note length"), gate);
            m.addItem (500, tr ("Latch  (keeps going after you let go)"), true, def.arpLatch);
        }
        else if (def.kind == EffectDef::Kind::chord)
        {
            for (int i = 0; i < MidiFx::numChordTypes(); ++i) m.addItem (600 + i, tr (MidiFx::chordTypes[i]), true, def.chordType == i);
        }
        else if (def.kind == EffectDef::Kind::humanize)
        {
            PopupMenu timing, vel;
            const int times[] = { 0, 5, 12, 25, 50 };
            const String timeNames[] = { tr ("On time"), tr ("Tight  (up to 5 ms late)"), tr ("Relaxed  (up to 12 ms)"), tr ("Lazy  (up to 25 ms)"), tr ("Sloppy  (up to 50 ms)") };
            for (int i = 0; i < 5; ++i) timing.addItem (1600 + times[i], timeNames[i], true, def.humanTimingMs == times[i]);
            const int vels[] = { 0, 5, 10, 20, 40 };
            for (int i = 0; i < 5; ++i) vel.addItem (1700 + vels[i], vels[i] == 0 ? String (tr ("As played")) : String (CharPointer_UTF8 ("\xc2\xb1")) + String (vels[i]), true, def.humanVelocity == vels[i]);
            m.addSubMenu (tr ("Timing"), timing);
            m.addSubMenu (tr ("Velocity"), vel);
        }
        else if (def.kind == EffectDef::Kind::controller)
        {
            /* The ones with names first, then every number */
            auto ccMenu = [] (int base, int now)
            {
                PopupMenu menu, all;
                for (int cc : { 1, 2, 4, 7, 11, 64, 70, 71, 74 }) menu.addItem (base + cc, MidiFx::controllerName (cc), true, now == cc);
                for (int from = 0; from < 120; from += 20)
                {
                    PopupMenu part;
                    for (int cc = jmax (1, from); cc < from + 20; ++cc) part.addItem (base + cc, tr ("CC {cc}", { { "cc", String (cc) } }), true, now == cc);
                    all.addSubMenu (tr ("{low} to {high}", { { "low", String (jmax (1, from)) }, { "high", String (from + 19) } }), part, true, nullptr, now >= from && now < from + 20);
                }
                menu.addSeparator();
                menu.addSubMenu (tr ("By number"), all);
                return menu;
            };
            auto valueMenu = [] (int base, int now)
            {
                PopupMenu menu;
                for (int v : { 0, 1, 16, 32, 48, 64, 80, 96, 112, 127 })
                    menu.addItem (base + v, v == 0 ? String (tr ("0  (off)")) : v == 1 ? String (tr ("1  (the least there is)")) : v == 127 ? String (tr ("127  (all of it)")) : String (v), true, now == v);
                return menu;
            };
            m.addSubMenu (tr ("Listens for"), ccMenu (4000, def.ctrlFrom));
            m.addSubMenu (tr ("The instrument gets"), ccMenu (4200, def.ctrlTo));
            m.addSubMenu (tr ("At rest it sends"), valueMenu (4400, def.ctrlLow));
            m.addSubMenu (tr ("All the way up it sends"), valueMenu (4600, def.ctrlHigh));
        }
        else if (def.kind == EffectDef::Kind::falls)
        {
            PopupMenu fall, shake, range;
            const std::pair<int, String> falls[] = { { 5, tr ("Short  (5 semitones)") }, { 8, tr ("Medium  (8 semitones)") }, { 12, tr ("Long  (an octave)") } };
            for (const auto& [n, words] : falls) fall.addItem (4800 + n, words, true, def.fallSteps == n);
            const std::pair<int, String> shakes[] = { { 2, tr ("A whole step") }, { 3, tr ("A minor third") }, { 4, tr ("A major third") }, { 5, tr ("A fourth") } };
            for (const auto& [n, words] : shakes) shake.addItem (4840 + n, words, true, def.shakeSemitones == n);
            range.addItem (2500, tr ("Any note"), true, def.voiceLow == 0 && def.voiceHigh == 127);
            const auto& horns = MidiFx::hornRanges();
            for (int i = 0; i < (int) horns.size(); ++i)
                range.addItem (2501 + i, tr (horns[(size_t) i].name) + "  (" + tr ("{low} to {high}", { { "low", MidiMessage::getMidiNoteName (horns[(size_t) i].low, true, true, 4) }, { "high", MidiMessage::getMidiNoteName (horns[(size_t) i].high, true, true, 4) } }) + ")", true,
                               def.voiceLow == horns[(size_t) i].low && def.voiceHigh == horns[(size_t) i].high);
            m.addSubMenu (tr ("Wheel down: the note falls"), fall);
            m.addSubMenu (tr ("Wheel up: it shakes with the note above by"), shake);
            m.addSubMenu (tr ("Its range  (a fall stops at the bottom, a shake at the top turns down)"), range);
        }
        else if (def.kind == EffectDef::Kind::voice)
        {
            PopupMenu which, fewer, gather;
            for (int i = 1; i <= 8; ++i) which.addItem (2200 + i, MidiFx::voiceName (i).substring (0, 1).toUpperCase() + MidiFx::voiceName (i).substring (1), true, def.voicePick == i);
            which.addSeparator();
            which.addItem (2200, tr ("The lowest note held  (a bass part, however many notes there are)"), true, def.voicePick == 0);
            fewer.addItem (2300, tr ("Plays the lowest note held  (one note: every horn plays it)"), true, def.voiceShort == 0);
            fewer.addItem (2301, tr ("Plays the top note an octave down  (as a baritone doubles the lead)"), true, def.voiceShort == 1);
            fewer.addItem (2302, tr ("Stays silent"), true, def.voiceShort == 2);
            gather.addItem (2400 + 10, tr ("Tight  (10 ms: keys pressed together)"), true, def.voiceGatherMs == 10);
            gather.addItem (2400 + 25, tr ("Loose  (25 ms: a chord not pressed quite together)"), true, def.voiceGatherMs == 25);
            gather.addItem (2400, tr ("No wait  (after Big band or a Chord, or on a MIDI file's part)"), true, def.voiceGatherMs == 0);
            m.addSubMenu (tr ("Plays"), which);
            m.addSubMenu (tr ("With fewer notes held than that"), fewer, def.voicePick >= 2);
            m.addSubMenu (tr ("Takes keys as one chord when they are within"), gather);
            /* Its range: a note outside it moves by octaves, where a sampled horn would be silent */
            auto noteName = [] (int n) { return MidiMessage::getMidiNoteName (n, true, true, 4); };
            PopupMenu range, low, high, trill, speed;
            range.addItem (2500, tr ("Any note, as played"), true, def.voiceLow == 0 && def.voiceHigh == 127);
            const auto& horns = MidiFx::hornRanges();
            for (int i = 0; i < (int) horns.size(); ++i)
                range.addItem (2501 + i, tr ("{name}  ({low} to {high})", { { "name", tr (horns[(size_t) i].name) }, { "low", noteName (horns[(size_t) i].low) }, { "high", noteName (horns[(size_t) i].high) } }), true,
                               def.voiceLow == horns[(size_t) i].low && def.voiceHigh == horns[(size_t) i].high);
            for (int n = 21; n <= 96; ++n) low.addItem (2600 + n, noteName (n), true, def.voiceLow == n, nullptr);
            for (int n = 33; n <= 108; ++n) high.addItem (2800 + n, noteName (n), true, def.voiceHigh == n, nullptr);
            range.addSeparator();
            range.addSubMenu (tr ("Its lowest note"), low);
            range.addSubMenu (tr ("Its highest note"), high);
            m.addSubMenu (tr ("Its range  (a note outside it is played an octave nearer)"), range);
            const String trills[] = { tr ("Never"), tr ("By itself, whenever two keys are held"), tr ("While the mod wheel is up  (further up, faster)"), tr ("While a key is pressed harder  (aftertouch)") };
            trill.addItem (3000, trills[0], true, def.voiceTrill == 0);
            trill.addItem (3004, tr ("By hand: hold a key and tap a higher one"), true, def.voiceTrill == 4);
            for (int i = 1; i < 4; ++i) trill.addItem (3000 + i, trills[i], true, def.voiceTrill == i);
            trill.addSeparator();
            const float rates[] = { 4.5f, 6.0f, 7.5f, 9.0f };
            const String rateNames[] = { tr ("Slow"), tr ("Medium"), tr ("Fast"), tr ("As fast as lips go") };
            for (int i = 0; i < 4; ++i) speed.addItem (3010 + i, rateNames[i], true, std::abs (def.voiceTrillRate - rates[i]) < 0.1f);
            trill.addSubMenu (tr ("How fast"), speed, def.voiceTrill > 0 && def.voiceTrill < 4);      // by hand it is as fast as the finger
            PopupMenu how;
            how.addItem (3020, tr ("Two notes, slurred  (an instrument that slurs by itself)"), true, def.voiceBend == 0);
            how.addSeparator();
            how.addSectionHeader (tr ("One note, its pitch flipped as lips do"));
            how.addItem (3025, tr ("StageRig Sounds' Trumpet - Slurred  (Sounds 1.16 or later)"), true, def.voiceBend == 100);
            const int bends[] = { 2, 12, 24, 48 };
            const String bendNames[] = { tr ("With the pitch wheel, which bends 2 semitones  (most instruments; trills of a whole step)"), tr ("With the pitch wheel, which bends 12 semitones"), tr ("With the pitch wheel, which bends 24 semitones"), tr ("With the pitch wheel, which bends 48 semitones") };
            for (int i = 0; i < 4; ++i) how.addItem (3021 + i, bendNames[i], true, def.voiceBend == bends[i]);
            trill.addSubMenu (tr ("How it is played"), how, def.voiceTrill > 0);
            m.addSubMenu (tr ("Lip trill"), trill);
        }
        else if (def.kind == EffectDef::Kind::phrase)
        {
            PopupMenu root, library;
            m.addItem (1800, def.phraseNotes.empty() ? tr ("Load a MIDI file...") : tr ("Load another MIDI file...  (now {phraseName})", { { "phraseName", def.phraseName } }));
            /* The built-in ones, a submenu per folder: licks and comping written
               in C, drums with the pitch fixed. The list is read when the menu
               opens, so a file dropped into the folder is there next time. */
            libraryFiles.clear();
            if (const auto folder = MidiFx::phraseLibraryFolder(); folder.isDirectory())
            {
                auto groups = folder.findChildFiles (File::findDirectories, false);
                groups.sort();
                for (const auto& g : groups)
                {
                    PopupMenu one;
                    auto files = g.findChildFiles (File::findFiles, false, "*.mid");
                    files.sort();
                    for (const auto& f : files)
                    {
                        one.addItem (2100 + (int) libraryFiles.size(), f.getFileNameWithoutExtension(), true, def.phraseName == f.getFileNameWithoutExtension());
                        libraryFiles.push_back (f);
                    }
                    library.addSubMenu (g.getFileName(), one);
                }
            }
            m.addSubMenu (tr ("Built-in phrases"), library, ! libraryFiles.empty());
            root.addItem (1900, tr ("Begins on the key pressed  (the file's first note moves to it)"), true, def.phraseRoot == -1);
            root.addItem (1901, tr ("As written  (the key C4 plays it as it is; others move it)"), true, def.phraseRoot == 60);
            root.addItem (1902, tr ("As written from C3"), true, def.phraseRoot == 48);
            root.addItem (1903, tr ("As written from C5"), true, def.phraseRoot == 72);
            root.addItem (1904, tr ("Fixed  (drums: every key plays it as written)"), true, def.phraseRoot == -2);
            m.addSubMenu (tr ("Pitch"), root, ! def.phraseNotes.empty());
            m.addItem (2000, tr ("Stop when the key is let go  (else a tap plays the whole phrase)"), ! def.phraseNotes.empty(), def.phraseStop);
            m.addItem (2001, tr ("Repeat while the key is held"), ! def.phraseNotes.empty(), def.phraseLoop);
        }
        else
        {
            PopupMenu root, mode;
            int kr, km;
            const bool songHasKey = engine.keyInPlay (kr, km);
            for (int i = 0; i < 12; ++i) root.addItem (700 + i, MidiFx::noteNames[i], true, ! def.followSongKey && def.scaleRoot == i);
            for (int i = 0; i < MidiFx::numScaleModes(); ++i) mode.addItem (800 + i, MidiFx::scaleName (i), true, ! def.followSongKey && def.scaleMode == i);
            m.addItem (1400, songHasKey ? tr ("Follow the song's key  ({key} now)", { { "key", MidiFx::keyName (kr, km) } }) : tr ("Follow the song's key  (this song has none, so its own key is used)"), true, def.followSongKey);
            m.addSubMenu (tr ("Key  (its own; picking one stops it following the song)"), root);
            m.addSubMenu (tr ("Scale  (its own)"), mode);
            if (def.kind == EffectDef::Kind::run)
            {
                PopupMenu notes, takes, starts;
                notes.addItem (900 + 8, tr ("An octave  (8 notes)"), true, def.runNotes == 8);
                notes.addItem (900 + 15, tr ("Two octaves  (15 notes)"), true, def.runNotes == 15);
                notes.addItem (900 + 5, tr ("A fifth  (5 notes)"), true, def.runNotes == 5);
                notes.addSeparator();
                for (int n = 3; n <= 16; ++n) if (n != 5 && n != 8 && n != 15) notes.addItem (900 + n, tr ("{n} notes", { { "n", String (n) } }), true, def.runNotes == n);
                const float options[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
                const String names[] = { tr ("A quarter of a beat"), tr ("Half a beat"), tr ("A beat"), tr ("Two beats"), tr ("A bar  (four beats)") };
                for (int i = 0; i < 5; ++i) takes.addItem (1000 + i, names[i], true, std::abs (def.runBeats - options[i]) < 0.01f);
                const String ordinals[] = { tr ("The key pressed"), tr ("The 2nd above it"), tr ("The 3rd above it"), tr ("The 4th above it"), tr ("The 5th above it"), tr ("The 6th above it"), tr ("The 7th above it") };
                for (int i = 0; i < 7; ++i) starts.addItem (1300 + i, ordinals[i], true, def.runDegree == i);
                m.addSubMenu (tr ("Length"), notes);
                m.addSubMenu (tr ("Takes  (the last note lands at the end)"), takes);
                m.addSubMenu (tr ("Starts on"), starts, def.runToKey == 0);
                m.addItem (1100, tr ("Up from where it starts"), true, def.runDown == 0 && def.runToKey == 0);
                m.addItem (1101, tr ("Down from where it starts"), true, def.runDown == 1 && def.runToKey == 0);
                m.addItem (1102, tr ("Up to the key  (begins below it, lands on it)"), true, def.runDown == 0 && def.runToKey == 1);
                m.addItem (1103, tr ("Down to the key  (begins above it, lands on it)"), true, def.runDown == 1 && def.runToKey == 1);
                m.addItem (1200, tr ("Hold the last note while the key is held"), true, def.runHoldLast);
            }
            if (def.kind == EffectDef::Kind::bigBand)
                m.addItem (1500, tr ("Chords...  (the chord each key plays, step by step)"));
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [self = SafePointer<EffectChainComponent> (this), &engine = engine, &owner = owner, a, s, index, def] (int r)
        {
            if (r == 0) return;
            EffectDef d = def;
            if (r >= 100 && r < 200)      d.arpRate = r - 100;
            else if (r >= 200 && r < 300) d.arpMode = r - 200;
            else if (r >= 300 && r < 400) d.arpOctaves = r - 300;
            else if (r >= 400 && r < 500) d.arpGate = r - 400;
            else if (r == 500)            d.arpLatch = ! d.arpLatch;
            else if (r >= 600 && r < 700) d.chordType = r - 600;
            else if (r >= 700 && r < 800) { d.scaleRoot = r - 700; d.followSongKey = false; }
            else if (r >= 800 && r < 900) { d.scaleMode = r - 800; d.followSongKey = false; }
            else if (r == 1400)           d.followSongKey = ! d.followSongKey;
            else if (r >= 900 && r < 1000) d.runNotes = r - 900;
            else if (r >= 1000 && r < 1100) { const float options[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f }; d.runBeats = options[jlimit (0, 4, r - 1000)]; }
            else if (r >= 1300 && r < 1400) d.runDegree = r - 1300;
            else if (r >= 1100 && r <= 1103) { d.runDown = (r - 1100) & 1; d.runToKey = (r - 1100) >> 1; }
            else if (r == 1200) d.runHoldLast = ! d.runHoldLast;
            else if (r == 1500) { if (self != nullptr) self->showBandChordsDialog (index, def); return; }
            else if (r >= 1600 && r < 1700) d.humanTimingMs = r - 1600;
            else if (r >= 1700 && r < 1800) d.humanVelocity = r - 1700;
            else if (r == 1800) { if (self != nullptr) self->loadPhraseFile (index, def); return; }
            else if (r >= 1900 && r <= 1904) { const int roots[] = { -1, 60, 48, 72, -2 }; d.phraseRoot = roots[r - 1900]; }
            else if (self != nullptr && r >= 2100 && r < 2100 + (int) self->libraryFiles.size())
            {
                const auto f = self->libraryFiles[(size_t) (r - 2100)];
                String error;
                if (! MidiFx::importPhrase (f, d, error)) { owner.showStatus (error); return; }
                const bool drums = f.getParentDirectory().getFileName() == "Drums";
                d.phraseRoot = drums ? -2 : 60;                 // written in C: C4 plays it as it is; drums stay put
                if (drums) d.phraseLoop = true;                 // a groove goes round while the key is held
            }
            else if (r >= 2200 && r <= 2208) d.voicePick = r - 2200;
            else if (r >= 2300 && r <= 2302) d.voiceShort = r - 2300;
            else if (r >= 2400 && r <= 2450) d.voiceGatherMs = r - 2400;
            else if (r == 2500) { d.voiceLow = 0; d.voiceHigh = 127; }
            else if (r > 2500 && r <= 2500 + (int) MidiFx::hornRanges().size()) { const auto& h = MidiFx::hornRanges()[(size_t) (r - 2501)]; d.voiceLow = h.low; d.voiceHigh = h.high; }
            else if (r >= 2600 && r < 2728) { d.voiceLow = r - 2600; if (d.voiceHigh < d.voiceLow + 11) d.voiceHigh = jmin (127, d.voiceLow + 11); }       // an octave at least, or some notes have no place in it
            else if (r >= 2800 && r < 2928) { d.voiceHigh = r - 2800; if (d.voiceLow > d.voiceHigh - 11) d.voiceLow = jmax (0, d.voiceHigh - 11); }
            else if (r >= 4000 && r < 4128) d.ctrlFrom = r - 4000;
            else if (r >= 4200 && r < 4328) d.ctrlTo = r - 4200;
            else if (r >= 4400 && r < 4528) d.ctrlLow = r - 4400;
            else if (r >= 4600 && r < 4728) d.ctrlHigh = r - 4600;
            else if (r >= 4803 && r <= 4824) d.fallSteps = r - 4800;
            else if (r >= 4841 && r <= 4852) d.shakeSemitones = r - 4840;
            else if (r >= 3000 && r <= 3004) d.voiceTrill = r - 3000;
            else if (r >= 3020 && r <= 3025) { const int bends[] = { 0, 2, 12, 24, 48, 100 }; d.voiceBend = bends[r - 3020]; }
            else if (r >= 3010 && r <= 3013) { const float rates[] = { 4.5f, 6.0f, 7.5f, 9.0f }; d.voiceTrillRate = rates[r - 3010]; }
            else if (r == 2000) d.phraseStop = ! d.phraseStop;
            else if (r == 2001) d.phraseLoop = ! d.phraseLoop;
            engine.setBuiltInMidiEffect (a.first, a.second, s, index, d);
            if (r == 3004 && a.first >= 0 && a.first < (int) engine.getSetup().inputs.size() && a.second >= 0 && a.second < (int) engine.getSetup().inputs[(size_t) a.first].programs.size())
            {
                // The rest of the section as well: they hold their notes while a key is tapped over the chord.
                const auto slots = engine.getSetup().inputs[(size_t) a.first].programs[(size_t) a.second].slots;
                for (int sl = 0; sl < (int) slots.size(); ++sl)
                    for (int e = 0; e < (int) slots[(size_t) sl].midiEffects.size(); ++e)
                        if (auto other = slots[(size_t) sl].midiEffects[(size_t) e]; other.kind == EffectDef::Kind::voice && other.voiceTrill != 4)
                        {
                            other.voiceTrill = 4;
                            engine.setBuiltInMidiEffect (a.first, a.second, sl, e, other);
                        }
            }
            owner.markDirty();
        });
    }

    void showBandChordsDialog (int index, const EffectDef& def)
    {
        /* Twelve lines, one per step of the key, each the chord that key
           plays: written as notes or as a name, whichever the player thinks
           in. Shown in the key in play, so the words match the chart. */
        const auto a = address();
        const int s = ProgramDef::slotOfChain (slot);
        const auto eff = engine.effectiveEffectDef (def);
        const int major = MidiFx::bandMajorRoot (eff.scaleRoot, eff.scaleMode);
        const bool flats = MidiFx::keyPrefersFlats (eff.scaleRoot, eff.scaleMode);
        const String key = MidiFx::keyName (eff.scaleRoot, eff.scaleMode);
        const bool relative = major != eff.scaleRoot;
        auto* w = new AlertWindow (tr ("Big band chords"),
                                   (relative ? tr ("The chord each key plays, in {key} (its chords are {major} major's).", { { "key", key }, { "major", String (MidiFx::noteNames[major]) } })
                                             : tr ("The chord each key plays, in {key}.", { { "key", key } }))
                                     + " " + tr ("Write each chord as notes with their octaves, the key pressed being octave 4 -- G3 C4 E4 A4 puts the G under the key, "
                                       "E3 G3 A3 C4 puts the key on top -- or as bare notes that climb from the key (C E G A), or as a name (C6, Dm7, G7, Bm7b5, C6/E). "
                                       "A blank step plays the key alone. The same chords serve every key: change the song's key and they move with it."),
                                   MessageBoxIconType::NoIcon);
        for (int r = 0; r < 12; ++r)
        {
            const int rowRoot = (major + r) % 12;
            const auto& row = (size_t) r < def.bandChords.size() ? def.bandChords[(size_t) r] : std::vector<int>();
            const String name = MidiFx::bandChordName (rowRoot, row, flats);
            const String notes = MidiFx::bandChordNotes (rowRoot, row, flats);
            w->addTextEditor ("c" + String (r), notes, String (MidiFx::bandDegrees[r]) + "  (" + MidiFx::bandChordNotes (rowRoot, { 0 }, flats, false) + ")"
                                                            + (name.isNotEmpty() && name != notes ? "   " + name : String()));
            w->getTextEditor ("c" + String (r))->setTextToShowWhenEmpty (tr ("the key alone"), textDim);
            w->getTextEditor ("c" + String (r))->getProperties().set ("shown", notes);
        }
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (tr ("Save"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        /* The engine and the window, not this row: a program change while the
           dialog is open rebuilds the rows and deletes this one. */
        w->enterModalState (true, ModalCallbackFunction::create ([&engine = engine, &owner = owner, w, a, s, index, def, major] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (r == 0) return;
            EffectDef d = def;
            d.bandChords.resize (12);
            StringArray bad;
            for (int i = 0; i < 12; ++i)
            {
                std::vector<int> offsets;
                const auto text = w->getTextEditorContents ("c" + String (i)).trim();
                // A row left as shown keeps exactly what it had: reading "C5" back could make a lone C a power chord.
                if (text == w->getTextEditor ("c" + String (i))->getProperties()["shown"].toString()) continue;
                if (MidiFx::parseBandChord (text, (major + i) % 12, offsets)) d.bandChords[(size_t) i] = offsets;
                else bad.add (String (MidiFx::bandDegrees[i]) + " (\"" + text + "\")");
            }
            engine.setBuiltInMidiEffect (a.first, a.second, s, index, d);
            owner.markDirty();
            if (! bad.isEmpty()) owner.showStatus (tr ("Could not read the chord on {joinIntoString}: kept as it was. Write notes (D F A C) or a name (Dm7).", { { "joinIntoString", bad.joinIntoString (", ") } }));
        }), false);
    }

    void loadPhraseFile (int index, const EffectDef& def)
    {
        const auto a = address();
        const int s = ProgramDef::slotOfChain (slot);
        chooser = std::make_unique<FileChooser> (tr ("A MIDI file for the phrase"), File::getSpecialLocation (File::userHomeDirectory), "*.mid;*.midi;*.MID");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [&engine = engine, &owner = owner, a, s, index, def] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            EffectDef d = def;
            String error;
            if (! MidiFx::importPhrase (f, d, error)) { owner.showStatus (error); return; }
            engine.setBuiltInMidiEffect (a.first, a.second, s, index, d);
            owner.markDirty();
            owner.showStatus (tr ("Phrase: {d}. Each key plays it, moved to the key pressed.", { { "d", MidiFx::describe (d) } }));
        });
    }

    Component* menuUnder = nullptr;
    Rectangle<int> menuArea;
    void showAddMenu()
    {
        Array<PluginDescription> effects, all;
        for (auto& d : engine.getPluginHost().getKnownPlugins().getTypes())
        {
            all.add (d);
            if (! d.isInstrument) effects.add (d);
        }
        const bool slotChain = slot >= 0;      // a slot's "+": its MIDI chain's blocks too
        if (effects.isEmpty() && ! slotChain)
        {
            owner.showStatus (tr ("No effect plugins known yet. Use Plugins... to scan for VST3, LV2 or CLAP plugins."));
            return;
        }
        constexpr int midiBase = 100000, sendBase = 200000, readyBase = 400000, keepId = 399999, knobsId = 399998, libraryId = 399997, openFileId = 399996, harmonyId = 399995, vocoderId = 399994, findId = 399993;
        const auto starredPlugins = favoriteSounds (owner.getSettings(), pluginFavorites);
        const String findItem (tr ("Find an effect...  (type to search every effect plugin, and star your favorites)"));
        PopupMenu menu;
        const auto ports = midiOutputPorts();
        /* Ready effects: sets of effects kept from any chain, each plugin as it
           was set and the knobs on them, added after what is here. */
        const auto a0 = address();
        const auto ready = EffectChains::installed (owner.settingsFolder(), engine.getPluginHost());
        PopupMenu readyMenu;
        bool anyHere = false;
        {
            for (const auto& kind : EffectChains::kinds())
            {
                PopupMenu sub;
                for (int i = 0; i < ready.size(); ++i)
                    if (ready[i].kind == kind)
                        sub.addItem (readyBase + i, ready[i].needs.isEmpty() ? ready[i].name : tr ("{name}  (needs {joinIntoString})", { { "name", ready[i].name }, { "joinIntoString", ready[i].needs.joinIntoString (", ") } }),
                                     ready[i].needs.isEmpty());
                if (sub.getNumItems() > 0) readyMenu.addSubMenu (tr (kind), sub);
            }
            if (ready.isEmpty()) readyMenu.addItem (-1, tr ("None yet: set some effects up, then Keep these effects... below"), false);
            bool any = false;
            if (const auto* def = engine.programAt (a0.first, a0.second))
                if (const auto* chain = def->chainFor (slot))
                    for (const auto& e : *chain) any = any || e.kind == EffectDef::Kind::plugin;
            readyMenu.addSeparator();
            readyMenu.addItem (keepId, slotChain ? tr ("Keep this instrument's effects...") : tr ("Keep these effects..."), any);
            readyMenu.addItem (openFileId, tr ("Open an effects file..."));
            readyMenu.addItem (libraryId, tr ("Community library...  (effects other players shared, and sharing yours)"));
            anyHere = any;
            if (const auto* def = engine.programAt (a0.first, a0.second); def != nullptr && slot < 0)
                for (const auto& sd : def->slots) anyHere = anyHere || sd.isPlugin();
        }
        const String knobsItem (tr ("On-screen knobs...  (one knob or switch turning several settings)"));
        // Built in, for a singer: they play the keys of the keyboard the microphone hears
        PopupMenu voiceMenu;
        voiceMenu.addItem (harmonyId, tr ("Harmony  ({whatItDoes})", { { "whatItDoes", BuiltInEffectsFormat::whatItDoes ("stagerig:harmony") } }));
        voiceMenu.addItem (vocoderId, tr ("Vocoder  ({whatItDoes})", { { "whatItDoes", BuiltInEffectsFormat::whatItDoes ("stagerig:vocoder") } }));
        if (! slotChain)
        {
            menu.addSubMenu (tr ("For a voice: Harmony, Vocoder"), voiceMenu);
            menu.addSubMenu (tr ("Ready effects"), readyMenu);
            menu.addItem (knobsId, knobsItem, anyHere);
            menu.addSeparator();
            menu.addItem (findId, findItem);
            menu.addSeparator();
            addPluginsToMenu (menu, effects, engine.getPluginHost().getIcons(), 1, starredPlugins);
        }
        else
        {
            /* Three things, said plainly: what they do, not what they are. */
            PopupMenu fxMenu, procMenu, sendMenu;
            fxMenu.addSubMenu (tr ("For a voice: Harmony, Vocoder"), voiceMenu);
            fxMenu.addItem (findId, findItem, ! effects.isEmpty());
            fxMenu.addSeparator();
            addPluginsToMenu (fxMenu, effects, engine.getPluginHost().getIcons(), 1, starredPlugins);
            if (effects.isEmpty()) fxMenu.addItem (99999, tr ("No effect plugins known yet: scan under Plugins..."), false);
            /* Any plugin can be a MIDI effect: arpeggiators and chord
               generators are filed as instruments as often as effects, and a
               plugin that plays no MIDI simply hands nothing on. */
            procMenu.addSectionHeader (tr ("Built in"));
            procMenu.addItem (300001, tr ("Arpeggiator  (held notes played one at a time, in time)"));
            procMenu.addItem (300002, tr ("Chord  (every note becomes a chord)"));
            procMenu.addItem (300003, tr ("Scale  (wrong notes bent to a scale)"));
            procMenu.addItem (300004, tr ("Run  (a scale run from each key, as a string section plays one)"));
            procMenu.addItem (300005, tr ("Big band  (each key plays the chord on that step of the key: C6, Dm7, G7)"));
            procMenu.addItem (300006, tr ("Humanize  (notes land a little late, a little louder or softer, as a player's do)"));
            procMenu.addItem (300007, tr ("Phrase  (each key plays a short MIDI file, moved to the key pressed)"));
            procMenu.addItem (300008, tr ("Voice  (this instrument plays one note of the chord: four horns, a note apiece)"));
            procMenu.addItem (300009, tr ("Lip trill  (a trumpet's: hold a key and tap a higher one)"));
            procMenu.addItem (300010, tr ("Controller  (one controller plays another: the mod wheel as vibrato)"));
            procMenu.addItem (300011, tr ("Falls and shakes  (a horn player's, on the pitch wheel)"));
            procMenu.addSectionHeader (tr ("Plugins"));
            addPluginsToMenu (procMenu, all, engine.getPluginHost().getIcons(), midiBase, starredPlugins);
            if (all.isEmpty()) procMenu.addItem (99998, tr ("No plugins known yet: scan under Plugins..."), false);
            addPortItems (sendMenu, ports, sendBase);
            if (! notesOnly) menu.addSubMenu (tr ("Effect on the sound (reverb, EQ, amp...)"), fxMenu);
            menu.addSubMenu (tr ("MIDI effect on the notes (arpeggiator, chords...)"), procMenu);
            menu.addSubMenu (tr ("Send to a MIDI device too (hardware synth, lights)"), sendMenu);
            if (! notesOnly)
            {
                menu.addSeparator();
                menu.addSubMenu (tr ("Ready effects (a set of effects, kept as it was set)"), readyMenu);
                menu.addItem (knobsId, knobsItem, anyHere);
            }
        }

        auto where = PopupMenu::Options().withTargetComponent (&addBtn);
        if (menuUnder != nullptr) where = PopupMenu::Options().withTargetComponent (menuUnder).withTargetScreenArea (menuArea);
        menu.showMenuAsync (where, [self = SafePointer<EffectChainComponent> (this), effects, all, ports, ready] (int result)
        {
            if (self == nullptr) return;        // the rows were rebuilt under the open menu
            auto& engine = self->engine;
            auto& owner = self->owner;
            const int slot = self->slot;
            const auto a = self->address();
            if (result == keepId) { owner.keepEffects (a.first, a.second, slot); return; }
            if (result == libraryId) { owner.showEffectsLibrary (a.first, a.second, slot); return; }
            if (result == openFileId) { owner.openEffectsFile (a.first, a.second, slot); return; }
            if (result == knobsId) { owner.editPanel (a.first, a.second, slot); return; }
            if (result == findId) { owner.showPluginFinder (false, a.first, a.second, slot); return; }
            if (result == harmonyId || result == vocoderId)
            {
                const auto d = BuiltInEffectsFormat::describe (result == harmonyId ? "stagerig:harmony" : "stagerig:vocoder");
                String error;
                if (! engine.addEffect (a.first, a.second, slot, d, error)) { owner.showStatus (tr ("Could not add {name}: {error}", { { "name", d.name }, { "error", error } })); return; }
                const auto& inputs = engine.getSetup().inputs;
                const bool onAudio = a.first >= 0 && a.first < (int) inputs.size() && inputs[(size_t) a.first].isAudio();
                const bool hears = onAudio && inputs[(size_t) a.first].notesFromName.isNotEmpty();
                owner.showStatus (! onAudio ? tr ("Added: it plays the notes this input's own keys play. On a microphone's input it follows a keyboard or a guitar: set Follows under Inputs.")
                                : hears ? tr ("Added: it plays the keys held on {notesFromName}.", { { "notesFromName", inputs[(size_t) a.first].notesFromName } })
                                        : String (tr ("Added. Now pick the keyboard or guitar it follows: Follows, under Inputs, for this input.")));
                owner.markDirty();
                return;
            }
            if (result >= readyBase && result < readyBase + ready.size()) { owner.addReadyEffects (a.first, a.second, slot, ready[result - readyBase].file); return; }
            if (result >= 300001 && result <= 300011)
            {
                const auto kind = result == 300001 ? EffectDef::Kind::arpeggio : result == 300002 ? EffectDef::Kind::chord
                                : result == 300003 ? EffectDef::Kind::scale : result == 300005 ? EffectDef::Kind::bigBand
                                : result == 300006 ? EffectDef::Kind::humanize : result == 300007 ? EffectDef::Kind::phrase
                                : result == 300010 ? EffectDef::Kind::controller
                                : result == 300011 ? EffectDef::Kind::falls
                                : result >= 300008 ? EffectDef::Kind::voice : EffectDef::Kind::run;
                /* A Voice takes the next note down from those the sound's other
                   instruments already have: added to four horns in turn, they are
                   the top, the 2nd, the 3rd and the 4th with nothing to set. */
                int nextVoice = 1;
                const int s = ProgramDef::slotOfChain (slot);
                const auto& inputs = engine.getSetup().inputs;
                const bool ours = a.first >= 0 && a.first < (int) inputs.size() && a.second >= 0 && a.second < (int) inputs[(size_t) a.first].programs.size();
                if (kind == EffectDef::Kind::voice && result != 300009 && ours)
                    for (const auto& sl : inputs[(size_t) a.first].programs[(size_t) a.second].slots)
                        for (const auto& e : sl.midiEffects)
                            if (e.kind == EffectDef::Kind::voice && e.voicePick >= nextVoice) nextVoice = jmin (8, e.voicePick + 1);
                if (! engine.addBuiltInMidiEffect (a.first, a.second, slot, kind)) return;
                if (result == 300009 && ours)
                {
                    // A Voice on the top note that trills: what Lip trill is
                    const auto& chain = inputs[(size_t) a.first].programs[(size_t) a.second].slots[(size_t) s].midiEffects;
                    EffectDef d = chain.back();
                    d.voiceTrill = 4;
                    engine.setBuiltInMidiEffect (a.first, a.second, s, (int) chain.size() - 1, d);
                    owner.showStatus (tr ("Added: hold a key and tap a higher one, and it slurs up and back with every tap. Settings... on its row can make it trill by itself instead."));
                    owner.markDirty();
                    return;
                }
                if (kind == EffectDef::Kind::voice && ours && nextVoice > 1)
                {
                    const auto& chain = inputs[(size_t) a.first].programs[(size_t) a.second].slots[(size_t) s].midiEffects;
                    EffectDef d = chain.back();
                    d.voicePick = nextVoice;
                    engine.setBuiltInMidiEffect (a.first, a.second, s, (int) chain.size() - 1, d);
                }
                owner.showStatus (kind == EffectDef::Kind::phrase ? String (tr ("Added. Settings... on its row loads the MIDI file it plays."))
                                : kind == EffectDef::Kind::controller ? String (tr ("Added. Settings... on its row picks the controller it listens for and the one the instrument gets."))
                                : kind == EffectDef::Kind::falls  ? String (tr ("Added: pull the pitch wheel down for a fall, push it up for a shake. On a section, add it after Voice on every horn."))
                                : kind == EffectDef::Kind::voice  ? tr ("Added: this instrument plays {nextVoice}. Add Voice to the next instrument and it takes the note below.", { { "nextVoice", MidiFx::voiceName (nextVoice) } })
                                                                  : String (tr ("Added. Settings... on its row sets it up; it works at the rig's tempo.")));
                owner.markDirty();
                return;
            }
            if (result >= sendBase && result < sendBase + ports.size())
            {
                engine.addMidiSend (a.first, a.second, slot, ports[result - sendBase]);
                owner.showStatus (tr ("This instrument's notes now also go to {name}. Click Device... on that row to set its channel and patch.", { { "name", ports[result - sendBase].name } }));
                owner.markDirty();
                return;
            }
            const bool midi = result >= midiBase && result < midiBase + all.size();
            const auto& types = midi ? all : effects;
            const int idx = midi ? result - midiBase : result - 1;
            if (idx < 0 || idx >= types.size()) return;
            String error;
            const int target = midi ? ProgramDef::midiChainOf (slot) : slot;
            if (! engine.addEffect (a.first, a.second, target, types[idx], error))
                owner.showStatus (tr ("Could not load {name}: {error}", { { "name", types[idx].name }, { "error", error } }));
            else if (MainComponent::looksLikeAraPlugin (types[idx]))
                owner.showStatus (araWarning (types[idx].name));
            else
                owner.showStatus (midi ? tr ("Added MIDI effect {name}: this instrument's notes go through it before the sound", { { "name", types[idx].name } })
                                       : tr ("Added effect {name}", { { "name", types[idx].name } }));
            owner.markDirty();
        });
    }

public:
    /** A MIDI device whose sound does not come back: + Add... offers the notes' blocks only
        (a MIDI effect, a send), as an effect on a sound that is not here would do nothing. */
    void setNotesOnly (bool only) { notesOnly = only; }

private:
    bool notesOnly = false, cards = false;
    Engine& engine;
    MainComponent& owner;
    int slot;
    TextButton addBtn { tr ("+ Add effect...") };
    std::vector<std::unique_ptr<Row>> rows;
    TextButton knobsBtn { tr ("On-screen knobs...") }, keepBtn { tr ("Keep...") }, shareBtn { tr ("Share...") };
    std::vector<std::unique_ptr<PanelControl>> controls;
    Rectangle<int> panelBox;
    std::vector<int> lit;
    std::unique_ptr<FileChooser> chooser;
    std::vector<File> libraryFiles;      // the built-in phrases, as the Settings menu last listed them

    friend struct Row;
};

//==============================================================================
//  SlotsPanel
//==============================================================================
/** A monitor mix's levels (OutputDef::monitor): every input, the backing track
    and each send effect as that output hears them. The same faders as the
    tablet's "My mix". */
class MonitorMixComponent : public Component
{
public:
    MonitorMixComponent (Engine& e, MainComponent& o, int out) : engine (e), owner (o), output (out)
    {
        const auto& setup = engine.getSetup();
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
            if (! setup.inputs[(size_t) i].isTrack()) add (setup.inputs[(size_t) i].name, i);
        add (tr ("Backing track"), Engine::monitorTrack);
        for (int k = 0; k < (int) setup.sends.size(); ++k)
            if (! setup.sends[(size_t) k].chain.effects.empty()) add (setup.sends[(size_t) k].name, Engine::monitorSend (k));
        add (tr ("Click"), Engine::monitorClick);
        setSize (360, 12 + 30 * (int) rows.size());
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (30).reduced (0, 3);
            row->name.setBounds (line.removeFromLeft (130));
            row->level.setBounds (line);
        }
    }
private:
    struct Row { Label name; Slider level; };
    void add (const String& name, int source)
    {
        auto row = std::make_unique<Row>();
        row->name.setText (name, dontSendNotification);
        row->level.setRange (-60.0, 12.0, 0.5);
        row->level.setSliderStyle (Slider::LinearBar);
        row->level.setTextValueSuffix (tr (" dB"));
        row->level.setDoubleClickReturnValue (true, 0.0);
        row->level.setValue (engine.getMonitorLevel (output, source), dontSendNotification);
        row->level.setTooltip (source == Engine::monitorClick
                                   ? tr ("The click and the count-in in this mix, whichever output a song plays them on. All the way down is none, which is where it starts.")
                             : Engine::sendOfMonitor (source) >= 0
                                   ? tr ("How loud this shared effect is in this monitor mix. Its fader in the main mix does not change it.")
                                   : tr ("How loud this is in the monitor mix; the main mix does not change. All the way down is off. Double-click for 0 dB, as it arrives."));
        row->level.onValueChange = [this, source, s = &row->level] { engine.setMonitorLevel (output, source, (float) s->getValue()); owner.markDirty(); };
        addAndMakeVisible (row->name); addAndMakeVisible (row->level);
        rows.push_back (std::move (row));
    }
    Engine& engine; MainComponent& owner; int output;
    std::vector<std::unique_ptr<Row>> rows;
};

/** What an output is for, in two words: the audience's, a player's ears, or one more that plays only what is sent to it. */
static String outputKind (const Setup& setup, int k)
{
    return k == 0 ? tr ("Main mix") : k < (int) setup.outputs.size() && setup.outputs[(size_t) k].monitor ? tr ("Monitor mix") : tr ("Extra output");
}

/** The interface channels it plays on, "1+2". */
static String outputChannels (const Setup& setup, int k)
{
    const auto& o = setup.outputs[(size_t) k];
    return String (o.left + 1) + (o.right >= 0 ? "+" + String (o.right + 1) : String());
}

/** Two outputs on the same channels are heard together: whose, and what to do; empty when it has its channels to itself. */
static String sharedChannelsText (const Setup& setup, int k)
{
    const auto same = setup.outputsSharing (k);
    if (same.empty()) return {};
    StringArray names;
    for (int o : same) names.add (setup.outputs[(size_t) o].name);
    return tr ("{names} plays on these channels too, so the two are heard together. Choose other channels to keep them apart.", { { "names", names.joinIntoString (", ") } });
}

/** Options > Outputs: the device channel pairs the rig lands on, each with a
    master chain and a volume. A window of its own because it is set up once
    per venue, not touched mid-set. */
class OutputsComponent : public Component,
                         private ListBoxModel,
                         private Engine::Listener
{
public:
    OutputsComponent (Engine& e, MainComponent& o, int select) : engine (e), owner (o), chain (e, o, -1)
    {
        engine.addListener (this);
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (40);
        list.setColour (ListBox::backgroundColourId, bgPanel);

        addAndMakeVisible (addBtn);
        addAndMakeVisible (removeBtn);
        addBtn.setTooltip (tr ("Add an output (a pair of interface channels)"));
        removeBtn.setTooltip (tr ("Remove this output; its inputs move to the first one"));
        addBtn.onClick = [this]
        {
            const auto names = engine.getAudioOutputChannelNames();
            const int n = (int) engine.getSetup().outputs.size();
            const int idx = engine.addOutput (tr ("Output {n}", { { "n", String (n + 1) } }), jmin (2 * n, 62), jmin (2 * n + 1, 63));
            owner.markDirty();
            list.updateContent();
            list.selectRow (idx);
            if (engine.getAudioOutputChannelNames().size() < 2 * n + 2)
                owner.showStatus (tr ("Your interface has not opened those channels. Open Audio..., tick more output channels, then pick them here."));
            ignoreUnused (names);
        };
        removeBtn.onClick = [this]
        {
            const int sel = list.getSelectedRow();
            if (sel > 0 || (sel == 0 && engine.getSetup().outputs.size() > 1)) { engine.removeOutput (sel); owner.markDirty(); list.updateContent(); list.selectRow (0); }
        };

        addAndMakeVisible (nameEditor);
        nameEditor.onTextChange = [this] { if (int s = list.getSelectedRow(); s >= 0) { engine.setOutputName (s, nameEditor.getText()); owner.markDirty(); list.repaintRow (s); } };

        addAndMakeVisible (channelsBox);
        channelsBox.setTooltip (tr ("Which interface channels this output plays through. Only channels ticked in Audio... are offered."));
        channelsBox.onChange = [this]
        {
            const int s = list.getSelectedRow(); const int id = channelsBox.getSelectedId();
            if (s < 0 || id <= 0) return;
            if (id >= 2000) engine.setOutputChannels (s, id - 2000, id - 2000 + 1); else engine.setOutputChannels (s, id - 1000, -1);
            owner.markDirty(); refresh();
        };

        addAndMakeVisible (volume);
        volume.setRange (-60.0, 12.0, 0.5);
        volume.setScrollWheelEnabled (false);
        volume.setSliderStyle (Slider::LinearBar);
        volume.setTextValueSuffix (tr (" dB"));
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip (tr ("Master volume of this output, after its effects. Double-click for 0 dB. Right-click: Learn a knob or pedal for it."));
        volume.onLearn = [this] { owner.learnOutputVolume (list.getSelectedRow()); };
        volume.onValueChange = [this] { if (int s = list.getSelectedRow(); s >= 0) { engine.setOutputGainDb (s, (float) volume.getValue()); owner.markDirty(); } };

        addAndMakeVisible (learnBtn);
        learnBtn.setTooltip (tr ("Choose the pedal, slider or knob that moves this output's volume, by moving it"));
        learnBtn.onClick = [this] { owner.learnOutputVolume (list.getSelectedRow()); };

        // How loud the pedal takes it at the top: 0 dB as always, or more, for a quiet room or a quiet interface.
        addAndMakeVisible (topBox);
        for (int db : { 0, 1, 2, 3, 4, 6, 9, 12 })
            topBox.addItem (tr ("Pedal up: {db}", { { "db", (db == 0 ? String (tr ("0 dB")) : tr ("+{db} dB", { { "db", String (db) } })) } }), 100 + db);
        topBox.setTooltip (tr ("How loud this output is with its volume pedal or knob all the way up"));
        topBox.onChange = [this]
        {
            if (int s = list.getSelectedRow(); s >= 0 && topBox.getSelectedId() >= 100) { engine.setOutputPedalTopDb (s, (float) (topBox.getSelectedId() - 100)); owner.markDirty(); }
        };

        // A monitor mix, for in-ears: it hears everything, each at a level of its own
        addAndMakeVisible (monitorToggle);
        monitorToggle.setTooltip (tr ("For in-ears or a wedge: this output also hears every input, the backing track and the shared effects, each at its own level here, whatever the audience hears. A tablet can take it as its own mix. Not for the first output, which is the main mix."));
        monitorToggle.onClick = [this] { if (int s = list.getSelectedRow(); s > 0) { engine.setOutputMonitor (s, monitorToggle.getToggleState()); owner.markDirty(); refresh(); } };
        addAndMakeVisible (mixBtn);
        mixBtn.setTooltip (tr ("How loud each input, the backing track and each shared effect are in this monitor mix"));
        mixBtn.onClick = [this]
        {
            if (int s = list.getSelectedRow(); s > 0)
                CallOutBox::launchAsynchronously (std::make_unique<MonitorMixComponent> (engine, owner, s), mixBtn.getScreenBounds(), nullptr);
        };

        for (auto* l : { &nameLabel, &channelsLabel, &volumeLabel, &ccLabel, &chainLabel })
        {
            addAndMakeVisible (l);
            l->setColour (Label::textColourId, textDim);
            l->setFont (FontOptions (12.0f));
        }
        chainLabel.setFont (FontOptions (13.0f, Font::bold));
        chainLabel.setColour (Label::textColourId, perf::theme::heading);
        addAndMakeVisible (sharedLabel);
        sharedLabel.setColour (Label::textColourId, amber);
        sharedLabel.setFont (FontOptions (12.0f));
        sharedLabel.setMinimumHorizontalScale (0.8f);

        addAndMakeVisible (chain);
        chain.address = [this] { return std::make_pair (Engine::outputAddress (list.getSelectedRow()), 0); };

        list.updateContent();
        list.selectRow (jlimit (0, jmax (0, (int) engine.getSetup().outputs.size() - 1), select));
        refresh();
    }
    ~OutputsComponent() override { engine.removeListener (this); }

    void refresh()
    {
        list.updateContent();
        list.repaint();
        const auto& outs = engine.getSetup().outputs;
        const int s = list.getSelectedRow();
        const bool valid = s >= 0 && s < (int) outs.size();
        for (auto* c : std::initializer_list<Component*> { &nameEditor, &channelsBox, &volume, &learnBtn, &topBox, &chain })
            c->setEnabled (valid);
        removeBtn.setEnabled (valid && outs.size() > 1);
        if (! valid) return;
        const auto& def = outs[(size_t) s];
        if (nameEditor.getText() != def.name) nameEditor.setText (def.name, dontSendNotification);
        volume.setValue (def.gainDb, dontSendNotification);
        monitorToggle.setEnabled (s > 0);
        monitorToggle.setToggleState (def.monitor && s > 0, dontSendNotification);
        mixBtn.setEnabled (def.monitor && s > 0);
        sharedLabel.setText (sharedChannelsText (engine.getSetup(), s), dontSendNotification);
        ccLabel.setText (def.volumeCC > 0 ? tr ("Follows {control}", { { "control", controlText (engine, -1, Engine::ControlJob::By::controller, def.volumeCC) } }) : tr ("No pedal or knob moves this volume yet"), dontSendNotification);
        {
            const int id = 100 + roundToInt (def.pedalTopDb);
            if (topBox.indexOfItemId (id) >= 0) topBox.setSelectedId (id, dontSendNotification);
            else topBox.setText (tr ("Pedal up: +{pedalTopDb} dB", { { "pedalTopDb", String (def.pedalTopDb, 1) } }), dontSendNotification);
            topBox.setVisible (def.volumeCC > 0);
        }

        const auto names = engine.getAudioOutputChannelNames();
        channelsBox.clear (dontSendNotification);
        for (int c = 0; c < names.size(); ++c)
            channelsBox.addItem (channelText (names, c, false), 1000 + c);
        for (int c = 0; c + 1 < names.size(); ++c)
            channelsBox.addItem (channelText (names, c, true), 2000 + c);
        const int want = def.right >= 0 ? 2000 + def.left : 1000 + def.left;
        if (channelsBox.indexOfItemId (want) >= 0) channelsBox.setSelectedId (want, dontSendNotification);
        else channelsBox.setText (tr ("{channels} (not open: see Audio...)", { { "channels", String (def.left + 1) + (def.right >= 0 ? "+" + String (def.right + 1) : String()) } }), dontSendNotification);

        chain.rebuild (def.chain.effects, Engine::outputAddress (s), 0);
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto left = r.removeFromLeft (200);
        auto buttons = left.removeFromBottom (26);
        addBtn.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
        removeBtn.setBounds (buttons.reduced (2, 0));
        left.removeFromBottom (6);
        list.setBounds (left);
        r.removeFromLeft (12);

        nameLabel.setBounds (r.removeFromTop (16));
        nameEditor.setBounds (r.removeFromTop (24)); r.removeFromTop (8);
        channelsLabel.setBounds (r.removeFromTop (16));
        channelsBox.setBounds (r.removeFromTop (24)); r.removeFromTop (2);
        if (sharedLabel.getText().isNotEmpty()) sharedLabel.setBounds (r.removeFromTop (32)); else sharedLabel.setBounds ({});
        r.removeFromTop (6);
        volumeLabel.setBounds (r.removeFromTop (16));
        auto vr = r.removeFromTop (24);
        volume.setBounds (vr.removeFromLeft (jmax (120, vr.getWidth() - 450))); vr.removeFromLeft (8);
        learnBtn.setBounds (vr.removeFromLeft (90)); vr.removeFromLeft (8);
        if (topBox.isVisible()) { topBox.setBounds (vr.removeFromRight (150)); vr.removeFromRight (8); }
        ccLabel.setBounds (vr);
        r.removeFromTop (8);
        auto mr = r.removeFromTop (24);
        monitorToggle.setBounds (mr.removeFromLeft (330)); mr.removeFromLeft (8);
        mixBtn.setBounds (mr.removeFromLeft (90));
        r.removeFromTop (12);
        chainLabel.setBounds (r.removeFromTop (20));
        chain.setBounds (r.removeFromTop (chain.preferredHeight()));
    }

    // ListBoxModel
    int getNumRows() override { return (int) engine.getSetup().outputs.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int, bool selected) override
    {
        const auto& outs = engine.getSetup().outputs;
        if (row < 0 || row >= (int) outs.size()) return;
        const auto& d = outs[(size_t) row];
        g.fillAll (selected ? perf::theme::selected : bgRow);
        g.setColour (Colours::white);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText (d.name, 8, 3, w - 16, 18, Justification::centredLeft, true);
        g.setFont (FontOptions (12.0f));
        g.setColour (textDim);
        int users = 0;
        for (auto& in : engine.getSetup().inputs) if (in.output == row) ++users;
        if (! engine.getSetup().outputsSharing (row).empty()) g.setColour (amber);
        g.drawText (outputKind (engine.getSetup(), row) + ", " + outputChannels (engine.getSetup(), row) + ", "
                    + (d.monitor && row > 0 ? String() : trn (users, "{n} input", "{n} inputs") + ", ") + trn ((int) d.chain.effects.size(), "{n} effect", "{n} effects"),
                    8, 21, w - 12, 16, Justification::centredLeft, true);
    }
    void selectedRowsChanged (int) override { refresh(); }

private:
    // Engine::Listener
    // Deferred, as MainComponent defers: a chain row's button may be the one asking.
    void outputsChanged() override { MessageManager::callAsync ([self = SafePointer<OutputsComponent> (this)] { if (self != nullptr) self->refresh(); }); }
    void setupChanged() override { refresh(); }

    Engine& engine;
    MainComponent& owner;
    ListBox list;
    TextButton addBtn { tr ("+ Add") }, removeBtn { tr ("- Remove") };
    Label nameLabel { {}, tr ("Name") }, channelsLabel { {}, tr ("Interface channels") }, volumeLabel { {}, tr ("Master volume") },
          sharedLabel, ccLabel, chainLabel { {}, tr ("MASTER EFFECTS  (on everything that lands on this output)") };
    TextEditor nameEditor;
    ComboBox channelsBox;
    LearnSlider volume;
    TextButton learnBtn { tr ("Learn...") };
    ComboBox topBox;
    ToggleButton monitorToggle { tr ("A monitor mix (in-ears): it hears every input") };
    TextButton mixBtn { tr ("Open this mix") };
    EffectChainComponent chain;
};

//==============================================================================
/** The tuner for an audio input: the note, how far off it is, and the sound
    silenced while it listens if wanted. Listens only while it is open. */
class TunerComponent : public Component,
                       private Timer
{
public:
    TunerComponent (Engine& e, int inputIndex) : engine (e), input (inputIndex)
    {
        addAndMakeVisible (mute);
        mute.setButtonText (tr ("Silence the sound while tuning"));
        mute.setToggleState (engine.isTunerMuting(), dontSendNotification);
        mute.setTooltip (tr ("Nobody hears you tune: the input's sound is silent while this window is open"));
        mute.onClick = [this] { engine.setTuner (input, mute.getToggleState()); };
        engine.setTuner (input, mute.getToggleState());
        startTimerHz (12);
    }
    ~TunerComponent() override { engine.setTuner (-1, mute.getToggleState()); }

    void paint (Graphics& g) override
    {
        g.fillAll (bgPanel);
        auto r = getLocalBounds().reduced (16);
        r.removeFromBottom (30);
        const bool have = shown.midiNote >= 0;
        const bool inTune = have && std::abs (cents) < 3.0f;
        const auto colour = ! have ? textDim : inTune ? Colours::limegreen : Colours::orange;

        auto top = r.removeFromTop (r.getHeight() / 2);
        g.setColour (colour);
        g.setFont (FontOptions (72.0f, Font::bold));
        g.drawText (have ? shown.name() : String ("-"), top, Justification::centred);

        // The scale: flat to the left, sharp to the right, the needle where the note is.
        auto scale = r.removeFromTop (40).reduced (10, 0);
        g.setColour (textDim);
        for (int c = -50; c <= 50; c += 10)
        {
            const float x = scale.getX() + scale.getWidth() * (c + 50) / 100.0f;
            g.drawVerticalLine ((int) x, (float) scale.getY() + (c == 0 ? 0.0f : 10.0f), (float) scale.getBottom() - (c == 0 ? 0.0f : 10.0f));
        }
        if (have)
        {
            const float x = scale.getX() + scale.getWidth() * (jlimit (-50.0f, 50.0f, cents) + 50.0f) / 100.0f;
            g.setColour (colour);
            g.fillRect (Rectangle<float> (x - 3.0f, (float) scale.getY(), 6.0f, (float) scale.getHeight()));
        }
        g.setColour (textDim);
        g.setFont (FontOptions (13.0f));
        auto words = r.removeFromTop (24);
        g.drawText (tr ("flat"), words.removeFromLeft (60), Justification::centredLeft);
        g.drawText (tr ("sharp"), words.removeFromRight (60), Justification::centredRight);
        g.drawText (have ? tr ("{cents} cents   {hz} Hz", { { "cents", String (roundToInt (cents) > 0 ? "+" : "") + String (roundToInt (cents)) }, { "hz", String (shown.hz, 1) } })
                         : String (tr ("Play one string or note")), words, Justification::centred);
    }

    void resized() override
    {
        mute.setBounds (getLocalBounds().reduced (16).removeFromBottom (24));
    }

private:
    void timerCallback() override
    {
        const auto now = engine.readTuner();
        if (now.midiNote < 0)
        {
            // Hold the last note a moment as a string dies away, then let go.
            if (++quiet > 6) { shown = {}; repaint(); }
            return;
        }
        quiet = 0;
        // Steady: a new note shows at once, the same note's cents settle.
        cents = (now.midiNote == shown.midiNote) ? cents + 0.35f * (now.cents - cents) : now.cents;
        shown = now;
        repaint();
    }

    Engine& engine;
    int input;
    ToggleButton mute;
    Tuner::Reading shown;
    float cents = 0.0f;
    int quiet = 0;
};

//==============================================================================
/** The send effects: a reverb or delay the whole setup shares. Each sound
    sends to it at its own level (under its effects); the plugins load once,
    so changing sounds loads nothing and the tail rings on. */
/** The name of a send made for this effect: the plugin's own, so it is plain
    what is on it; numbered where another send has that one already. */
static String sendTitle (const PluginDescription& plugin, const Setup& setup, int except = -1)
{
    const auto taken = [&] (const String& title)
    {
        for (int k = 0; k < (int) setup.sends.size(); ++k)
            if (k != except && setup.sends[(size_t) k].name == title) return true;
        return false;
    };
    String title = plugin.name;
    for (int n = 2; taken (title); ++n) title = plugin.name + " " + String (n);
    return title;
}

/** A name StageRig gave a send, not the player: an effect's, or one from when
    sends were made empty and called "Reverb", whatever went there, if anything did. */
static bool isUnchosenSendName (Engine& engine, const String& name)
{
    for (const auto& d : engine.getPluginHost().getKnownPlugins().getTypes())
        if (! d.isInstrument && SendDef::isNamedAfter (name, d.name)) return true;
    if (name == "Reverb" || name == "Delay" || name == "Chorus") return true;       // what older versions called them
    for (int n = 1; n <= Setup::maxSends; ++n)
        if (name == "Send " + String (n) || name == "Shared effect " + String (n) || name == tr ("Shared effect {n}", { { "n", String (n) } })) return true;
    return false;
}

/** A send gets its first effect: a name nobody chose becomes the effect's. */
static void nameSendByEffect (Engine& engine, int send, const String& title)
{
    const auto& name = engine.getSetup().sends[(size_t) send].name;
    if (isUnchosenSendName (engine, name) && title.isNotEmpty()) engine.setSendName (send, title);
}

static bool sendIsEmpty (const Setup& setup, int send)
{
    return send >= 0 && send < (int) setup.sends.size() && setup.sends[(size_t) send].chain.effects.empty();
}

/** The sends with an effect on them: the ones a channel or a sound can feed. An empty one is only on the mixer's own strip. */
static std::vector<int> sendsWithEffect (const Setup& setup)
{
    std::vector<int> all;
    for (int k = 0; k < (int) setup.sends.size(); ++k) if (! sendIsEmpty (setup, k)) all.push_back (k);
    return all;
}

/** An empty send to put the next effect on, or -1: make one. */
static int firstEmptySend (const Setup& setup)
{
    for (int k = 0; k < (int) setup.sends.size(); ++k) if (sendIsEmpty (setup, k)) return k;
    return -1;
}

/** What a send effect needs to be heard, done as an effect goes onto it.
    The plugin is set all wet: left as it loads, it passes the sound on as
    well, and the send only made the sound louder. And when it is the
    send's first effect and nothing sends there yet, the sound in play
    does, at a level that is heard: left at "none", the reverb just added
    made no difference at all and looked broken. Only as the effect goes
    in: a send nobody uses is not switched on again each time its window
    opens. `seen`: how many effects it had when last looked at. */
static void sendGotEffects (Engine& engine, MainComponent& owner, int send, int& seen)
{
    const auto& setup = engine.getSetup();
    if (send < 0 || send >= (int) setup.sends.size()) return;
    const int before = seen, count = (int) setup.sends[(size_t) send].chain.effects.size();
    seen = count;
    if (count <= before) return;
    if (before == 0)
    {
        nameSendByEffect (engine, send, sendTitle (setup.sends[(size_t) send].chain.effects.front().plugin, setup, send));
        engine.sendsWereChanged();
    }
    bool used = false;
    for (auto& in : setup.inputs)
    {
        used = used || in.channelSend (send).isUsed();
        for (auto& pd : in.programs) used = used || pd.sendLevel (send).isUsed();
    }
    const int input = owner.getSelectedInput();
    const bool sendFrom = before == 0 && ! used && input >= 0 && input < (int) setup.inputs.size() && ! setup.inputs[(size_t) input].isTrack();
    owner.setAllWetOnceLoaded (send, count - 1, sendFrom ? input : -1, sendFrom ? setup.inputs[(size_t) input].currentProgram : -1);
}

class SendsComponent : public Component,
                       private ListBoxModel,
                       private Engine::Listener
{
public:
    SendsComponent (Engine& e, MainComponent& o, int select) : engine (e), owner (o), chain (e, o, -1)
    {
        for (auto& sd : engine.getSetup().sends) effectsSeen.push_back ((int) sd.chain.effects.size());
        engine.addListener (this);
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (40);
        list.setColour (ListBox::backgroundColourId, bgPanel);

        addAndMakeVisible (addBtn);
        addAndMakeVisible (removeBtn);
        addBtn.setTooltip (tr ("Add a shared effect: a reverb or a delay that every sound can use"));
        removeBtn.setTooltip (tr ("Remove this shared effect; every sound forgets its level for it"));
        addBtn.onClick = [this]
        {
            owner.pickSendEffect (addBtn, -1, [self = SafePointer<SendsComponent> (this)] (int k)
            {
                if (self == nullptr) return;
                self->list.updateContent();
                self->list.selectRow (k);
            });
        };
        removeBtn.onClick = [this]
        {
            const int sel = list.getSelectedRow();
            if (sel < 0 || sel >= (int) engine.getSetup().sends.size()) return;
            confirm (tr ("Remove shared effect"), tr ("Remove \"{name}\"?\n\nEvery sound and input forgets how much of it they used. There is no undo.", { { "name", engine.getSetup().sends[(size_t) sel].name } }), tr ("Remove"),
                     [this, sel] { engine.removeSend (sel); if (sel < (int) effectsSeen.size()) effectsSeen.erase (effectsSeen.begin() + sel); owner.markDirty(); list.updateContent(); list.selectRow (jmax (0, sel - 1)); refresh(); });
        };

        addAndMakeVisible (nameEditor);
        nameEditor.onTextChange = [this] { if (int s = list.getSelectedRow(); s >= 0) { engine.setSendName (s, nameEditor.getText()); owner.markDirty(); list.repaintRow (s); } };

        addAndMakeVisible (outputBox);
        outputBox.setTooltip (tr ("Which output this effect plays on, ahead of that output's master effects"));
        outputBox.onChange = [this] { if (int s = list.getSelectedRow(); s >= 0 && outputBox.getSelectedId() > 0) { engine.setSendOutput (s, outputBox.getSelectedId() - 1); owner.markDirty(); } };

        addAndMakeVisible (level);
        level.setRange (-60.0, 12.0, 0.5);
        level.setScrollWheelEnabled (false);
        level.setSliderStyle (Slider::LinearBar);
        level.setTextValueSuffix (tr (" dB"));
        level.setDoubleClickReturnValue (true, 0.0);
        level.setTooltip (tr ("How loud this effect is, for every sound. Double-click for 0 dB."));
        level.onValueChange = [this] { if (int s = list.getSelectedRow(); s >= 0) { engine.setSendReturnDb (s, (float) level.getValue()); owner.markDirty(); } };

        for (auto* l : { &nameLabel, &outputLabel, &levelLabel, &about })
        {
            addAndMakeVisible (l);
            l->setColour (Label::textColourId, textDim);
            l->setFont (FontOptions (12.0f));
        }
        about.setJustificationType (Justification::topLeft);
        about.setText (tr ("Each sound takes as much of it as it wants: under the sound's effects, SHARED EFFECTS. The plugin loads once, so changing sounds loads nothing and what it is playing rings on."), dontSendNotification);
        addAndMakeVisible (chainLabel);
        chainLabel.setFont (FontOptions (13.0f, Font::bold));
        chainLabel.setColour (Label::textColourId, perf::theme::heading);

        addAndMakeVisible (chain);
        chain.address = [this] { return std::make_pair (Engine::sendAddress (list.getSelectedRow()), 0); };

        list.updateContent();
        list.selectRow (jlimit (0, jmax (0, (int) engine.getSetup().sends.size() - 1), select));
        refresh();
    }
    ~SendsComponent() override { engine.removeListener (this); }

    void refresh()
    {
        list.updateContent();
        list.repaint();
        const auto& all = engine.getSetup().sends;
        startSendingToNew();
        const int s = list.getSelectedRow();
        const bool valid = s >= 0 && s < (int) all.size();
        for (auto* c : std::initializer_list<Component*> { &nameEditor, &outputBox, &level, &chain, &removeBtn })
            c->setEnabled (valid);
        addBtn.setEnabled ((int) all.size() < Setup::maxSends);
        chain.setVisible (valid);
        if (! valid)
        {
            nameEditor.setText ({}, dontSendNotification);
            outputBox.clear (dontSendNotification);
            chainLabel.setText (tr ("No shared effects yet: + Add makes one."), dontSendNotification);
            return;
        }
        const auto& def = all[(size_t) s];
        if (nameEditor.getText() != def.name) nameEditor.setText (def.name, dontSendNotification);
        level.setValue (def.returnDb, dontSendNotification);
        outputBox.clear (dontSendNotification);
        for (int o = 0; o < (int) engine.getSetup().outputs.size(); ++o)
            outputBox.addItem (engine.getSetup().outputs[(size_t) o].name, o + 1);
        outputBox.setSelectedId (def.output + 1, dontSendNotification);
        chainLabel.setText (def.chain.effects.empty() ? tr ("EMPTY: CHOOSE AN EFFECT  (until then no sound can use it)")
                                                          : tr ("THE EFFECT ITSELF  (StageRig sets it all wet where it can)"), dontSendNotification);
        chain.rebuild (def.chain.effects, Engine::sendAddress (s), 0);
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto left = r.removeFromLeft (200);
        auto buttons = left.removeFromBottom (26);
        addBtn.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
        removeBtn.setBounds (buttons.reduced (2, 0));
        left.removeFromBottom (6);
        list.setBounds (left);
        r.removeFromLeft (12);

        about.setBounds (r.removeFromTop (34)); r.removeFromTop (4);
        nameLabel.setBounds (r.removeFromTop (16));
        nameEditor.setBounds (r.removeFromTop (24)); r.removeFromTop (8);
        outputLabel.setBounds (r.removeFromTop (16));
        outputBox.setBounds (r.removeFromTop (24)); r.removeFromTop (8);
        levelLabel.setBounds (r.removeFromTop (16));
        level.setBounds (r.removeFromTop (24)); r.removeFromTop (12);
        chainLabel.setBounds (r.removeFromTop (20));
        chain.setBounds (r.removeFromTop (jmax (30, chain.preferredHeight())));
    }

    // ListBoxModel
    int getNumRows() override { return (int) engine.getSetup().sends.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int, bool selected) override
    {
        const auto& all = engine.getSetup().sends;
        if (row < 0 || row >= (int) all.size()) return;
        const auto& d = all[(size_t) row];
        g.fillAll (selected ? perf::theme::selected : bgRow);
        g.setColour (Colours::white);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText (d.name, 8, 3, w - 16, 18, Justification::centredLeft, true);
        g.setFont (FontOptions (12.0f));
        g.setColour (textDim);
        int users = 0;
        for (auto& in : engine.getSetup().inputs)
            for (auto& pd : in.programs) if (pd.sendLevel (row).isUsed()) ++users;
        if (d.chain.effects.empty()) { g.drawText (tr ("Empty: choose an effect"), 8, 21, w - 12, 16, Justification::centredLeft, true); return; }
        g.drawText (trn ((int) d.chain.effects.size(), "{n} effect", "{n} effects") + ", "
                    + trn (users, "{n} sound uses it", "{n} sounds use it"), 8, 21, w - 12, 16, Justification::centredLeft, true);
    }
    void selectedRowsChanged (int) override { refresh(); }

private:
    // Deferred, as the Outputs window does: a chain row's button may be the one asking.
    void sendsChanged() override { MessageManager::callAsync ([self = SafePointer<SendsComponent> (this)] { if (self != nullptr) self->refresh(); }); }
    void setupChanged() override { refresh(); }
    void outputsChanged() override { refresh(); }

    void startSendingToNew()
    {
        const auto& setup = engine.getSetup();
        if (effectsSeen.size() > setup.sends.size()) effectsSeen.resize (setup.sends.size());
        for (int k = 0; k < (int) setup.sends.size(); ++k)
        {
            if ((size_t) k >= effectsSeen.size()) effectsSeen.push_back ((int) setup.sends[(size_t) k].chain.effects.size());      // made with its effect on it, and seen to there
            sendGotEffects (engine, owner, k, effectsSeen[(size_t) k]);
        }
    }
    std::vector<int> effectsSeen;      // how many effects each send had when last looked at; one made since comes with its own

    Engine& engine;
    MainComponent& owner;
    ListBox list;
    TextButton addBtn { tr ("+ Add") }, removeBtn { tr ("- Remove") };
    Label nameLabel { {}, tr ("Name") }, outputLabel { {}, tr ("Plays on") }, levelLabel { {}, tr ("Level") }, about, chainLabel;
    TextEditor nameEditor;
    ComboBox outputBox;
    Slider level;
    EffectChainComponent chain;
};

//==============================================================================
/** What an empty setup shows where its instruments will be: the three things
    between it and a first sound, each with the button that does it and a tick
    once it is done. Gone as soon as there is a sound. */
class FirstSteps : public Component, private Timer
{
public:
    std::function<void()> onAudio, onFindKeyboard, onKeys, onSound, onDemo;

    explicit FirstSteps (Engine& e) : engine (e)
    {
        for (auto* l : { &title, &sayAudio, &sayKeyboard, &saySound })
        {
            addAndMakeVisible (l);
            l->setColour (Label::textColourId, text);
            l->setMinimumHorizontalScale (0.75f);
        }
        title.setFont (FontOptions (17.0f, Font::bold));
        saySound.setText (tr ("Pick a sound to play. You can change it, or add more to it, at any time."), dontSendNotification);
        for (auto* b : { &audio, &find, &keys, &sound, &demo }) addAndMakeVisible (b);
        sound.setColour (TextButton::buttonColourId, accentDim);
        audio.onClick = [this] { if (onAudio) onAudio(); };
        find.onClick  = [this] { if (onFindKeyboard) onFindKeyboard(); };
        keys.onClick  = [this] { if (onKeys) onKeys(); };
        sound.onClick = [this] { if (onSound) onSound(); };
        demo.onClick  = [this] { if (onDemo) onDemo(); };
    }

    /** The input the keyboard step is about. */
    void setInput (int i) { input = i; look(); }

    void visibilityChanged() override { if (isVisible()) { look(); startTimer (700); } else stopTimer(); }

    void paint (Graphics& g) override
    {
        const bool done[] { audioDone, keyboardDone, false };
        for (int i = 0; i < 3; ++i)
        {
            auto c = rows[i].withWidth (26).withSizeKeepingCentre (26, 26).toFloat();
            g.setColour (done[i] ? accent : border);
            if (done[i]) g.fillEllipse (c); else g.drawEllipse (c.reduced (1.0f), 1.5f);
            g.setColour (done[i] ? Colours::white : text);
            if (done[i])
            {
                Path tick; tick.startNewSubPath (c.getX() + 7.5f, c.getCentreY() + 0.5f); tick.lineTo (c.getX() + 11.5f, c.getCentreY() + 4.5f); tick.lineTo (c.getX() + 18.5f, c.getCentreY() - 4.5f);
                g.strokePath (tick, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            else { g.setFont (FontOptions (14.0f, Font::bold)); g.drawText (String (i + 1), c, Justification::centred); }
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().withSizeKeepingCentre (jmin (getWidth() - 16, 620), jmin (getHeight(), 250));
        title.setBounds (r.removeFromTop (30));
        const int rowHeight = jmin (56, (r.getHeight() - 30) / 3);
        const int buttons = 170;
        Label* says[] { &sayAudio, &sayKeyboard, &saySound };
        for (int i = 0; i < 3; ++i)
        {
            auto row = r.removeFromTop (rowHeight);
            rows[i] = row;
            row.removeFromLeft (34);
            auto b = row.removeFromRight (buttons).withSizeKeepingCentre (buttons, jmin (52, rowHeight - 4));
            row.removeFromRight (8);
            says[i]->setBounds (row);
            if (i == 1) { find.setBounds (b.removeFromTop (b.getHeight() / 2).reduced (0, 1)); keys.setBounds (b.reduced (0, 1)); }
            else (i == 0 ? audio : sound).setBounds (b.withSizeKeepingCentre (buttons, 28));
        }
        demo.setBounds (r.removeFromBottom (26).withSizeKeepingCentre (jmin (r.getWidth(), 260), 24));
    }

private:
    void timerCallback() override { look(); }

    void look()
    {
        auto* d = engine.getDeviceManager().getCurrentAudioDevice();
        const auto& inputs = engine.getSetup().inputs;
        const auto device = input >= 0 && input < (int) inputs.size() ? inputs[(size_t) input].midiDeviceName : String();
        const bool a = d != nullptr, k = device.isNotEmpty();
        const auto say = [] (Label& l, const String& s) { if (l.getText() != s) l.setText (s, dontSendNotification); };
        say (sayAudio, a ? tr ("Sound comes out of {device}.", { { "device", d->getName() } }) : tr ("Choose what the sound comes out of: your audio interface, or the computer itself."));
        say (sayKeyboard, k ? tr ("{device} plays this input.", { { "device", device } }) : tr ("Say which keyboard you play. None here? Play the keys on the screen."));
        if (a != audioDone || k != keyboardDone) { audioDone = a; keyboardDone = k; repaint(); }
    }

    Engine& engine;
    int input = -1;
    bool audioDone = false, keyboardDone = false;
    Rectangle<int> rows[3];
    Label title { {}, tr ("Three steps to your first sound") }, sayAudio, sayKeyboard, saySound;
    TextButton audio { tr ("Audio...") }, find { tr ("Find it: play a key...") }, keys { tr ("Keys on the screen") }, sound { tr ("Find a sound...") }, demo { tr ("Or look around the demo first") };
};

//==============================================================================
class SlotsPanel : public Component
{
public:
    static constexpr int slotHeaderHeight = 118;

    struct SlotRow : public Component
    {
        SlotRow (SlotsPanel& p, int idx) : panel (p), index (idx), midiChain (p.engine, p.owner, ProgramDef::midiChainOf (idx)), chain (p.engine, p.owner, idx)
        {
            addAndMakeVisible (enabled);
            enabled.setTooltip (tr ("On. Off silences this instrument but keeps it loaded"));
            addAndMakeVisible (icon);
            addAndMakeVisible (name);
            // A click on the row itself (its name, its icon, the space between) plays this instrument on the on-screen keyboard.
            name.setInterceptsMouseClicks (false, false);
            icon.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (gain);
            addAndMakeVisible (matchBtn);
            matchBtn.onClick = [this] { matchClicked(); };
            addAndMakeVisible (transpose);
            addAndMakeVisible (keyRange);
            addAndMakeVisible (outCh);
            addAndMakeVisible (inCh);
            addAndMakeVisible (pan);
            addAndMakeVisible (velRange);
            addAndMakeVisible (velCurve);
            addAndMakeVisible (curveBtn);
            curveBtn.setTooltip (tr ("Draw the velocity curve by points, or type them (0,0;60,60;100,85;127,100), or paste two columns from a spreadsheet"));
            addChildComponent (outputBox);
            addChildComponent (outputCap);
            addChildComponent (noAudioNote);
            noAudioNote.setColour (Label::textColourId, textDim);
            noAudioNote.setFont (FontOptions (12.5f, Font::italic));
            noAudioNote.setMinimumHorizontalScale (0.8f);
            noAudioNote.setText (tr ("Its sound goes from the device to your mixer. To bring it in here for effects, level and pan: "
                                 "Device... > Audio comes back on."), dontSendNotification);
            outputBox.setTooltip (tr ("Which output this instrument plays on. Normally its keyboard's. One of its own takes it there straight after its own effects, level and pan, past the sound's and the keyboard's effects (it still reaches the shared effects): the piano on 1-2 and the organ on 3-4 from one keyboard, for the sound desk to balance."));
            for (auto* c : { &gainCap, &transposeCap, &keysCap, &chCap, &inChCap, &panCap, &velCap, &curveCap, &outputCap })
            {
                addAndMakeVisible (c);
                c->setFont (FontOptions (10.5f, Font::bold));
                c->setColour (Label::textColourId, textDim);
                c->setJustificationType (Justification::bottomLeft);
                c->setBorderSize ({ 0, 3, 0, 0 });
            }
            gainCap.setText (tr ("LEVEL"), dontSendNotification);
            transposeCap.setText (tr ("TRANSPOSE"), dontSendNotification);
            chCap.setText (tr ("TO CHANNEL"), dontSendNotification);
            inChCap.setText (tr ("FROM CHANNEL"), dontSendNotification);
            panCap.setText (tr ("PAN"), dontSendNotification);
            curveCap.setText (tr ("VELOCITY CURVE"), dontSendNotification);
            outputCap.setText (tr ("TO OUTPUT"), dontSendNotification);

            pan.setRange (-1.0, 1.0, 0.01);
            pan.setScrollWheelEnabled (false);
            pan.setSliderStyle (Slider::LinearBar);
            pan.textFromValueFunction = [] (double v) { const int n = (int) std::lround (std::abs (v) * 100.0); return n == 0 ? String (tr ("centre")) : (v < 0 ? "L " : "R ") + String (n); };
            pan.valueFromTextFunction = [] (const String& t) { const double n = t.retainCharacters ("0123456789").getDoubleValue() / 100.0; return t.containsIgnoreCase ("L") ? -n : (t.containsIgnoreCase ("R") ? n : 0.0); };
            pan.setDoubleClickReturnValue (true, 0.0);
            pan.updateText();     // the bar's text box was filled before the formatter existed
            pan.setTooltip (tr ("Where this instrument sits left to right. Double-click for centre."));

            velRange.setRange (1, 127, 1);
            velRange.setScrollWheelEnabled (false);
            velRange.setMinAndMaxValues (1, 127, dontSendNotification);
            velRange.setPopupDisplayEnabled (true, false, this);
            velRange.setTooltip (tr ("Only notes played within this velocity range reach this instrument. Two instruments whose ranges meet switch sounds by how hard you play."));

            velCurve.setRange (-1.0, 1.0, 0.05);
            velCurve.setScrollWheelEnabled (false);
            velCurve.setSliderStyle (Slider::LinearBar);
            velCurve.textFromValueFunction = [this] (double v)
            {
                // With a drawn curve the middle is that curve, not linear, and a bend is on top of it.
                const int n = (int) std::lround (std::abs (v) * 100.0);
                const String bend = v > 0 ? tr ("+{n} % louder", { { "n", String (n) } }) : tr ("{n} % softer", { { "n", String (n) } });
                if (curveDrawn) return n == 0 ? tr ("drawn curve") : tr ("drawn curve, {bend}", { { "bend", bend } });
                return n == 0 ? tr ("linear") : bend;
            };
            velCurve.valueFromTextFunction = [] (const String& t) { const double n = (t.containsChar (',') ? t.fromFirstOccurrenceOf (",", false, false) : t).retainCharacters ("0123456789").getDoubleValue() / 100.0; return t.containsIgnoreCase ("soft") || t.containsIgnoreCase (tr ("{n} % softer").fromLastOccurrenceOf ("%", false, false).trim()) || t.startsWith ("-") ? -n : n; };
            velCurve.setDoubleClickReturnValue (true, 0.0);
            velCurve.updateText();     // the bar's text box was filled before the formatter existed
            velCurve.setTooltip (tr ("Reshapes incoming velocities: louder makes soft playing come out stronger (for a stiff keyboard or a quiet library), softer does the opposite. Double-click for linear."));
            addAndMakeVisible (guiBtn);
            addAndMakeVisible (knobsBtn);
            knobsBtn.setTooltip (tr ("What the keyboard's eight knobs turn on this plugin, the same on any keyboard and in every sound with it"));
            knobsBtn.onClick = [this] { panel.owner.showKnobsFor (index); };
            addChildComponent (soundsBtn);
            soundsBtn.setTooltip (tr ("This plugin's presets: try them while you play, and keep one in this sound"));
            soundsBtn.onClick = [this] { panel.owner.showSoundsFor (index); };
            addAndMakeVisible (removeBtn);
            removeBtn.setTooltip (tr ("Remove this instrument from the sound"));
            addAndMakeVisible (midiChain);
            addAndMakeVisible (chain);

            name.setFont (FontOptions (14.0f, Font::bold));
            name.setColour (Label::textColourId, Colours::white);

            gain.setRange (-60.0, 12.0, 0.1);
            gain.setScrollWheelEnabled (false);
            gain.setSliderStyle (Slider::LinearBar);
            gain.setTextValueSuffix (tr (" dB"));
            gain.setDoubleClickReturnValue (true, 0.0);
            gain.setTooltip (tr ("Level of this instrument, after its effects. Drag, or double-click for 0 dB. Right-click: Learn a knob or pedal for it."));
            gain.onLearn = [this] { panel.owner.learnSlotLevel (panel.owner.getSelectedInput(), panel.owner.getEditedProgram(), index); };

            transpose.setRange (-36, 36, 1);
            transpose.setScrollWheelEnabled (false);     // every bar: the wheel scrolls the list, and never moves a value by accident
            transpose.setSliderStyle (Slider::LinearBar);
            transpose.textFromValueFunction = [] (double v) { const int st = (int) v; return tr ("{st}{st2} st", { { "st", (st > 0 ? "+" : "") }, { "st2", String (st) } }); };
            transpose.valueFromTextFunction = [] (const String& t) { return (double) t.retainCharacters ("-0123456789").getIntValue(); };
            transpose.setDoubleClickReturnValue (true, 0.0);
            transpose.updateText();     // the bar's text box was filled before the formatter existed
            transpose.setTooltip (tr ("Shift incoming notes by this many semitones (+12 = one octave up). Double-click for none."));

            keyRange.setRange (0, 127, 1);
            keyRange.setScrollWheelEnabled (false);
            keyRange.setMinAndMaxValues (0, 127, dontSendNotification);
            keyRange.textFromValueFunction = [] (double v) { return noteName ((int) v); };
            keyRange.setPopupDisplayEnabled (true, false, this);
            keyRange.setTooltip (tr ("Which keys reach this instrument. Drag the two handles to make a split: notes outside the range do not play it."));

            outCh.addItem (tr ("Same channel"), 1);
            for (int c = 1; c <= 16; ++c) outCh.addItem (tr ("Channel {c}", { { "c", String (c) } }), c + 1);
            inCh.setTooltip (tr ("Which MIDI channels this instrument takes notes from. Normally all of them. Pick channels when one keyboard "
                             "sends its zones on different channels, or to give each part of a MIDI file its own sound."));
            outCh.setTooltip (tr ("Which MIDI channel the instrument itself is on. Normally the same channel the notes came in on. "
                              "Set one for a hardware synth, or a multitimbral plugin like Kontakt with a sound per channel."));

            auto& e = panel.engine;
            auto& o = panel.owner;
            enabled.onClick   = [this, &e, &o] { e.setSlotEnabled   (o.getSelectedInput(), o.getEditedProgram(), index, enabled.getToggleState()); o.markSlotEdited (o.getSelectedInput(), o.getEditedProgram()); };
            gain.onValueChange      = [this, &e, &o] { e.setSlotGainDb    (o.getSelectedInput(), o.getEditedProgram(), index, (float) gain.getValue()); o.markSlotEdited (o.getSelectedInput(), o.getEditedProgram()); };
            transpose.onValueChange = [this, &e, &o] { e.setSlotTranspose (o.getSelectedInput(), o.getEditedProgram(), index, (int) transpose.getValue()); o.markDirty(); };
            keyRange.onValueChange  = [this, &e, &o] { e.setSlotKeyRange (o.getSelectedInput(), o.getEditedProgram(), index, (int) keyRange.getMinValue(), (int) keyRange.getMaxValue());
                                                       updateKeyCaption(); o.markDirty(); };
            pan.onValueChange       = [this, &e, &o] { e.setSlotPan (o.getSelectedInput(), o.getEditedProgram(), index, (float) pan.getValue()); o.markDirty(); };
            velCurve.onValueChange  = [this, &e, &o] { e.setSlotVelocityCurve (o.getSelectedInput(), o.getEditedProgram(), index, (float) velCurve.getValue()); o.markDirty(); };
            curveBtn.onClick = [this, &e, &o]
            {
                auto editor = std::make_unique<VelocityCurveEditor> (e, o.getSelectedInput(), o.getEditedProgram(), index,
                    [self = SafePointer<Component> (this), this, &e, &o, in = o.getSelectedInput(), prog = o.getEditedProgram()]
                    {
                        o.markDirty();
                        if (self == nullptr) return;
                        if (const auto* d = e.programAt (in, prog); d != nullptr && index < (int) d->slots.size())
                            showCurveState (d->slots[(size_t) index]);
                    });
                CallOutBox::launchAsynchronously (std::move (editor), curveBtn.getScreenBounds(), nullptr);
            };
            velRange.onValueChange  = [this, &e, &o] { e.setSlotVelocityRange (o.getSelectedInput(), o.getEditedProgram(), index, (int) velRange.getMinValue(), (int) velRange.getMaxValue());
                                                       updateVelCaption(); o.markDirty(); };
            outCh.onChange    = [this, &e, &o] { e.setSlotOutChannel (o.getSelectedInput(), o.getEditedProgram(), index, outCh.getSelectedId() - 1); o.markDirty(); };
            outputBox.onChange = [this, &e, &o] { e.setSlotOutput (o.getSelectedInput(), o.getEditedProgram(), index, outputBox.getSelectedId() - 2); o.markDirty(); };
            inCh.onClick      = [this] { showListensToMenu(); };
            guiBtn.onClick    = [this, &e, &o] { if (external)    showExternalMenu();
                                                 else if (gm && alive) showGmSoundMenu();
                                                 else if (alive) o.openPluginEditor (o.getSelectedInput(), o.getEditedProgram(), index, -1);
                                                 else       e.reloadPlugin (o.getSelectedInput(), o.getEditedProgram(), index, -1); };
            removeBtn.onClick = [this, &e, &o]
            {
                const int in = o.getSelectedInput(), p = o.getEditedProgram(), s = index;
                if (slotDef.isShared())
                {
                    /* The row goes; the shared instrument stays for the other
                       sounds. When this was the last sound to play it, it is
                       asked whether it goes too: what was set up in its window
                       (the instruments on its channels) would go with it. */
                    const int k = slotDef.sharedIndex;
                    const auto name = slotDef.sharedName;
                    confirm (tr ("Remove instrument"), tr ("Remove {name} (shared) from this sound?\n\nThe other sounds that play it keep it.", { { "name", name } }), tr ("Remove"),
                             [&e, &o, in, p, s, k, name]
                             {
                                 e.removeSlot (in, p, s);
                                 if (k < 0 || e.getSetup().sharedUses (k) > 0) return;
                                 confirm (tr ("Remove shared instrument"), tr ("No sound plays {name} now.\n\nRemove it too? Everything set up in its window goes with it. Keep it, and it stays under + Add instrument... > Shared instrument for next time.", { { "name", name } }), tr ("Remove it"),
                                          [&e, &o, k] { e.removeSharedInstrument (k); o.markDirty(); });
                             });
                    return;
                }
                confirm (tr ("Remove instrument"), tr ("Remove {displayName} from this sound?\n\nIts settings and effects go with it. There is no undo.", { { "displayName", slotDef.displayName() } }), tr ("Remove"),
                         [&e, in, p, s] { e.removeSlot (in, p, s); });
            };
        }

        void update (const SlotDef& saved, bool loaded, bool loading, const String& error, int inputIndex, int program)
        {
            SlotDef def = saved;
            if (panel.engine.editIsForThePart (inputIndex, program))   // what the part has it on
            {
                def.enabled = panel.engine.slotEnabledNow (inputIndex, program, index);
                def.gainDb  = panel.engine.slotGainDbNow  (inputIndex, program, index);
            }
            alive = loaded;
            guiBtn.setVisible (true);
            enabled.setToggleState (def.enabled, dontSendNotification);
            external = def.isExternal();
            gm = def.isGm();
            inputSlot = def.isInput();
            shared = def.isShared();
            const auto& sharedDefs = panel.engine.getSetup().shared;
            const SlotDef* sharedSlot = shared && def.sharedIndex >= 0 && def.sharedIndex < (int) sharedDefs.size() && ! sharedDefs[(size_t) def.sharedIndex].slots.empty()
                                          ? &sharedDefs[(size_t) def.sharedIndex].slots[0] : nullptr;
            PluginDescription forIcon = sharedSlot != nullptr ? sharedSlot->plugin : def.plugin;
            if (external)  { forIcon = {}; forIcon.name = def.midiOutName; forIcon.pluginFormatName = "MIDI"; }   // a badge with the port's initials
            if (gm)        { forIcon = {}; forIcon.name = "General MIDI"; forIcon.pluginFormatName = "GM"; }
            if (inputSlot) { forIcon = {}; forIcon.name = def.targetInputName; forIcon.pluginFormatName = "Keys"; }
            icon.setImage (panel.engine.getPluginHost().getIcons().get (forIcon, 48), RectanglePlacement::centred);
            icon.setAlpha (def.enabled ? 1.0f : 0.45f);
            if (external)
            {
                String what = tr ("{midiOutName}  [MIDI device", { { "midiOutName", def.midiOutName } });
                if (def.patch >= 0) what << tr (", patch ") << (def.patch + 1);
                what << (def.returnLeft >= 0 ? tr (", audio in {returnLeft}{returnRight}", { { "returnLeft", String (def.returnLeft + 1) }, { "returnRight", (def.returnRight >= 0 ? "+" + String (def.returnRight + 1) : String()) } }) : String()) << "]";
                name.setText (what, dontSendNotification);
                name.setColour (Label::textColourId, loaded ? Colours::white : Colours::orangered);
                name.setTooltip (loaded ? tr ("A MIDI device (hardware synth, module, lights) played through this MIDI port") : error);
            }
            else if (gm)
            {
                name.setText (tr ("General MIDI player: {sound}", { { "sound", gmSoundName (def) } })
                                  + (def.gmSoundfont.isNotEmpty() ? "  [" + File (def.gmSoundfont).getFileNameWithoutExtension() + "]" : String())
                                  + (loading ? "   " + tr ("loading...") : String()), dontSendNotification);
                name.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : (loading ? textDim : Colours::white));
                name.setTooltip (error.isNotEmpty() ? error : tr ("The built-in General MIDI player: the standard 128 sounds and drum kits. Presets... picks the one this plays; "
                                                             "\"As the notes say\" lets the program changes in the notes choose, which is how a MIDI file's parts work (each part's sound is then set in the song's window (Parts and backing track...))."));
            }
            else if (shared)
            {
                const int uses = def.sharedIndex >= 0 ? panel.engine.getSetup().sharedUses (def.sharedIndex) : 0;
                name.setText (tr ("{name}  [shared, channel {channel}]", { { "name", def.sharedName }, { "channel", String (jmax (1, def.outChannel)) } }) + (loading ? "   " + tr ("loading...") : String()), dontSendNotification);
                name.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : (loading ? textDim : Colours::white));
                name.setTooltip (error.isNotEmpty() ? error
                                 : tr ("One {name} for the whole setup: this sound plays it on channel {channel}, and {others}. "
                                       "It is loaded once, so changing sounds loads nothing. Window opens it: what is on each channel is set there.",
                                       { { "name", sharedSlot != nullptr ? sharedSlot->plugin.name : tr ("plugin") }, { "channel", String (jmax (1, def.outChannel)) },
                                         { "others", uses > 1 ? trn (uses - 1, "{n} other instrument row plays it too", "{n} other instrument rows play it too") : tr ("no other sound plays it yet") } }));
            }
            else if (inputSlot)
            {
                name.setText (def.targetProgram >= 0 ? tr ("{targetInputName}: {targetProgramName}  [that keyboard's sound {paddedLeft}]", { { "targetInputName", def.targetInputName }, { "targetProgramName", def.targetProgramName }, { "paddedLeft", String (def.targetProgram).paddedLeft ('0', 3) } })
                                                     : tr ("{targetInputName}'s sounds  [whatever that keyboard is playing]", { { "targetInputName", def.targetInputName } }), dontSendNotification);
                name.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : Colours::white);
                name.setTooltip (error.isNotEmpty() ? error : def.targetProgram >= 0 ? tr ("The notes this gets are played by that sound of that keyboard, whatever the keyboard itself is on: a layer from another keyboard, or a MIDI file part.")
                                                                                      : tr ("The notes this gets are played by whatever that keyboard is playing right now: a layer from another keyboard, or a MIDI file part."));
            }
            else
            {
                name.setText (def.plugin.name + (def.soundName.isNotEmpty() ? ": " + def.soundName : String())
                              + "  [" + def.plugin.pluginFormatName + "]" + (loading ? "   " + tr ("loading...") : String()), dontSendNotification);
                name.setColour (Label::textColourId, error.isNotEmpty() ? Colours::orangered : (loading ? textDim : Colours::white));
                name.setTooltip (error.isNotEmpty() ? error : tr ("File: {fileOrIdentifier}", { { "fileOrIdentifier", def.plugin.fileOrIdentifier } }));
            }
            gain.setValue (def.gainDb, dontSendNotification);
            const String matched = def.matchDb == 0.0f ? tr ("as it comes") : tr (def.matchDb > 0.0f ? "turned up {db} dB" : "turned down {db} dB", { { "db", String (std::abs (def.matchDb), 1) } });
            matchBtn.setColour (TextButton::buttonColourId, def.matchDb != 0.0f ? accentDim : bgRaised);
            matchBtn.setTooltip (tr ("Brings this instrument to the same loudness as your other sounds, whatever its level here says: click, then play for a few seconds. Now: {matched}.", { { "matched", matched } }));
            transpose.setValue (def.transpose, dontSendNotification);
            keyRange.setMinAndMaxValues (def.lowKey, def.highKey, dontSendNotification);
            updateKeyCaption();
            pan.setValue (def.pan, dontSendNotification);
            velCurve.setValue (def.velocityCurve, dontSendNotification);
            showCurveState (def);
            velRange.setMinAndMaxValues (def.lowVelocity, def.highVelocity, dontSendNotification);
            updateVelCaption();
            outCh.setSelectedId (def.outChannel + 1, dontSendNotification);
            {
                /* The output: its keyboard's, or one of its own. Only worth a
                   column when there is more than one, and only for what makes
                   sound here (another keyboard's or a shared instrument's
                   sound is played, and placed, where that one is). */
                const auto& setup = panel.engine.getSetup();
                const bool want = setup.outputs.size() > 1 && ! inputSlot && ! shared && ! (external && def.returnLeft < 0);
                if (want)
                {
                    outputBox.clear (dontSendNotification);
                    const auto channels = [] (const OutputDef& od) { return String (od.left + 1) + (od.right >= 0 ? "+" + String (od.right + 1) : String()); };
                    const int kb = inputIndex >= 0 && inputIndex < (int) setup.inputs.size() ? setup.inputs[(size_t) inputIndex].output : 0;
                    if (kb >= 0 && kb < (int) setup.outputs.size())
                        outputBox.addItem (tr ("The keyboard's: {name}  ({kb})", { { "name", setup.outputs[(size_t) kb].name }, { "kb", channels (setup.outputs[(size_t) kb]) } }), 1);
                    else
                        outputBox.addItem (tr ("The keyboard's"), 1);
                    outputBox.addSeparator();
                    for (int k = 0; k < (int) setup.outputs.size(); ++k)
                        outputBox.addItem (setup.outputs[(size_t) k].name + "  (" + channels (setup.outputs[(size_t) k]) + ")", k + 2);
                    outputBox.setSelectedId (def.output >= 0 && def.output < (int) setup.outputs.size() ? def.output + 2 : 1, dontSendNotification);
                    outputBox.setColour (ComboBox::textColourId, def.output >= 0 ? Colours::white : textDim);
                }
                if (want != showsOutput)
                {
                    showsOutput = want;
                    outputBox.setVisible (want);
                    outputCap.setVisible (want);
                    resized();
                }
            }
            inCh.setButtonText (def.listensToText());
            // A keyboard's instruments rarely need the channel controls; they stay for the multi-channel cases.
            inCh.setColour (TextButton::textColourOffId, def.hearsAll() ? textDim : Colours::white);
            slotDef = def;
            if (external)
            {
                guiBtn.setButtonText (tr ("Device..."));
                guiBtn.setTooltip (tr ("MIDI port, patch recall and audio return"));
                guiBtn.setEnabled (true);
                guiBtn.setColour (TextButton::buttonColourId, getLookAndFeel().findColour (TextButton::buttonColourId));
            }
            else if (gm)
            {
                // Running, its button picks the sound; not running, it retries the soundfont.
                guiBtn.setButtonText (loading ? tr ("Loading") : loaded ? tr ("Presets...") : tr ("Retry"));
                guiBtn.setTooltip (loaded ? tr ("Pick the General MIDI sound this plays") : tr ("The player stopped: load it again"));
                guiBtn.setEnabled (! loading);
                guiBtn.setVisible (true);
                guiBtn.setColour (TextButton::buttonColourId, loaded || loading ? getLookAndFeel().findColour (TextButton::buttonColourId) : Colours::darkred);
            }
            else if (inputSlot)
                guiBtn.setVisible (false);
            else if (shared)
            {
                guiBtn.setButtonText (loading ? tr ("Loading") : loaded ? tr ("Window") : tr ("Reload"));
                guiBtn.setTooltip (loaded ? tr ("Open the shared instrument's window: the same one every sound that plays it opens") : tr ("It stopped: load it again"));
                guiBtn.setEnabled (! loading && sharedSlot != nullptr);
                guiBtn.setColour (TextButton::buttonColourId, loaded || loading ? getLookAndFeel().findColour (TextButton::buttonColourId) : Colours::darkred);
            }
            /* A shared instrument's level, pan and effects are its own, the
               same in every sound: set in its window, per channel. */
            for (auto* c : std::initializer_list<Component*> { &gain, &pan, &gainCap, &panCap }) c->setEnabled (! shared);
            gain.setTooltip (shared ? tr ("A shared instrument's level is set in its own window, for each channel") : tr ("Level of this instrument, after its effects. Drag, or double-click for 0 dB. Right-click: Learn a knob or pedal for it."));
            pan.setTooltip (shared ? tr ("A shared instrument's pan is set in its own window, for each channel") : tr ("Where this instrument sits left to right. Double-click for centre."));
            outCh.setItemEnabled (1, ! shared);         // a shared instrument is always played on a channel of its own
            /* A MIDI device's sound is StageRig's only once it comes back on interface inputs:
               till then level, pan and effects would do nothing, so they are not shown. */
            if (const bool none = external && def.returnLeft < 0; none != noAudio)
            {
                noAudio = none;
                for (auto* c : std::initializer_list<Component*> { &gain, &gainCap, &pan, &panCap })
                    c->setVisible (! none);
                noAudioNote.setVisible (none);
                resized();
            }
            matchBtn.setVisible (! noAudio && ! shared && ! inputSlot);
            chain.setNotesOnly (noAudio);
            chain.setVisible (! shared);
            knobsBtn.setVisible (def.isPlugin());
            soundsBtn.setVisible (def.isPlugin() && loaded);
            if (def.isPlugin())
            {
                guiBtn.setButtonText (loading ? tr ("Loading") : loaded ? tr ("Window") : tr ("Reload"));
                guiBtn.setTooltip (loaded ? tr ("Open the plugin's own window") : tr ("The plugin stopped: load it again"));
                guiBtn.setEnabled (! loading);
                // A sampled instrument its maker gave no controls has no window to open.
                if (auto* running = panel.engine.getPlugin (inputIndex, program, index); loaded && running != nullptr && ! running->hasEditor())
                {
                    guiBtn.setEnabled (false);
                    guiBtn.setTooltip (tr ("This instrument has no window of its own"));
                }
                guiBtn.setColour (TextButton::buttonColourId, loaded || loading ? getLookAndFeel().findColour (TextButton::buttonColourId) : Colours::darkred);
            }
            midiChain.rebuild (def.midiEffects, inputIndex, program);
            chain.rebuild (def.effects, inputIndex, program);
        }

        void mouseDown (const MouseEvent&) override { panel.owner.playInstrumentFromKeyboard (index); }

        int midiChainHeight() const { const int h = midiChain.preferredHeight(); return h > 0 ? h + 2 : 0; }
        int preferredHeight() const { return slotHeaderHeight + midiChainHeight() + (chain.isVisible() ? chain.preferredHeight() : 0) + (noAudio ? 22 : 0) + 4; }

        void updateVelCaption()
        {
            const int lo = (int) velRange.getMinValue(), hi = (int) velRange.getMaxValue();
            velCap.setText (tr ("VELOCITY") + "   " + (lo <= 1 && hi >= 127 ? tr ("all") : tr ("{low} to {high}", { { "low", String (lo) }, { "high", String (hi) } })), dontSendNotification);
        }

        void updateKeyCaption()
        {
            const int lo = (int) keyRange.getMinValue(), hi = (int) keyRange.getMaxValue();
            keysCap.setText (tr ("KEY RANGE") + "   " + (lo == 0 && hi == 127 ? tr ("all keys") : tr ("{low} to {high}", { { "low", noteName (lo) }, { "high", noteName (hi) } })), dontSendNotification);
        }

        void paint (Graphics& g) override
        {
            g.setColour (bgRow);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 1), 4.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            auto top = r.removeFromTop (24);
            enabled.setBounds (top.removeFromLeft (24));
            icon.setBounds (top.removeFromLeft (24).reduced (0, 1)); top.removeFromLeft (8);
            removeBtn.setBounds (top.removeFromRight (28));
            top.removeFromRight (4);
            guiBtn.setBounds (top.removeFromRight (64));
            if (knobsBtn.isVisible()) { top.removeFromRight (4); knobsBtn.setBounds (top.removeFromRight (roomFor (knobsBtn, 104, 18))); }
            if (soundsBtn.isVisible()) { top.removeFromRight (4); soundsBtn.setBounds (top.removeFromRight (76)); }
            name.setBounds (top);

            r.removeFromTop (2);
            auto caps = r.removeFromTop (14);
            auto bottom = r.removeFromTop (22);
            const int w = bottom.getWidth();
            auto column = [&] (int percent, Component& cap, Component& control)
            {
                const int cw = w * percent / 100;
                cap.setBounds (caps.removeFromLeft (cw).reduced (2, 0));
                control.setBounds (bottom.removeFromLeft (cw).reduced (2, 0));
            };
            if (noAudio)
            {
                // Notes only: what reaches the device, nothing about a sound that is not here.
                column (16, transposeCap, transpose);
                column (34, inChCap, inCh);
                chCap.setBounds (caps.removeFromLeft (w * 25 / 100).reduced (2, 0));
                outCh.setBounds (bottom.removeFromLeft (w * 25 / 100).reduced (2, 0));
            }
            else if (showsOutput)
            {
                column (16, gainCap, gain);
                { auto g = gain.getBounds(); matchBtn.setBounds (g.removeFromRight (48)); gain.setBounds (g.withTrimmedRight (2)); }
                column (10, panCap, pan);
                column (11, transposeCap, transpose);
                column (20, inChCap, inCh);
                column (17, chCap, outCh);
                outputCap.setBounds (caps.reduced (2, 0));
                outputBox.setBounds (bottom.reduced (2, 0));
            }
            else
            {
                column (20, gainCap, gain);
                { auto g = gain.getBounds(); matchBtn.setBounds (g.removeFromRight (48)); gain.setBounds (g.withTrimmedRight (2)); }
                column (12, panCap, pan);
                column (14, transposeCap, transpose);
                column (27, inChCap, inCh);
                chCap.setBounds (caps.reduced (2, 0));
                outCh.setBounds (bottom.reduced (2, 0));
            }

            r.removeFromTop (4);
            caps = r.removeFromTop (14);
            bottom = r.removeFromTop (22);
            column (38, keysCap, keyRange);
            column (36, velCap, velRange);
            curveCap.setBounds (caps.reduced (2, 0));
            curveBtn.setBounds (bottom.removeFromRight (62).reduced (2, 0));
            velCurve.setBounds (bottom.reduced (2, 0));

            // In signal order: the notes' MIDI chain, then (the sound, above) its effects.
            r.removeFromTop (6);
            if (const int mh = midiChainHeight(); mh > 0)
                midiChain.setBounds (r.removeFromTop (mh).withTrimmedLeft (24).withTrimmedBottom (2));
            if (noAudio) noAudioNote.setBounds (r.removeFromTop (20).withTrimmedLeft (24));
            chain.setBounds (r.withTrimmedLeft (24));
        }

        /** Match: at once when it is as it comes; one already matched can be matched again or put back. */
        void matchClicked()
        {
            auto& o = panel.owner;
            const int in = o.getSelectedInput(), prog = o.getEditedProgram();
            if (slotDef.matchDb == 0.0f || panel.engine.levelMatch().input >= 0) { o.matchLevel (in, prog, index); return; }
            PopupMenu m;
            m.addSectionHeader (tr (slotDef.matchDb > 0.0f ? "Turned up {db} dB to match your other sounds" : "Turned down {db} dB to match your other sounds", { { "db", String (std::abs (slotDef.matchDb), 1) } }));
            m.addItem (1, tr ("Match it again  (play for a few seconds)"));
            m.addItem (2, tr ("Leave it as it comes"));
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (matchBtn), [self = SafePointer<SlotRow> (this), &o, in, prog, index = index] (int r)
            {
                if (self == nullptr || r == 0) return;
                if (r == 1) { o.matchLevel (in, prog, index); return; }
                self->panel.engine.setSlotMatchDb (in, prog, index, 0.0f);
                o.markDirty();
                self->panel.refresh();
            });
        }

        /** The button says whether a curve is drawn; the bar bends it either way. */
        void showCurveState (const SlotDef& d)
        {
            const bool drawn = ! d.velocityPoints.empty();
            if (drawn != curveDrawn) { curveDrawn = drawn; velCurve.updateText(); }
            velCurve.setValue (d.velocityCurve, dontSendNotification);      // a first drawing takes in the bar's bend
            curveBtn.setButtonText (drawn ? tr ("Drawn") : tr ("Draw..."));
            curveBtn.setColour (TextButton::buttonColourId, drawn ? accentDim : bgRaised);
            velCurve.setTooltip ((drawn ? tr ("Bends the drawn curve ({points}) softer or harder, for a quick change.", { { "points", SlotDef::velocityPointsText (d.velocityPoints) } })
                                               : tr ("Reshapes incoming velocities: louder makes soft playing come out stronger (for a stiff keyboard or a quiet library), softer does the opposite."))
                                 + " " + (drawn ? tr ("Double-click for the drawn curve unbent.") : tr ("Double-click for linear.")));
        }

        /** Which channels this instrument plays: all, or any set of them. */
        void showListensToMenu()
        {
            PopupMenu m;
            m.addItem (1, tr ("All channels"), true, slotDef.hearsAll());
            m.addSeparator();
            for (int c = 1; c <= 16; ++c)
                m.addItem (1 + c, tr ("Channel {c}", { { "c", String (c) } }), true, ! slotDef.hearsAll() && slotDef.hears (c));
            m.addSeparator();
            m.addItem (100, tr ("Held by the sustain pedal"), true, slotDef.hearsPedal);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (inCh), [self = SafePointer<SlotRow> (this)] (int r)
            {
                if (r < 1 || self == nullptr) return;       // gone: the rows were rebuilt under the open menu
                auto& e = self->panel.engine;
                auto& o = self->panel.owner;
                if (r == 100)
                {
                    e.setSlotHearsPedal (o.getSelectedInput(), o.getEditedProgram(), self->index, ! self->slotDef.hearsPedal);
                    o.markDirty();
                    self->panel.refresh();
                    return;
                }
                int mask = self->slotDef.listensTo;
                if (r == 1) mask = SlotDef::kAllChannels;
                else
                {
                    const int bit = 1 << (r - 2);
                    // From "all", picking one channel means that one only; otherwise it toggles.
                    mask = self->slotDef.hearsAll() ? bit : (mask ^ bit);
                    if (mask == 0) mask = SlotDef::kAllChannels;
                }
                e.setSlotListensTo (o.getSelectedInput(), o.getEditedProgram(), self->index, mask);
                o.markDirty();
                self->panel.refresh();
            });
        }

        /** An external instrument's port, patch recall and audio return. */
        /** The General MIDI player's sound on the channels this slot takes
            notes from: one name when they agree, as a keyboard's do. */
        static String gmSoundName (const SlotDef& def) { return gmSlotSoundName (def); }

        /** Menu ids of the instruments: a code (GmSynth::instrumentCode) above this. */
        static constexpr int instrumentIds = 200000;

        /** Sound...: the General MIDI instrument for the channels this slot hears
            (a kit for channel 10), or back to the program changes in the notes. */
        void showGmSoundMenu()
        {
            const auto def = slotDef;
            int current = -2;
            for (int c = 1; c <= 16; ++c)
                if (def.hears (c) && c != 10) { current = def.gmChannels[(size_t) c - 1].program; break; }
            PopupMenu m;
            m.addItem (1, tr ("As the notes say  (program changes choose, as a MIDI file's do)"), true, current == -1);
            m.addSeparator();
            // This player's own soundfont names them, when it has one
            const File ownFont = def.gmSoundfont.isNotEmpty() && File::isAbsolutePath (def.gmSoundfont) && File (def.gmSoundfont).existsAsFile() ? File (def.gmSoundfont) : File();
            addGmInstrumentsToMenu (m, instrumentIds, current, ownFont);
            if (def.hears (10))
            {
                PopupMenu kits;
                addGmKitsToMenu (kits, 2000, def.gmChannels[9].program, ownFont);
                m.addSubMenu (tr ("Drum kit (channel 10)"), kits);
            }
            auto& e = panel.engine;
            auto& o = panel.owner;
            auto& p = panel;
            /* Which soundfont those sounds come from: the rig's usual one
               (Options), or one of this player's own. */
            const auto fonts = GmSynth::installedSoundfonts (o.getSettings().getFile().getParentDirectory());
            {
                const auto usual = GmSynth::findSoundfont (e.getGmSoundfont());
                const File own = def.gmSoundfont.isNotEmpty() ? File (def.gmSoundfont) : File();
                PopupMenu sf;
                sf.addItem (3000, tr ("The rig's usual one{fileNameWithoutExtension}", { { "fileNameWithoutExtension", (usual != File() ? "  (" + usual.getFileNameWithoutExtension() + ")" : String()) } }), true, own == File());
                sf.addSeparator();
                bool listed = false;
                for (int i = 0; i < fonts.size(); ++i)
                {
                    sf.addItem (3001 + i, fonts[i].getFileNameWithoutExtension(), true, fonts[i] == own);
                    listed = listed || fonts[i] == own;
                }
                if (own != File() && ! listed)
                    sf.addItem (-1, own.getFileNameWithoutExtension() + (own.existsAsFile() ? String() : String (tr ("  (not on this computer)"))), false, true);
                sf.addSeparator();
                sf.addItem (2999, tr ("Choose a file..."));
                m.addSeparator();
                m.addSubMenu (tr ("Soundfont") + "  (" + (own != File() ? own.getFileNameWithoutExtension() : tr ("the rig's usual one")) + ")", sf);
            }
            const int in = o.getSelectedInput(), prog = o.getEditedProgram(), slot = index;
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&guiBtn), [&e, &o, &p, in, prog, slot, def, fonts] (int r)
            {
                if (r < 1) return;
                if (r == 2999) { o.chooseSlotSoundfont (in, prog, slot); return; }
                if (r >= 3000 && r < instrumentIds)
                {
                    const File f = r == 3000 ? File() : fonts[r - 3001];
                    e.setGmSlotSoundfont (in, prog, slot, f);
                    o.showStatus (f == File() ? String (tr ("This General MIDI player uses the rig's usual soundfont again"))
                                              : tr ("This General MIDI player now plays {fileNameWithoutExtension}", { { "fileNameWithoutExtension", f.getFileNameWithoutExtension() } }));
                    o.markDirty();
                    p.refresh();
                    return;
                }
                for (int c = 1; c <= 16; ++c)
                {
                    if (! def.hears (c)) continue;
                    const bool kit = r >= 2000 && r < 2128;
                    if (kit && c != 10) continue;                     // a kit is channel 10's
                    if (r >= instrumentIds && c == 10) continue;      // an instrument is the others'
                    auto gc = def.gmChannels[(size_t) c - 1];
                    gc.program = r == 1 ? -1 : kit ? r - 2000 : r - instrumentIds;
                    e.setGmChannel (in, prog, slot, c, gc);
                }
                o.markDirty();
                p.refresh();          // last: it rebuilds the rows, this one included
            });
        }

        void showExternalMenu()
        {
            auto& e = panel.engine;
            auto& o = panel.owner;
            const int in = o.getSelectedInput(), prog = o.getEditedProgram();
            const auto ports = midiOutputPorts();
            const auto inputs = e.getAudioInputChannelNames();

            PopupMenu portMenu;
            addPortItems (portMenu, ports, 100, slotDef.midiOutIdentifier, slotDef.midiOutName);
            PopupMenu returnMenu;
            returnMenu.addItem (300, tr ("None: its sound goes to the mixer on its own, not through StageRig"), true, slotDef.returnLeft < 0);
            for (int c = 0; c < inputs.size(); ++c)
                returnMenu.addItem (400 + c, channelText (inputs, c, false), true, slotDef.returnLeft == c && slotDef.returnRight < 0);
            for (int c = 0; c + 1 < inputs.size(); ++c)
                returnMenu.addItem (500 + c, channelText (inputs, c, true), true,
                                    slotDef.returnLeft == c && slotDef.returnRight == c + 1);
            if (inputs.isEmpty()) returnMenu.addItem (301, tr ("(no interface inputs open: see Audio...)"), false);

            PopupMenu m;
            m.addSubMenu (tr ("MIDI port"), portMenu);
            m.addItem (200, tr ("Patch recall..."));
            m.addSubMenu (tr ("Audio comes back on"), returnMenu);
            /* The row may be rebuilt while the menu or the dialog is open (a refresh follows any
               change to the program, a port that just connected among them): the engine, the
               owner and the slot's index are what the choice needs, and the panel is reached
               through a SafePointer. Reaching the row through `this` here crashed StageRig. */
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (guiBtn), [p = SafePointer<SlotsPanel> (&panel), &e, &o, in, prog, index = index, ports] (int r)
            {
                if (r >= 100 && r < 100 + ports.size()) e.setSlotMidiOut (in, prog, index, ports[r - 100]);
                else if (r == 200) { if (p != nullptr && index < (int) p->rows.size()) p->rows[(size_t) index]->showPatchDialog(); return; }
                else if (r == 300) e.setSlotReturn (in, prog, index, -1, -1);
                else if (r >= 400 && r < 500) e.setSlotReturn (in, prog, index, r - 400, -1);
                else if (r >= 500) e.setSlotReturn (in, prog, index, r - 500, r - 500 + 1);
                else return;
                o.markDirty();
                if (p != nullptr) p->refresh();
            });
        }

        void showPatchDialog()
        {
            auto& e = panel.engine;
            auto& o = panel.owner;
            const int in = o.getSelectedInput(), prog = o.getEditedProgram();
            showPatchRecallDialog (slotDef.midiOutName, slotDef.bankMsb, slotDef.bankLsb, slotDef.patch, [p = SafePointer<SlotsPanel> (&panel), &e, &o, in, prog, index = index] (int msb, int lsb, int patch)
            {
                e.setSlotPatch (in, prog, index, msb, lsb, patch);
                o.markDirty();
                if (p != nullptr) p->refresh();
            });
        }

        SlotsPanel& panel;
        int index;
        bool alive = false, external = false, gm = false, inputSlot = false, shared = false;
        SlotDef slotDef;
        ImageComponent icon;
        ToggleButton enabled;
        Label name;
        TextButton matchBtn { tr ("Match") };
        TextButton curveBtn { tr ("Draw...") };
        bool curveDrawn = false;                    // the bar's text: "drawn curve" in the middle, not "linear"
        LearnSlider gain;
        Slider transpose, pan, velCurve, keyRange { Slider::TwoValueHorizontal, Slider::NoTextBox }, velRange { Slider::TwoValueHorizontal, Slider::NoTextBox };
        Label gainCap, transposeCap, keysCap, chCap, inChCap, panCap, velCap, curveCap, outputCap;
        ComboBox outCh, outputBox;
        bool showsOutput = false;      // only with more than one output to choose from
        bool noAudio = false;          // a MIDI device whose sound does not come back: notes only
        Label noAudioNote;
        TextButton inCh { tr ("All channels") };
        TextButton guiBtn { tr ("Window") }, knobsBtn { tr ("Physical knobs") }, soundsBtn { tr ("Presets...") }, removeBtn { "X" };
        EffectChainComponent midiChain, chain;
    };

    /** The program-level chain, shown after the slots. */
    struct ProgramChainRow : public Component
    {
        ProgramChainRow (SlotsPanel& p) : chain (p.engine, p.owner, -1)
        {
            addAndMakeVisible (header);
            addAndMakeVisible (chain);
            header.setFont (FontOptions (13.0f, Font::bold));
            header.setColour (Label::textColourId, perf::theme::heading);
        }
        int preferredHeight() const { return 26 + chain.preferredHeight() + 6; }
        void paint (Graphics& g) override
        {
            g.setColour (bgRow.darker (0.15f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 1), 4.0f);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            header.setBounds (r.removeFromTop (22));
            chain.setBounds (r.withTrimmedLeft (24));
        }
        Label header { {}, tr ("EFFECTS ON THE WHOLE SOUND  (after its instruments)") };
        EffectChainComponent chain;
    };

    /** How much of the sound goes to each of the setup's send effects. */
    struct SendsRow : public Component
    {
        SendsRow (SlotsPanel& p) : panel (p)
        {
            addAndMakeVisible (header);
            header.setFont (FontOptions (13.0f, Font::bold));
            header.setColour (Label::textColourId, perf::theme::heading);
            addAndMakeVisible (setupBtn);
            setupBtn.onClick = [this] { if (const auto& now = panel.engine.getSetup(); sendsWithEffect (now).empty()) choose (setupBtn, firstEmptySend (now)); else panel.owner.showSends (-1); };
        }

        /** The effect first, then a send for it (or this empty one filled), with this sound going there. */
        void choose (Component& under, int send)
        {
            panel.owner.pickSendEffect (under, send, [&e = panel.engine, in = input, prog = program] (int k)
            {
                if (in < 0 || in >= (int) e.getSetup().inputs.size() || prog < 0 || prog >= (int) e.getSetup().inputs[(size_t) in].programs.size()) return;
                SendLevel heard;
                heard.gainDb = SendLevel::startDb;
                e.setProgramSend (in, prog, k, heard);
                e.sendsWereChanged();
            });
        }

        void update (const ProgramDef& def, int in, int prog)
        {
            input = in; program = prog;
            lines.clear();
            const auto& all = panel.engine.getSetup().sends;
            const auto there = sendsWithEffect (panel.engine.getSetup());
            setupBtn.setButtonText (there.empty() ? tr ("+ Add a shared effect...") : tr ("Shared effects..."));
            setupBtn.setTooltip (there.empty() ? tr ("A reverb or a delay the whole setup shares: each sound takes as much of it as it wants, and changing sounds loads nothing")
                                             : tr ("The shared effects themselves: their plugins, names, outputs and levels"));
            for (int k : there)
            {
                auto line = std::make_unique<Line>();
                /* A sound that has never sent here is shown as a box to tick, with the
                   level it will send at beside it. It used to be a bar at the bottom
                   reading "none", which looked like a send effect that did not work. */
                line->name.setText (all[(size_t) k].name, dontSendNotification);
                line->name.setFont (FontOptions (13.0f));
                addAndMakeVisible (line->name);
                auto sl = def.sendLevel (k);
                const bool never = ! sl.isUsed();
                if (never) { sl.gainDb = SendLevel::startDb; sl.on = false; }
                line->on.setToggleState (sl.on, dontSendNotification);
                line->on.setTooltip (never ? tr ("Tick to put {name} on this sound", { { "name", all[(size_t) k].name } })
                                           : String (tr ("On (off = this sound does without it, and keeps its level for when it is on again)")));
                line->level.setRange (SendLevel::offDb, 12.0, 0.5);
                line->level.setScrollWheelEnabled (false);
                line->level.setSliderStyle (Slider::LinearBar);
                line->level.textFromValueFunction = [] (double v) { return v <= SendLevel::offDb ? String (tr ("none")) : tr ("{v} dB", { { "v", String (v, 1) } }); };
                line->level.setValue (sl.gainDb, dontSendNotification);
                line->level.updateText();          // at 0 dB the value has not changed, and the text was written before it could say "dB"
                line->level.setDoubleClickReturnValue (true, SendLevel::startDb);
                line->level.setTooltip (tr ("How much of this sound goes to {name}. Double-click for -12 dB.", { { "name", all[(size_t) k].name } }));
                line->level.setAlpha (sl.on ? 1.0f : 0.45f);
                auto send = [this, in, prog, k, l = line.get()]
                {
                    SendLevel v; v.gainDb = (float) l->level.getValue(); v.on = l->on.getToggleState();
                    l->level.setAlpha (v.on ? 1.0f : 0.45f);
                    panel.engine.setProgramSend (in, prog, k, v);
                    panel.owner.markDirty();
                };
                line->on.onClick = send;
                // Moving the bar of a send that is not ticked is asking for it: it is ticked too.
                line->level.onValueChange = [send, never, l = line.get()]
                {
                    if (never && ! l->on.getToggleState()) l->on.setToggleState (true, dontSendNotification);
                    send();
                };
                for (auto* c : std::initializer_list<Component*> { &line->on, &line->level }) addAndMakeVisible (c);
                lines.push_back (std::move (line));
            }
            resized();
        }

        int preferredHeight() const { return 26 + (int) lines.size() * 26 + 6; }
        void paint (Graphics& g) override
        {
            g.setColour (bgRow.darker (0.15f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 1), 4.0f);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            auto top = r.removeFromTop (22);
            setupBtn.setBounds (top.removeFromRight (jmin (180, top.getWidth() / 2)));
            header.setBounds (top);
            r.removeFromLeft (24);
            for (auto& l : lines)
            {
                auto row = r.removeFromTop (26).reduced (0, 2);
                l->on.setBounds (row.removeFromLeft (24));
                l->name.setBounds (row.removeFromLeft (140));
                l->level.setBounds (row.removeFromLeft (jmin (300, row.getWidth())));
            }
        }

        struct Line { ToggleButton on; Label name; Slider level; };
        int input = -1, program = -1;
        SlotsPanel& panel;
        Label header { {}, tr ("SHARED EFFECTS  (one of each, for every sound)") };
        TextButton setupBtn;
        std::vector<std::unique_ptr<Line>> lines;
    };

    SlotsPanel (Engine& e, MainComponent& o) : engine (e), owner (o)
    {
        styleHeader (header);
        addAndMakeVisible (header);
        addAndMakeVisible (addBtn);
        addBtn.setTooltip (tr ("A plugin, a MIDI device, the built-in General MIDI player, or another keyboard's sound"));
        addBtn.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (msgBtn);
        msgBtn.setTooltip (tr ("What happens as this sound is chosen, and as another sound takes over: "
                           "MIDI to a device -- a pedal board's effect on and off, a lighting cue, a hardware synth's volume"));
        msgBtn.onClick = [this] { showMessages(); };
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&container, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (emptyLabel);
        emptyLabel.setColour (Label::textColourId, textDim);
        emptyLabel.setJustificationType (Justification::centred);
        /* The hint lies across the chain row, and a Label takes the clicks that
           land on it: with no instrument yet, "+ Add effect" did nothing. For
           an audio input that is the normal state, not a passing one. */
        emptyLabel.setInterceptsMouseClicks (false, false);
        addChildComponent (firstSteps);

        // Audio inputs only: the level arriving, and the trim on the signal before the chain.
        addChildComponent (tunerBtn);
        tunerBtn.setTooltip (tr ("Tune: shows the note this input is playing and how far off it is"));
        tunerBtn.onClick = [this] { owner.showTuner (owner.getSelectedInput()); };
        addChildComponent (meter);
        meter.setTooltip (tr ("What is arriving at this input, before the trim: set the interface's gain so it stays out of the red."));
        addChildComponent (trimCap);
        trimCap.setFont (FontOptions (10.5f, Font::bold));
        trimCap.setColour (Label::textColourId, textDim);
        trimCap.setJustificationType (Justification::centredRight);
        addChildComponent (trim);
        trim.setRange (-60.0, 24.0, 0.5);
        trim.setScrollWheelEnabled (false);
        trim.setSliderStyle (Slider::LinearBar);
        trim.setTextValueSuffix (tr (" dB"));
        trim.setDoubleClickReturnValue (true, 0.0);
        trim.setTooltip (tr ("Level of the incoming signal before this sound's effects. Double-click for 0 dB."));
        trim.onValueChange = [this]
        {
            engine.setProgramInputGainDb (owner.getSelectedInput(), owner.getEditedProgram(), (float) trim.getValue());
            owner.markDirty();
        };
    }

    void refresh()
    {
        const auto& inputs = engine.getSetup().inputs;
        const int in = owner.getSelectedInput();
        const int prog = owner.getEditedProgram();
        rows.clear();
        programChain.reset();
        sendsRow.reset();
        audioInput = in >= 0 && in < (int) inputs.size() && inputs[(size_t) in].isAudio();
        if (in >= 0 && in < (int) inputs.size())
        {
            const auto& def = inputs[(size_t) in].programs[(size_t) prog];
            const int messages = (int) engine.soundMessages (in, prog).size();
            msgBtn.setButtonText (messages == 0 ? String (tr ("Actions...")) : trn (messages, "{n} action...", "{n} actions..."));
            if (! audioInput)
                for (int s = 0; s < (int) def.slots.size(); ++s)
                {
                    auto row = std::make_unique<SlotRow> (*this, s);
                    // On and level as they are now: a scene may have changed them for itself (Engine::setSlotLive).
                    auto shown = def.slots[(size_t) s];
                    shown.enabled = engine.slotEnabledNow (in, prog, s);
                    shown.gainDb = engine.slotGainDbNow (in, prog, s);
                    row->update (shown, engine.isPluginAlive (in, prog, s), engine.isPluginLoading (in, prog, s), engine.getPluginLoadError (in, prog, s), in, prog);
                    container.addAndMakeVisible (row.get());
                    rows.push_back (std::move (row));
                }
            programChain = std::make_unique<ProgramChainRow> (*this);
            if (audioInput)
                programChain->header.setText (tr ("EFFECTS  (on the incoming signal)"), dontSendNotification);
            programChain->chain.rebuild (def.effects, in, prog);
            container.addAndMakeVisible (programChain.get());
            if (! inputs[(size_t) in].isTrack())
            {
                sendsRow = std::make_unique<SendsRow> (*this);
                sendsRow->update (def, in, prog);
                container.addAndMakeVisible (sendsRow.get());
            }
            trim.setValue (def.inputGainDb, dontSendNotification);
            meter.setInput (in);
        }
        /* An audio input has no instruments to add: the signal is the
           instrument. Its chain's own "+ Add effect" is the way in. The
           backing track's instruments are the song's parts' -- say where
           they are chosen, so nobody builds them here by hand. */
        const bool trackInput = in >= 0 && in < (int) inputs.size() && inputs[(size_t) in].isTrack();
        header.setText (audioInput ? tr ("EFFECTS") : trackInput ? tr ("INSTRUMENTS  (set per MIDI part in the song's window (Parts and backing track...))")
                                                            : tr ("INSTRUMENTS"), dontSendNotification);
        addBtn.setVisible (! audioInput);
        meter.setVisible (audioInput);
        tunerBtn.setVisible (audioInput);
        trimCap.setVisible (audioInput);
        trim.setVisible (audioInput);
        emptyLabel.setText (audioInput ? tr ("No effects in this sound. The signal passes straight through; add an effect above.")
                            : trackInput ? tr ("No backing-track parts yet. Add a MIDI file to the song (Parts and backing track... under the songs) and pick what plays each of its parts there.")
                                         : tr ("No instruments in this sound. Click \"Add instrument...\""), dontSendNotification);
        const bool starting = ! audioInput && ! trackInput && rows.empty() && owner.setupIsEmpty();
        firstSteps.setInput (in);
        firstSteps.setVisible (starting);
        viewport.setVisible (! starting);        // a sound's effects and sends, once there is one
        msgBtn.setVisible (! audioInput && ! starting);
        emptyLabel.setVisible (! starting && rows.empty() && (programChain == nullptr || def_hasNoEffects (in, prog)));
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        auto top = r.removeFromTop (24);
        if (audioInput)
        {
            trim.setBounds (top.removeFromRight (100));
            top.removeFromRight (4);
            trimCap.setBounds (top.removeFromRight (80));
            top.removeFromRight (12);
            meter.setBounds (top.removeFromRight (160).reduced (0, 5));
            top.removeFromRight (8);
            tunerBtn.setBounds (top.removeFromRight (70));
        }
        else
        {
            addBtn.setBounds (top.removeFromRight (140));
            top.removeFromRight (6);
            msgBtn.setBounds (top.removeFromRight (msgBtn.getBestWidthForHeight (24) + 6));
        }
        msgBtn.setVisible (! audioInput && ! firstSteps.isVisible());
        header.setBounds (top);
        r.removeFromTop (4);
        viewport.setBounds (r);
        firstSteps.setBounds (r);
        layoutRows();
    }

public:
    /** The sound's actions (SoundMessages): what goes out as it is chosen and as it is left. */
    void showMessages()
    {
        SafePointer<SlotsPanel> self (this);
        auto& o = owner;
        showSoundMessages (engine, owner.getSelectedInput(), owner.getEditedProgram(), [self, &o]
        {
            o.markDirty();
            if (self != nullptr) self->refresh();
        });
    }

private:
    bool def_hasNoEffects (int in, int prog) const
    {
        const auto& inputs = engine.getSetup().inputs;
        if (in < 0 || in >= (int) inputs.size()) return true;
        return inputs[(size_t) in].programs[(size_t) prog].effects.empty();
    }

    void layoutRows()
    {
        int total = 0;
        for (auto& r : rows) total += r->preferredHeight() + 4;
        if (programChain != nullptr) total += programChain->preferredHeight() + 4;
        if (sendsRow != nullptr) total += sendsRow->preferredHeight() + 4;

        const int w = viewport.getWidth() - (total > viewport.getHeight() ? viewport.getScrollBarThickness() : 0);
        container.setSize (jmax (1, w), jmax (1, total));
        // That there is nothing yet, in what the rows leave; with no room for it, the rows say enough
        const auto left = viewport.getBounds().withTrimmedTop (total);
        emptyLabel.setBounds (left.getHeight() >= 24 ? left.withTrimmedBottom (left.getHeight() / 3) : Rectangle<int>());
        int y = 0;
        for (auto& r : rows) { r->setBounds (0, y, w, r->preferredHeight()); y += r->preferredHeight() + 4; }
        if (programChain != nullptr) { programChain->setBounds (0, y, w, programChain->preferredHeight()); y += programChain->preferredHeight() + 4; }
        if (sendsRow != nullptr) sendsRow->setBounds (0, y, w, sendsRow->preferredHeight());
    }

    void showAddMenu()
    {
        /* The kinds of instrument: a plugin; a MIDI device -- a hardware
           synth or module, a lighting controller -- played through a MIDI
           port, with everything a plugin slot does (splits, layers, curves,
           MIDI effects); the built-in General MIDI player; or another
           keyboard's sounds, for a layer from one keyboard to the other or a
           MIDI file part played by what that keyboard is on. */
        Array<PluginDescription> types;
        for (auto& d : engine.getPluginHost().getKnownPlugins().getTypes())
            if (d.isInstrument) types.add (d);
        if (types.isEmpty()) types = engine.getPluginHost().getKnownPlugins().getTypes();   // nothing filed as one: offer what there is
        PopupMenu plugins;
        plugins.addItem (329001, tr ("Find a plugin...  (type to search every instrument plugin, and star your favorites)"), ! types.isEmpty());
        plugins.addSeparator();
        addPluginsToMenu (plugins, types, engine.getPluginHost().getIcons(), 1, favoriteSounds (owner.getSettings(), pluginFavorites));
        if (types.isEmpty()) plugins.addItem (99998, tr ("No plugins known yet: scan under Plugins..."), false);

        const auto ports = midiOutputPorts();
        PopupMenu external;
        addPortItems (external, ports, 100000);

        const auto& inputs = engine.getSetup().inputs;
        const int self = owner.getSelectedInput();
        PopupMenu others;
        for (int i = 0; i < (int) inputs.size(); ++i)
        {
            const auto& in = inputs[(size_t) i];
            if (i == self || in.isAudio() || in.isTrack()) continue;
            // Its programs by name, as its pages have them, then whatever it is playing.
            PopupMenu programs;
            String group;
            for (int k = 0; k < (int) in.programs.size(); ++k)
            {
                const auto& pd = in.programs[(size_t) k];
                if (pd.isEmpty() && pd.name.isEmpty()) continue;
                if (pd.group.isNotEmpty() && pd.group != group) { programs.addSectionHeader (pd.group); group = pd.group; }
                programs.addItem (210000 + i * 128 + k, String (k).paddedLeft ('0', 3) + "  " + (pd.name.isNotEmpty() ? pd.name : String (tr ("(unnamed)"))));
            }
            if (programs.getNumItems() > 0) programs.addSeparator();
            programs.addItem (200000 + i, tr ("Whatever {name} is playing", { { "name", in.name } }));
            others.addSubMenu (in.name, programs);
        }
        if (others.getNumItems() == 0) others.addItem (199999, tr ("No other keyboard"), false);

        /* Ready sounds: a whole program -- instruments, effects, levels -- from
           a file, StageRig Sounds' or the player's own. Opening one replaces
           the program, so it comes first: for an empty program it is the
           quickest way to a sound. */
        const auto settingsFolder = owner.getSettings().getFile().getParentDirectory();
        const auto sounds = SoundFiles::installed (settingsFolder, engine.getPluginHost());
        // The General MIDI player's sounds are ready sounds too, where it can play
        const auto gm = GmSynth::isAvailable() ? gmSounds() : std::vector<GmSound>();
        PopupMenu ready;
        {
            /* A kind with many sounds stays a menu you can find things in: sounds
               whose names share a first word ("OB-X ...", "Odin ...") get a menu of
               their own once there are several, and any run longer than a screen
               is cut into alphabetical pieces. */
            std::map<String, std::vector<int>> byKind;
            for (int i = 0; i < sounds.size(); ++i) byKind[sounds.getReference (i).kind].push_back (i);
            auto item = [&] (PopupMenu& m, int i)
            {
                const auto& snd = sounds.getReference (i);
                PopupMenu::Item it (snd.needs.isEmpty() ? snd.title() : tr ("{title}  -- needs {joinIntoString}", { { "title", snd.title() }, { "joinIntoString", snd.needs.joinIntoString (", ") } }));
                it.itemID = 330000 + i;
                it.isEnabled = snd.needs.isEmpty();
                if (snd.knobs) it.shortcutKeyDescription = tr ("knobs");     // at the right, dim: it has a panel made for it
                m.addItem (it);
            };
            auto addRun = [&] (PopupMenu& into, const std::vector<int>& run, const String& prefix)
            {
                constexpr size_t perMenu = 36;
                if (run.size() <= perMenu + 8) { for (int i : run) item (into, i); return; }
                for (size_t a = 0; a < run.size(); a += perMenu)
                {
                    const size_t b = std::min (run.size(), a + perMenu) - 1;
                    auto key = [&] (int i) { return sounds.getReference (i).name.substring (prefix.length()).trimStart().substring (0, 3); };
                    PopupMenu piece;
                    for (size_t k = a; k <= b; ++k) item (piece, run[k]);
                    into.addSubMenu (key (run[a]) + " - " + key (run[b]), piece);
                }
            };
            // The ones starred in Find a sound, first.
            const auto starred = favoriteSounds (owner.getSettings(), readyFavorites);
            std::vector<int> favorites;
            for (int i = 0; i < sounds.size(); ++i) if (starred.contains (sounds.getReference (i).file.getFullPathName())) favorites.push_back (i);
            if (! favorites.empty())
            {
                std::sort (favorites.begin(), favorites.end(), [&] (int a, int b) { return sounds.getReference (a).name.compareNatural (sounds.getReference (b).name) < 0; });
                PopupMenu favMenu;
                addRun (favMenu, favorites, {});
                ready.addSubMenu (tr ("Favorites  ({favorites})", { { "favorites", String ((int) favorites.size()) } }), favMenu);
                ready.addSeparator();
            }
            /* The sounds with a panel of knobs made for them, a few among hundreds (the grands,
               the Rhodes, the organs...): together in one menu, by kind, and each still in its place below. */
            {
                PopupMenu knobsMenu;
                int n = 0;
                for (const auto& k : SfzSynth::categories())
                {
                    std::vector<int> run;
                    if (auto it = byKind.find (k); it != byKind.end())
                        for (int i : it->second) if (sounds.getReference (i).knobs) run.push_back (i);
                    if (run.empty()) continue;
                    // installed() put a kind's leading sounds first; here it is by name alone
                    std::sort (run.begin(), run.end(), [&] (int a, int b) { return sounds.getReference (a).name.compareNatural (sounds.getReference (b).name, false) < 0; });
                    PopupMenu sub;
                    addRun (sub, run, {});
                    knobsMenu.addSubMenu (tr (k) + "  (" + String ((int) run.size()) + ")", sub);
                    n += (int) run.size();
                }
                if (n > 0)
                {
                    ready.addSubMenu (tr ("With on-screen knobs  ({n})", { { "n", String (n) } }), knobsMenu);
                    ready.addSeparator();
                }
            }
            for (const auto& k : SfzSynth::categories())
            {
                auto it = byKind.find (k);
                // The General MIDI player's instruments of this kind, in a menu of their own at the end
                std::vector<int> gmHere;
                for (int g = 0; g < (int) gm.size(); ++g) if (gm[(size_t) g].kind == k) gmHere.push_back (g);
                if (it == byKind.end() && gmHere.empty()) continue;
                PopupMenu kindMenu;
                int count = (int) gmHere.size();
                if (it != byKind.end())
                {
                    count += (int) it->second.size();
                    /* A kind laid out in groups ("Acoustic pianos"): a menu each, its leading sound
                       (the file says "first") at the top of its own group and not above them all,
                       where it was looked for in vain; a sound's variations ("StageRig Rhodes -
                       Chorus") in a menu under its name. What belongs in no group follows. */
                    bool grouped = false;
                    for (int i : it->second) grouped = grouped || sounds.getReference (i).group.isNotEmpty();
                    if (grouped)
                    {
                        StringArray order = SoundFiles::groupsOf (k);
                        for (int i : it->second) if (const auto& g = sounds.getReference (i).group; g.isNotEmpty()) order.addIfNotAlreadyThere (g);
                        std::vector<int> loose;
                        for (int i : it->second) if (sounds.getReference (i).group.isEmpty()) loose.push_back (i);
                        for (const auto& g : order)
                        {
                            std::vector<int> leading, rest;
                            for (int i : it->second)
                                if (sounds.getReference (i).group == g) (sounds.getReference (i).first ? leading : rest).push_back (i);
                            if (leading.empty() && rest.empty()) continue;
                            PopupMenu gm;
                            for (int i : leading) item (gm, i);
                            if (! leading.empty() && ! rest.empty()) gm.addSeparator();
                            auto base = [&] (int i) { return sounds.getReference (i).name.upToFirstOccurrenceOf (" - ", false, false).trim(); };
                            std::map<String, std::vector<int>> byBase;
                            for (int i : rest) byBase[base (i)].push_back (i);
                            std::set<String> done;
                            for (int i : rest)
                            {
                                const auto& run = byBase[base (i)];
                                if (run.size() < 3) { item (gm, i); continue; }
                                if (! done.insert (base (i)).second) continue;
                                PopupMenu variations;
                                for (int j : run) item (variations, j);
                                gm.addSubMenu (base (i) + "  (" + String ((int) run.size()) + ")", variations);
                            }
                            kindMenu.addSubMenu (tr (g) + "  (" + String ((int) (leading.size() + rest.size())) + ")", gm);
                        }
                        if (! loose.empty()) { kindMenu.addSeparator(); addRun (kindMenu, loose, {}); }
                    }
                    else
                    {
                    // A kind's leading sounds (the file says "first") stay at its top, above the menus by first word.
                    std::map<String, std::vector<int>> byWord;
                    std::vector<int> rest;
                    for (int i : it->second)
                        if (sounds.getReference (i).first) item (kindMenu, i);
                        else { rest.push_back (i); byWord[sounds.getReference (i).name.upToFirstOccurrenceOf (" ", false, false)].push_back (i); }
                    if (kindMenu.getNumItems() > 0 && ! rest.empty()) kindMenu.addSeparator();
                    const int leading = kindMenu.getNumItems();
                    std::vector<int> loose;
                    if (it->second.size() > 30)
                        for (auto& [word, run] : byWord)
                            if (run.size() >= 8) { PopupMenu sub; addRun (sub, run, word); kindMenu.addSubMenu (word + "  (" + String ((int) run.size()) + ")", sub); }
                            else loose.insert (loose.end(), run.begin(), run.end());
                    else loose = rest;
                    std::sort (loose.begin(), loose.end());      // installed() sorted them by name
                    if (! loose.empty() && kindMenu.getNumItems() > leading) kindMenu.addSeparator();
                    addRun (kindMenu, loose, {});
                    }
                }
                if (! gmHere.empty())
                {
                    PopupMenu gmMenu;
                    for (int g : gmHere) gmMenu.addItem (350000 + g, gm[(size_t) g].name.fromFirstOccurrenceOf ("GM ", false, false));
                    if (kindMenu.getNumItems() > 0) kindMenu.addSeparator();
                    kindMenu.addSubMenu (tr ("General MIDI  ({gmHere})", { { "gmHere", String ((int) gmHere.size()) } }), gmMenu);
                }
                ready.addSubMenu (tr (k) + "  (" + String (count) + ")", kindMenu);
            }
            if (sounds.isEmpty()) ready.addItem (-1, tr ("None yet: install the stagerig-sounds package  (see Free sampled instruments in the manual)"), false);
            ready.addSeparator();
            ready.addItem (339997, tr ("Community library  (sounds other players shared)..."));
            ready.addItem (339999, tr ("Open a sound file..."));
            const auto& inputs = engine.getSetup().inputs;
            const int in = owner.getSelectedInput(), prog = owner.getEditedProgram();
            const bool hasSomething = in >= 0 && in < (int) inputs.size() && ! inputs[(size_t) in].programs[(size_t) prog].isEmpty();
            ready.addItem (339998, tr ("Save this sound as a ready sound..."), hasSomething);
        }

        /* Shared instruments: one plugin for the whole setup -- a Kontakt
           with an instrument on each channel -- played from any sound on a
           channel. Each channel says which sounds already play it, so
           "the piano on 1" is found again without remembering. */
        PopupMenu sharedMenu;
        {
            const auto& st = engine.getSetup();
            const int in = owner.getSelectedInput(), prog = owner.getEditedProgram();
            for (int k = 0; k < (int) st.shared.size(); ++k)
            {
                std::array<StringArray, 16> users;
                for (int i = 0; i < (int) st.inputs.size(); ++i)
                    for (int p = 0; p < InputDef::numPrograms; ++p)
                    {
                        const auto& pd = st.inputs[(size_t) i].programs[(size_t) p];
                        for (const auto& sd : pd.slots)
                            if (sd.isShared() && sd.sharedIndex == k && sd.outChannel >= 1 && sd.outChannel <= 16)
                                users[(size_t) sd.outChannel - 1].addIfNotAlreadyThere (pd.name.isNotEmpty() ? pd.name : st.inputs[(size_t) i].name + " " + String (p).paddedLeft ('0', 3));
                    }
                PopupMenu chans;
                for (int c = 1; c <= 16; ++c)
                {
                    auto& u = users[(size_t) c - 1];
                    String label = tr ("Channel {c}", { { "c", String (c) } });
                    if (u.isEmpty()) label << tr ("  (nothing plays it yet)");
                    else
                    {
                        StringArray shown;
                        for (int j = 0; j < jmin (3, u.size()); ++j) shown.add (u[j]);
                        label << "  -- " << tr ("as in {sounds}", { { "sounds", shown.joinIntoString (", ") } }) << (u.size() > 3 ? " " + tr ("and {n} more", { { "n", String (u.size() - 3) } }) : String());
                    }
                    chans.addItem (400000 + k * 16 + (c - 1), label);
                }
                const auto& own = st.shared[(size_t) k];
                sharedMenu.addSubMenu (own.name + (own.slots.empty() ? String() : "  [" + own.slots[0].plugin.pluginFormatName + "]"), chans,
                                       true, own.slots.empty() ? Image() : engine.getPluginHost().getIcons().get (own.slots[0].plugin, 32));
            }
            if (! st.shared.empty()) sharedMenu.addSeparator();
            PopupMenu fresh;
            addPluginsToMenu (fresh, types, engine.getPluginHost().getIcons(), 500001);
            if (types.isEmpty()) fresh.addItem (-1, tr ("No plugins known yet: scan under Plugins..."), false);
            sharedMenu.addSubMenu (tr ("New shared instrument"), fresh);
            // An instrument already in this sound, shared as it is: nothing reloads.
            PopupMenu share;
            if (in >= 0 && in < (int) st.inputs.size())
            {
                const auto& pd = st.inputs[(size_t) in].programs[(size_t) prog];
                for (int sl = 0; sl < (int) pd.slots.size(); ++sl)
                    if (pd.slots[(size_t) sl].isPlugin())
                        share.addItem (600000 + sl, pd.slots[(size_t) sl].plugin.name + (pd.slots[(size_t) sl].soundName.isNotEmpty() ? ": " + pd.slots[(size_t) sl].soundName : String()));
            }
            if (share.getNumItems() == 0) share.addItem (-1, tr ("No plugin in this sound to share"), false);
            sharedMenu.addSubMenu (tr ("Share one of this sound's instruments"), share);
            PopupMenu unused;
            for (int k = 0; k < (int) st.shared.size(); ++k)
                if (st.sharedUses (k) == 0) unused.addItem (700000 + k, st.shared[(size_t) k].name);
            if (unused.getNumItems() > 0) sharedMenu.addSubMenu (tr ("Remove one no sound plays"), unused);
        }

        PopupMenu menu;
        menu.addItem (329000, tr ("Find a sound...  (search every ready sound, sampled instrument and plugin preset)"));
        menu.addSeparator();
        menu.addSubMenu (tr ("Ready sound"), ready);
        menu.addSeparator();
        menu.addSubMenu (tr ("Plugin instrument"), plugins);
        menu.addSubMenu (tr ("Shared instrument  (one plugin, many sounds)"), sharedMenu);
        menu.addSubMenu (tr ("MIDI device (hardware synth, module, lights)"), external);
        menu.addItem (300000, GmSynth::isAvailable() ? String (tr ("General MIDI player (built in)"))
                                                     : tr ("General MIDI player (built in)  -- {gmSoundfont}", { { "gmSoundfont", GmSynth::unavailableReason (engine.getGmSoundfont()) } }), GmSynth::isAvailable());
        /* Sampled instruments: the ones on this computer, or an SFZ file from anywhere.
           Each is added as a plugin is, and is one in everything that follows. */
        const auto sampled = SfzSynth::installedInstruments (owner.getSettings().getFile().getParentDirectory());
        {
            PopupMenu sm = sampledInstrumentsMenu (sampled, 310000);
            if (sampled.isEmpty()) sm.addItem (-1, tr ("None yet: add a sample library  (see Free sampled instruments in the manual)"), false);
            sm.addSeparator();
            sm.addItem (319997, tr ("Add a sample library  (a .zip file you downloaded)..."));
            sm.addItem (319998, tr ("Add a sample library  (a folder you downloaded)..."));
            sm.addItem (319999, tr ("Choose an instrument file  (SFZ or Decent Sampler)..."));
            menu.addSubMenu (tr ("Sampled instrument (built in)"), sm);
        }
        menu.addSubMenu (tr ("Another keyboard's sound"), others);

        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&addBtn), [this, types, ports, sampled, sounds, gm] (int result)
        {
            const int in = owner.getSelectedInput(), prog = owner.getEditedProgram();
            if (result >= 350000 && result - 350000 < (int) gm.size()) { owner.addGmSound (in, prog, gm[(size_t) (result - 350000)]); return; }
            if (result == 329000) { owner.showSoundFinder(); return; }
            if (result == 329001) { owner.showPluginFinder (true, -1, -1, -1); return; }
            const int numShared = (int) engine.getSetup().shared.size();
            if (result >= 400000 && result < 400000 + 16 * numShared)
            {
                const int k = (result - 400000) / 16, ch = (result - 400000) % 16 + 1;
                if (engine.addSharedSlot (in, prog, k, ch))
                    owner.showStatus (tr ("This sound plays {name} on channel {ch}. Nothing new loads: it is the same one the other sounds play. Its Window sets what is on each channel.", { { "name", engine.getSetup().shared[(size_t) k].name }, { "ch", String (ch) } }));
                owner.markDirty();
                return;
            }
            if (result >= 500001 && result < 500001 + types.size())
            {
                const auto& d = types[result - 500001];
                if (const int k = engine.addSharedInstrument (in, prog, d); k >= 0)
                    owner.showStatus (tr ("Added {name} as a shared instrument, played here on channel 1. Put an instrument on each channel in its window, then add it to other sounds from Shared instrument, on their channels.", { { "name", engine.getSetup().shared[(size_t) k].name } }));
                owner.markDirty();
                return;
            }
            if (result >= 600000 && result < 610000)
            {
                const int sl = result - 600000;
                if (const int k = engine.shareSlot (in, prog, sl); k >= 0)
                {
                    const auto& st = engine.getSetup();
                    const auto& row = st.inputs[(size_t) in].programs[(size_t) prog].slots[(size_t) sl];
                    owner.showStatus (tr ("{name} is shared now, as it was: this sound plays it on channel {outChannel}. Add it to other sounds from Shared instrument, instead of loading another copy.", { { "name", st.shared[(size_t) k].name }, { "outChannel", String (row.outChannel) } }));
                }
                else
                    owner.showStatus (tr ("That instrument is still loading: try again in a moment."));
                owner.markDirty();
                return;
            }
            if (result >= 700000 && result < 700000 + numShared)
            {
                const int k = result - 700000;
                const auto name = engine.getSetup().shared[(size_t) k].name;
                confirm (tr ("Remove shared instrument"), tr ("Remove {name}? No sound plays it. Everything set up in its window goes with it.", { { "name", name } }), tr ("Remove"),
                         [this, k] { engine.removeSharedInstrument (k); owner.markDirty(); });
                return;
            }
            if (result == 339999) { owner.chooseSoundFile (in, prog); return; }
            if (result == 339998) { owner.saveProgramAsSound (in, prog); return; }
            if (result == 339997) { owner.showLibrary (in, prog); return; }
            if (result >= 330000 && result - 330000 < sounds.size()) { owner.openSound (in, prog, sounds.getReference (result - 330000).file); return; }
            if (result == 319999) { owner.chooseSamplerFile (in, prog); return; }
            if (result == 319998) { owner.chooseSampleLibrary(); return; }
            if (result == 319997) { owner.chooseSampleZip(); return; }
            if (result >= 310000 && result - 310000 < sampled.size())
            {
                String error;
                const auto& chosen = sampled.getReference (result - 310000);
                if (engine.addSlot (in, prog, SamplerPluginFormat::describe (chosen.file), error))
                    owner.showStatus (tr ("Added {name}, a sampled instrument", { { "name", chosen.family + (chosen.style.isNotEmpty() ? " (" + chosen.style + ")" : String()) } })
                                      + (sampledStyles (sampled, chosen) > 1 ? ". " + tr ("Its other playing styles are under its Presets... button.") : String()));
                else
                    owner.showStatus (error);
                owner.markDirty();
                return;
            }
            if (result >= 100000 && result < 100000 + ports.size())
            {
                engine.addExternalSlot (in, prog, ports[result - 100000]);
                owner.showStatus (tr ("Added {name}. Click Device... on its row to set its channel, patch and audio return.", { { "name", ports[result - 100000].name } }));
                owner.markDirty();
                return;
            }
            if (result == 300000)
            {
                engine.addGmSlot (in, prog);
                owner.showStatus (tr ("Added the General MIDI player: the standard 128 sounds, chosen by the program changes in the notes. Presets... picks one instead."));
                owner.markDirty();
                return;
            }
            if (result >= 200000 && result < 200000 + (int) engine.getSetup().inputs.size())
            {
                engine.addInputSlot (in, prog, result - 200000);
                owner.showStatus (tr ("Added {name}'s sounds: what this gets is played by whatever that keyboard is on", { { "name", engine.getSetup().inputs[(size_t) (result - 200000)].name } }));
                owner.markDirty();
                return;
            }
            if (result >= 210000 && result < 210000 + 128 * (int) engine.getSetup().inputs.size())
            {
                const int target = (result - 210000) / 128, program = (result - 210000) % 128;
                if (engine.addInputSlot (in, prog, target, program))
                    owner.showStatus (tr ("Added {name}: {name2} -- that sound plays what this gets, whatever the keyboard itself is on", { { "name", engine.getSetup().inputs[(size_t) target].name }, { "name2", engine.getSetup().inputs[(size_t) target].programs[(size_t) program].name } }));
                owner.markDirty();
                return;
            }
            const int idx = result - 1;
            if (idx < 0 || idx >= types.size()) return;
            String error;
            if (! engine.addSlot (owner.getSelectedInput(), owner.getEditedProgram(), types[idx], error))
                owner.showStatus (tr ("Could not load {name}: {error}", { { "name", types[idx].name }, { "error", error } }));
            else if (MainComponent::looksLikeAraPlugin (types[idx]))
                owner.showStatus (araWarning (types[idx].name));
            else
                owner.showStatus (tr ("Added {name}", { { "name", types[idx].name } }));
        });
    }

    Engine& engine;
    MainComponent& owner;
    Label header { {}, tr ("INSTRUMENTS") };
    TextButton addBtn { tr ("+ Add instrument...") };
    TextButton msgBtn { tr ("Actions...") };
    Viewport viewport;
    Component container;
    std::vector<std::unique_ptr<SlotRow>> rows;
    std::unique_ptr<ProgramChainRow> programChain;
    std::unique_ptr<SendsRow> sendsRow;
    TextButton tunerBtn { tr ("Tuner") };
    Label emptyLabel { {}, tr ("No instruments in this sound. Click \"Add instrument...\"") };
    bool audioInput = false;
    LevelMeter meter { engine };
    Label trimCap { {}, tr ("INPUT TRIM") };
    Slider trim;

    friend struct SlotRow;
    friend struct ProgramChainRow;

public:
    /** Shown in an empty setup; what its buttons do is set by the window. After `engine`, which it is made with. */
    FirstSteps firstSteps { engine };
};

//==============================================================================
//  SuggestionsComponent -- confirm dialog for proposed mappings
//==============================================================================
class SuggestionsComponent : public Component,
                             private ListBoxModel
{
public:
    SuggestionsComponent (Engine& e, int input, int program, const String& targetName, std::vector<MappingSuggestion> s)
        : engine (e), inputIndex (input), programIndex (program), suggestions (std::move (s))
    {
        selected.insertMultiple (0, true, (int) suggestions.size());

        addAndMakeVisible (info);
        info.setColour (Label::textColourId, textDim);
        info.setText (suggestions.empty()
                        ? tr ("No suggestions for {targetName}: its parameter names do not look like any standard controller, and no template has been saved for it. Map it once with Learn MIDI, then press Save template so Suggest... can offer those mappings next time.", { { "targetName", targetName } })
                        : tr ("{suggestions} proposed mappings for {targetName}. Untick any you don't want.", { { "suggestions", String ((int) suggestions.size()) }, { "targetName", targetName } }),
                      dontSendNotification);
        info.setJustificationType (Justification::topLeft);

        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (24);
        list.setColour (ListBox::backgroundColourId, bgPanel);
        list.setClickingTogglesRowSelection (false);

        addAndMakeVisible (addBtn);
        addAndMakeVisible (cancelBtn);
        addBtn.setEnabled (! suggestions.empty());
        addBtn.onClick = [this]
        {
            int n = 0;
            for (int i = 0; i < (int) suggestions.size(); ++i)
                if (selected[i]) { engine.addMapping (inputIndex, programIndex, suggestions[(size_t) i].mapping); ++n; }
            close();
        };
        cancelBtn.onClick = [this] { close(); };
        setSize (620, jlimit (180, 520, 110 + 24 * (int) suggestions.size()));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        info.setBounds (r.removeFromTop (40));
        auto buttons = r.removeFromBottom (28);
        cancelBtn.setBounds (buttons.removeFromRight (100));
        buttons.removeFromRight (6);
        addBtn.setBounds (buttons.removeFromRight (130));
        r.removeFromBottom (8);
        list.setBounds (r);
    }

    int getNumRows() override { return (int) suggestions.size(); }

    void paintListBoxItem (int row, Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) suggestions.size()) return;
        const auto& s = suggestions[(size_t) row];
        g.fillAll (row % 2 ? bgRow : bgPanel);
        getLookAndFeel().drawTickBox (g, *this, 6.0f, 4.0f, 16.0f, 16.0f, selected[row], true, false, false);
        g.setColour (Colours::white);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (s.mapping.sourceDescription(), 30, 0, 90, h, Justification::centredLeft, true);
        g.setFont (FontOptions (13.0f));
        g.drawText (s.mapping.paramName, 125, 0, w * 45 / 100, h, Justification::centredLeft, true);
        g.setColour (textDim);
        g.setFont (FontOptions (12.0f));
        g.drawText (s.reason, 125 + w * 45 / 100, 0, w - (125 + w * 45 / 100) - 6, h, Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const MouseEvent&) override
    {
        if (row >= 0 && row < selected.size()) { selected.set (row, ! selected[row]); list.repaintRow (row); }
    }

private:
    void close()
    {
        if (auto* dw = findParentComponentOfClass<DialogWindow>())
            dw->exitModalState (0);
    }

    Engine& engine;
    int inputIndex, programIndex;
    std::vector<MappingSuggestion> suggestions;
    Array<bool> selected;
    Label info;
    ListBox list;
    TextButton addBtn { tr ("Add selected") }, cancelBtn { tr ("Cancel") };
};

//==============================================================================
//  MappingsPanel
//==============================================================================
class MappingsPanel : public Component,
                      private TableListBoxModel
{
public:
    enum Columns { colSource = 1, colTarget, colParam, colMin, colMax, colPass };

    struct Target { int slot = 0, effect = -1; String label; };

    MappingsPanel (Engine& e, MainComponent& o) : engine (e), owner (o)
    {
        styleHeader (header);
        addAndMakeVisible (header);
        /* The keyboard's eight knobs are the other kind of control: they follow
           the instrument in play (its Knobs button), so they are named here,
           not listed as mappings. */
        addAndMakeVisible (knobsLine);
        knobsLine.setColour (Label::textColourId, textDim);
        knobsLine.setFont (FontOptions (12.5f));
        addAndMakeVisible (knobsBtn);
        knobsBtn.setTooltip (tr ("What the keyboard's eight knobs turn on the instrument: the same in every sound with it"));
        knobsBtn.onClick = [this] { owner.showKnobsForFocus(); };
        addAndMakeVisible (table);
        table.setModel (this);
        table.setColour (ListBox::backgroundColourId, bgPanel);
        table.setHeaderHeight (22);
        table.setRowHeight (22);
        auto& th = table.getHeader();
        th.addColumn (tr ("Controller"), colSource, 90);
        th.addColumn (tr ("Instrument / effect"), colTarget, 150);
        th.addColumn (tr ("Parameter"), colParam, 220);
        th.addColumn (tr ("Min"), colMin, 50);
        th.addColumn (tr ("Max"), colMax, 50);
        th.addColumn (tr ("Pass through"), colPass, 70);
        th.setStretchToFitActive (true);
        // In the window's colours: JUCE's own header is light grey, a stripe of another program in a dark panel.
        th.setColour (TableHeaderComponent::backgroundColourId, bgRow);
        th.setColour (TableHeaderComponent::textColourId, textDim);
        th.setColour (TableHeaderComponent::outlineColourId, bgPanel);
        th.setColour (TableHeaderComponent::highlightColourId, accentDim);

        // Editor row 1: target
        addAndMakeVisible (targetBox);
        addAndMakeVisible (paramBox);
        addAndMakeVisible (touchedBtn);
        targetBox.setTooltip (tr ("Which instrument or effect the controller will move"));
        targetBox.onChange = [this] { fillParams(); };
        paramBox.onChange  = [this] { updateButtons(); };
        touchedBtn.onClick = [this] { useTouched(); };
        touchedBtn.setTooltip (tr ("Pick the parameter you last moved in a plugin's window"));

        // Editor row 2: source + range
        addAndMakeVisible (learnBtn);
        addAndMakeVisible (sourceLabel);
        addAndMakeVisible (minSlider);
        addAndMakeVisible (maxSlider);
        addAndMakeVisible (passToggle);
        addAndMakeVisible (flipToggle);
        learnBtn.setClickingTogglesState (true);
        learnBtn.setTooltip (tr ("Press, then move the knob, pedal or wheel on your keyboard"));
        learnBtn.setColour (TextButton::buttonOnColourId, Colours::orangered);
        learnBtn.onClick = [this]
        {
            engine.setLearnArmed (learnBtn.getToggleState());
            if (learnBtn.getToggleState()) { owner.setLearner (this); owner.showStatus (tr ("Move a MIDI controller...")); }
        };
        sourceLabel.setColour (Label::textColourId, perf::theme::heading);
        sourceLabel.setFont (FontOptions (13.0f, Font::bold));
        for (auto* s : { &minSlider, &maxSlider })
        {
            s->setRange (0.0, 1.0, 0.01);
            s->setScrollWheelEnabled (false);
            s->setSliderStyle (Slider::LinearBar);
        }
        minSlider.setValue (0.0, dontSendNotification);
        maxSlider.setValue (1.0, dontSendNotification);
        minSlider.setTooltip (tr ("Parameter value at controller minimum"));
        maxSlider.setTooltip (tr ("Parameter value at controller maximum"));
        passToggle.setTooltip (tr ("Also let the controller message itself reach the plugin. Normally a mapped controller is used up by the mapping."));
        flipToggle.setTooltip (tr ("For a pad or footswitch: each press switches the setting between Min and Max, and letting go does nothing. "
                               "Without it the setting follows the controller, so it goes back when the pad is let go."));

        // Editor row 3: actions
        addAndMakeVisible (addBtn);
        addAndMakeVisible (updateBtn);
        addAndMakeVisible (removeBtn);
        addAndMakeVisible (suggestBtn);
        addAndMakeVisible (templateBtn);
        addBtn.setTooltip (tr ("Add this mapping to the sound"));
        updateBtn.setTooltip (tr ("Change the selected mapping to what is set above"));
        removeBtn.setTooltip (tr ("Delete the selected mapping"));
        suggestBtn.setTooltip (tr ("Propose mappings for the selected target: from its saved template, or from parameter names matched to standard MIDI controller numbers"));
        templateBtn.setTooltip (tr ("Save the selected target's current mappings as the default template for this plugin"));
        suggestBtn.onClick  = [this] { showSuggestions(); };
        templateBtn.onClick = [this] { saveTemplate(); };
        addBtn.onClick    = [this] { if (auto m = makeMapping()) engine.addMapping (addrInput(), addrProgram(), *m); };
        updateBtn.onClick = [this] { int r = table.getSelectedRow(); if (isMapping (r)) if (auto m = makeMapping()) engine.updateMapping (addrInput(), addrProgram(), r, *m); };
        removeBtn.onClick = [this]
        {
            const int r = table.getSelectedRow();
            if (isMapping (r)) engine.removeMapping (addrInput(), addrProgram(), r);
            else if (const auto k = panelRow (r); k.knob != nullptr)       // the knob stays: its controller goes
            {
                const auto said = tr ("CC {cc} no longer turns {name}.", { { "cc", String (k.knob->cc) }, { "name", k.knob->name } });
                engine.givePanelController (addrInput(), addrProgram(), k.knob->slot, k.index, 0);
                owner.markDirty();
                owner.showStatus (said);
            }
        };

        /* Min, max and pass-through apply to the selected mapping as they are
           changed. They used to take effect only on Update, and nothing said
           so: a pass-through ticked and never pressed home left the CC consumed
           by its mapping and never reaching the plugin, which looked like the
           plugin ignoring the controller. Source and target still go through
           Update, since changing those is making a different mapping. */
        auto applyEdit = [this]
        {
            const int r = table.getSelectedRow();
            const auto* def = currentProgram();
            if (r < 0 || def == nullptr || r >= (int) def->mappings.size()) return;
            auto m = def->mappings[(size_t) r];
            m.minValue    = (float) minSlider.getValue();
            m.maxValue    = (float) maxSlider.getValue();
            m.passThrough = passToggle.getToggleState();
            m.toggle      = flipToggle.getToggleState();
            engine.updateMapping (addrInput(), addrProgram(), r, m);
            owner.markDirty();
        };
        minSlider.onValueChange = applyEdit;
        maxSlider.onValueChange = applyEdit;
        passToggle.onClick      = applyEdit;
        flipToggle.onClick      = applyEdit;
    }

    void hideHeader()                       { header.setVisible (false); }

    /** Whose mappings these are: the sound being edited, unless set to an
        input's own effects (Engine::inputRackAddress, program 0). */
    std::function<std::pair<int, int>()> address;
    int addrInput() const   { return address ? address().first : owner.getSelectedInput(); }
    int addrProgram() const { return address ? address().second : owner.getEditedProgram(); }
    bool isRack() const     { return Engine::isInputRackAddress (addrInput()); }
    /** The input whose keyboard and pedals the mappings hear. */
    int realInput() const   { return isRack() ? Engine::inputFromRackAddress (addrInput()) : addrInput(); }
    /** For the input's own effects: no keyboard-knob line (the knobs follow the sound). */
    void showAsRack()
    {
        hideHeader();
        knobsLine.setVisible (false);
        knobsBtn.setVisible (false);
        table.getHeader().setColumnName (colTarget, tr ("Effect"));
        addBtn.setTooltip (tr ("Add this mapping to the input's effects"));
        resized();
    }

    void refresh()
    {
        Target prev;
        bool hadPrev = false;
        if (auto* t = selectedTarget()) { prev = *t; hadPrev = true; }

        targets.clear();
        targetBox.clear (dontSendNotification);
        if (const auto* def = currentProgram())
        {
            // Every instrument and effect: a plugin's parameters, and the thing itself (on, off, its level) for any of them.
            for (int s = 0; s < (int) def->slots.size(); ++s)
            {
                targets.push_back ({ s, -1, String (s + 1) + ": " + def->slots[(size_t) s].displayName() });
                const auto& midiChain = def->slots[(size_t) s].midiEffects;
                for (int e = 0; e < (int) midiChain.size(); ++e)
                    targets.push_back ({ ProgramDef::midiChainOf (s), e, String (s + 1) + " > " + tr ("MIDI effect {n}", { { "n", String (e + 1) } }) + ": " + midiChain[(size_t) e].displayName() });
                for (int e = 0; e < (int) def->slots[(size_t) s].effects.size(); ++e)
                    targets.push_back ({ s, e, String (s + 1) + " > " + tr ("effect {n}", { { "n", String (e + 1) } }) + ": " + def->slots[(size_t) s].effects[(size_t) e].displayName() });
            }
            for (int e = 0; e < (int) def->effects.size(); ++e)
                targets.push_back ({ -1, e, tr (isRack() ? "Input effect {n}" : "Sound effect {n}", { { "n", String (e + 1) } }) + ": " + def->effects[(size_t) e].displayName() });
            // The sound's sends: a pedal switches one, a knob is its level.
            if (! isRack() && addrInput() >= 0)
                for (int k = 0; k < (int) engine.getSetup().sends.size(); ++k)
                    targets.push_back ({ MappingDef::sendTarget (k), -1, tr ("Amount of {name}", { { "name", engine.getSetup().sends[(size_t) k].name } }) });
        }
        for (int i = 0; i < (int) targets.size(); ++i)
            targetBox.addItem (targets[(size_t) i].label, i + 1);

        int reselect = targets.empty() ? 0 : 1;
        if (hadPrev)
            for (int i = 0; i < (int) targets.size(); ++i)
                if (targets[(size_t) i].slot == prev.slot && targets[(size_t) i].effect == prev.effect) reselect = i + 1;
        if (reselect > 0) targetBox.setSelectedId (reselect, dontSendNotification);

        fillParams();
        table.updateContent();
        table.repaint();
        updateButtons();
        const auto summary = owner.keyboardKnobsSummary();
        knobsLine.setText (summary.isNotEmpty() ? tr ("Physical knobs 1-8: {summary}", { { "summary", summary } }) : String (tr ("Physical knobs 1-8: set on each instrument, with its Physical knobs button")), dontSendNotification);
        knobsBtn.setEnabled (summary.isNotEmpty());
    }

    /** Another Learn was pressed: this one is off. */
    void stopLearning() { learnBtn.setToggleState (false, dontSendNotification); }

    void onKeyboardKnob (int knob)
    {
        learnBtn.setToggleState (false, dontSendNotification);
        haveSource = false;
        sourceLabel.setText (tr ("physical knob {knob}", { { "knob", String (knob + 1) } }), dontSendNotification);
        owner.showStatus (tr ("That is physical knob {knob}: it follows the instrument's Physical knobs, so it is never a mapping. Learn a pedal, wheel or slider instead.", { { "knob", String (knob + 1) } }));
        updateButtons();
    }

    void onLearn (MappingDef::Source s, int number)
    {
        learnedSource = s;
        learnedNumber = number;
        haveSource = true;
        learnBtn.setToggleState (false, dontSendNotification);
        MappingDef tmp; tmp.source = s; tmp.number = number;
        sourceLabel.setText (tmp.sourceDescription(), dontSendNotification);
        owner.showStatus (tr ("Learned {sourceDescription}. Pick a parameter and click Add.", { { "sourceDescription", tmp.sourceDescription() } }));
        updateButtons();
    }

    void onTouched (int slot, int effect, int paramIndex)
    {
        touchedSlot = slot; touchedEffect = effect; touchedParam = paramIndex;
        touchedBtn.setEnabled (true);
        if (auto* plugin = engine.getPlugin (addrInput(), addrProgram(), slot, effect))
            for (auto& p : plugin->getParameters())
                if (p.index == paramIndex)
                    touchedBtn.setButtonText (tr ("Use last moved: {substring}", { { "substring", p.name.substring (0, 24) } }));
    }

    void paintOverChildren (Graphics& g) override
    {
        if (getNumRows() > 0) return;
        g.setColour (textDim);
        g.setFont (FontOptions (13.0f));
        g.drawFittedText (isRack() ? String (tr ("No pedals or knobs work these effects yet.\n\nTo make one: press Learn MIDI, move a pedal or knob, "
                                             "pick the effect and what it should do (On / off for a pedal), then Add."))
                                   : String (tr ("No mappings in this sound.\n\nTo make one: press Learn MIDI, move a knob or pedal on your keyboard, "
                                             "pick the instrument or effect and the parameter it should move, then Add.")),
                          table.getBounds().withTrimmedTop (22).reduced (24), Justification::centred, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        if (header.isVisible()) header.setBounds (r.removeFromTop (22));
        if (knobsLine.isVisible())
        {
            auto knobsRow = r.removeFromTop (22);
            knobsBtn.setBounds (knobsRow.removeFromRight (124).reduced (0, 1));
            knobsRow.removeFromRight (6);
            knobsLine.setBounds (knobsRow);
            r.removeFromTop (2);
        }
        auto editor = r.removeFromBottom (3 * 26 + 8);
        r.removeFromBottom (4);
        table.setBounds (r);

        auto row1 = editor.removeFromTop (24);
        targetBox.setBounds (row1.removeFromLeft (220)); row1.removeFromLeft (4);
        touchedBtn.setBounds (row1.removeFromRight (200)); row1.removeFromRight (4);
        paramBox.setBounds (row1);
        editor.removeFromTop (4);

        auto row2 = editor.removeFromTop (24);
        learnBtn.setBounds (row2.removeFromLeft (100)); row2.removeFromLeft (4);
        sourceLabel.setBounds (row2.removeFromLeft (100)); row2.removeFromLeft (4);
        passToggle.setBounds (row2.removeFromRight (120));
        flipToggle.setBounds (row2.removeFromRight (150));
        auto half = row2.getWidth() / 2;
        minSlider.setBounds (row2.removeFromLeft (half).reduced (2, 0));
        maxSlider.setBounds (row2.reduced (2, 0));
        editor.removeFromTop (4);

        auto row3 = editor.removeFromTop (24);
        addBtn.setBounds (row3.removeFromLeft (100)); row3.removeFromLeft (4);
        updateBtn.setBounds (row3.removeFromLeft (100)); row3.removeFromLeft (4);
        removeBtn.setBounds (row3.removeFromLeft (100));
        templateBtn.setBounds (row3.removeFromRight (120)); row3.removeFromRight (4);
        suggestBtn.setBounds (row3.removeFromRight (110));
        fitRow ({ &addBtn, &updateBtn, &removeBtn, &suggestBtn, &templateBtn });
    }

    // TableListBoxModel
    int getNumRows() override
    {
        auto* d = currentProgram();
        if (d == nullptr) return 0;
        return (int) d->mappings.size() + (int) std::count_if (d->panel.begin(), d->panel.end(), [] (const PanelKnob& k) { return k.cc > 0; });
    }

    /** The rows after the mappings: the knobs and switches of its own the sound has
        that a controller turns too (PanelKnob). Which one a row is, and its place among its chain's. */
    struct PanelRow { const PanelKnob* knob = nullptr; int index = -1; };
    PanelRow panelRow (int row) const
    {
        auto* d = currentProgram();
        if (d == nullptr || row < (int) d->mappings.size()) return {};
        int left = row - (int) d->mappings.size();
        for (size_t i = 0; i < d->panel.size(); ++i)
            if (d->panel[i].cc > 0 && left-- == 0)
                return { &d->panel[i], (int) std::count_if (d->panel.begin(), d->panel.begin() + (ptrdiff_t) i, [&] (const PanelKnob& k) { return k.slot == d->panel[i].slot; }) };
        return {};
    }
    bool isMapping (int row) const { auto* d = currentProgram(); return d != nullptr && isPositiveAndBelow (row, (int) d->mappings.size()); }

    void cellDoubleClicked (int row, int, const MouseEvent&) override
    {
        if (const auto k = panelRow (row); k.knob != nullptr) owner.editPanel (addrInput(), addrProgram(), k.knob->slot, k.index);
    }

    String getCellTooltip (int row, int) override
    {
        return panelRow (row).knob != nullptr ? String (tr ("One of the sound's own knobs, and the controller that turns it too. Double-click to change what it turns; Remove takes the controller off it"))
                                              : String();
    }

    String panelCell (const PanelKnob& k, int col) const
    {
        const bool one = k.targets.size() == 1 && ! k.targets[0].isOnOff();
        switch (col)
        {
            case colSource:
            {
                const int taken = engine.keyboardKnobFor (realInput(), k.cc);
                return tr ("CC {cc}{taken}", { { "cc", String (k.cc) }, { "taken", (taken >= 0 ? "  " + tr ("(taken by physical knob {n})", { { "n", String (taken + 1) } }) : String()) } });
            }
            case colTarget: return tr (k.isSwitch ? "Switch: {name}" : "Knob: {name}", { { "name", k.name } });
            case colParam:
            {
                if (k.targets.empty()) return tr ("turns nothing yet");
                const auto& t = k.targets[0];
                const auto what = t.isOnOff() ? String (tr ("on / off")) : t.paramName.isNotEmpty() ? t.paramName : t.paramId;
                return what + (k.targets.size() > 1 ? "  " + tr ("and {n} more", { { "n", String ((int) k.targets.size() - 1) } }) : String()) + (k.isSwitch && k.latch ? "   " + tr ("(each press flips it)") : String());
            }
            case colMin: return one ? String (k.targets[0].minValue, 2) : String ("-");
            case colMax: return one ? String (k.targets[0].maxValue, 2) : String ("-");
            default: return "-";
        }
    }

    void paintRowBackground (Graphics& g, int row, int, int, bool selected) override
    {
        g.fillAll (selected ? perf::theme::selected : (row % 2 ? bgRow : bgPanel));
    }

    void paintCell (Graphics& g, int row, int col, int w, int h, bool) override
    {
        auto* def = currentProgram();
        if (def == nullptr || row < 0) return;
        if (const auto k = panelRow (row); k.knob != nullptr)
        {
            g.setColour (Colours::white);
            g.setFont (FontOptions (13.0f));
            g.drawText (panelCell (*k.knob, col), 4, 0, w - 8, h, Justification::centredLeft, true);
            return;
        }
        if (! isMapping (row)) return;
        const auto& m = def->mappings[(size_t) row];
        String text;
        switch (col)
        {
            case colSource:
                text = m.sourceDescription();
                // A controller the keyboard's knobs take never reaches a mapping: say so where it is set.
                if (m.source == MappingDef::Source::CC)
                    if (const int k = engine.keyboardKnobFor (realInput(), m.number); k >= 0)
                        text << "  " << tr ("(taken by physical knob {n})", { { "n", String (k + 1) } });
                break;
            case colTarget: text = targetLabel (m.slot, m.effect); break;
            case colParam:  text = (m.paramName.isNotEmpty() ? m.paramName : m.paramId) + (m.toggle ? "   " + tr ("(each press flips it)") : String()); break;
            case colMin:    text = String (m.minValue, 2); break;
            case colMax:    text = String (m.maxValue, 2); break;
            case colPass:   text = m.passThrough ? tr ("yes") : "-"; break;
            default: break;
        }
        g.setColour (Colours::white);
        g.setFont (FontOptions (13.0f));
        g.drawText (text, 4, 0, w - 8, h, Justification::centredLeft, true);
    }

    void selectedRowsChanged (int row) override
    {
        auto* def = currentProgram();
        if (def == nullptr || row < 0 || row >= (int) def->mappings.size()) { updateButtons(); return; }
        const auto& m = def->mappings[(size_t) row];
        learnedSource = m.source; learnedNumber = m.number; haveSource = true;
        sourceLabel.setText (m.sourceDescription(), dontSendNotification);
        for (int i = 0; i < (int) targets.size(); ++i)
            if (targets[(size_t) i].slot == m.slot && targets[(size_t) i].effect == m.effect)
                targetBox.setSelectedId (i + 1, dontSendNotification);
        fillParams();
        for (int i = 0; i < paramIds.size(); ++i)
            if (paramIds[i] == m.paramId) { paramBox.setSelectedId (i + 1, dontSendNotification); break; }
        minSlider.setValue (m.minValue, dontSendNotification);
        maxSlider.setValue (m.maxValue, dontSendNotification);
        passToggle.setToggleState (m.passThrough, dontSendNotification);
        flipToggle.setToggleState (m.toggle, dontSendNotification);
        updateButtons();
    }

private:
    /** MIDI channel the target plugin receives on: the slot's forced channel if set,
        else the input's channel (0 = omni / unknown). */
    int channelInto (const Target& t) const
    {
        const auto& inputs = engine.getSetup().inputs;
        const int in = realInput();
        int ch = (in >= 0 && in < (int) inputs.size()) ? inputs[(size_t) in].channel : 0;
        if (auto* def = currentProgram(); def != nullptr && t.slot >= 0 && t.slot < (int) def->slots.size()
                                           && def->slots[(size_t) t.slot].outChannel > 0)
            ch = def->slots[(size_t) t.slot].outChannel;
        return ch;
    }

    const ProgramDef* currentProgram() const { return engine.findDef (addrInput(), addrProgram()); }

    String targetLabel (int slot, int effect) const
    {
        for (auto& t : targets)
            if (t.slot == slot && t.effect == effect) return t.label;
        if (const int k = MappingDef::sendOf (slot); k >= 0)
            return k < (int) engine.getSetup().sends.size() ? tr ("Amount of {name}", { { "name", engine.getSetup().sends[(size_t) k].name } }) : tr ("Shared effect {k}", { { "k", String (k + 1) } });
        if (slot < 0) return tr (isRack() ? "Input effect {n}" : "Sound effect {n}", { { "n", String (effect + 1) } });
        return String (slot + 1) + (effect >= 0 ? " > " + tr ("effect {n}", { { "n", String (effect + 1) } }) : String());
    }

    const Target* selectedTarget() const
    {
        const int i = targetBox.getSelectedId() - 1;
        return (i >= 0 && i < (int) targets.size()) ? &targets[(size_t) i] : nullptr;
    }

    void fillParams()
    {
        const String prev = paramBox.getSelectedId() > 0 && paramBox.getSelectedId() <= paramIds.size()
                                ? paramIds[paramBox.getSelectedId() - 1] : String();
        paramBox.clear (dontSendNotification);
        paramIds.clear();
        auto* t = selectedTarget();
        auto* plugin = t != nullptr ? engine.getPlugin (addrInput(), addrProgram(), t->slot, t->effect) : nullptr;
        paramIndices.clear();
        int id = 1, reselect = 0;
        const auto* shownProg = currentProgram();
        const bool sharedTarget = t != nullptr && t->effect < 0 && shownProg != nullptr && t->slot >= 0
                               && t->slot < (int) shownProg->slots.size() && shownProg->slots[(size_t) t->slot].isShared();
        if (t != nullptr)
        {
            /* The thing itself comes first: a pedal that switches a layer or
               an effect, a knob that is its level. No plugin needed, so a
               hardware synth or the GM player can be switched the same way. */
            const bool instrument = t->effect < 0;
            auto builtIn = [&] (const String& pid, const String& name)
            {
                paramBox.addItem (name, id);
                paramIds.add (pid);
                paramIndices.add (-1);
                if (pid == prev) reselect = id;
                ++id;
            };
            builtIn ("#on",     instrument ? tr ("On / off  (pedal down = on)") : tr ("On / off  (pedal down = on, up = bypassed)"));
            builtIn ("#toggle", tr ("On / off, toggled by each press"));
            // A shared instrument's level is its own, set in its window: no fader here to move.
            if (instrument && ! sharedTarget) builtIn ("#level", tr ("Level  (the fader: -60 dB to +12)"));
        }
        if (plugin == nullptr)
        {
            paramBox.setTextWhenNothingSelected (MappingDef::sendOf (t != nullptr ? t->slot : 0) >= 0 ? tr ("(a shared effect: on and off, or how much of it)")
                                                 : sharedTarget ? tr ("(a shared instrument: set it in its own window)")
                                                 : t != nullptr ? tr ("(plugin not loaded)") : tr ("(no plugin)"));
            if (reselect > 0) paramBox.setSelectedId (reselect, dontSendNotification);
            updateButtons();
            return;
        }
        paramBox.setTextWhenNothingSelected (tr ("Choose parameter..."));
        paramBox.setPreferredChannel (channelInto (*t));
        for (auto& p : plugin->getParameters())
        {
            paramBox.addItem (p, id);
            paramIds.add (p.id);
            paramIndices.add (p.index);
            if (paramIds[paramIds.size() - 1] == prev) reselect = id;
            ++id;
        }
        if (reselect > 0) paramBox.setSelectedId (reselect, dontSendNotification);
        updateButtons();
    }

    void useTouched()
    {
        if (touchedParam < 0) return;
        for (int i = 0; i < (int) targets.size(); ++i)
            if (targets[(size_t) i].slot == touchedSlot && targets[(size_t) i].effect == touchedEffect)
                targetBox.setSelectedId (i + 1, dontSendNotification);
        fillParams();
        const int pos = paramIndices.indexOf (touchedParam);
        if (pos >= 0)
            paramBox.setSelectedId (pos + 1, dontSendNotification);
        updateButtons();
    }

    std::optional<MappingDef> makeMapping()
    {
        auto* t = selectedTarget();
        const int pi = paramBox.getSelectedId() - 1;
        if (! haveSource) { owner.showStatus (tr ("Click Learn MIDI and move a controller first.")); return {}; }
        if (t == nullptr || pi < 0 || pi >= paramIds.size()) { owner.showStatus (tr ("Choose a target plugin and a parameter.")); return {}; }
        MappingDef m;
        m.source = learnedSource; m.number = learnedNumber;
        m.slot = t->slot; m.effect = t->effect; m.paramId = paramIds[pi];
        m.paramName = paramBox.getItemText (pi);
        m.minValue = (float) minSlider.getValue();
        m.maxValue = (float) maxSlider.getValue();
        m.passThrough = passToggle.getToggleState();
        m.toggle = flipToggle.getToggleState();
        return m;
    }

    void updateButtons()
    {
        const bool canMake = haveSource && targetBox.getSelectedId() > 0 && paramBox.getSelectedId() > 0;
        addBtn.setEnabled (canMake);
        updateBtn.setEnabled (canMake && isMapping (table.getSelectedRow()));
        removeBtn.setEnabled (table.getSelectedRow() >= 0);
        touchedBtn.setEnabled (touchedParam >= 0);

        auto* t = selectedTarget();
        const bool loaded = t != nullptr && engine.getPlugin (addrInput(), addrProgram(), t->slot, t->effect) != nullptr;
        suggestBtn.setEnabled (loaded);
        int mappedHere = 0;
        if (auto* def = currentProgram(); def != nullptr && t != nullptr)
            for (auto& m : def->mappings) if (m.slot == t->slot && m.effect == t->effect) ++mappedHere;
        templateBtn.setEnabled (loaded && mappedHere > 0);
    }

    const PluginDescription* targetDescription (const Target& t) const
    {
        auto* def = currentProgram();
        if (def == nullptr) return nullptr;
        if (t.effect < 0) return (t.slot >= 0 && t.slot < (int) def->slots.size()) ? &def->slots[(size_t) t.slot].plugin : nullptr;
        auto* chain = def->chainFor (t.slot);
        return (chain != nullptr && t.effect < (int) chain->size()) ? &(*chain)[(size_t) t.effect].plugin : nullptr;
    }

    void showSuggestions()
    {
        auto* t = selectedTarget();
        auto* def = currentProgram();
        if (t == nullptr || def == nullptr) return;
        auto* plugin = engine.getPlugin (addrInput(), addrProgram(), t->slot, t->effect);
        auto* desc = targetDescription (*t);
        if (plugin == nullptr || desc == nullptr) { owner.showStatus (tr ("Plugin is not loaded")); return; }

        auto suggestions = suggestMappings (plugin->getParameters(), *desc, engine.getPluginHost().getMappingTemplates(), t->slot, t->effect, def->mappings);
        auto* content = new SuggestionsComponent (engine, addrInput(), addrProgram(), t->label, std::move (suggestions));
        perf::theme::launchDialog (content, tr ("Suggested mappings"), 0, 0, false);
    }

    void saveTemplate()
    {
        auto* t = selectedTarget();
        auto* def = currentProgram();
        if (t == nullptr || def == nullptr) return;
        auto* desc = targetDescription (*t);
        if (desc == nullptr) return;
        std::vector<MappingDef> mine;
        for (auto& m : def->mappings)
            if (m.slot == t->slot && m.effect == t->effect) mine.push_back (m);
        if (mine.empty()) { owner.showStatus (tr ("No mappings on this target to save")); return; }
        engine.getPluginHost().getMappingTemplates().set (*desc, mine);
        owner.showStatus (tr ("Saved {mine} mappings as the template for {name}. Suggest... will offer them for any {name2}.", { { "mine", String ((int) mine.size()) }, { "name", desc->name }, { "name2", desc->name } }));
    }

    Engine& engine;
    MainComponent& owner;
    Label header { {}, tr ("MIDI MAPPINGS  (this sound only: a pedal, wheel or slider moves one parameter)") };
    Label knobsLine;
    TextButton knobsBtn { tr ("Physical knobs") };
    TableListBox table;
    ComboBox targetBox;
    ParamPicker paramBox;
    std::vector<Target> targets;
    StringArray paramIds;
    Array<int> paramIndices;
    TextButton touchedBtn { tr ("Use last moved") }, learnBtn { tr ("Learn MIDI") }, addBtn { tr ("Add") }, updateBtn { tr ("Update") }, removeBtn { tr ("Remove") },
               suggestBtn { tr ("Suggest...") }, templateBtn { tr ("Save template") };
    Label sourceLabel { {}, tr ("(nothing learned)") };
    Slider minSlider, maxSlider;
    ToggleButton passToggle { tr ("Pass through") };
    ToggleButton flipToggle { tr ("Each press flips it") };
    MappingDef::Source learnedSource = MappingDef::Source::CC;
    int learnedNumber = 1;
    bool haveSource = false;
    int touchedSlot = -1, touchedEffect = -1, touchedParam = -1;
};

//==============================================================================
/** The ranges of an input's own effects' pedals and knobs, for who wants more
    than Learn: the mappings table of a sound, pointed at the input's effects. */
class InputEffectControls : public Component,
                            private Engine::Listener
{
public:
    InputEffectControls (Engine& e, MainComponent& o, int inputIndex) : engine (e), input (inputIndex), mappings (e, o)
    {
        engine.addListener (this);
        mappings.address = [this] { return std::make_pair (Engine::inputRackAddress (input), 0); };
        mappings.showAsRack();
        addAndMakeVisible (mappings);
        mappings.refresh();
    }
    ~InputEffectControls() override { engine.removeListener (this); }
    void resized() override { mappings.setBounds (getLocalBounds().reduced (6)); }

private:
    void inputEffectsChanged (int i) override
    {
        if (i == input) MessageManager::callAsync ([self = SafePointer<InputEffectControls> (this)] { if (self != nullptr) self->mappings.refresh(); });
    }
    void setupChanged() override { mappings.refresh(); }
    void parameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex) override
    {
        if (inputIndex == Engine::inputRackAddress (input) && program == 0) mappings.onTouched (slot, effect, paramIndex);
    }

    Engine& engine;
    int input;
    MappingsPanel mappings;
};

/** What a sound is called, or one of its instruments. */
static String soundTitle (const ProgramDef& d, int program, int slot)
{
    if (slot >= 0) return slot < (int) d.slots.size() ? d.slots[(size_t) slot].displayName() : String();
    return d.name.isNotEmpty() ? d.name : tr ("Sound {n}", { { "n", String (program).paddedLeft ('0', 3) } });
}

/** The effects of an input, an output, a send effect or a sound (or one of
    its instruments): one window for all of them, each effect a card in the order the sound goes through them. */
class EffectsWindow : public Component,
                      private Engine::Listener
{
public:
    enum class Of { input, output, send, sound };

    /** `inProgram` and `ofSlot`: which sound of the input's, and which instrument of it (-1: the whole sound). */
    EffectsWindow (Engine& e, MainComponent& o, Of whose, int which, int inProgram = 0, int ofSlot = -1)
        : engine (e), owner (o), of (whose), index (which), program (inProgram), slot (ofSlot), chain (e, o, ofSlot)
    {
        engine.addListener (this);
        chain.showAsCards();
        chain.address = [this] { return std::make_pair (addr(), program); };
        chain.onLearned = [this] { later(); };
        addAndMakeVisible (about);
        about.setColour (Label::textColourId, textDim);
        about.setFont (FontOptions (13.0f));
        about.setJustificationType (Justification::centredLeft);
        about.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (view);
        view.setViewedComponent (&chain, false);
        view.setScrollBarsShown (true, false);
        addChildComponent (moreBtn);
        if (of == Of::input)
        {
            moreBtn.setButtonText (tr ("Pedal ranges..."));
            moreBtn.setTooltip (tr ("For more than Learn does: which setting each pedal or knob moves, and how far"));
            moreBtn.onClick = [this]
            {
                auto* content = new InputEffectControls (engine, owner, index);
                content->setSize (700, 380);
                perf::theme::launchDialog (content, tr ("{name}: pedals and knobs on its effects", { { "name", name() } }), 0, 0);
            };
        }
        else if (of == Of::send)
        {
            moreBtn.setVisible (true);
            moreBtn.setButtonText (tr ("Shared effect settings..."));
            moreBtn.setTooltip (tr ("Its name, its level and the output it plays on; and adding or removing shared effects"));
            moreBtn.onClick = [this] { owner.showSends (index); };
            if (const auto* d = def()) seen = (int) d->effects.size();
        }
        refresh();
        // As tall as what is in it, with room for an effect more
        const int around = 10 + 24 + 8 + 8 + 28 + 10;
        setSize (620, jlimit (300, 600, chain.preferredHeight() + EffectChainComponent::cardHeight + around));
    }
    ~EffectsWindow() override { engine.removeListener (this); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        about.setBounds (r.removeFromTop (24));
        r.removeFromTop (8);
        if (moreBtn.isVisible())
        {
            auto foot = r.removeFromBottom (28);
            moreBtn.setBounds (foot.removeFromRight (roomFor (moreBtn, 120, 28)));
            r.removeFromBottom (8);
        }
        view.setBounds (r);
        chain.setSize (view.getMaximumVisibleWidth(), chain.preferredHeight());
        chain.setSize (view.getMaximumVisibleWidth(), chain.preferredHeight());     // the scroll bar may have come with that
    }

private:
    int addr() const { return of == Of::sound ? index : of == Of::input ? Engine::inputRackAddress (index) : of == Of::output ? Engine::outputAddress (index) : Engine::sendAddress (index); }
    const ProgramDef* def() const { return engine.programAt (addr(), program); }
    String name() const
    {
        const auto& s = engine.getSetup();
        if (of == Of::sound)  { const auto* d = def(); return d == nullptr ? String() : soundTitle (*d, program, slot); }
        if (of == Of::input)  return index < (int) s.inputs.size()  ? s.inputs[(size_t) index].name  : String();
        if (of == Of::output) return index < (int) s.outputs.size() ? s.outputs[(size_t) index].name : String();
        return index < (int) s.sends.size() ? s.sends[(size_t) index].name : String();
    }

    void refresh()
    {
        const auto* d = def();
        if (d == nullptr || name().isEmpty() || d->chainFor (slot) == nullptr) { setEnabled (false); return; }
        const auto& inputs = engine.getSetup().inputs;
        about.setText (of == Of::output ? tr ("On everything {name} plays, just before its fader.", { { "name", name() } })
                       : of == Of::sound ? (slot >= 0 ? tr ("On {name} alone, in this sound.", { { "name", name() } }) : tr ("On all of {name}, after its instruments. Other sounds do not get them.", { { "name", name() } }))
                       : of == Of::send ? tr ("Every input that uses {name} goes through these.", { { "name", name() } })
                       : inputs[(size_t) index].isTrack() ? tr ("On the instruments that play your songs' MIDI files.")
                       : inputs[(size_t) index].isAudio() ? tr ("On {name}, before its sound: they stay when you change sounds.", { { "name", name() } })
                                                          : tr ("On {name}, after its sound: they stay when you change sounds.", { { "name", name() } }), dontSendNotification);
        chain.rebuild (*d->chainFor (slot), addr(), program);
        if (of == Of::input) moreBtn.setVisible (! d->effects.empty());
        resized();
    }
    // Deferred, as the Outputs window does: a card's button may be the one asking.
    void later() { MessageManager::callAsync ([self = SafePointer<EffectsWindow> (this)] { if (self != nullptr) self->refresh(); }); }
    void inputEffectsChanged (int i) override { if (of == Of::input && i == index) later(); }
    void outputsChanged() override            { if (of == Of::output) later(); }
    void sendsChanged() override              { if (of == Of::send) { sendGotEffects (engine, owner, index, seen); later(); } }
    void setupChanged() override              { later(); }
    void programContentChanged (int i, int p) override { if (of == Of::sound && i == index && p == program) later(); }
    void slotLiveChanged (int i, int p, int) override  { if (of == Of::sound && i == index && p == program) later(); }

    Engine& engine;
    MainComponent& owner;
    Of of;
    int index, program, slot, seen = 0;
    Label about;
    Viewport view;
    TextButton moreBtn;
    EffectChainComponent chain;
};

//==============================================================================
/** The one table of what every control does, in two tabs: This program (a
    pedal, wheel or slider moves one parameter: the mappings) and Everywhere
    (the rig's pedals, each output's volume, and each keyboard's own jobs and
    taught knobs). One question, one place: "what does this pedal do?" is
    answered here, whichever kind of job it has. */
class ControlsPanel : public Component
{
public:
    ControlsPanel (Engine& e, MainComponent& o) : engine (e), owner (o), mappings (e, o)
    {
        styleHeader (header);
        addAndMakeVisible (header);
        for (auto* b : { &programTab, &everywhereTab, &learnedTab })
        {
            addAndMakeVisible (b);
            b->setClickingTogglesState (true);
            b->setRadioGroupId (77);
            b->setColour (TextButton::buttonOnColourId, accentDim);
            b->onClick = [this] { showTab(); };
        }
        programTab.setTooltip (tr ("A pedal, wheel or slider that moves one parameter, in this sound only"));
        everywhereTab.setTooltip (tr ("The set list, the track, the tempo, the loop and the outputs' volume from a pedal on any keyboard; and each keyboard's own jobs and knobs"));
        learnedTab.setTooltip (tr ("Every knob, pedal, button and key that was given something to do: what it does and where, to change or forget"));
        programTab.setToggleState (true, dontSendNotification);
        mappings.hideHeader();
        addAndMakeVisible (mappings);
        learned.reset (createLearnedList (engine, [this] (const String& said) { if (onEdited) onEdited(); owner.showStatus (said); }));
        addChildComponent (*learned);
        addChildComponent (noHub);
        noHub.setColour (Label::textColourId, textDim);
        noHub.setJustificationType (Justification::centred);
    }

    /** The hub the Everywhere tab is built on; none while it is not there. */
    void setHub (SurfaceHub* h)
    {
        pedals.reset();
        if (h != nullptr)
        {
            pedals.reset (createPedalsView (engine, *h, [this] { if (onEdited) onEdited(); }));
            addChildComponent (*pedals);
        }
        showTab();
    }
    void showEverywhere()                   { everywhereTab.setToggleState (true, dontSendNotification); showTab(); }
    void showThisProgram()                  { programTab.setToggleState (true, dontSendNotification); showTab(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        auto top = r.removeFromTop (22);
        learnedTab.setBounds (top.removeFromRight (roomFor (learnedTab, 90, 20)).reduced (0, 1)); top.removeFromRight (4);
        everywhereTab.setBounds (top.removeFromRight (220).reduced (0, 1)); top.removeFromRight (4);
        programTab.setBounds (top.removeFromRight (110).reduced (0, 1)); top.removeFromRight (8);
        header.setBounds (top);
        header.setVisible (top.getWidth() >= GlyphArrangement::getStringWidthInt (header.getFont(), header.getText()) + 8);      // whole, or not at all
        const auto body = getLocalBounds().withTrimmedTop (30);
        mappings.setBounds (body);
        if (pedals != nullptr) pedals->setBounds (body);
        learned->setBounds (body);
        noHub.setBounds (body);
    }

    std::function<void()> onEdited;
private:
    Engine& engine;
    MainComponent& owner;
public:
    MappingsPanel mappings;

private:
    void showTab()
    {
        const bool program = programTab.getToggleState();
        mappings.setVisible (program);
        if (pedals != nullptr) pedals->setVisible (everywhereTab.getToggleState());
        noHub.setVisible (everywhereTab.getToggleState() && pedals == nullptr);
        learned->setVisible (learnedTab.getToggleState());
        resized();
    }

    Label header { {}, tr ("CONTROLS") };
    TextButton programTab { tr ("This sound") }, everywhereTab { tr ("Everywhere, and each keyboard") }, learnedTab { tr ("Learned") };
    std::unique_ptr<Component> pedals, learned;
    Label noHub { {}, tr ("Starting up...") };
};

//==============================================================================
//  MainComponent
//==============================================================================
bool MainComponent::looksLikeAraPlugin (const PluginDescription& d)
{
    // JUCE doesn't expose the OnlyARA sub-category, so fall back to the name.
    return d.name.containsWholeWordIgnoreCase ("ARA") || d.category.containsIgnoreCase ("ARA");
}

static String shownPath (const File&);

struct MainComponent::HandOver
{
    File file;
    bool dirty = false, newerFile = false, overwriteWarned = false, autosaveToKeep = false, updateInstalled = false;
    int selectedInput = 0;
    String systemVolumeChecked;
    SoundsPacks::News soundsNews;
    double lastSoundsCheck = 0.0;
    std::unique_ptr<ControlMapLibrary> controlMaps;      // before the hub, which reads it: it goes after it
    std::unique_ptr<SurfaceHub> surfaceHub;
    std::unique_ptr<RemoteServer> remote;
    std::unique_ptr<OscControl> osc;
};

std::shared_ptr<MainComponent::HandOver> MainComponent::handOver()
{
    auto h = std::make_shared<HandOver>();
    keyboardPanel->releaseAll();
    finishAutosaves();
    h->file = currentFile;
    h->dirty = unsavedChanges(); h->newerFile = newerFile; h->overwriteWarned = overwriteWarned;
    h->autosaveToKeep = autosaveToKeep; h->updateInstalled = updateInstalled;
    h->selectedInput = selectedInput;
    h->systemVolumeChecked = systemVolumeChecked;
    h->soundsNews = soundsNews; h->lastSoundsCheck = lastSoundsCheck;
    // Nothing of this window is called from them any more. The panels here let go of the hub before it leaves.
    stagePanel->setHub (nullptr);
    controlsPanel->setHub (nullptr);
    setLearnHub (nullptr);
    surfaceHub->onEdited = nullptr; surfaceHub->onSurfacesChanged = nullptr; surfaceHub->onSurfaceProblem = nullptr;
    h->controlMaps = std::move (controlMaps);
    h->surfaceHub = std::move (surfaceHub);
    if (remote != nullptr)
    {
        remote->onEdited = nullptr; remote->onSoundList = nullptr; remote->onSoundChoose = nullptr; remote->onSoundFavorite = nullptr;
        remote->onSetupName = nullptr; remote->onSetupList = nullptr; remote->onSetupSave = nullptr; remote->onSetupOpen = nullptr;
        h->remote = std::move (remote);
    }
    h->osc = std::move (osc);
    return h;
}

MainComponent::MainComponent (Engine& e, PropertiesFile& s, const File& initialSetup, std::shared_ptr<HandOver> from) : engine (e), settings (s)
{
    pluginRatings = std::make_unique<PluginRatings> (settings.getFile().getParentDirectory().getChildFile ("Plugin ratings.json"));
    menuRatings = pluginRatings.get();
    inputsPanel   = std::make_unique<InputsPanel> (engine, *this);
    programsPanel = std::make_unique<ProgramsPanel> (engine, *this);
    slotsPanel    = std::make_unique<SlotsPanel> (engine, *this);
    controlsPanel = std::make_unique<ControlsPanel> (engine, *this);
    controlsPanel->onEdited = [this] { markDirty(); };
    mappingsPanel = &controlsPanel->mappings;
    for (auto* c : std::initializer_list<Component*> { inputsPanel.get(), programsPanel.get(), slotsPanel.get(), controlsPanel.get() })
        addAndMakeVisible (c);

    for (auto* b : { &newBtn, &openBtn, &saveBtn, &saveAsBtn, &audioBtn, &pluginsBtn, &panicBtn })
        addAndMakeVisible (b);
    newBtn.onClick         = [this] { newSetup(); };
    openBtn.onClick        = [this] { openSetup(); };
    saveBtn.onClick        = [this] { saveSetup (false); };
    saveAsBtn.onClick      = [this] { saveSetup (true); };
    audioBtn.onClick       = [this] { showAudioSettings(); };
    pluginsBtn.onClick     = [this] { showPluginManager(); };
    panicBtn.onClick       = [this] { engine.panic(); engine.stopTrack(); showStatus (tr ("Panic: all notes off, backing track stopped")); };
    panicBtn.setColour (TextButton::buttonColourId, Colours::darkred);
    newBtn.setTooltip (tr ("Start a new, empty setup (inputs, sounds, songs: everything)"));
    openBtn.setTooltip (tr ("Open a setup file (*.stagerig.json)"));
    saveBtn.setTooltip (tr ("Save this setup"));
    saveAsBtn.setTooltip (tr ("Save this setup under a new name"));
    audioBtn.setTooltip (tr ("Audio interface, sample rate and buffer size"));
    pluginsBtn.setTooltip (tr ("Scan for plugins and manage the list"));
    panicBtn.setTooltip (tr ("All notes off, on every instrument and MIDI device"));

    /* What is set up once and then left alone -- the two switches and the two
       occasional actions -- lives in a menu. As toolbar buttons they did not
       fit a 1280-wide window: the tempo readout was squashed to nothing and
       the preload checkbox hidden, on exactly the laptop this runs on. */
    addAndMakeVisible (optionsBtn);
    optionsBtn.setTooltip (tr ("Getting sounds and Windows plugins; your keyboards and pedals; outputs, MIDI clock and Link; the pre-show check and recording; colours and updates"));
    optionsBtn.onClick = [this] { showOptionsWindow (*this); };

    keyboardPanel = std::make_unique<KeyboardPanel> (engine);
    addChildComponent (keyboardPanel.get());
    addAndMakeVisible (keyboardBtn);
    keyboardBtn.setClickingTogglesState (true);
    keyboardBtn.setColour (TextButton::buttonOnColourId, accentDim);
    keyboardBtn.setTooltip (tr ("Show an on-screen keyboard and controllers that play into the selected input, for trying sounds without a keyboard"));
    keyboardBtn.onClick = [this]
    {
        const bool show = keyboardBtn.getToggleState();
        if (! show) keyboardPanel->releaseAll();
        keyboardPanel->setVisible (show);
        settings.setValue ("showKeyboard", show);
        resized();
    };
    keyboardBtn.setToggleState (settings.getBoolValue ("showKeyboard", false), dontSendNotification);
    slotsPanel->firstSteps.onAudio        = [this] { showAudioSettings(); };
    slotsPanel->firstSteps.onFindKeyboard = [this] { inputsPanel->findKeyboard(); };
    slotsPanel->firstSteps.onKeys         = [this] { keyboardBtn.setToggleState (true, sendNotificationSync); };
    slotsPanel->firstSteps.onSound        = [this] { showSoundFinder(); };
    slotsPanel->firstSteps.onDemo         = [this] { openDemo(); };
    keyboardPanel->setVisible (keyboardBtn.getToggleState());
    addAndMakeVisible (mixerBtn);
    mixerBtn.setClickingTogglesState (true);
    mixerBtn.setColour (TextButton::buttonOnColourId, accentDim);
    mixerBtn.setTooltip (tr ("Show the mixer along the bottom: a fader, a mute and a pan for every input, groups, the click, the shared effects and the outputs"));
    mixerBtn.onClick = [this] { showMixerPane (mixerBtn.getToggleState()); };
    mixerBtn.setToggleState (settings.getBoolValue ("showMixer", false), dontSendNotification);
    if (mixerBtn.getToggleState())
        MessageManager::callAsync ([self = SafePointer<MainComponent> (this)] { if (self != nullptr) self->showMixerPane (true); });

    // Stage display: the active program per input, big enough to read from a stand.
    stagePanel = std::make_unique<StagePanel> (engine);
    stagePanel->onEdited = [this] { markDirty(); };
    stagePanel->onSelectInput = [this] (int i) { selectInput (i); };
    stagePanel->selectedInput = [this] { return selectedInput; };
    stagePanel->onOpenKnobs = [this] (int in, int prog, int slot) { showKnobsFor (in, prog, slot); };
    stagePanel->onHeightChanged = [this] { resized(); };
    addChildComponent (stagePanel.get());
    addAndMakeVisible (stageBtn);
    stageBtn.setClickingTogglesState (true);
    stageBtn.setColour (TextButton::buttonOnColourId, accentDim);
    stageBtn.setTooltip (tr ("The performance view: each input's sound in large type, with a front panel of knobs for its sound -- level, pan, and the parameters a player reaches for"));
    stageBtn.onClick = [this]
    {
        const bool show = stageBtn.getToggleState();
        stagePanel->setVisible (show);
        settings.setValue ("showStage", show);
        resized();
    };
    stageBtn.setToggleState (settings.getBoolValue ("showStage", false), dontSendNotification);
    stagePanel->setVisible (stageBtn.getToggleState());

    /* Perform: the editing panes go, and the performance view takes the
       window -- the program in letters a foot high, the knobs under it, the
       set list beside it. For the laptop on a stand behind the player. */
    addAndMakeVisible (performBtn);
    performBtn.setClickingTogglesState (true);
    performBtn.setColour (TextButton::buttonOnColourId, accentDim);
    performBtn.setTooltip (tr ("Perform: hide the editing panes and give the window to the performance view and the set list, big enough to read from the stand"));
    performBtn.onClick = [this]
    {
        settings.setValue ("perform", performBtn.getToggleState());
        stageBtn.setEnabled (! performBtn.getToggleState());    // Perform is the stage view: the button would do nothing
        resized();
    };
    performBtn.setToggleState (settings.getBoolValue ("perform", false), dontSendNotification);
    stageBtn.setEnabled (! performBtn.getToggleState());

    /* Songs and sets. Hidden by default and remembered, like Stage: it is the
       panel you want while building a set and while playing one, and in the way
       the rest of the time. */
    songsPanel = std::make_unique<SongsPanel> (engine);
    songsPanel->onShowPedals = [this] { showPedals(); };
    songsPanel->onStatus = [this] (const String& s) { showStatus (s); };
    songsPanel->onSongLibrary = [this] (bool shareNow) { showSongLibrary (shareNow); };
    songsPanel->selectedInputProvider = [this] { return getSelectedInput(); };
    songsPanel->settings = &settings;

    // Pane dividers: drag to give a pane more room; remembered across runs.
    songsWidth    = settings.getIntValue ("paneSongsWidth",    SongsPanel::preferredWidth);
    inputsWidth   = settings.getIntValue ("paneInputsWidth",   260);
    programsWidth = settings.getIntValue ("paneProgramsWidth", 260);
    for (auto* d : { &songsDivider, &inputsDivider, &programsDivider })
    {
        addAndMakeVisible (d);
        /* A drag works on what is on screen. After the window shrank, the
           stored widths may be wider than the panes could be shown; dragging
           from there changed a number nothing reflected, and the dividers
           seemed stuck until the stored width had come back under the
           limit. Start from the shown widths instead. */
        d->onBegin = [this]
        {
            if (songsPanel != nullptr && songsPanel->isVisible()) songsWidth = songsPanel->getWidth();
            inputsWidth   = inputsPanel->getWidth();
            programsWidth = programsPanel->getWidth();
        };
        d->onRelease = [this] { savePaneWidths(); };
    }
    // Clamped as dragged, so a width that cannot be shown is never stored.
    songsDivider.onDrag    = [this] (int dx)
    {
        /* Dragged well past its minimum, the set list folds away -- the one
           gesture for "I do not use this" -- and comes back from Options at
           a usable width. */
        if (songsWidth + dx < SongsPanel::minimumWidth - 50) { songsWidth = SongsPanel::preferredWidth; setSongsPanelShown (false, true); return; }
        songsWidth = jlimit (SongsPanel::minimumWidth, 900, songsWidth + dx);
        resized();
    };
    inputsDivider.onDrag   = [this] (int dx) { inputsWidth   = jlimit (200, 900, inputsWidth + dx);   resized(); };
    programsDivider.onDrag = [this] (int dx) { programsWidth = jlimit (200, 900, programsWidth + dx); resized(); };
    addChildComponent (songsPanel.get());
    songsPanel->setVisible (settings.getBoolValue ("showSongs", true));

    // The songs and set lists panel has a button like Stage and Keyboard: it is where a gig is built and played.
    addAndMakeVisible (songsBtn);
    songsBtn.setClickingTogglesState (true);
    songsBtn.setColour (TextButton::buttonOnColourId, accentDim);
    songsBtn.setTooltip (tr ("Show the songs and set lists: what every keyboard plays for each number, in order"));
    songsBtn.setToggleState (songsPanel->isVisible(), dontSendNotification);
    songsBtn.onClick = [this] { setSongsPanelShown (songsBtn.getToggleState(), false); };


    addAndMakeVisible (helpBtn);
    helpBtn.setTooltip (tr ("The user manual, without leaving the app"));
    helpBtn.onClick = [] { HelpWindow::show(); };

    addAndMakeVisible (remoteBtn);
    // Lit while tablet control is on; a click opens the Tablets window, where it is turned on and off.
    remoteBtn.setClickingTogglesState (false);
    remoteBtn.setColour (TextButton::buttonOnColourId, accentDim);
    remoteBtn.setTooltip (tr ("Tablets: control StageRig from a tablet on the same wifi, and the bookmarks every tablet shows"));
    remoteBtn.onClick = [this] { showTablets(); };

    /* Tempo. Tapping is the point -- between songs you set it by ear -- but a
       tempo you already know is faster typed than tapped, so the reading is
       also the text box: click it and type. Right-click still has the tap
       controller.

       One click, not two: on stage, a number you have to double-click is a
       number you cannot change. */
    addAndMakeVisible (tempoLabel);
    tempoLabel.setColour (Label::textColourId, Colours::white);
    tempoLabel.setJustificationType (Justification::centredRight);
    tempoLabel.setTooltip (tr ("The tempo every plugin is told. Click to type one; right-click for the pedal that taps it."));
    tempoLabel.setEditable (true, true, false);

    /* Editing shows a box round the number, so it is obvious it can be typed
       in. Until then it reads as a plain label, which is what it was. */
    tempoLabel.setColour (Label::outlineWhenEditingColourId, accent);

    tempoLabel.onEditorShow = [this]
    {
        /* Just the number while editing: "120.0 bpm" would have to be retyped
           in full, and the unit is not in question. */
        if (auto* ed = tempoLabel.getCurrentTextEditor())
        {
            ed->setText (String (engine.getTempoBpm(), 1), false);
            ed->setJustification (Justification::centredRight);
            ed->setInputRestrictions (6, "0123456789.");
            ed->selectAll();
        }
    };

    tempoLabel.onTextChange = [this]
    {
        const auto typed = tempoLabel.getText().retainCharacters ("0123456789.").getDoubleValue();
        if (typed <= 0.0)
        {
            // Not a tempo: put the old one back rather than leaving a blank.
            showStatus (tr ("That is not a tempo."));
            updateTempoLabel();
            return;
        }

        engine.setTempoBpm (typed);
        engine.resetTapTempo();          // a typed tempo ends the tapping
        updateTempoLabel();              // shows what the engine clamped it to
        showStatus (tr ("Tempo {tempoBpm} bpm", { { "tempoBpm", String (engine.getTempoBpm(), 1) } }));
        markDirty();
    };

    /* The tempo lives in the setup, and someone who types one at a music stand
       has no way to reach Ctrl+S -- same reason a program picked from the
       tablet is saved promptly. */

    addAndMakeVisible (tapButton);
    tapButton.setTooltip (tr ("Tap four times in time. Click the number to type a tempo; right-click for the pedal that taps it."));
    tapButton.onClick = [this]
    {
        // A right-click arrives here too; treat it as "configure", not a tap,
        // so someone reaching for the menu does not nudge the tempo.
        if (ModifierKeys::getCurrentModifiers().isPopupMenu()) { showTempoMenu(); return; }
        if (const double bpm = engine.tapTempo(); bpm > 0.0)
            showStatus (tr ("Tempo {bpm} bpm", { { "bpm", String (bpm, 1) } }));
        updateTempoLabel();
    };

    addAndMakeVisible (tailLabel);
    addAndMakeVisible (outLabel);
    outLabel.setColour (Label::textColourId, textDim);
    outLabel.setJustificationType (Justification::centredRight);
    {
        auto meter = std::make_unique<LevelMeter> (engine);
        meter->setOutput (0);
        meter->setTooltip (tr ("What is going out of the first output, after its effects and level: green to -12 dB, amber to -3, red above. "
                           "The mark at its end stays lit for a moment after it clips. Its level is in Options, Audio and sync, Outputs and master effects."));
        outMeter = std::move (meter);
        addAndMakeVisible (*outMeter);
    }
    tailLabel.setColour (Label::textColourId, textDim);
    tailLabel.setTooltip (tr ("How long the previous sound keeps sounding after a program change"));
    addAndMakeVisible (tailSlider);
    tailSlider.setRange (0.0, 20.0, 0.5);
    tailSlider.setScrollWheelEnabled (false);
    tailSlider.setSliderStyle (Slider::LinearBar);
    tailSlider.setTextValueSuffix (" s");
    tailSlider.setTooltip (tr ("How long the previous sound keeps sounding after a program change"));
    tailSlider.onValueChange = [this] { engine.setReleaseTailSeconds (tailSlider.getValue()); };

    for (auto* l : { &statusLabel, &cpuLabel, &fileLabel })
    {
        addAndMakeVisible (l);
        l->setFont (FontOptions (12.0f));
        l->setColour (Label::textColourId, textDim);
    }
    cpuLabel.setJustificationType (Justification::centredRight);
    fileLabel.setJustificationType (Justification::centredRight);

    engine.addListener (this);

    /* Keyboards' knobs, screens and lights. The layouts are files beside the
       settings, so they belong to the computer and every setup file uses them.
       The folder was "Controller setups" before the window called them layouts: an old one is renamed, once. */
    if (from != nullptr) { controlMaps = std::move (from->controlMaps); surfaceHub = std::move (from->surfaceHub); }
    const auto layoutsFolder = settings.getFile().getParentDirectory().getChildFile ("Knob layouts");
    if (const auto old = settings.getFile().getParentDirectory().getChildFile ("Controller setups"); old.isDirectory() && ! layoutsFolder.exists())
        old.moveFileTo (layoutsFolder);
    if (controlMaps == nullptr)
    {
        controlMaps = std::make_unique<ControlMapLibrary> (layoutsFolder);
        /* Where the makers install their sounds, and the Sounds folder beside
           the settings: a sound library downloaded for a plugin (the NKS
           libraries people share) goes in there, in a folder of any name. */
        auto folders = ControlMapLibrary::defaultNksFolders();
        const auto own = controlMaps->getFolder().getParentDirectory().getChildFile ("Sounds");
        own.createDirectory();
        folders.addIfNotAlreadyThere (own);
        controlMaps->startNksSearch (folders);
    }
    if (surfaceHub == nullptr) surfaceHub = std::make_unique<SurfaceHub> (engine, *controlMaps, settings);
    stagePanel->setHub (surfaceHub.get());
    controlsPanel->setHub (surfaceHub.get());
    setLearnHub (surfaceHub.get());
    surfaceHub->onEdited = [this] { markDirty(); };
    surfaceHub->onSurfacesChanged = [this]
    {
        StringArray names;
        for (const auto& sf : surfaceHub->getSurfaces()) names.add (sf.name);
        if (! names.isEmpty()) showStatus (tr ("Keyboard found: {joinIntoString}. Its knobs follow the sound in play.", { { "joinIntoString", names.joinIntoString (", ") } }));
    };
    surfaceHub->onSurfaceProblem = [this] (const String& problem) { showStatus (problem); };

    // Open the requested setup, else restore the last one.
    /* The first of these that is there and reads; one that is there and does
       not read (damaged: a disk that filled, a power cut) falls back on its
       save before, then on the next. Nothing readable where something was is
       said in a window, and the autosave on disk is kept aside before this
       session writes its own over it. */
    File last (settings.getValue ("lastSetup"));
    bool loaded = false, anyThere = false;
    if (from != nullptr)
    {
        // Made again in another language: the setup is in the engine, playing.
        loaded = true;
        currentFile = from->file;
        fileLabel.setText (currentFile == File() ? tr ("(unsaved setup)") : shownPath (currentFile), dontSendNotification);
        dirty = from->dirty; newerFile = from->newerFile; overwriteWarned = from->overwriteWarned;
        autosaveToKeep = from->autosaveToKeep; updateInstalled = from->updateInstalled;
        systemVolumeChecked = from->systemVolumeChecked;
        soundsNews = from->soundsNews; lastSoundsCheck = from->lastSoundsCheck;
        lastAutosaveTime = Time::getMillisecondCounterHiRes();
        refreshAll();
        selectInput (from->selectedInput);
    }
    else for (const auto& f : { initialSetup, last, getAutosaveFile() })
    {
        if (f == File() || ! (f.existsAsFile() || Setup::backupOf (f).existsAsFile())) continue;
        anyThere = true;
        if (loadSetupFile (f)) { loaded = true; break; }
    }
    if (! loaded)
    {
        refreshAll();
        if (anyThere)
        {
            autosaveToKeep = true;
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("The setup could not be read"),
                tr ("StageRig could not read the setup it had last time, nor the copy from the save before it, so it has started empty.\n\nNothing has been deleted: the files are still in {fullPathName}, and the autosave there is kept aside before a new one is written. Open... loads another setup file.", { { "fullPathName", getAutosaveFile().getParentDirectory().getFullPathName() } }));
        }
    }

    /* A copy with a settings folder of its own (STAGERIG_SETTINGS_DIR, beside a running
       rig) may read the setup its settings name, but it is not that setup's owner:
       saving goes to its own autosave, never over the rig's file. */
    if (from == nullptr && std::getenv ("STAGERIG_SETTINGS_DIR") != nullptr && currentFile != File()
        && ! currentFile.isAChildOf (settings.getFile().getParentDirectory()))
        setCurrentFile ({});

    /* Started again by the watchman after a crash (see Main.cpp): back to the
       song, scene and programs the show was on, which the timer below keeps
       in the settings as they change. The track is armed, not started --
       the band decides when it comes back in. */
    const char* rec = std::getenv ("STAGERIG_RECOVERED");
    const bool recovered = from == nullptr && rec != nullptr && *rec != 0;
    const auto pos = Engine::LivePosition::fromString (settings.getValue ("livePosition"));
    /* Any start without a file named on the command line comes back where it
       was: the same song, scene, programs and tempo, the same input chosen, the
       knobs on the same instrument and page. */
    /* ...of the setup it was in: the position is a handful of numbers (which
       program, which song), and applied to another setup they pointed at
       whatever happened to have those numbers there -- empty programs, the
       wrong song -- and were then saved into it. */
    const auto positionOf = settings.getValue ("livePositionOf");
    const bool sameSetup = positionOf.isEmpty() || positionOf == livePositionOwner();
    if (from == nullptr && ! recovered && ! initialSetup.existsAsFile() && sameSetup)
    {
        engine.restoreLivePosition (pos);
        refreshAll();
    }
    if (from == nullptr && (recovered || ! initialSetup.existsAsFile()))
    {
        if (settings.containsKey ("selectedInput")) selectInput (settings.getIntValue ("selectedInput"));
        surfaceHub->restoreFocusState (settings.getValue ("knobFocus"));
    }
    if (recovered)
    {
        engine.restoreLivePosition (pos);
        surfaceHub->restoreFocusState (settings.getValue ("knobFocus"));
        const auto& songs = engine.getSetup().songs;
        showStatus (tr ("StageRig stopped and restarted itself.") + " " + (pos.song >= 0 && pos.song < (int) songs.size()
                        ? tr ("Back on {name}; the plugins are loading.", { { "name", songs[(size_t) pos.song].name } })
                        : tr ("The plugins are loading.")));
        refreshAll();
    }
    lastLivePosition = engine.getLivePosition().toString();

    /* Restore tablet control if it was on when we last quit. Someone who set up a
       tablet on a stand expects it to still work after a restart, and discovering
       otherwise mid-set is exactly when they can least afford to go and fix it.
       Started after the setup is loaded so the page has programs to show. */
    if (from != nullptr)
    {
        remote = std::move (from->remote);
        osc = std::move (from->osc);
        if (remote != nullptr) { wireRemote(); remote->touch(); }      // the tablets see the new language, and take it
        remoteBtn.setToggleState (tabletControlOn(), dontSendNotification);
    }
    else if (settings.getBoolValue ("remoteOn", false))
    {
        remoteBtn.setToggleState (true, dontSendNotification);
        if (startRemote())
            showStatus (tr ("Tablet control on: {url}  code {token}", { { "url", remote->getUrl() }, { "token", remote->getToken() } }));
    }

    // OSC as it was left: a controller on a stand expects the rig to answer after a restart.
    if (from == nullptr && settings.getBoolValue ("oscOn", false))
        if (const auto err = startOsc(); err.isNotEmpty()) showStatus (tr ("OSC control is off: {err}", { { "err", err } }));

    updateTempoLabel();
    startTimerHz (4);
    setSize (1280, 800);
    pluginWatch = std::make_unique<PluginWatch> (engine.getPluginHost(), settings.getFile().getParentDirectory(), [this] (const String& s) { showStatus (s); });

    /* The first time, with nothing plugged in and nothing scanned, the window
       says where to start. Once, when it has settled; never again after that. */
    if (from == nullptr) Timer::callAfterDelay (1500, [self = SafePointer<MainComponent> (this)]
    {
        if (self == nullptr) return;
        const auto& inputs = self->engine.getSetup().inputs;
        bool anyDevice = false;
        for (const auto& in : inputs) if (in.midiDeviceIdentifier.isNotEmpty() || in.isAudio()) anyDevice = true;
        if (! anyDevice && self->engine.getPluginHost().getKnownPlugins().getTypes().isEmpty())
            self->showStatus (tr ("Start here: Audio... picks your interface; choose each keyboard's MIDI device under INPUTS; then + Add instrument... > Ready sound gives you a finished sound to start from."));
        /* The free sounds and plugins, offered once while none are here: Not now
           asks again next time, Don't ask again does not, and Options has it always. */
        if (self->settings.getValue ("soundsOffer") != "never" && ! SoundsPacks::anythingInstalled() && std::getenv ("STAGERIG_SETTINGS_DIR") == nullptr)
            showSoundsDownload (self->settings, true, [self] (const String& t) { if (self != nullptr) self->showStatus (t); },
                                [self] (bool ok)
                                {
                                    /* The first time, with nothing set up yet: into the demo, which plays at
                                       once -- once the free plugins just installed are looked at, or they
                                       would be missing from it (the timer opens it then). */
                                    if (! ok || self == nullptr || ! self->setupIsEmpty() || SoundsPacks::demoFile() == File()) return;
                                    self->demoAfterScanSince = Time::getMillisecondCounterHiRes();
                                    if (self->pluginWatch != nullptr) self->pluginWatch->lookNow();
                                    self->showStatus (tr ("Getting the new plugins ready; the demo opens in a moment."));
                                });
    });

    /* Updates: asked once, the first time; after that the timer looks once a day. */
    addChildComponent (updateBtn);
    updateBtn.setColour (TextButton::buttonColourId, accentDim);
    updateBtn.onClick = [this] { updatePressed(); };
    showUpdateButton();     // on unless turned off under Options: the status line says so once

    addAndMakeVisible (whereLabel);
    whereLabel.setFont (FontOptions (13.0f));
    whereLabel.setColour (Label::textColourId, textDim);
    whereLabel.setMinimumHorizontalScale (0.7f);
    whereLabel.setTooltip (tr ("Where the show is: the set list, the song, its part, and the sound each keyboard plays. "
                           "A song chooses a sound for each keyboard; its parts can change them, and turn a sound's instruments and effects on or off."));

    addChildComponent (soundsBtn);
    soundsBtn.setColour (TextButton::buttonColourId, accentDim);
    soundsBtn.setTooltip (tr ("StageRig Sounds has new or updated sounds. Opens the download, with those ticked; nothing is downloaded until you say so."));
    soundsBtn.onClick = [this]
    {
        settings.setValue ("soundsNewsSeen", soundsNews.key);
        const auto news = soundsNews;
        soundsNews = {};
        showSoundsButton();
        if (! news.toDownload.empty())
            showSoundsNews (settings, news.toDownload, [self = SafePointer<MainComponent> (this)] (const String& t) { if (self != nullptr) self->showStatus (t); });
        if (! news.bySystem.isEmpty())
            showStatus (tr ("New sounds for {joinIntoString} come with your system's updates (the update manager, or sudo apt upgrade, dnf upgrade, pacman -Syu).", { { "joinIntoString", news.bySystem.joinIntoString (", ") } }));
    };
}

String MainComponent::whereText() const
{
    const auto& s = engine.getSetup();
    const String arrow = String (CharPointer_UTF8 ("  \xe2\x96\xb8  "));
    StringArray parts;
    const int song = engine.currentSongIndex();
    if (song >= 0 && song < (int) s.songs.size())
    {
        if (s.currentSet >= 0 && s.currentSet < (int) s.sets.size() && s.currentSongInSet >= 0
            && s.currentSongInSet < (int) s.sets[(size_t) s.currentSet].songs.size() && s.sets[(size_t) s.currentSet].songs[(size_t) s.currentSongInSet] == song)
            parts.add (s.sets[(size_t) s.currentSet].name + " " + String (s.currentSongInSet + 1) + "/" + String ((int) s.sets[(size_t) s.currentSet].songs.size()));
        parts.add (tr ("Song: {name}", { { "name", s.songs[(size_t) song].name } }));
        if (const int n = engine.getSceneCount(); n > 0)
        {
            const int part = engine.getScene();
            parts.add (part >= 0 && part < n ? tr ("Part {part}/{n}: {name}", { { "part", String (part + 1) }, { "n", String (n) }, { "name", s.songs[(size_t) song].markers[(size_t) part].name } })
                                             : trn (n, "{n} part", "{n} parts"));
        }
    }
    else parts.add (tr ("No song in play"));
    StringArray playing;
    for (const auto& in : s.inputs)
    {
        if (in.isTrack() || in.hiddenOnStage) continue;
        const auto& p = in.programs[(size_t) jlimit (0, InputDef::numPrograms - 1, in.currentProgram)];
        playing.add (in.name + ": " + String (in.currentProgram).paddedLeft ('0', 3) + (p.name.isNotEmpty() ? " " + p.name : p.isEmpty() ? " " + tr ("(empty)") : String()));
    }
    if (! playing.isEmpty()) parts.add (playing.joinIntoString ("    "));
    return parts.joinIntoString (arrow);
}

bool MainComponent::setupIsEmpty() const
{
    const auto& s = engine.getSetup();
    if (! s.songs.empty()) return false;
    for (const auto& in : s.inputs)
        for (const auto& p : in.programs)
            if (! p.isEmpty()) return false;
    return true;
}

void MainComponent::openDemo (bool welcome)
{
    const auto demo = SoundsPacks::demoFile();
    if (demo == File()) { showStatus (tr ("The demo comes with the free plugins: Options > Sounds and plugins > Download sounds and plugins...")); return; }
    const auto folder = getSettings().getFile().getParentDirectory();
    // What is open and in no file of its own is kept, so trying the demo never loses work.
    if (! setupIsEmpty() && currentFile == File())
        writeSetupFile (folder.getChildFile ("Before the demo " + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M") + ".stagerig.json"), 5000);
    else if (unsavedChanges() && currentFile != File())
        writeSetupFile (currentFile, 5000);
    // A fresh copy to play with; the last one, if any, kept beside it.
    const auto copy = folder.getChildFile ("StageRig Demo.stagerig.json");
    if (copy.existsAsFile())
    {
        const auto backup = Setup::backupOf (copy);
        backup.deleteFile(); copy.moveFileTo (backup);
        // Its charts go with it, so the kept copy still opens with them.
        const auto oldCharts = chartsFolderFor (copy), backupCharts = chartsFolderFor (backup);
        backupCharts.deleteRecursively();
        if (oldCharts.isDirectory()) oldCharts.moveFileTo (backupCharts);
    }
    chartsFolderFor (copy).deleteRecursively();
    if (! demo.copyFileTo (copy)) { showStatus (tr ("Could not open the demo")); return; }
    // The demo's charts and backing tracks, beside its setup as Save As would put them.
    if (const auto demoCharts = chartsFolderFor (demo); demoCharts.isDirectory())
        demoCharts.copyDirectoryTo (chartsFolderFor (copy));
    if (! loadSetupFile (copy)) { showStatus (tr ("Could not open the demo")); return; }

    // Its keyboard input plays whatever keyboard is plugged in.
    StringArray taken;
    for (const auto& in : engine.getSetup().inputs) if (in.midiDeviceIdentifier.isNotEmpty()) taken.add (in.midiDeviceIdentifier);
    Array<MidiDeviceInfo> keyboards;
    for (const auto& d : MidiInput::getAvailableDevices())
        if (! d.name.containsIgnoreCase ("Midi Through") && ! d.name.startsWith ("StageRig") && ! d.name.containsIgnoreCase ("DAW") && ! taken.contains (d.identifier))
            keyboards.add (d);
    const auto& inputs = engine.getSetup().inputs;
    String which;
    for (int i = 0; i < (int) inputs.size() && ! keyboards.isEmpty(); ++i)
        if (inputs[(size_t) i].midiDeviceIdentifier.isEmpty() && ! inputs[(size_t) i].isAudio() && ! inputs[(size_t) i].isTrack())
        {
            engine.setInputMidiDevice (i, keyboards[0]);
            which = keyboards[0].name;
            break;
        }
    // On its set list's first song, in its first part: playing the moment a key goes down.
    if (! engine.getSets().empty()) { if (engine.getCurrentSet() < 0) engine.selectSet (0); engine.selectSongInSet (0); }
    refreshAll();
    const String how = which.isNotEmpty()
        ? tr ("It plays from {which}.", { { "which", which } })
        : tr ("Plug in your keyboard, then under INPUTS press Find it: play a key.");
    showStatus (tr ("The demo is open. {how}", { { "how", how } }));
    if (welcome)
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("The demo is open"),
            tr ("Your free sounds are in, and a demo set list is open to play with.\n\n{how}\n\nOn the left are the SONGS and the SET LIST. Pick a song: each keyboard gets its sound. A song's PARTS -- intro, verse, chorus -- are the numbered buttons under Play; Next part steps through them, or a footswitch does.\n\nIn the middle are each keyboard's SOUNDS. Click one to play it; on the right are the instruments and effects inside it.\n\nNothing here is yours to lose: this is a copy. New, at the top left, starts your own.", { { "how", how } }));
}

void MainComponent::checkForSounds()
{
    if (settings.getValue ("soundsNews") == "0" || soundsChecking || ! SoundsPacks::anythingInstalled()) return;
    if (Time::getMillisecondCounterHiRes() - lastSoundsCheck < 24.0 * 3600000.0) return;
    // Not at the very start, when plugins are loading: a minute in.
    if (Time::getMillisecondCounterHiRes() < 60000.0 + startedAt) return;
    lastSoundsCheck = Time::getMillisecondCounterHiRes();
    soundsChecking = true;
    std::thread ([self = SafePointer<MainComponent> (this)]
    {
        String text;
        if (auto in = URL (SoundsPacks::releaseUrl() + "/SHA256SUMS").createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                                                        .withConnectionTimeoutMs (8000)
                                                                                        .withExtraHeaders ("User-Agent: StageRig")))
            text = in->readEntireStreamAsString();
        const auto news = SoundsPacks::whatsNew (SoundsPacks::parseSums (text));
        const bool reached = ! SoundsPacks::parseSums (text).empty();
        MessageManager::callAsync ([self, news, reached]
        {
            if (self == nullptr) return;
            self->soundsChecking = false;
            if (! reached) { self->lastSoundsCheck -= 23.0 * 3600000.0; return; }     // offline: tried again in an hour
            self->soundsNews = news;
            self->showSoundsButton();
        });
    }).detach();
}

void MainComponent::showSoundsButton()
{
    const bool show = ! soundsNews.empty() && soundsNews.key != settings.getValue ("soundsNewsSeen") && settings.getValue ("soundsNews") != "0";
    if (show)
    {
        StringArray names;
        for (const auto& p : soundsNews.toDownload) names.add (p.name);
        names.addArray (soundsNews.bySystem);
        soundsBtn.setButtonText (tr ("New sounds: {joinIntoString}", { { "joinIntoString", names.joinIntoString (", ") } }));
    }
    if (show != soundsBtn.isVisible())
    {
        soundsBtn.setVisible (show);
        resized();
    }
}

static String runningVersion()
{
    return JUCEApplicationBase::getInstance() != nullptr ? JUCEApplicationBase::getInstance()->getApplicationVersion() : String ("0");
}

void MainComponent::checkForUpdates()
{
    if (! UpdateCheck::isOn (settings) || updateChecking) return;
    const auto today = Time::getCurrentTime().formatted ("%Y-%m-%d");
    if (settings.getValue ("updateCheckedDay") == today) return;
    // Not reached (no network at a gig): tried again in an hour, not four times a second.
    if (Time::getMillisecondCounterHiRes() - lastUpdateAttempt < 3600000.0) return;
    lastUpdateAttempt = Time::getMillisecondCounterHiRes();

    auto id = settings.getValue ("installId");
    if (id.length() != 32 || ! id.containsOnly ("0123456789abcdef"))
    {
        id = Uuid().toString();
        settings.setValue ("installId", id);
        settings.saveIfNeeded();
    }
    // On unless turned off, so said once, with where to turn it off, before the first one goes.
    if (settings.getValue ("updateCheckSaid") != "1")
    {
        settings.setValue ("updateCheckSaid", "1");
        settings.saveIfNeeded();
        showStatus (tr ("StageRig looks for a newer version once a day (it sends its version, your distribution's name, which StageRig sound packs are installed and a random number). Options > StageRig turns it off."));
    }
    updateChecking = true;
    Thread::launch ([self = SafePointer<MainComponent> (this), id, today, version = runningVersion()]
    {
        String latest, url;
        UpdateCheck::fetchLatest (version, id, latest, url, {}, UpdateCheck::installedPacks());
        MessageManager::callAsync ([self, latest, url, today]
        {
            if (self == nullptr) return;
            self->updateChecking = false;
            if (latest.isEmpty()) return;
            self->settings.setValue ("updateCheckedDay", today);
            self->settings.setValue ("updateLatest", latest);
            self->settings.setValue ("updateUrl", url);
            self->settings.saveIfNeeded();
            self->showUpdateButton();
        });
    });
}

void MainComponent::showUpdateButton()
{
    const auto latest = settings.getValue ("updateLatest");
    const bool show = UpdateCheck::isOn (settings) && UpdateCheck::isNewer (latest, runningVersion());
    const bool here = ! PluginInstall::updateCommand().isEmpty();
    if (show)
    {
        updateBtn.setButtonText (updateInstalled ? tr ("StageRig {latest} is installed: restart", { { "latest", latest } })
                                                 : tr (here ? "StageRig {version} is out: install" : "StageRig {version} is out: download", { { "version", latest } }));
        updateBtn.setTooltip (updateInstalled ? tr ("The new version is installed; StageRig is still the old one until it is started again.")
                              : here ? tr ("Installs it with this computer's own software installer, which asks for your password. Your setups and settings stay as they are -- best done after the show.")
                                     : tr ("Opens the download page in your browser. Your setups and settings stay as they are when you install it -- best done after the show."));
        updateBtn.setEnabled (! updateInstalling);
    }
    if (show != updateBtn.isVisible())
    {
        updateBtn.setVisible (show);
        resized();
    }
}

void MainComponent::updatePressed()
{
    const auto latest = settings.getValue ("updateLatest");
    auto openPage = [this]
    {
        auto url = settings.getValue ("updateUrl");
        if (! url.startsWith ("https://") || ! OpenOutside::isWebAddress (url)) url = "https://github.com/dguedry/stagerig/releases/latest";
        OpenOutside::web (url);
    };
    auto askRestart = [this, latest]
    {
        if (perf::liveness == nullptr)
        {
            AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::InfoIcon).withTitle (tr ("StageRig {latest} is installed", { { "latest", latest } }))
                                        .withMessage (tr ("Close StageRig and open it again to use it. Your setup comes back as it is."))
                                        .withButton (tr ("OK")).withAssociatedComponent (this), nullptr);
            return;
        }
        AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle (tr ("StageRig {latest} is installed", { { "latest", latest } }))
                                    .withMessage (tr ("Restart StageRig now to use it? The sound stops while it starts again, and your setup comes back as it is.\n\n"
                                                  "Later is fine: this StageRig plays on as it is until then."))
                                    .withButton (tr ("Restart now")).withButton (tr ("Later")).withAssociatedComponent (this),
                                [] (int r)
                                {
                                    if (r != 1) return;
                                    if (auto* l = perf::liveness) l->restart.store (1);
                                    if (auto* app = JUCEApplication::getInstance()) app->systemRequestedQuit();
                                });
    };
    if (updateInstalled) { askRestart(); return; }
    if (updateInstalling) return;
    if (PluginInstall::updateCommand().isEmpty()) { openPage(); return; }

    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle (tr ("Install StageRig {latest}?", { { "latest", latest } }))
                                .withMessage (tr ("This computer's own software installer brings it in, and asks for your password first. "
                                              "StageRig plays on while it installs; the new version is used once StageRig is started again.\n\n"
                                              "Your setups, sounds and settings stay as they are. Best done after the show, not before one."))
                                .withButton (tr ("Install now")).withButton (tr ("Open the download page")).withButton (tr ("Not now")).withAssociatedComponent (this),
        [self = SafePointer<MainComponent> (this), latest, openPage, askRestart] (int r)
        {
            if (self == nullptr || r == 0) return;
            if (r == 2) { openPage(); return; }
            self->updateInstalling = true;
            self->showUpdateButton();
            self->showStatus (tr ("Installing StageRig {latest}... the system asks for your password.", { { "latest", latest } }));
            PluginInstall::updateStageRig ([self, latest, openPage, askRestart] (bool ok, String output)
            {
                if (self == nullptr) return;
                self->updateInstalling = false;
                /* The package manager can end well with nothing new (its list not caught up yet): the
                   version on disk is what says it worked. */
                const auto onDisk = ok ? PluginInstall::installedStageRigVersion() : String();
                const bool there = ok && (onDisk.isEmpty() || ! UpdateCheck::isNewer (latest, onDisk));
                self->updateInstalled = there;
                self->showUpdateButton();
                if (there)
                {
                    self->showStatus (tr ("StageRig {latest} is installed. It is used once StageRig is started again.", { { "latest", latest } }));
                    askRestart();
                    return;
                }
                self->showStatus (tr ("StageRig {latest} was not installed.", { { "latest", latest } }));
                AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::WarningIcon).withTitle (tr ("StageRig {latest} was not installed", { { "latest", latest } }))
                                            .withMessage (tr ("{length}\n\nNothing has changed: this StageRig plays on as it is.", { { "length", (ok ? String (tr ("The installer finished, but the new version is not there yet. Try again in a little while, or get it from the download page."))
                                                              : output.trim().substring (jmax (0, output.trim().length() - 600))) } }))
                                            .withButton (tr ("Open the download page")).withButton (tr ("OK")).withAssociatedComponent (self.getComponent()),
                                        [openPage] (int again) { if (again == 1) openPage(); });
            });
        });
}

MainComponent::~MainComponent()
{
    menuRatings = nullptr;
    // Their windows hold on to the hub: they go first. Then the keyboards are put back as they were, while the engine is still here.
    setLearnHub (nullptr);
    for (auto& w : controllerWindows)
        if (w != nullptr) delete w.getComponent();
    if (stagePanel != nullptr) stagePanel->setHub (nullptr);
    if (controlsPanel != nullptr) controlsPanel->setHub (nullptr);
    if (remote != nullptr) remote->setHub (nullptr);
    surfaceHub.reset();
    engine.removeListener (this);
    finishAutosaves();
}

bool MainComponent::raiseWindow (const String& title)
{
    // One window per job: the one already open comes to the front rather than a second opening behind it.
    controllerWindows.erase (std::remove (controllerWindows.begin(), controllerWindows.end(), nullptr), controllerWindows.end());
    for (auto& w : controllerWindows)
        if (auto* dw = w->findParentComponentOfClass<DialogWindow>(); dw != nullptr && dw->getName() == title)
        {
            dw->toFront (true);
            return true;
        }
    return false;
}

void MainComponent::showKnobsFor (int slot)                       { showKnobsFor (selectedInput, getEditedProgram(), slot); }

void MainComponent::showKnobsFor (int input, int program, int slot)
{
    if (surfaceHub == nullptr) return;
    const auto& inputs = engine.getSetup().inputs;
    if (input >= 0 && input < (int) inputs.size() && program >= 0 && program < InputDef::numPrograms
        && slot >= 0 && slot < (int) inputs[(size_t) input].programs[(size_t) program].slots.size()
        && raiseWindow (tr ("Physical knobs: {name}  (every sound with it)", { { "name", inputs[(size_t) input].programs[(size_t) program].slots[(size_t) slot].plugin.name } }))) return;
    controllerWindows.push_back (showControlMapEditor (engine, *surfaceHub, *controlMaps, input, program, slot, [this] { markDirty(); }));
}

/* Sounds you kept, one folder a plugin beside the settings: "Sounds/Kontakt 8 (VST3)/Rhodes.stagerig-sound",
   each the plugin's state as it gives it. Copy the folder to take them to another computer. */
static File keptSoundsFolder (const ControlMapLibrary& lib, const PluginDescription& d)
{
    return lib.getFolder().getParentDirectory().getChildFile ("Sounds")
              .getChildFile (File::createLegalFileName (d.name + " (" + d.pluginFormatName + ")"));
}

/* Favorite sounds, starred in Presets...: in the settings, one list a plugin,
   "Dexed (VST3)" -> its sounds' favoriteKey. The built-in sampler's are one list
   for all its instruments, since choosing one there changes the instrument. */
static String favoritesPluginKey (const PluginDescription& d)
{
    return d.pluginFormatName == "SFZ" ? String ("SFZ") : d.name + " (" + d.pluginFormatName + ")";
}

static StringArray favoriteSounds (PropertiesFile& settings, const String& listName)
{
    StringArray keys;
    const auto all = JSON::parse (settings.getValue ("favoriteSounds"));
    if (const auto* list = all[Identifier (listName)].getArray())
        for (const auto& k : *list) keys.add (k.toString());
    return keys;
}

static void setFavoriteSound (PropertiesFile& settings, const String& listName, const String& key, bool on)
{
    auto all = JSON::parse (settings.getValue ("favoriteSounds"));
    if (all.getDynamicObject() == nullptr) all = var (new DynamicObject());
    auto keys = favoriteSounds (settings, listName);
    if (on) keys.addIfNotAlreadyThere (key);
    else    keys.removeString (key);
    Array<var> list;
    for (const auto& k : keys) list.add (k);
    if (list.isEmpty()) all.getDynamicObject()->removeProperty (Identifier (listName));
    else                all.getDynamicObject()->setProperty (Identifier (listName), list);
    settings.setValue ("favoriteSounds", JSON::toString (all, true));
}

static StringArray favoriteSounds (PropertiesFile& settings, const PluginDescription& d) { return favoriteSounds (settings, favoritesPluginKey (d)); }
static void setFavoriteSound (PropertiesFile& settings, const PluginDescription& d, const SoundChoice& c, bool on) { setFavoriteSound (settings, favoritesPluginKey (d), favoriteKey (c), on); }

std::vector<SoundChoice> MainComponent::soundChoicesFor (int input, int program, int slot)
{
    std::vector<SoundChoice> all;
    const auto& inputs = engine.getSetup().inputs;
    if (controlMaps == nullptr || input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return all;
    const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
    if (slot < 0 || slot >= (int) slots.size()) return all;
    if (slots[(size_t) slot].isGm())
    {
        // The General MIDI player: its 128 instruments by family, the kits when it plays channel 10.
        const auto& def = slots[(size_t) slot];
        all.push_back ({ SoundChoice::From::gm, tr ("As the notes say"), tr ("Program changes choose, as a MIDI file's do"), {}, -1, {} });
        bool pitched = false;
        for (int c = 1; c <= 16; ++c) pitched = pitched || (c != 10 && def.hears (c));
        const File font = def.gmSoundfont.isNotEmpty() && File::isAbsolutePath (def.gmSoundfont) && File (def.gmSoundfont).existsAsFile() ? File (def.gmSoundfont) : File();
        if (pitched)
            for (int p = 0; p < 128; ++p)
            {
                all.push_back ({ SoundChoice::From::gm, gmInstrumentName (p, font), {}, {}, p, { gmFamilyName (p) } });
                for (int v : gmVariations (p, font))
                    all.push_back ({ SoundChoice::From::gm, gmInstrumentName (v, font), {}, {}, v, { gmFamilyName (p) } });
            }
        if (def.hears (10))
            for (int k : gmKitPrograms (font))
                all.push_back ({ SoundChoice::From::gm, gmKitName (k, font), {}, {}, GmSynth::kitBase + k, { "Drum kits" } });
        return all;
    }
    if (! slots[(size_t) slot].isPlugin()) return all;
    const auto desc = slots[(size_t) slot].plugin;
    /* The built-in sampler: the other sampled instruments on this computer.
       Listed even while it is not running: an instrument that is missing is
       exchanged for one that is here. */
    std::vector<SoundChoice> instruments;
    if (desc.pluginFormatName == "SFZ")
    {
        /* By kind of sound; an instrument with several playing styles is a
           group of its own inside that, so its styles sit together. */
        auto found = SfzSynth::installedInstruments (getSettings().getFile().getParentDirectory());
        const auto order = SfzSynth::categories();
        std::stable_sort (found.begin(), found.end(), [&order] (const SfzSynth::Instrument& a, const SfzSynth::Instrument& b)
                          { return order.indexOf (a.category) < order.indexOf (b.category); });
        for (const auto& i : found)
        {
            StringArray group { i.category };
            if (sampledStyles (found, i) > 1) group.add (i.family);
            // Whose it is, only where two libraries have one of that name.
            bool twin = false;
            for (const auto& o : found) twin = twin || (o.family == i.family && o.library != i.library);
            instruments.push_back ({ SoundChoice::From::instrument, i.name, twin ? i.library : String(), i.file, -1, group });
        }
    }
    auto* plugin = engine.getPlugin (input, program, slot);
    if (plugin == nullptr || ! plugin->isAlive()) return instruments;
    all = std::move (instruments);
    const auto folder = keptSoundsFolder (*controlMaps, desc);
    // Yours first, then the plugin's own, then its maker's.
    auto kept = folder.findChildFiles (File::findFiles, false, "*.stagerig-sound");
    kept.sort();
    for (size_t i = 0; i < (size_t) kept.size(); ++i)
        all.insert (all.begin() + (std::ptrdiff_t) i, { SoundChoice::From::kept, kept[(int) i].getFileNameWithoutExtension(), {}, kept[(int) i], -1, { "Kept by you" } });
    const auto programs = plugin->getProgramNames();
    for (int i = 0; i < programs.size(); ++i)
        if (programs[i].isNotEmpty())
            all.push_back ({ SoundChoice::From::program, programs[i], tr ("Preset {index}", { { "index", String (i + 1) } }), {}, i, { "The plugin's own presets" } });
    for (const auto& f : vst3PresetFilesFor (desc))
    {
        const auto bank = f.getParentDirectory().getFileName();
        StringArray group { "VST3 presets" };
        if (! bank.equalsIgnoreCase (desc.name)) group.add (bank);
        all.push_back ({ SoundChoice::From::vst3Preset, f.getFileNameWithoutExtension(), {}, f, -1, group });
    }
    /* The maker's patch files (Surge XT's and OB-Xf's .fxp, Odin 2's .odin): made for the plugin's VST2
       sound, which its VST3 reads the same; another version is offered them
       only when it keeps its sound that way, tried here on the first. */
    auto patches = fxpPatchFilesFor (desc);
    if (! patches.empty() && desc.pluginFormatName != "VST3")
    {
        MemoryBlock now, made;
        if (! plugin->getState (now, 10000) || fxpState (patches.front().file, now, made).failed()) patches.clear();
    }
    for (const auto& p : patches)
        all.push_back ({ SoundChoice::From::fxp, p.file.getFileNameWithoutExtension(), {}, p.file, -1, p.group });
    // DX7 cartridges in Dexed's folder: every voice by name. Another version of Dexed is offered them when it takes the first.
    auto voices = dexedVoicesFor (desc);
    if (! voices.empty() && desc.pluginFormatName != "VST3")
    {
        MemoryBlock now, made;
        if (! plugin->getState (now, 10000) || dexedVoiceState (voices.front().file, 0, now, made).failed()) voices.clear();
    }
    for (const auto& v : voices)
        all.push_back ({ SoundChoice::From::dexed, v.name, tr ("{fileNameWithoutExtension}, voice {index}", { { "fileNameWithoutExtension", v.file.getFileNameWithoutExtension() }, { "index", String (v.index + 1) } }), v.file, v.index, v.group });
    // DW-8000 banks for WJ-8000: every patch, by bank and slot; a blank one is INIT.
    for (const auto& v : dw8000PatchesFor (desc))
        all.push_back ({ SoundChoice::From::dw8000, v.name, tr ("{fileNameWithoutExtension}, program {index}{index2}", { { "fileNameWithoutExtension", v.file.getFileNameWithoutExtension() }, { "index", String (v.index / 8 + 1) }, { "index2", String (v.index % 8 + 1) } }), v.file, v.index, v.group });

    /* The maker's sounds are made for the plugin's VST3 version. Another
       version is offered them only when it reads the same sound (Surge XT's
       CLAP and LV2 do): tried here on the first, so none is listed that
       would not load. */
    auto makers = controlMaps->soundsFor (desc);
    if (desc.pluginFormatName != "VST3" && ! makers.empty())
    {
        MemoryBlock now, made;
        if (! plugin->getState (now, 10000) || nksStateFor (makers.front().file, now, made).failed()) makers.clear();
    }
    const auto groups = nksGroupsFor (makers);
    const size_t firstMakers = all.size();
    StringArray products;
    for (const auto& m : makers) if (m.product.isNotEmpty()) products.addIfNotAlreadyThere (m.product);
    for (size_t i = 0; i < makers.size(); ++i)
        all.push_back ({ SoundChoice::From::nks, makers[i].name, makers[i].tags.joinIntoString (", "), makers[i].file, -1, groups[i] });
    // Beside your own and the plugin's programs they go under one heading, unless they are whole libraries.
    if (firstMakers > 0 && products.size() <= 1)
        for (size_t i = firstMakers; i < all.size(); ++i) all[i].group.insert (0, "The maker's sounds");

    /* A CLAP plugin's own list of its sounds (preset discovery): kept from
       reading it before, or asked of it now. One a file above gives already
       by that name is not listed twice. */
    if (desc.pluginFormatName == "CLAP")
    {
        StringArray names;
        std::vector<ClapPreset> presets;
        if (! getSoundReader().names().known (desc, names, &presets)) presets = plugin->getPresets();
        std::set<String> given;
        for (const auto& c : all)
            if (c.from == SoundChoice::From::fxp || c.from == SoundChoice::From::vst3Preset || c.from == SoundChoice::From::nks)
                given.insert (c.name.toLowerCase().trim());
        for (const auto& f : SoundIndex::presetSounds (desc, presets))
            if (given.count (f.name.toLowerCase().trim()) == 0) all.push_back (f.choice);
    }
    return all;
}

String MainComponent::giveSound (int input, int program, int slot, const SoundChoice& s, const MemoryBlock& before, const String& beforeName)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return tr ("That sound is not there.");
    const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
    if (slot < 0 || slot >= (int) slots.size() || ! (slots[(size_t) slot].isPlugin() || slots[(size_t) slot].isGm())) return tr ("That instrument is not there.");
    const auto pluginName = slots[(size_t) slot].isGm() ? String (tr ("General MIDI player")) : slots[(size_t) slot].plugin.name;
    if (slots[(size_t) slot].isGm() != (s.from == SoundChoice::From::gm)) return tr ("That sound is not one of {pluginName}'s.", { { "pluginName", pluginName } });
    auto& e = engine;
    String problem;
    switch (s.from)
    {
        case SoundChoice::From::gm:
        {
            // An instrument is for every channel but 10, a kit for channel 10, "as the notes say" for all of them.
            const auto def = slots[(size_t) slot];
            const bool kit = GmSynth::isKitChoice (s.program);
            for (int c = 1; c <= 16; ++c)
            {
                if (! def.hears (c)) continue;
                if (s.program >= 0 && kit != (c == 10)) continue;
                auto gc = def.gmChannels[(size_t) c - 1];
                gc.program = kit ? s.program - GmSynth::kitBase : s.program;
                e.setGmChannel (input, program, slot, c, gc);
            }
            break;
        }
        case SoundChoice::From::instrument:
            problem = e.replaceSlotPlugin (input, program, slot, SamplerPluginFormat::describe (s.file));
            break;
        case SoundChoice::From::before:
            problem = before.isEmpty() ? String (tr ("There is no sound from before to go back to."))
                                       : e.setPluginState (input, program, slot, -1, before, beforeName);
            break;
        case SoundChoice::From::kept:
        {
            MemoryBlock state;
            problem = s.file.loadFileAsData (state) && ! state.isEmpty() ? e.setPluginState (input, program, slot, -1, state, s.name)
                                                                         : tr ("Could not read {fullPathName}", { { "fullPathName", s.file.getFullPathName() } });
            break;
        }
        case SoundChoice::From::program:
            problem = e.setPluginProgram (input, program, slot, -1, s.program, s.name);
            break;
        case SoundChoice::From::vst3Preset:
        {
            MemoryBlock state;
            const auto r = vst3PresetState (s.file, state);
            problem = r.failed() ? r.getErrorMessage() : e.setPluginState (input, program, slot, -1, state, s.name);
            break;
        }
        case SoundChoice::From::nks:
            problem = e.setPluginSound (input, program, slot, -1, s.file, s.name);
            break;
        case SoundChoice::From::clapPreset:
        {
            ClapPreset p;
            p.kind = s.program;
            p.location = s.file == File() ? String() : s.file.getFullPathName();
            p.loadKey = s.key;
            problem = e.setPluginPreset (input, program, slot, -1, p, s.name);
            break;
        }
        case SoundChoice::From::fxp:
        case SoundChoice::From::dexed:
        case SoundChoice::From::dw8000:
        {
            MemoryBlock now, state;
            auto* p = e.getPlugin (input, program, slot);
            if (p == nullptr || ! p->getState (now, 10000)) { problem = tr ("the plugin did not answer"); break; }
            const auto r = s.from == SoundChoice::From::fxp    ? fxpState (s.file, now, state)
                         : s.from == SoundChoice::From::dw8000 ? dw8000PatchState (s.file, s.program, now, state)
                                                               : dexedVoiceState (s.file, s.program, now, state);
            problem = r.failed() ? r.getErrorMessage() : e.setPluginState (input, program, slot, -1, state, s.name);
            break;
        }
    }
    if (problem.isNotEmpty()) { showStatus (pluginName + ": " + problem); return problem; }
    markDirty();
    if (surfaceHub != nullptr) surfaceHub->soundChanged();
    showStatus (s.from == SoundChoice::From::instrument ? tr ("Now playing {name}, a sampled instrument", { { "name", s.name } })
                                                        : pluginName + ": " + (s.from == SoundChoice::From::before ? String (tr ("the sound before")) : s.name));
    if (slotsPanel != nullptr) slotsPanel->refresh();
    return {};
}

void MainComponent::showSoundsFor (int slot)
{
    const int input = selectedInput, program = getEditedProgram();
    const auto& inputs = engine.getSetup().inputs;
    if (controlMaps == nullptr || input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return;
    const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
    if (slot < 0 || slot >= (int) slots.size() || ! slots[(size_t) slot].isPlugin()) return;
    const auto& def = slots[(size_t) slot];
    const auto title = tr ("Sounds: {name}", { { "name", def.plugin.name } });
    if (raiseWindow (title)) return;
    auto* plugin = engine.getPlugin (input, program, slot);
    if (plugin == nullptr || ! plugin->isAlive()) { showStatus (tr ("{name} is not running.", { { "name", def.plugin.name } })); return; }

    const auto desc = def.plugin;
    const auto folder = keptSoundsFolder (*controlMaps, desc);
    auto all = soundChoicesFor (input, program, slot);
    // The stars, lit wherever the sound is listed.
    const auto favorites = favoriteSounds (settings, desc);
    for (auto& c : all) c.favorite = favorites.contains (favoriteKey (c));

    // The sound it has now, to go back to.
    MemoryBlock before;
    plugin->getState (before, 10000);
    const auto beforeName = def.soundName;
    const auto pluginName = desc.name;
    auto sp = Component::SafePointer<MainComponent> (this);

    SoundBrowser::Callbacks cb;
    cb.choose = [sp, input, program, slot, before, beforeName, title] (const SoundChoice& s)
    {
        if (sp == nullptr) return;
        const auto problem = sp->giveSound (input, program, slot, s, before, beforeName);
        /* Another sampled instrument is another plugin, with its own kept
           sounds: this window was the old one's, so it closes. Sounds...
           opens the new one's. */
        if (s.from == SoundChoice::From::instrument && problem.isEmpty())
            MessageManager::callAsync ([name = theme::windowTitle (title)]
            {
                for (int i = TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
                    if (auto* dw = dynamic_cast<DialogWindow*> (TopLevelWindow::getTopLevelWindow (i)); dw != nullptr && dw->getName() == name)
                        dw->exitModalState (0);
            });
    };
    cb.keep = [sp, input, program, slot, folder, pluginName] (const String& name) -> std::optional<SoundChoice>
    {
        if (sp == nullptr) return std::nullopt;
        auto* p = sp->engine.getPlugin (input, program, slot);
        MemoryBlock state;
        if (p == nullptr || ! p->isAlive() || ! p->getState (state, 10000) || state.isEmpty())
        {
            sp->showStatus (tr ("{pluginName} did not give its sound.", { { "pluginName", pluginName } }));
            return std::nullopt;
        }
        const auto file = folder.getChildFile (File::createLegalFileName (name) + ".stagerig-sound");
        if (! folder.createDirectory() || ! file.replaceWithData (state.getData(), state.getSize()))
        {
            sp->showStatus (tr ("Could not save {fullPathName}", { { "fullPathName", file.getFullPathName() } }));
            return std::nullopt;
        }
        sp->engine.keepPluginState (input, program, slot, -1, name, state);
        sp->markDirty();
        sp->showStatus (tr ("{pluginName}: kept \"{name}\"", { { "pluginName", pluginName }, { "name", name } }));
        if (sp->slotsPanel != nullptr) sp->slotsPanel->refresh();
        return SoundChoice { SoundChoice::From::kept, file.getFileNameWithoutExtension(), {}, file, -1, { "Kept by you" } };
    };
    cb.forget = [sp, desc] (const SoundChoice& s)
    {
        if (! s.file.deleteFile()) return false;
        if (sp != nullptr && s.favorite) setFavoriteSound (sp->settings, desc, s, false);
        return true;
    };
    cb.hideBlanks = [sp] (bool hide) { if (sp != nullptr) sp->settings.setValue ("hideInitPresets", hide); };
    cb.favorite = [sp, desc] (const SoundChoice& s, bool on) { if (sp != nullptr) setFavoriteSound (sp->settings, desc, s, on); };

    theme::launchDialog (new SoundBrowser (std::move (all), def.soundName, pluginName, std::move (cb),
                                           settings.getBoolValue ("hideInitPresets", false)), title, 0, 0);
}

void MainComponent::showSoundFinder()
{
    const juce::String title = tr ("Find a sound");
    if (raiseWindow (theme::windowTitle (title))) return;
    auto* finder = new SoundFinder();
    auto sp = Component::SafePointer<MainComponent> (this);
    // Into the sound being edited when it is chosen, wherever that is by then.
    finder->add = [sp] (const FoundSound& s) { if (sp != nullptr) sp->addFoundSound (sp->selectedInput, sp->getEditedProgram(), s); };

    finder->favorite = [sp] (const FoundSound& s, bool on) { if (sp != nullptr) setFavoriteSound (sp->settings, readyFavorites, s.file.getFullPathName(), on); };

    // What is quick to read at once; the plugins' files after, from another thread.
    const auto settingsFolder = settings.getFile().getParentDirectory();
    auto quick = SoundIndex::readyAndSampled (settingsFolder, engine.getPluginHost(), engine.getGmSoundfont());
    const auto starred = favoriteSounds (settings, readyFavorites);
    for (auto& s : quick) s.favorite = s.type == FoundSound::Type::ready && starred.contains (s.file.getFullPathName());
    const auto plugins = SoundIndex::pluginsToIndex (engine.getPluginHost().getKnownPlugins().getTypes());
    if (controlMaps != nullptr)
    {
        auto nks = SoundIndex::nksSounds (plugins, *controlMaps);
        quick.insert (quick.end(), std::make_move_iterator (nks.begin()), std::make_move_iterator (nks.end()));
    }
    /* What only a running plugin can list (its programs, a CLAP's own sounds):
       the plugins read before, at once from what was kept; any not read yet
       are read now in the background, as the reader does by itself when a
       plugin is installed, and come into the list as each one is done. */
    auto& reader = getSoundReader();
    const auto known = engine.getPluginHost().getKnownPlugins().getTypes();
    std::set<String> main;
    for (const auto& d : plugins) main.insert (d.createIdentifierString());
    std::vector<FoundSound> own;
    for (const auto& d : SoundIndex::pluginsToRead (known))
    {
        StringArray n;
        std::vector<ClapPreset> presets;
        if (reader.names().known (d, n, &presets))
        {
            auto sounds = SoundIndex::ownSounds (d, n, presets, main.count (d.createIdentifierString()) != 0);
            own.insert (own.end(), std::make_move_iterator (sounds.begin()), std::make_move_iterator (sounds.end()));
        }
    }
    SoundIndex::addWithoutTwins (quick, std::move (own));
    const bool reading = reader.read (known);
    finder->expect (reading ? 2 : 1);
    finder->addSounds (std::move (quick), false);
    const auto fp = Component::SafePointer<SoundFinder> (finder);
    reader.found    = [fp] (std::vector<FoundSound> more) { if (fp != nullptr) fp->addSounds (std::move (more), false); };
    reader.looking  = [fp] (const String& what) { if (fp != nullptr) fp->setLooking (what); };
    reader.finished = [fp] { if (fp != nullptr) fp->addSounds ({}, true); };
    // Closed: the reading goes on by itself, for next time.
    finder->closing = [sp]
    {
        if (sp == nullptr || sp->soundReader == nullptr) return;
        sp->soundReader->found = nullptr;
        sp->soundReader->looking = nullptr;
        sp->soundReader->finished = nullptr;
    };
    const auto keptRoot = controlMaps != nullptr ? controlMaps->getFolder().getParentDirectory().getChildFile ("Sounds") : File();
    Thread::launch ([fp, plugins, keptRoot]
    {
        auto files = SoundIndex::presetFiles (plugins, keptRoot);
        MessageManager::callAsync ([fp, files = std::move (files)]() mutable { if (fp != nullptr) fp->addSounds (std::move (files), true); });
    });
    if (auto* w = theme::launchDialog (finder, title, 0, 0)) controllerWindows.push_back (w);
}

void MainComponent::showPluginFinder (bool instruments, int address, int program, int slot, std::function<void (const PluginDescription&)> take)
{
    const juce::String title = instruments ? tr ("Find a plugin") : tr ("Find an effect");
    // One at a time: an open one was for another place, so it goes.
    for (auto& w : controllerWindows)
    {
        auto* dw = dynamic_cast<DialogWindow*> (w.getComponent());
        if (dw == nullptr && w != nullptr) dw = w->findParentComponentOfClass<DialogWindow>();
        if (dw != nullptr && dw->getName() == theme::windowTitle (title)) { delete dw; w = nullptr; }
    }
    controllerWindows.erase (std::remove (controllerWindows.begin(), controllerWindows.end(), nullptr), controllerWindows.end());
    Array<PluginDescription> types;
    for (auto& d : engine.getPluginHost().getKnownPlugins().getTypes())
        if (d.isInstrument == instruments) types.add (d);
    if (types.isEmpty() && instruments) types = engine.getPluginHost().getKnownPlugins().getTypes();
    auto* finder = new PluginFinder (types, favoriteSounds (settings, pluginFavorites), &engine.getPluginHost().getIcons(), instruments);
    auto sp = Component::SafePointer<MainComponent> (this);
    finder->favorite = [sp] (const PluginDescription& d, bool on) { if (sp != nullptr) setFavoriteSound (sp->settings, pluginFavorites, pluginFavoriteKey (d), on); };
    finder->ratingText = [sp] (const PluginDescription& d) { return sp != nullptr ? PluginRatings::shortText (sp->pluginRatings->of (d)) : String(); };
    finder->rate = [sp] (const PluginDescription& d, Component* target) { if (sp != nullptr) sp->showRateMenu (d, target); };
    {
        const double mean = pluginRatings->mean();      // once for the window: the sort reads it per plugin
        finder->ratingScore = [sp, mean] (const PluginDescription& d)
        {
            if (sp == nullptr) return std::make_pair (mean, 0);
            const auto r = sp->pluginRatings->of (d);
            return std::make_pair (PluginRatings::score (r, mean), r.count);
        };
    }
    finder->sortChanged = [sp] (bool on) { if (sp != nullptr) { sp->settings.setValue ("pluginFinderBestRated", on); sp->settings.saveIfNeeded(); } };
    if (settings.getBoolValue ("pluginFinderBestRated", false)) finder->sortBestRated (true);
    if (take != nullptr) finder->add = std::move (take);
    else if (instruments)
    {
        // Into the sound being edited when it is chosen, wherever that is by then.
        finder->add = [sp] (const PluginDescription& d)
        {
            if (sp == nullptr) return;
            String error;
            if (! sp->engine.addSlot (sp->selectedInput, sp->getEditedProgram(), d, error)) sp->showStatus (tr ("Could not load {name}: {error}", { { "name", d.name }, { "error", error } }));
            else if (looksLikeAraPlugin (d)) sp->showStatus (araWarning (d.name));
            else sp->showStatus (tr ("Added {name}", { { "name", d.name } }));
            sp->markDirty();
            if (sp->slotsPanel != nullptr) sp->slotsPanel->refresh();
        };
    }
    else
    {
        /* The effects it was opened for, told apart from what may sit at the
           same place later (as the effects library's window does). */
        auto chainKey = [this, address, program, slot]
        {
            const auto* def = engine.programAt (address, program);
            if (def == nullptr || def->chainFor (slot) == nullptr) return String();
            String key = def->name + "|" + String ((int) def->slots.size());
            if (slot >= 0 && slot < (int) def->slots.size()) key << "|" << def->slots[(size_t) slot].displayName();
            if (address >= 0 && address < (int) engine.getSetup().inputs.size()) key << "|" << engine.getSetup().inputs[(size_t) address].name;
            return key;
        };
        const auto openedFor = chainKey();
        finder->add = [sp, address, program, slot, chainKey, openedFor] (const PluginDescription& d)
        {
            if (sp == nullptr) return;
            if (openedFor.isEmpty() || chainKey() != openedFor)
            {
                sp->showStatus (tr ("The effects this window was opened for have moved or gone. Open it again from their + Add effect... button."));
                return;
            }
            String error;
            if (! sp->engine.addEffect (address, program, slot, d, error)) sp->showStatus (tr ("Could not load {name}: {error}", { { "name", d.name }, { "error", error } }));
            else if (looksLikeAraPlugin (d)) sp->showStatus (araWarning (d.name));
            else sp->showStatus (tr ("Added effect {name}", { { "name", d.name } }));
            sp->markDirty();
        };
    }
    if (auto* w = theme::launchDialog (finder, title, 0, 0)) controllerWindows.push_back (w);
}

SoundIndex::SoundReader& MainComponent::getSoundReader()
{
    if (soundReader == nullptr)
        soundReader = std::make_unique<SoundIndex::SoundReader> (settings.getFile().getParentDirectory().getChildFile ("Program names.json"));
    return *soundReader;
}

void MainComponent::readNewPluginSounds()
{
    // While the rig loads its sounds, the reading waits: those come first.
    if (soundReader != nullptr) soundReader->hold (engine.hasPendingLoads());
    const auto now = Time::getMillisecondCounter();
    if (pluginsCheckAt == 0) pluginsCheckAt = now + 30000;      // after the start, once the rig is up
    if (now < pluginsCheckAt) return;
    pluginsCheckAt = now + 10000;
    // The list as it stands: a plugin added, removed or updated changes it.
    const auto known = engine.getPluginHost().getKnownPlugins().getTypes();
    String seen;
    for (const auto& d : known) seen << d.createIdentifierString() << d.version << String (d.lastFileModTime.toMilliseconds()) << ";";
    const auto stamp = seen.hashCode64();
    if (stamp == pluginsReadFor) return;
    pluginsReadFor = stamp;
    getSoundReader().hold (engine.hasPendingLoads());
    getSoundReader().read (known);
}

void MainComponent::addGmSound (int input, int program, const GmSound& g)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return;
    if (inputs[(size_t) input].isAudio()) { showStatus (tr ("Choose a keyboard's sound first: {name} is an instrument.", { { "name", g.name } })); return; }
    const auto& pd = inputs[(size_t) input].programs[(size_t) program];
    const bool fresh = pd.isEmpty() && pd.name.isEmpty();
    if (! engine.addGmSound (input, program, g.program)) return;
    if (fresh) engine.setProgramName (input, program, g.name.fromFirstOccurrenceOf ("GM ", false, false));
    markDirty();
    if (slotsPanel != nullptr) slotsPanel->refresh();
    const auto sf = GmSynth::findSoundfont (engine.getGmSoundfont());
    showStatus (tr ("Added {name} on the General MIDI player", { { "name", g.name.fromFirstOccurrenceOf ("GM ", false, false) } })
                + (sf != File() ? " (" + sf.getFileNameWithoutExtension() + ")" : String())
                + (g.isKit() ? ": " + tr ("the keyboard plays the kit, as channel 10.") : String (".")));
}

void MainComponent::addFoundSound (int input, int program, const FoundSound& s)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size() || program < 0 || program >= InputDef::numPrograms) return;
    if (inputs[(size_t) input].isAudio()) { showStatus (tr ("Choose a keyboard's sound first: {name} is an instrument.", { { "name", s.name } })); return; }
    if (s.type == FoundSound::Type::ready) { openSound (input, program, s.file); return; }
    if (s.choice.from == SoundChoice::From::gm) { addGmSound (input, program, { s.name, s.kind, s.choice.program }); return; }
    const auto& pd = inputs[(size_t) input].programs[(size_t) program];
    const bool fresh = pd.isEmpty() && pd.name.isEmpty();
    const auto desc = s.type == FoundSound::Type::sampled ? SamplerPluginFormat::describe (s.file) : s.desc;
    String error;
    if (! engine.addSlot (input, program, desc, error)) { showStatus (tr ("Could not load {name}: {error}", { { "name", desc.name }, { "error", error } })); return; }
    if (fresh) engine.setProgramName (input, program, s.name);
    markDirty();
    if (slotsPanel != nullptr) slotsPanel->refresh();
    if (s.type == FoundSound::Type::sampled) { showStatus (tr ("Added {name}, a sampled instrument", { { "name", s.name } })); return; }
    const int slot = (int) engine.getSetup().inputs[(size_t) input].programs[(size_t) program].slots.size() - 1;
    showStatus (tr ("Adding {name} with {name2}...", { { "name", desc.name }, { "name2", s.name } }));
    giveWhenRunning (input, program, slot, desc, s.choice);
}

void MainComponent::giveWhenRunning (int input, int program, int slot, const PluginDescription& desc, const SoundChoice& c, int tries)
{
    Timer::callAfterDelay (250, [sp = Component::SafePointer<MainComponent> (this), input, program, slot, desc, c, tries]
    {
        if (sp == nullptr) return;
        const auto& inputs = sp->engine.getSetup().inputs;
        if (input >= (int) inputs.size()) return;
        const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
        // Gone, or another instrument in its place by now: nothing to give.
        if (slot >= (int) slots.size() || slots[(size_t) slot].plugin.createIdentifierString() != desc.createIdentifierString()) return;
        if (auto* p = sp->engine.getPlugin (input, program, slot); p != nullptr && p->isAlive())
        {
            sp->giveSound (input, program, slot, c, {}, {});
            return;
        }
        if (const auto problem = sp->engine.getPluginLoadError (input, program, slot); problem.isNotEmpty())
        {
            sp->showStatus (tr ("{name} did not load, so {name2} could not be given: {problem}", { { "name", desc.name }, { "name2", c.name }, { "problem", problem } }));
            return;
        }
        if (tries >= 480)
        {
            sp->showStatus (tr ("{name} is not running yet: choose {name2} under its Sounds... once it is.", { { "name", desc.name }, { "name2", c.name } }));
            return;
        }
        sp->giveWhenRunning (input, program, slot, desc, c, tries + 1);
    });
}

void MainComponent::showPedals()
{
    // The Everywhere tab of the Controls panel, in the main window: Perform hides the panes, so it comes off first.
    if (performBtn.getToggleState()) performBtn.setToggleState (false, sendNotification);
    controlsPanel->showEverywhere();
    showStatus (tr ("Controls, Everywhere: every pedal and button job, below."));
}

void MainComponent::showControllers()
{
    if (surfaceHub == nullptr || raiseWindow (tr ("Your keyboards"))) return;
    controllerWindows.push_back (perf::showControllers (engine, *surfaceHub, [this] { markDirty(); }));
}

int MainComponent::getEditedProgram() const
{
    const auto& inputs = engine.getSetup().inputs;
    if (selectedInput < 0 || selectedInput >= (int) inputs.size()) return 0;
    return inputs[(size_t) selectedInput].currentProgram;
}

void MainComponent::paint (Graphics& g)
{
    g.fillAll (bgDark);
    auto r = getLocalBounds();
    r.removeFromTop (44);
    r.removeFromBottom (24);
    g.setColour (bgPanel);
    for (const Component* c : std::initializer_list<const Component*> { inputsPanel.get(), programsPanel.get(), slotsPanel.get(), controlsPanel.get() })
        if (c->isVisible()) g.fillRect (c->getBounds());
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto toolbar = r.removeFromTop (44).reduced (8, 8);
    for (auto* b : { &newBtn, &openBtn, &saveBtn, &saveAsBtn })
    {
        b->setBounds (toolbar.removeFromLeft (72));
        toolbar.removeFromLeft (3);
    }
    toolbar.removeFromLeft (10);
    remoteBtn.setBounds (toolbar.removeFromLeft (66));      toolbar.removeFromLeft (8);
    helpBtn.setBounds (toolbar.removeFromLeft (52));        toolbar.removeFromLeft (8);
    audioBtn.setBounds (toolbar.removeFromLeft (68));       toolbar.removeFromLeft (4);
    pluginsBtn.setBounds (toolbar.removeFromLeft (70));     toolbar.removeFromLeft (4);
    optionsBtn.setBounds (toolbar.removeFromLeft (66));     toolbar.removeFromLeft (8);
    panicBtn.setBounds (toolbar.removeFromRight (76));      toolbar.removeFromRight (6);
    keyboardBtn.setBounds (toolbar.removeFromRight (56));   toolbar.removeFromRight (4);
    mixerBtn.setBounds (toolbar.removeFromRight (58));      toolbar.removeFromRight (4);
    stageBtn.setBounds (toolbar.removeFromRight (60));      toolbar.removeFromRight (4);
    performBtn.setBounds (toolbar.removeFromRight (70));    toolbar.removeFromRight (4);
    songsBtn.setBounds (toolbar.removeFromRight (60));      toolbar.removeFromRight (4);
    fitRow ({ &newBtn, &openBtn, &saveBtn, &saveAsBtn });
    fitRow ({ &remoteBtn, &helpBtn, &audioBtn, &pluginsBtn, &optionsBtn });
    fitRow ({ &songsBtn, &performBtn, &stageBtn, &mixerBtn, &keyboardBtn, &panicBtn });
    tailSlider.setBounds (toolbar.removeFromRight (60));    toolbar.removeFromRight (2);
    // Room for what it says: the tempo, a song's transpose, and Link with its peers.
    const int tempoRoom = 70 + (engine.getTranspose() != 0 ? 52 : 0) + (engine.isLinkEnabled() ? (engine.getLinkPeers() > 0 ? 66 : 46) : 0) + (shownClockTag == 1 ? 52 : shownClockTag == 2 ? 74 : 0);
    // A longer word than Tail is there while the tempo keeps its room; the slider's tooltip says it too.
    int tailRoom = toolbar.getWidth() - 8 - 44 - tempoRoom >= 26 ? 26 : 0;
    if (i18n::current() != "en") { tailRoom = jmin (56, toolbar.getWidth() - 8 - 44 - tempoRoom); if (tailRoom < 38) tailRoom = 0; }
    tailLabel.setBounds (toolbar.removeFromRight (tailRoom));     toolbar.removeFromRight (8);
    tapButton.setBounds (toolbar.removeFromRight (42));     toolbar.removeFromRight (2);
    tempoLabel.setBounds (toolbar.removeFromRight (tempoRoom));    toolbar.removeFromRight (8);
    // The output's meter takes what room is left between the two rows of buttons; on a narrow window, none
    {
        const bool room = toolbar.getWidth() >= 90 && settings.getBoolValue ("showOutputMeter", true);
        outMeter->setVisible (room);
        outLabel.setVisible (room);
        if (room)
        {
            auto m = toolbar.removeFromRight (jmin (170, toolbar.getWidth()));
            outLabel.setBounds (m.removeFromLeft (30));
            outMeter->setBounds (m.withSizeKeepingCentre (m.getWidth() - 6, 14));
        }
    }

    whereLabel.setBounds (r.removeFromTop (22).reduced (12, 0));

    auto status = r.removeFromBottom (24).reduced (8, 2);
    cpuLabel.setBounds (status.removeFromRight (470));
    fileLabel.setBounds (status.removeFromRight (320));
    if (updateBtn.isVisible())
    {
        status.removeFromRight (6);
        updateBtn.setBounds (status.removeFromRight (220));
        status.removeFromRight (6);
    }
    if (soundsBtn.isVisible())
    {
        status.removeFromRight (6);
        soundsBtn.setBounds (status.removeFromRight (jmin (260, status.getWidth() / 2)));
        status.removeFromRight (6);
    }
    statusLabel.setBounds (status);

    if (keyboardPanel != nullptr && keyboardPanel->isVisible())
    {
        keyboardPanel->setBounds (r.removeFromBottom (KeyboardPanel::preferredHeight).reduced (8, 0));
        r.removeFromBottom (8);
    }
    const bool mixerFills = mixerPane != nullptr && mixerPane->isVisible() && ! performBtn.getToggleState() && settings.getBoolValue ("mixerFills", false);
    if (! mixerFills && mixerPane != nullptr && mixerPane->isVisible())
    {
        // Never more than half of what is left: the sounds stay in reach above it
        mixerPane->setBounds (r.removeFromBottom (jmin (360, r.getHeight() / 2)).reduced (8, 0));
        r.removeFromBottom (8);
    }
    const bool perform = performBtn.getToggleState();
    for (auto* c : std::initializer_list<Component*> { inputsPanel.get(), programsPanel.get(), slotsPanel.get(), controlsPanel.get(), &inputsDivider, &programsDivider })
        if (c != nullptr) c->setVisible (! perform && ! mixerFills);
    if (perform || mixerFills)
    {
        // The set list on the left if it is shown, the performance view or the mixer on everything else.
        if (stagePanel != nullptr) stagePanel->setVisible (perform);
        r.reduce (8, 0);
        const bool songsOn = songsPanel != nullptr && songsPanel->isVisible();
        songsDivider.setVisible (songsOn);
        if (songsOn)
        {
            songsPanel->setBounds (r.removeFromLeft (jlimit (SongsPanel::minimumWidth, 900, songsWidth)));
            songsDivider.setBounds (r.removeFromLeft (8));
        }
        if (mixerFills) mixerPane->setBounds (r.withTrimmedBottom (8));
        else if (stagePanel != nullptr) stagePanel->setBounds (r);
        return;
    }
    if (stagePanel != nullptr) stagePanel->setVisible (stageBtn.getToggleState());
    if (stagePanel != nullptr && stagePanel->isVisible())
    {
        stagePanel->setBounds (r.removeFromTop (stagePanel->preferredHeight()).reduced (8, 0));
        r.removeFromTop (8);
    }

    r.reduce (8, 0);
    /* The dividers live in the 8 px gaps between the panes. Each pane has a
       width the player chose by dragging, within limits: the right side keeps
       enough for the mappings table, whose columns collapse into "0..." and
       "1..." when squeezed, and when the window cannot hold it all the songs
       panel yields first -- a set list is readable much narrower than that
       table is usable, and below its minimum it hides entirely until the
       toggle turns it back on. */
    /* The dragged widths are preferences, kept as dragged: when the window is
       too narrow for them the panes are squeezed for this layout only --
       programs first, then inputs, then the set list, each down to its
       minimum -- and come back as the window grows. The right side keeps room
       for the mappings table. At the window's minimum width everything fits
       at its minimum, so nothing ever has to be hidden; a pane that vanished
       when the window shrank, with nothing to bring it back, was worse than
       a squeezed one. */
    const int gap = 8, rightMin = 420, paneMin = 200, paneMax = 900;
    const bool songsShown = songsPanel != nullptr && songsPanel->isVisible();
    int songsW    = songsShown ? jlimit (SongsPanel::minimumWidth, paneMax, songsWidth) : 0;
    int inputsW   = jlimit (paneMin, paneMax, inputsWidth);
    int programsW = jlimit (paneMin, paneMax, programsWidth);

    int over = (songsW + (songsShown ? gap : 0) + inputsW + gap + programsW + gap + rightMin) - r.getWidth();
    if (over > 0) { const int cut = jmin (over, programsW - paneMin); programsW -= cut; over -= cut; }
    if (over > 0) { const int cut = jmin (over, inputsW - paneMin);   inputsW   -= cut; over -= cut; }
    if (over > 0 && songsShown) { const int cut = jmin (over, songsW - SongsPanel::minimumWidth); songsW -= cut; }

    songsDivider.setVisible (songsShown);
    if (songsShown)
    {
        songsPanel->setBounds (r.removeFromLeft (songsW));
        songsDivider.setBounds (r.removeFromLeft (gap));
    }

    inputsPanel->setBounds (r.removeFromLeft (inputsW));
    inputsDivider.setBounds (r.removeFromLeft (gap));
    programsPanel->setBounds (r.removeFromLeft (programsW));
    programsDivider.setBounds (r.removeFromLeft (gap));
    controlsPanel->setBounds (r.removeFromBottom (jmax (200, r.getHeight() * 40 / 100)));
    r.removeFromBottom (8);
    slotsPanel->setBounds (r);
}

void MainComponent::PaneDivider::paint (Graphics& g)
{
    // A quiet grip: three dots in the gap, brighter under the mouse.
    const auto c = (isMouseOver() || isMouseButtonDown()) ? accent : textDim.withAlpha (0.45f);
    g.setColour (c);
    const float x = getWidth() * 0.5f;
    const float y = getHeight() * 0.5f;
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (x - 1.5f, y + 7.0f * (float) i - 1.5f, 3.0f, 3.0f);
}

void MainComponent::setSongsPanelShown (bool show, bool byDrag)
{
    if (songsPanel == nullptr) return;
    songsPanel->setVisible (show);
    songsBtn.setToggleState (show, dontSendNotification);
    settings.setValue ("showSongs", show);
    settings.saveIfNeeded();
    resized();
    if (byDrag)
        showStatus (tr ("Songs and set lists hidden. The Songs button in the toolbar brings the panel back."));
}

void MainComponent::savePaneWidths()
{
    settings.setValue ("paneSongsWidth",    songsWidth);
    settings.setValue ("paneInputsWidth",   inputsWidth);
    settings.setValue ("paneProgramsWidth", programsWidth);
    settings.saveIfNeeded();
}

String MainComponent::formatElapsed (double seconds) { return clockText (seconds); }

void MainComponent::toggleRecording()
{
    if (engine.isRecording())
    {
        const auto folder = engine.getRecordingFolder();
        engine.stopRecording();
        showStatus (tr ("Recording saved in {fullPathName}", { { "fullPathName", folder.getFullPathName() } }));
        return;
    }
    String error;
    if (engine.startRecording (error))
        showStatus (tr ("Recording every output to {fullPathName}  (Options to stop)", { { "fullPathName", engine.getRecordingFolder().getFullPathName() } }));
    else
        showStatus (tr ("Could not record: {error}", { { "error", error } }));
}

/* The status bar shows where the setup is kept with the home folder as ~,
   which is shorter, and keeps the computer's user name off a shared screen,
   a stream or a video. */
static juce::String shownPath (const juce::File& f)
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return f.isAChildOf (home) ? "~/" + f.getRelativePathFrom (home) : f.getFullPathName();
}

void MainComponent::setAllWetOnceLoaded (int send, int effect, int input, int program)
{
    /* The sound sends from this moment, not from when the plugin has loaded:
       a Windows plugin takes a while, one that fails never loads, and all that
       time the sound's send read "none". */
    const auto& setup = engine.getSetup();
    if (input >= 0 && input < (int) setup.inputs.size()
        && program >= 0 && program < (int) setup.inputs[(size_t) input].programs.size())
    {
        SendLevel heard;
        heard.gainDb = SendLevel::startDb;
        engine.setProgramSend (input, program, send, heard);
        engine.sendsWereChanged();
    }
    allWetWaiting.push_back ({ send, effect, input, program, Time::getMillisecondCounter() });
}

/** The plugins just put on a send, seen to as each finishes loading (a Windows
    one can take a while, and the Send effects window may be shut by then).
    The plugin is set all wet. Its own wet level is left as it came, and in
    most that is modest (a fifth, in the reverbs StageRig brings): with the
    dry part gone, what came back was too quiet to notice, and the send looked
    as if it did nothing. So where the send's first effect has its dry part
    turned off and no wet level already set high, the send's return level
    goes up to make the difference, once, and only if nobody has moved it.
    A plugin that has not loaded in two minutes is let be. */
void MainComponent::setWaitingAllWet()
{
    for (auto it = allWetWaiting.begin(); it != allWetWaiting.end();)
    {
        const auto& setup = engine.getSetup();
        const auto& sends = setup.sends;
        const bool there = it->send < (int) sends.size() && it->effect < (int) sends[(size_t) it->send].chain.effects.size();
        auto* plugin = there ? engine.getPlugin (Engine::sendAddress (it->send), 0, -1, it->effect) : nullptr;
        const bool alive = plugin != nullptr && plugin->isAlive();
        if (alive && it->aliveSince == 0) it->aliveSince = Time::getMillisecondCounter();
        // Its parameters arrive a moment after it does; one with none at all is not waited on for long.
        if (alive && (! plugin->getParameters().empty() || Time::getMillisecondCounter() - it->aliveSince > 5000u))
        {
            bool dryOff = false, mixFull = false, wetHigh = false;
            for (auto& p : plugin->getParameters())
            {
                if (isWetLevel (p.name) && p.value >= 0.5f) wetHigh = true;
                if (const auto move = wetMoveFor (p.name); move != WetMove::leave)
                    if (plugin->setParameterValue (p.index, move == WetMove::toFull ? 1.0f : 0.0f, 500))
                        (move == WetMove::toFull ? mixFull : dryOff) = true;
            }

            StringArray said;
            const auto name = sends[(size_t) it->send].chain.effects[(size_t) it->effect].plugin.name;
            if (dryOff || mixFull) said.add (tr ("{name} is set all wet, as a shared effect has to be.", { { "name", name } }));
            else                   said.add (tr ("{name}: if it has a dry level or a mix, set it all wet in its window. The sound itself is already playing.", { { "name", name } }));

            if (it->effect == 0 && dryOff && ! mixFull && ! wetHigh && std::abs (sends[(size_t) it->send].returnDb) < 0.01f)
            {
                engine.setSendReturnDb (it->send, 12.0f);
                for (int o = 1; o < (int) setup.outputs.size(); ++o)        // and in every monitor mix, which hears it ahead of that fader
                    if (setup.outputs[(size_t) o].monitor && std::abs (engine.getMonitorLevel (o, Engine::monitorSend (it->send))) < 0.01f)
                        engine.setMonitorLevel (o, Engine::monitorSend (it->send), 12.0f);
            }

            if (it->input >= 0 && it->input < (int) setup.inputs.size()
                && it->program >= 0 && it->program < (int) setup.inputs[(size_t) it->input].programs.size())
            {
                const auto sound = setup.inputs[(size_t) it->input].programs[(size_t) it->program].name;
                said.add (tr ("{sound} now has some {name}. For any other sound, tick {name2} under its SHARED EFFECTS.", { { "sound", (sound.isNotEmpty() ? "\"" + sound + "\"" : String (tr ("The sound"))) }, { "name", sends[(size_t) it->send].name }, { "name2", sends[(size_t) it->send].name } }));
            }
            showStatus (said.joinIntoString ("  "));
            engine.sendsWereChanged();
            it = allWetWaiting.erase (it);
        }
        else if (! there || Time::getMillisecondCounter() - it->since > 120000u) it = allWetWaiting.erase (it);
        else ++it;
    }
}

void MainComponent::timerCallback()
{
    if (! allWetWaiting.empty()) setWaitingAllWet();
    PluginView::dropDeadSessions();      // a mirrored window that was closed ends its session
    checkForUpdates();                    // once a day, when the player said yes
    if (UpdateCheck::isOn (settings) && Time::getMillisecondCounterHiRes() - startedAt > 20000.0)
        pluginRatings->refresh (runningVersion());   // everyone's ratings, every few hours (nothing is sent but StageRig's version)
    checkForSounds();                     // new sounds in StageRig Sounds, once a run and daily after
    readNewPluginSounds();                // a plugin installed or updated: its own sounds, in the background
    if (const auto w = whereText(); w != whereLabel.getText()) whereLabel.setText (w, dontSendNotification);
    if (engine.getClockFrom().name.isNotEmpty() && engine.isClockArriving() != shownClockArriving) updateTempoLabel();
    {
        // Each audio interface, once it is open: is the computer turning it down?
        auto& dm = engine.getDeviceManager();
        const auto device = dm.getCurrentAudioDevice() != nullptr ? dm.getCurrentAudioDeviceType() + "|" + dm.getAudioDeviceSetup().outputDeviceName : String();
        if (device != systemVolumeChecked) { systemVolumeChecked = device; if (device.isNotEmpty()) checkSystemVolume(); }
    }
    if (demoAfterScanSince > 0.0)
    {
        // The free plugins looked at: one of the pack's own is in the list, and nothing is scanning.
        bool packKnown = false;
        for (const auto& d : engine.getPluginHost().getKnownPlugins().getTypes()) packKnown = packKnown || PluginHost::isPackPlugin (d);
        const bool idle = (pluginWatch == nullptr || ! pluginWatch->isBusy()) && ! engine.getPluginHost().getScanner().isScanning();
        if ((packKnown && idle) || Time::getMillisecondCounterHiRes() - demoAfterScanSince > 300000.0)
        {
            demoAfterScanSince = 0.0;
            if (setupIsEmpty()) openDemo (true);
        }
    }

    /* Where the show is, kept as it changes: a StageRig restarted after a
       crash comes back exactly here. A few numbers, written only when one
       moves -- a song, a scene, a program, the tempo. */
    if (const auto live = engine.getLivePosition().toString(); live != lastLivePosition)
    {
        lastLivePosition = live;
        settings.setValue ("livePosition", live);
        settings.setValue ("livePositionOf", livePositionOwner());
        settings.saveIfNeeded();
    }
    if (surfaceHub != nullptr)
        if (auto view = String (selectedInput) + "/" + surfaceHub->getFocusState(); view != lastViewState)
        {
            lastViewState = view;
            settings.setValue ("selectedInput", selectedInput);
            settings.setValue ("knobFocus", surfaceHub->getFocusState());
            settings.saveIfNeeded();
        }

    const auto now = Time::getMillisecondCounterHiRes();
    if (keyboardPanel != nullptr && keyboardPanel->isVisible()) keyboardPanel->refreshLabel();   // input name/channel may have been edited
    {
        String dev;
        if (auto* d = engine.getDeviceManager().getCurrentAudioDevice())
        {
            const int smp = engine.getLastBlockSize() > 0 ? engine.getLastBlockSize() : d->getCurrentBufferSizeSamples();
            dev = tr ("{currentSampleRate} kHz / {smp} samples ({currentSampleRate2} ms)", { { "currentSampleRate", String (d->getCurrentSampleRate() / 1000.0, 1) }, { "smp", String (smp) }, { "currentSampleRate2", String (1000.0 * smp / d->getCurrentSampleRate(), 1) } });
        }
        else dev = tr ("no audio device: open Audio...");
        // Said for as long as it is so: off, the processor slows down between notes and plugins answer late.
        const bool powerOff = ! settings.getBoolValue ("performanceMode", true);
        if (powerOff) dev << "  |  " << tr ("performance mode off");
        const int wanted = settings.getBoolValue ("pipewireTakeover", true) ? settings.getIntValue ("pipewireQuantum", 128) : 0;
        const bool clockHeld = wanted > 0 && engine.getLastBlockSize() > wanted
                               && engine.getDeviceManager().getCurrentAudioDevice() != nullptr
                               && engine.getDeviceManager().getCurrentAudioDevice()->getTypeName() == "JACK";
        cpuLabel.setText (tr ("{recordingSeconds}CPU {cpuUsage}%  |  {dev}{clockHeld}{lateBlockCount}{deviceXrunCount}", { { "recordingSeconds", (engine.isRecording() ? tr ("REC") + " " + formatElapsed (engine.getRecordingSeconds()) + "  |  " : String()) }, { "cpuUsage", String (engine.getCpuUsage() * 100.0, 1) }, { "dev", dev }, { "clockHeld", (clockHeld ? "  |  " + tr ("clock held by another app") : String()) }, { "lateBlockCount", (engine.getLateBlockCount() > 0 ? "  |  " + trn ((int) engine.getLateBlockCount(), "{n} dropout", "{n} dropouts") : String()) }, { "deviceXrunCount", (engine.getDeviceXrunCount() > 0 ? "  |  " + trn ((int) engine.getDeviceXrunCount(), "{n} underrun", "{n} underruns") : String()) } }), dontSendNotification);
        cpuLabel.setTooltip (clockHeld ? tr ("StageRig asked for a {wanted}-sample buffer but the system is running a bigger one: another application (Bitwig, for example) has forced it. Close that app, or set its buffer to {wanted2}.", { { "wanted", String (wanted) }, { "wanted2", String (wanted) } })
                             : powerOff ? tr ("The computer is not held in its performance power mode, so the processor may answer late and the sound crackle. Turn it on in Audio...: Keep the processor at full speed.") : String());
        cpuLabel.setColour (Label::textColourId, (engine.getDeviceManager().getCurrentAudioDevice() == nullptr || engine.getLateBlockCount() > 0 || clockHeld || powerOff) ? Colours::orange
                                                 : engine.isRecording() ? Colour (0xffe05a5a) : textDim);
    }
    if (statusText.isNotEmpty() && now - statusTime > 8000.0)
    {
        statusText.clear();
        statusLabel.setText ({}, dontSendNotification);
    }

    /* Periodic autosave, so a crash or a frozen plugin doesn't cost the session.

       This also writes the open setup file, not just the recovery copy: a
       change made from a tablet mid-set has no Ctrl+S, and if the machine is
       then killed rather than quit, saveOnQuit() never runs. Writing the file
       the user actually opened is what they expect "it saved" to mean. Where
       the show is (song, scene, programs) is kept apart, in a few numbers in
       the settings (livePosition above), so picking a program needs no save.

       The snapshot is taken here; making its text and writing the files is
       done on the autosave's own thread, so the window never waits for it. */
    if (statesWaiting && engine.getQuietMs() >= autosaveQuietMs)
    {
        // The playing has stopped: the plugins passed over are read now, and not a minute from now.
        dirty = true;
        lastAutosaveTime = now - autosaveIntervalMs - 1.0;
    }
    if (dirty && now - lastAutosaveTime > autosaveIntervalMs && (autosaver == nullptr || autosaver->getNumJobs() == 0))
    {
        lastAutosaveTime = now;
        dirty = false;

        /* Only the plugins that may have changed, within a budget, and only
           while nothing is playing: this runs mid-set, and a plugin that
           stalls its audio to serialise, or a host that has stopped
           answering, must not take the music with it. Mid-phrase, the setup
           is written with the states it has, and the plugins are read at the
           next quiet moment. */
        auto captured = std::make_shared<Setup> (engine.captureSetup (5000, true, autosaveQuietMs, &statesWaiting));
        const auto snapshot = setupWriter->ticket();
        const auto autosaveFile = getAutosaveFile();
        // The open file too -- but never unasked over one a newer StageRig made (Save asks first).
        const auto alsoFile = currentFile != File() && currentFile.existsAsFile() && ! (newerFile && ! overwriteWarned) ? currentFile : File();
        const bool keepAside = autosaveToKeep;
        autosaveToKeep = false;
        if (autosaver == nullptr)
            autosaver = std::make_unique<ThreadPool> (ThreadPoolOptions().withThreadName ("stagerig-autosave").withNumberOfThreads (1));
        autosaver->addJob ([captured, snapshot, autosaveFile, alsoFile, keepAside, writer = setupWriter, self = SafePointer<MainComponent> (this)]
        {
            if (keepAside)
                for (const auto& f : { autosaveFile, Setup::backupOf (autosaveFile) })
                    if (f.existsAsFile() && f.getSize() > 2)
                        f.copyFileTo (f.getSiblingFile (f.getFileName() + ".unread-" + Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S")));
            const auto text = captured->toText();          // once, for both files
            auto saved = writer->write (autosaveFile, text, snapshot, false);
            if (saved.wasOk() && alsoFile != File()) saved = writer->write (alsoFile, text, snapshot, true);
            MessageManager::callAsync ([self, saved]
            {
                if (self == nullptr) return;
                if (saved.failed())
                {
                    // Not saved is still to be saved, and said: tried again at the next interval.
                    self->dirty = true;
                    self->showStatus (tr ("Autosave failed: {errorMessage}", { { "errorMessage", saved.getErrorMessage() } }));
                    return;
                }
                self->fileLabel.setText (tr ("{currentFile}   autosaved {false}", { { "currentFile", (self->currentFile == File() ? String (tr ("(unsaved setup)")) : shownPath (self->currentFile)) }, { "false", Time::getCurrentTime().toString (false, true, false) } }), dontSendNotification);
            });
        });
    }
}

void MainComponent::showStatus (const String& s)
{
    statusText = s;
    statusTime = Time::getMillisecondCounterHiRes();
    statusLabel.setText (s, dontSendNotification);
}

//==============================================================================
void MainComponent::selectInput (int idx)
{
    const auto& inputs = engine.getSetup().inputs;
    selectedInput = jlimit (0, jmax (0, (int) inputs.size() - 1), idx);
    if (keyboardPanel != nullptr) keyboardPanel->setTargetInput (inputs.empty() ? -1 : selectedInput);
    if (inputsPanel != nullptr) inputsPanel->followSelection (selectedInput);
    refreshProgramView();
}

void MainComponent::refreshAll()
{
    const auto& setup = engine.getSetup();
    selectedInput = jlimit (0, jmax (0, (int) setup.inputs.size() - 1), selectedInput);
    tailSlider.setValue (setup.releaseTailSeconds, dontSendNotification);
    inputsPanel->refresh();
    inputsPanel->setSelected (selectedInput);
    if (keyboardPanel != nullptr) keyboardPanel->setTargetInput (setup.inputs.empty() ? -1 : selectedInput);
    refreshProgramView();
}

void MainComponent::refreshProgramView()
{
    programsPanel->refresh();
    slotsPanel->refresh();
    mappingsPanel->refresh();
}

// Engine::Listener ------------------------------------------------------------
void MainComponent::setupChanged()
{
    markDirty();
    updateTempoLabel();
    if (songsPanel != nullptr) songsPanel->refresh();
    refreshAll();
}

void MainComponent::tapTempoLearned (int cc)
{
    showStatus (tr ("CC {cc} now taps the tempo.", { { "cc", String (cc) } }));
    markDirty();
}

void MainComponent::programChanged (int inputIndex, int)
{
    /* Not a change to save: where the show is -- the program on each keyboard
       -- is kept as it changes in the settings (livePosition, in the timer),
       which is how StageRig comes back on it after a crash. Saving the whole
       setup for it froze the window a moment after every change on a setup
       with a big plugin state. What a plugin was changed to in its own window
       is captured as its program is left (Engine::selectProgram), and that
       counts as a change (pluginStateCaptured). */
    if (keyboardPanel != nullptr) keyboardPanel->refreshLabel();
    inputsPanel->repaint();
    if (inputIndex == selectedInput) refreshProgramView();
}

void MainComponent::programContentChanged (int inputIndex, int program)
{
    markDirty();
    if (Engine::isSharedAddress (inputIndex))
    {
        // A shared instrument loaded, stopped or came back: the rows that play it say so.
        MessageManager::callAsync ([self = SafePointer<MainComponent> (this)] { if (self != nullptr) self->slotsPanel->refresh(); });
        return;
    }
    if (inputIndex != selectedInput) return;
    /* Deferred: this arrives from inside the engine call that a row's button
       made (remove this effect, move it), and the refresh rebuilds the rows
       -- deleting that button under its own click handler. The handler
       finishes first; the rows follow a moment later. */
    MessageManager::callAsync ([self = SafePointer<MainComponent> (this), inputIndex, program]
    {
        if (self == nullptr || inputIndex != self->selectedInput) return;
        self->programsPanel->repaint();
        if (program == self->getEditedProgram())
        {
            self->slotsPanel->refresh();
            self->mappingsPanel->refresh();
        }
    });
}

void MainComponent::slotLiveChanged (int inputIndex, int program, int)
{
    // Not a change to the setup (nothing to save): only what the rows show.
    MessageManager::callAsync ([self = SafePointer<MainComponent> (this), inputIndex, program]
    {
        if (self != nullptr && inputIndex == self->selectedInput && program == self->getEditedProgram())
            self->slotsPanel->refresh();
    });
}

void MainComponent::setLearner (MappingsPanel* p)
{
    learner = p;
}

void MainComponent::learn (Engine::ControlJob job, std::function<void()> then, MappingDef fresh)
{
    // One learn at a time
    for (auto* p : { mappingsPanel, dynamic_cast<MappingsPanel*> (learner.getComponent()) })
        if (p != nullptr) p->stopLearning();
    engine.setLearnArmed (false);
    showLearn (engine, std::move (job), [self = SafePointer<MainComponent> (this), then = std::move (then)] (const String& said)
    {
        if (self == nullptr) return;
        self->markDirty();
        self->showStatus (said);
        if (then) then();
    }, std::move (fresh));
}

void MainComponent::learnPanelKnob (int address, int program, int slot, int knob, std::function<void()> then)
{
    const auto knobs = engine.getPanel (address, program, slot);
    if (! isPositiveAndBelow (knob, (int) knobs.size())) return;
    Engine::ControlJob job;
    job.kind = Engine::ControlJob::Kind::panelKnob;
    job.a = address; job.b = program; job.c = slot; job.d = knob;
    job.what = knobs[(size_t) knob].name;
    learn (std::move (job), std::move (then));
}

void MainComponent::learnSlotLevel (int input, int program, int slot)
{
    const auto* def = engine.programAt (input, program);
    if (def == nullptr || ! isPositiveAndBelow (slot, (int) def->slots.size())) return;
    MappingDef fresh;
    fresh.slot = slot; fresh.effect = -1;
    fresh.paramId = "#level";
    fresh.paramName = tr ("Level  (the fader: -60 dB to +12)");
    Engine::ControlJob job;
    job.kind = Engine::ControlJob::Kind::mapping;
    job.a = input; job.b = program; job.c = -1;
    for (int i = 0; i < (int) def->mappings.size(); ++i)
        if (const auto& m = def->mappings[(size_t) i]; m.slot == slot && m.effect == -1 && m.paramId == "#level" && m.source == MappingDef::Source::CC) { job.c = i; break; }
    job.what = tr ("{name}: Level", { { "name", def->slots[(size_t) slot].displayName() } });
    learn (std::move (job), {}, std::move (fresh));
}

void MainComponent::learnOutputVolume (int output)
{
    if (! isPositiveAndBelow (output, (int) engine.getSetup().outputs.size())) return;
    Engine::ControlJob job;
    job.kind = Engine::ControlJob::Kind::outputVolume;
    job.a = output;
    job.what = tr ("{name} volume", { { "name", engine.getSetup().outputs[(size_t) output].name } });
    learn (std::move (job));
}

void MainComponent::learnReceived (int inputIndex, MappingDef::Source source, int number)
{
    // The panel whose Learn was pressed: this window's, or an input's effects window.
    auto* target = dynamic_cast<MappingsPanel*> (learner.getComponent());
    if (target == nullptr) target = mappingsPanel;
    if (target == nullptr) return;
    const int wanted = target->realInput();

    // A mapping belongs to the input the controller arrives on. One from another
    // keyboard would be stored here and never fire: say so, and keep waiting.
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex != wanted && inputIndex >= 0 && inputIndex < (int) inputs.size())
    {
        MappingDef tmp; tmp.source = source; tmp.number = number;
        showStatus (tr (target == mappingsPanel ? "{control} came from {from}, not {wanted}: select that input under INPUTS to map it there."
                                               : "{control} came from {from}, not {wanted}.",
                        { { "control", tmp.sourceDescription() }, { "from", inputs[(size_t) inputIndex].name },
                          { "wanted", wanted >= 0 && wanted < (int) inputs.size() ? inputs[(size_t) wanted].name : tr ("this input") } })
                    + " " + tr ("Still waiting..."));
        engine.setLearnArmed (true);
        return;
    }
    target->onLearn (source, number);
}

void MainComponent::learnedKeyboardKnob (int, int knob)
{
    mappingsPanel->onKeyboardKnob (knob);
}

String MainComponent::keyboardKnobsSummary() const
{
    if (surfaceHub == nullptr || selectedInput < 0 || selectedInput >= (int) engine.getSetup().inputs.size()) return {};
    const auto& in = engine.getSetup().inputs[(size_t) selectedInput];
    if (in.kind != InputDef::Kind::midi) return {};
    const int program = getEditedProgram();
    const auto& prog = in.programs[(size_t) program];
    // The knobs are on the program in play; for another program, its first instrument is what they would be on.
    int slot = program == in.currentProgram ? surfaceHub->getFocusSlot (selectedInput) : -1;
    if (slot < 0)
        for (int s = 0; s < (int) prog.slots.size(); ++s)
            if (prog.slots[(size_t) s].isPlugin()) { slot = s; break; }
    if (slot < 0 || slot >= (int) prog.slots.size() || ! prog.slots[(size_t) slot].isPlugin()) return {};
    const auto& sd = prog.slots[(size_t) slot];
    String text = sd.plugin.name;
    const auto layout = surfaceHub->layoutFor (selectedInput, program, slot);
    if (! layout.pages.empty())
    {
        const int page = program == in.currentProgram ? jlimit (0, (int) layout.pages.size() - 1, surfaceHub->getFocusPage (selectedInput)) : 0;
        text << ", " << (layout.pages.size() > 1 ? tr ("page \"{name}\" of {n}", { { "name", shownPageName (layout.pages[(size_t) page].name, page) }, { "n", String ((int) layout.pages.size()) } })
                                                 : tr ("page \"{name}\"", { { "name", shownPageName (layout.pages[(size_t) page].name, page) } }));
    }
    text << (layout.map.has_value() ? " " + tr ("(your layout \"{name}\")", { { "name", layout.map->name } }) : layout.fromNks ? " " + tr ("(the maker's pages)") : " " + tr ("(automatic)"));
    return text;
}

void MainComponent::showKnobsForFocus()
{
    if (surfaceHub == nullptr || selectedInput < 0 || selectedInput >= (int) engine.getSetup().inputs.size()) return;
    const auto& in = engine.getSetup().inputs[(size_t) selectedInput];
    const int program = getEditedProgram();
    const auto& prog = in.programs[(size_t) program];
    int slot = program == in.currentProgram ? surfaceHub->getFocusSlot (selectedInput) : -1;
    if (slot < 0)
        for (int s = 0; s < (int) prog.slots.size(); ++s)
            if (prog.slots[(size_t) s].isPlugin()) { slot = s; break; }
    if (slot >= 0) showKnobsFor (slot);
}

void MainComponent::parameterTouched (int inputIndex, int program, int slot, int effect, int paramIndex)
{
    if (inputIndex == selectedInput && program == getEditedProgram())
        mappingsPanel->onTouched (slot, effect, paramIndex);
}

void MainComponent::statusMessage (const String& s) { showStatus (s); }

//==============================================================================
void MainComponent::openPluginEditor (int inputIndex, int program, int slot, int effect)
{
    if (auto* plugin = engine.getPlugin (inputIndex, program, slot, effect); plugin != nullptr && looksLikeAraPlugin (plugin->getDescription()))
        showStatus (araWarning (plugin->getName()));
    if (const auto problem = engine.openPluginWindow (inputIndex, program, slot, effect); problem.isNotEmpty())
        showStatus (problem);
}

//==============================================================================
File MainComponent::getAutosaveFile() const
{
    return settings.getFile().getSiblingFile ("autosave.stagerig.json");
}

void MainComponent::setCurrentFile (const File& f)
{
    currentFile = f;
    /* An unsaved setup keeps its charts beside the recovery copy, so attaching
       one before the first Save still has somewhere to go; Save As brings the
       folder along. */
    engine.setSetupFile (f == File() ? getAutosaveFile() : f);
    settings.setValue ("lastSetup", f.getFullPathName());
    settings.saveIfNeeded();
    fileLabel.setText (f == File() ? tr ("(unsaved setup)") : shownPath (f), dontSendNotification);
}

void MainComponent::newSetup()
{
    auto start = [this]
    {
        engine.loadSetup (Setup::makeDefault());
        statesWaiting = false;
        setCurrentFile ({});
        showStatus (tr ("New setup"));
    };
    /* The autosave clears `dirty` every minute, and for a setup never saved
       under a name the autosave is its only copy: asked about all the same. */
    if (! unsavedChanges() && ! unnamedWork()) { start(); return; }
    auto* w = new AlertWindow (tr ("New setup"), unsavedChanges() ? tr ("Start an empty setup? The current one has unsaved changes.")
                                                  : tr ("Start an empty setup? The current one has never been saved under a name."), MessageBoxIconType::QuestionIcon);
    w->addButton (tr ("Save first"), 2, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Discard"), 1);
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, start] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r == 0) return;
        if (r == 2) { const bool named = currentFile != File(); saveSetup (false); if (unsavedChanges() || ! named) return; }      // a cancelled save keeps the setup, and so does one still asking for its name
        start();
    }), false);
}

/** Which setup the live position is a position in: its file, or the unsaved one by what is in it. */
String MainComponent::livePositionOwner() const
{
    if (currentFile != File()) return currentFile.getFullPathName();
    const auto& st = engine.getSetup();
    String shape ("unsaved:");
    for (const auto& in : st.inputs) shape << in.name << '/';
    return shape << (int) st.songs.size() << '/' << (int) st.sets.size();
}

void MainComponent::keepAutosaveAside()
{
    if (! autosaveToKeep) return;
    autosaveToKeep = false;
    for (const auto& f : { getAutosaveFile(), Setup::backupOf (getAutosaveFile()) })
        if (f.existsAsFile() && f.getSize() > 2)
            f.copyFileTo (f.getSiblingFile (f.getFileName() + ".unread-" + Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S")));
}

bool MainComponent::loadSetupFile (const File& f)
{
    Setup s;
    auto r = f.existsAsFile() ? Setup::loadFromFile (f, s) : Result::fail (tr ("{fileName} is not there.", { { "fileName", f.getFileName() } }));
    if (r.failed())
    {
        // The save before it, if this one is damaged.
        const auto bak = Setup::backupOf (f);
        Setup fromBak;
        if (bak.existsAsFile() && Setup::loadFromFile (bak, fromBak).wasOk())
        {
            s = std::move (fromBak);
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("An older copy was loaded"),
                tr ("{fileName} could not be read ({errorMessage}).\n\nStageRig loaded the copy from the save before it, {fileName2}, from {true}. Changes made after that are not in it.", { { "fileName", f.getFileName() }, { "errorMessage", r.getErrorMessage() }, { "fileName2", bak.getFileName() }, { "true", bak.getLastModificationTime().toString (true, true, false, true) } }));
        }
        else
        {
            showStatus (tr ("Load failed: {errorMessage}", { { "errorMessage", r.getErrorMessage() } }));
            refreshAll();
            return false;
        }
    }
    const int madeBy = s.loadedFormatVersion;
    /* Made on another computer (the demo, a friend's): its plugins and sampled
       instruments are looked up here, as a shared sound's are. */
    StringArray changed, missing;
    const int repointed = SoundFiles::resolveSetup (s, getSettings().getFile().getParentDirectory(), engine.getPluginHost(), &changed, &missing);
    /* A plugin the autosave was still waiting to read goes with the setup
       that is leaving: into its file first, as the autosave would have. Not
       when it is the same file opened again -- that is going back to it. */
    if (statesWaiting && currentFile != File() && currentFile != f && ! (newerFile && ! overwriteWarned)) writeSetupFile (currentFile, 5000);
    statesWaiting = false;
    engine.loadSetup (std::move (s));
    setCurrentFile (f == getAutosaveFile() ? File() : f);
    if (madeBy > Setup::formatVersion)
    {
        /* Made by a newer StageRig: whatever it has that this one does not
           know is not loaded, and saving over the file would lose it. Say so
           before anyone presses Save. */
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Made by a newer StageRig"),
            tr ("{fileName} was saved by a newer version of StageRig. Anything in it this version does not know -- a newer MIDI effect, a newer setting -- was not loaded, and saving over the file would lose it.\n\nUpdate StageRig, or use Save As... to keep this version's copy separate.", { { "fileName", f.getFileName() } }));
        overwriteWarned = false;
        newerFile = true;
    }
    else newerFile = false;
    dirty = false;
    lastAutosaveTime = Time::getMillisecondCounterHiRes();

    // Warn if an autosave is newer than the file we just opened (a previous session died).
    if (f != getAutosaveFile() && getAutosaveFile().existsAsFile()
        && getAutosaveFile().getLastModificationTime() > f.getLastModificationTime() + RelativeTime::seconds (5))
        showStatus (tr ("Loaded {fileName}.  A newer autosave exists ({true}): Open... > {fileName2}", { { "fileName", f.getFileName() }, { "true", getAutosaveFile().getLastModificationTime().toString (false, true, false, true) }, { "fileName2", getAutosaveFile().getFileName() } }));
    else
        showStatus (tr ("Loaded {file}", { { "file", f.getFileName() } })
                    + (! missing.isEmpty() ? ".  " + tr ("Not on this computer: {names}", { { "names", missing.joinIntoString (", ") } })
                       : repointed > 0 ? ".  " + trn (repointed, "{n} instrument or effect was found where this computer keeps it", "{n} instruments and effects were found where this computer keeps them") : String())
                    + (changed.isEmpty() ? String() : ".  " + changed[0] + (changed.size() > 1 ? " (" + tr ("and {n} more", { { "n", String (changed.size() - 1) } }) + ")" : String())));
    if (repointed > 0) dirty = true;      // saved as this computer has them
    return true;
}

bool MainComponent::writeSetupFile (const File& f, int captureBudgetMs)
{
    if (newerFile && f == currentFile && ! overwriteWarned && f != getAutosaveFile())
    {
        /* The first save over a newer version's file asks first: it would lose
           what this version could not load. Yes saves; the question is not asked again. */
        SafePointer<MainComponent> self (this);
        AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, tr ("Save over a newer StageRig's file?"),
            tr ("{fileName} was saved by a newer version of StageRig. Saving over it with this version loses anything in it this version did not load.\n\nSave As... keeps both.", { { "fileName", f.getFileName() } }), tr ("Save over it"), tr ("Cancel"), nullptr,
            ModalCallbackFunction::create ([self, f, captureBudgetMs] (int r)
            {
                if (self == nullptr || r == 0) return;
                self->overwriteWarned = true;
                if (self->writeSetupFile (f, captureBudgetMs)) self->showStatus (tr ("Saved {fileName}", { { "fileName", f.getFileName() } }));
            }));
        return false;
    }
    if (f == getAutosaveFile()) keepAutosaveAside();
    const auto snapshot = setupWriter->ticket();      // newer than any autosave on its way: that one will not write over this
    auto r = setupWriter->write (f, engine.captureSetup (captureBudgetMs).toText(), snapshot, f != getAutosaveFile());
    if (r.failed()) { showStatus (tr ("Save failed: {errorMessage}", { { "errorMessage", r.getErrorMessage() } })); return false; }
    if (f != getAutosaveFile()) newerFile = false;     // written by this version now: Save no longer asks
    dirty = statesWaiting = false;
    lastAutosaveTime = Time::getMillisecondCounterHiRes();
    return true;
}

bool MainComponent::unnamedWork() const
{
    if (currentFile != File()) return false;
    const auto& st = engine.getSetup();
    if (! st.songs.empty()) return true;
    for (const auto& in : st.inputs)
        for (const auto& p : in.programs)
            if (! p.isEmpty()) return true;
    return false;
}

void MainComponent::openSetup()
{
    if (unnamedWork() && ! openAnyway)
    {
        auto* w = new AlertWindow (tr ("Open a setup"), tr ("Open another setup? The current one has never been saved under a name."), MessageBoxIconType::QuestionIcon);
        w->addButton (tr ("Save first"), 2, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Open without saving"), 1);
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (r == 2) saveSetup (false);
            else if (r == 1) { openAnyway = true; openSetup(); openAnyway = false; }
        }), false);
        return;
    }
    fileChooser = std::make_unique<FileChooser> (tr ("Open StageRig setup"),
                                                 currentFile.exists() ? currentFile.getParentDirectory() : File::getSpecialLocation (File::userHomeDirectory),
                                                 "*.stagerig.json;*.performer.json;*.json");
    fileChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f != File()) loadSetupFile (f);
    });
}

void MainComponent::saveSetup (bool forceAskForFile)
{
    if (! forceAskForFile && currentFile != File())
    {
        if (writeSetupFile (currentFile)) showStatus (tr ("Saved {fileName}", { { "fileName", currentFile.getFileName() } }));
        return;
    }
    fileChooser = std::make_unique<FileChooser> (tr ("Save StageRig setup"),
                                                 currentFile != File() ? currentFile : File::getSpecialLocation (File::userHomeDirectory).getChildFile ("MySetup.stagerig.json"),
                                                 "*.stagerig.json");
    fileChooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        if (! f.hasFileExtension ("json")) f = f.withFileExtension ("stagerig.json");
        saveSetupTo (f);
    });
}

void MainComponent::markSlotEdited (int inputIndex, int program)
{
    markDirty();
    if (inputIndex >= 0 && engine.editIsForThePart (inputIndex, program))
        showStatus (tr ("For the part you are setting up: Capture (or + Add part) keeps it. The sound itself, in other songs, is unchanged."));
}

bool MainComponent::saveSetupTo (const File& f)
{
    if (! writeSetupFile (f)) return false;
    // The charts travel with the setup: copy the folder to the new name.
    const auto from = engine.getChartsFolder(), to = chartsFolderFor (f);
    if (from.isDirectory() && from != to) from.copyDirectoryTo (to);
    setCurrentFile (f);
    showStatus (tr ("Saved {fileName}", { { "fileName", f.getFileName() } }));
    return true;
}

File MainComponent::setupsFolder() const
{
    return currentFile != File() ? currentFile.getParentDirectory() : File::getSpecialLocation (File::userHomeDirectory);
}

String MainComponent::setupNameOf (const File& f)
{
    const auto n = f.getFileName();
    for (const char* end : { ".stagerig.json", ".performer.json", ".json" })
        if (n.endsWithIgnoreCase (end)) return n.dropLastCharacters ((int) strlen (end));
    return n;
}

void MainComponent::saveOnQuit()
{
    /* Bounded: a host that has stopped answering must not hold the exit.
       Eight seconds covers every healthy host on a big rig; a plugin that
       cannot answer in that time keeps the state the model last had for it,
       which the autosave and the program changes have been keeping current. */
    // A newer version's file is never written over unasked: quitting keeps the work in the autosave instead.
    if (currentFile != File() && ! (newerFile && ! overwriteWarned)) writeSetupFile (currentFile, 8000);
    else                       writeSetupFile (getAutosaveFile(), 8000);
    finishAutosaves();
}

void MainComponent::finishAutosaves()
{
    // One being written is let finish (its file is whole either way: it goes in beside, then in place); one not started is not needed.
    if (autosaver != nullptr) autosaver->removeAllJobs (false, 30000);
}

//==============================================================================
namespace
{
    /** The pre-show check: a line per finding, worst first, with a dot that
        says how much it matters, and a button to look again after fixing. */
    class ShowCheckView : public Component
    {
    public:
        explicit ShowCheckView (std::function<std::vector<Engine::CheckItem>()> run) : runCheck (std::move (run))
        {
            addAndMakeVisible (viewport);
            viewport.setViewedComponent (&list, false);
            viewport.setScrollBarsShown (true, false);
            addAndMakeVisible (againBtn);
            againBtn.onClick = [this] { refresh(); };
            addAndMakeVisible (summary);
            summary.setFont (FontOptions (17.0f, Font::bold));
            refresh();
        }

        void refresh()
        {
            items = runCheck();
            int problems = 0, warnings = 0;
            for (auto& i : items) { problems += i.level == Engine::CheckItem::problem; warnings += i.level == Engine::CheckItem::warning; }
            summary.setText (problems > 0 ? trn (problems, "{n} thing to fix before the show", "{n} things to fix before the show")
                             : warnings > 0 ? trn (warnings, "Ready, with {n} thing to look at", "Ready, with {n} things to look at")
                             : tr ("Ready to play"), dontSendNotification);
            summary.setColour (Label::textColourId, problems > 0 ? Colour (0xffe05a5a) : warnings > 0 ? Colours::orange : Colour (0xff5ac77a));
            list.items = items;
            resized();
            list.repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (32);
            againBtn.setBounds (top.removeFromRight (120).reduced (0, 2));
            summary.setBounds (top);
            r.removeFromTop (8);
            viewport.setBounds (r);
            list.setSize (jmax (100, r.getWidth() - viewport.getScrollBarThickness()), list.heightFor (jmax (100, r.getWidth() - viewport.getScrollBarThickness())));
        }

    private:
        struct List : public Component
        {
            std::vector<Engine::CheckItem> items;
            static constexpr float fontSize = 15.0f;

            static float rowHeight (const String& text, int width)
            {
                AttributedString a;
                a.append (text, FontOptions (fontSize), Colours::white);
                TextLayout t;
                t.createLayout (a, (float) (width - 34));
                return jmax (22.0f, t.getHeight() + 10.0f);
            }
            int heightFor (int width) const
            {
                float h = 0;
                for (auto& i : items) h += rowHeight (i.text, width);
                return (int) h + 4;
            }
            void paint (Graphics& g) override
            {
                float y = 0;
                for (auto& i : items)
                {
                    const float h = rowHeight (i.text, getWidth());
                    g.setColour (i.level == Engine::CheckItem::problem ? Colour (0xffe05a5a)
                                 : i.level == Engine::CheckItem::warning ? Colours::orange : Colour (0xff5ac77a));
                    g.fillEllipse (6.0f, y + 9.0f, 10.0f, 10.0f);
                    AttributedString a;
                    a.append (i.text, FontOptions (fontSize), i.level == Engine::CheckItem::good ? textDim : Colours::white);
                    TextLayout t;
                    t.createLayout (a, (float) (getWidth() - 34));
                    t.draw (g, { 28.0f, y + 5.0f, (float) getWidth() - 34.0f, h });
                    y += h;
                }
            }
        };

        std::function<std::vector<Engine::CheckItem>()> runCheck;
        std::vector<Engine::CheckItem> items;
        Label summary;
        TextButton againBtn { tr ("Check again") };
        Viewport viewport;
        List list;
    };
}

void MainComponent::showShowCheck()
{
    /* The engine knows the rig; the window adds what only it knows: the
       file, and the tablet. Captured by value or weakly, so a check left
       open never reaches into a window that has gone. */
    auto run = [self = SafePointer<MainComponent> (this), &eng = engine]
    {
        auto items = eng.showCheck();
        if (self != nullptr)
        {
            using L = Engine::CheckItem;
            if (self->currentFile == File())
                items.push_back ({ L::warning, tr ("This setup has never been saved to a file of its own. Use Save As... so it can be brought to another computer.") });
            else if (self->unsavedChanges())
                items.push_back ({ L::warning, tr ("There are unsaved changes. Save, so a restart comes back to this.") });
            if (self->remote != nullptr && self->remote->isRunning())
                items.push_back ({ L::good, tr ("Tablet control is on") });
            std::stable_sort (items.begin(), items.end(), [] (const L& a, const L& b) { return a.level > b.level; });
        }
        return items;
    };
    auto* content = new ShowCheckView (run);
    content->setSize (720, 520);
    perf::theme::launchDialog (content, tr ("Pre-show check"), 0, 0);
}

void MainComponent::addInput (bool audio) { inputsPanel->addNew (audio); }

void MainComponent::showOutputs (int select)
{
    auto* content = new OutputsComponent (engine, *this, select);
    content->setSize (760, 420);
    perf::theme::launchDialog (content, tr ("Outputs & master effects"), 0, 0);
}

void MainComponent::showTuner (int input)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size() || ! inputs[(size_t) input].isAudio()) return;
    if (tunerWindow != nullptr) delete tunerWindow.getComponent();      // one tuner at a time
    auto* content = new TunerComponent (engine, input);
    content->setSize (420, 280);
    tunerWindow = perf::theme::launchDialog (content, tr ("{name}: tuner", { { "name", inputs[(size_t) input].name } }), 0, 0);
}

void MainComponent::tunerPedal (int input)
{
    // Pressed again: the tuner goes, and the sound comes back.
    if (tunerWindow != nullptr) { delete tunerWindow.getComponent(); showStatus (tr ("Tuner off")); return; }
    const auto& inputs = engine.getSetup().inputs;
    int target = input >= 0 && input < (int) inputs.size() && inputs[(size_t) input].isAudio() ? input : -1;
    for (int i = 0; target < 0 && i < (int) inputs.size(); ++i)
        if (inputs[(size_t) i].isAudio()) target = i;
    if (target < 0) { showStatus (tr ("The tuner pedal: there is no audio input to tune")); return; }
    showTuner (target);
}

//==============================================================================
/** Each send effect has a colour of its own, the same on every knob that feeds
    it, on its strip and on its tab: which goes where is seen, not worked out.
    None is the desk's blue, or the amber and red of solo and mute. */
static Colour sendColour (int send)
{
    static const uint32 colours[] = { 0xff2fc4a8, 0xffb08cf0, 0xffe884b4, 0xff9ccc5a, 0xff5cc8e8, 0xffd8c06a };
    return Colour (colours[(size_t) jmax (0, send) % numElementsInArray (colours)]);
}

/** A small knob drawn as a desk's: an arc from its start, or from the middle
    for a pan. Dragged up and down; a click alone does nothing, and there is no
    box to type in. */
class DeskKnob : public Slider
{
public:
    explicit DeskKnob (bool middle = false) : fromMiddle (middle)
    {
        setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        setScrollWheelEnabled (false);
    }
    void paint (Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().withSizeKeepingCentre ((float) jmin (getWidth(), getHeight()), (float) jmin (getWidth(), getHeight())).reduced (3.0f);
        const float r = box.getWidth() * 0.5f, from = -2.4f, to = 2.4f;
        const float at = from + (to - from) * (float) valueToProportionOfLength (getValue());
        const auto c = box.getCentre();
        const PathStrokeType stroke (3.0f, PathStrokeType::curved, PathStrokeType::rounded);
        Path whole, lit;
        whole.addCentredArc (c.x, c.y, r, r, 0.0f, from, to, true);
        g.setColour (bgDark);
        g.strokePath (whole, stroke);
        const float start = fromMiddle ? 0.0f : from;
        if (std::abs (at - start) > 0.02f)
        {
            lit.addCentredArc (c.x, c.y, r, r, 0.0f, jmin (start, at), jmax (start, at), true);
            g.setColour (colour);
            g.strokePath (lit, stroke);
        }
        g.setColour (isMouseOverOrDragging() ? text : textDim);
        g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.25f, at), c.getPointOnCircumference (r * 0.72f, at)), 2.0f);
    }
    void mouseEnter (const MouseEvent& e) override { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override  { Slider::mouseExit (e); repaint(); }
    Colour colour = accent;
private:
    bool fromMiddle;
};

/** One channel's send to one send effect, for whatever sound the input is on:
    a knob, the effect's name and how much goes there. A right click has
    whether it is taken after the fader or ahead of it. */
class ChannelSendKnob : public Component
{
public:
    static constexpr int height = 32;

    ChannelSendKnob (Engine& e, MainComponent& o, int inputIndex, int sendIndex) : engine (e), owner (o), input (inputIndex), send (sendIndex)
    {
        addAndMakeVisible (knob);
        knob.setRange (-60.0, 12.0, 0.5);
        knob.setSkewFactorFromMidPoint (-12.0);
        knob.setDoubleClickReturnValue (true, -60.0);
        knob.onValueChange = [this] { engine.setInputSendDb (input, send, (float) knob.getValue()); owner.markDirty(); repaint(); };
        knob.asked = [this] { showMenu(); };
        knob.colour = sendColour (send);
        knob.addMouseListener (this, false);    // pointing at the knob is pointing at the send
        sync();
    }
    void sync()
    {
        const auto& setup = engine.getSetup();
        if (input >= (int) setup.inputs.size() || send >= (int) setup.sends.size()) return;
        const auto s = setup.inputs[(size_t) input].channelSend (send);
        const auto& called = setup.sends[(size_t) send].name;
        const auto& whose = setup.inputs[(size_t) input].name;
        if (! knob.isMouseButtonDown() && ! approximatelyEqual ((float) knob.getValue(), s.db)) { knob.setValue (s.db, dontSendNotification); repaint(); }
        if (pre != s.pre) { pre = s.pre; repaint(); }
        if (name == called && inputName == whose) return;
        name = called;
        inputName = whose;
        knob.setTooltip (tr ("How much {name} goes on {input}. The same whatever sound it is on. Double-click for off; right-click for whether it follows the fader. What its sound uses comes on top.", { { "name", name }, { "input", inputName } }));
        repaint();
    }
    void resized() override { knob.setBounds (getLocalBounds().removeFromLeft (height).reduced (1)); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().withTrimmedLeft (height + 2);
        const bool off = knob.getValue() <= -59.95;
        g.setColour (off ? textDim : text);
        g.setFont (FontOptions (12.0f));
        g.drawFittedText (name, r.removeFromTop (height / 2), Justification::bottomLeft, 1, 0.7f);
        g.setColour (off ? textDim : sendColour (send));
        g.setFont (FontOptions (11.0f));
        g.drawFittedText ((off ? String (tr ("Off")) : tr ("{v} dB", { { "v", String (knob.getValue(), 1) } })) + (pre ? " " + String (tr ("(fixed)")) : String()), r, Justification::topLeft, 1, 0.7f);
    }
    void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu() && e.eventComponent == this) showMenu(); }
    /** The effect first, then a send for it (or this empty one filled), with this channel going there. */
    static void chooseFor (Engine& e, MainComponent& o, int channel, Component& under, int send)
    {
        o.pickSendEffect (under, send, [&e, channel] (int k)
        {
            if (channel < (int) e.getSetup().inputs.size() && ! e.getSetup().inputs[(size_t) channel].channelSend (k).isUsed())
                e.setInputSendDb (channel, k, SendLevel::startDb);
        });
    }
    /** The send effect it feeds, while the mouse is on it; -1 as it leaves. */
    std::function<void (int)> onPointed;
    void mouseEnter (const MouseEvent&) override { if (onPointed) onPointed (send); }
    void mouseExit (const MouseEvent&) override  { if (onPointed && ! isMouseOver (true)) onPointed (-1); }

private:
    struct Knob : public DeskKnob
    {
        std::function<void()> asked;
        void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu()) asked(); else DeskKnob::mouseDown (e); }
        void mouseDrag (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) DeskKnob::mouseDrag (e); }
        void mouseUp (const MouseEvent& e) override   { if (! e.mods.isPopupMenu()) DeskKnob::mouseUp (e); }
    };
    void showMenu()
    {
        PopupMenu m;
        m.addSectionHeader (name);
        m.addItem (1, tr ("Follows the fader: turn the input down and its effect goes down too"), true, ! pre);
        m.addItem (2, tr ("Fixed: the effect stays as it is when the fader moves"), true, pre);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<ChannelSendKnob> (this)] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            safe->engine.setInputSendPre (safe->input, safe->send, r == 2);
            safe->owner.markDirty();
            safe->sync();
        });
    }
    Engine& engine;
    MainComponent& owner;
    int input, send;
    bool pre = false;
    String name, inputName;
    Knob knob;
};

/** The effects of a channel, a send effect or an output as a desk's slots, in
    the order the sound goes through them: the light switches one, its name
    opens it, and the empty slot under them adds one. More than fit are behind
    the last slot, which opens the whole chain. */
class EffectSlots : public Component,
                    public TooltipClient
{
public:
    static constexpr int slotHeight = 21;

    /** Whose effects: an address and program as the engine has them, and the chain:
        an instrument's by its place, or -1 for the whole of it. A sound's (`withInstruments`)
        has its instruments' own effects first, as the sound goes through them. */
    struct Chain { int addr = 0, program = 0, slot = -1; bool withInstruments = false; };

    EffectSlots (Engine& e, MainComponent& o, Chain whose, std::function<void()> showAll)
        : engine (e), owner (o), addr (whose.addr), program (whose.program), chain (whose.slot), withInstruments (whose.withInstruments), all (std::move (showAll)), adder (e, o, whose.slot)
    {
        adder.address = [this] { return std::make_pair (addr, program); };
        setRepaintsOnMouseActivity (true);
        sync();
    }

    int count() const { return (int) items.size(); }
    /** The last slot, when there are more than fit; none: what `showAll` opens. */
    std::function<void()> onMore;

    void sync()
    {
        std::vector<Item> now;
        if (const auto* d = engine.programAt (addr, program))
        {
            const auto take = [&] (int slot, const String& on)
            {
                const auto* c = d->chainFor (slot);
                for (int i = 0; c != nullptr && i < (int) c->size(); ++i)
                    now.push_back ({ (*c)[(size_t) i].displayName(), on, slot, i,
                                     ! (addr >= 0 ? engine.effectBypassedNow (addr, program, slot, i) : (*c)[(size_t) i].bypassed),       // a sound's: a part may have it otherwise
                                     engine.isPluginAlive (addr, program, slot, i), engine.isPluginLoading (addr, program, slot, i) });
            };
            if (withInstruments)
                for (int k = 0; k < (int) d->slots.size(); ++k) take (k, d->slots[(size_t) k].displayName());
            take (chain, {});
        }
        // The first effect on a send just made: all wet, and heard (see sendGotEffects)
        if (adding && Engine::isSendAddress (addr) && (int) now.size() > before)
        {
            adding = false;
            sendGotEffects (engine, owner, Engine::sendFromAddress (addr), before);
        }
        if (now == items) return;
        items = std::move (now);
        repaint();
    }

    void paint (Graphics& g) override
    {
        const int hover = isMouseOver() ? rowAt (getMouseXYRelative()) : -1;
        for (int i = 0; i < rows(); ++i)
        {
            const auto r = Rectangle<int> (0, i * slotHeight, getWidth(), slotHeight - 2);
            const auto kind = what (i);
            if (kind == Row::nothing) continue;
            const bool lit = i == hover;
            g.setColour (kind == Row::effect ? bgPanel.brighter (lit ? 0.14f : 0.04f) : lit ? bgPanel : Colours::transparentBlack);
            g.fillRoundedRectangle (r.toFloat(), 4.0f);
            g.setColour (lit ? accent : perf::theme::border);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setFont (FontOptions (12.0f));
            if (kind != Row::effect)
            {
                g.setColour (lit ? text : textDim);
                g.drawFittedText (kind == Row::add ? (count() == 0 && Engine::isSendAddress (addr) ? tr ("Choose an effect") : tr ("+ Effect")) : i == 0 ? tr ("Effects ({n})...", { { "n", String (count()) } }) : tr ("{n} more...", { { "n", String (count() - i) } }), r.reduced (4, 0), Justification::centred, 1, 0.7f);
                continue;
            }
            const auto& it = items[(size_t) i];
            const auto light = r.withWidth (lightWidth).toFloat().withSizeKeepingCentre (9.0f, 9.0f);
            g.setColour (! it.alive && ! it.loading ? Colours::orangered : it.on ? accent : bgDark);
            g.fillEllipse (light);
            g.setColour (textDim);
            g.drawEllipse (light, 1.0f);
            g.setColour (it.on && it.alive ? text : textDim);
            g.drawFittedText (it.name, r.withTrimmedLeft (lightWidth).withTrimmedRight (3), Justification::centredLeft, 1, 0.65f);
        }
    }

    String getTooltip() override
    {
        const auto at = getMouseXYRelative();
        const int i = rowAt (at);
        switch (what (i))
        {
            case Row::nothing: return {};
            case Row::add:     return withInstruments ? tr ("Add an effect to the sound that is playing, after its instruments. Other sounds do not get it.")
                                     : chain >= 0      ? tr ("Add an effect to this instrument alone, in this sound")
                                                       : tr ("Add an effect here: an EQ, a compressor, a reverb");
            case Row::more:    return tr ("All of them, to open, switch and drag into order");
            case Row::effect:  break;
        }
        const auto& it = items[(size_t) i];
        if (at.x < lightWidth) return it.on ? tr ("Click the dot to switch {name} off.", { { "name", it.name } }) : tr ("Click the dot to switch {name} on.", { { "name", it.name } });
        if (it.loading) return tr ("{name} is loading...", { { "name", it.name } });
        if (! it.alive) return tr ("{name} did not load. Click to try again.", { { "name", it.name } });
        const auto open = tr ("Open {name}. Right-click: order, bypass, remove.", { { "name", it.name } });
        return it.instrument.isEmpty() ? open : tr ("On {instrument} alone, before the rest of the sound.", { { "instrument", it.instrument } }) + " " + open;
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || ! getLocalBounds().contains (e.getPosition()) || e.getDistanceFromDragStart() > 8) return;
        const int i = rowAt (e.getPosition());
        switch (what (i))
        {
            case Row::nothing: return;
            case Row::more:    if (onMore) onMore(); else all(); return;
            case Row::add:
                adding = true;
                before = count();
                adder.askToAdd (*this, localAreaToGlobal (Rectangle<int> (0, i * slotHeight, getWidth(), slotHeight)));
                return;
            case Row::effect:  if (e.x < lightWidth) toggle (i); else open (i); return;
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int i = rowAt (e.getPosition());
        if (! e.mods.isPopupMenu() || what (i) != Row::effect) return;
        PopupMenu m;
        m.addSectionHeader (items[(size_t) i].name);
        m.addItem (1, tr ("Open"));
        m.addItem (2, items[(size_t) i].on ? tr ("Bypass it") : tr ("Switch it on"));
        m.addSeparator();
        const auto& it = items[(size_t) i];
        m.addItem (3, tr ("Move up"), it.index > 0);
        m.addItem (4, tr ("Move down"), i + 1 < count() && items[(size_t) i + 1].slot == it.slot);
        m.addItem (5, tr ("All effects, and pedals for them..."));
        m.addSeparator();
        m.addItem (6, tr ("Remove"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (Rectangle<int> (0, i * slotHeight, getWidth(), slotHeight))),
                         [safe = SafePointer<EffectSlots> (this), i, was = it.name] (int r)
        {
            if (safe == nullptr || r <= 0 || i >= safe->count() || safe->items[(size_t) i].name != was) return;      // changed under the open menu
            auto& s = *safe;
            if (r == 1) s.open (i);
            else if (r == 2) s.toggle (i);
            else if (r == 5) { if (s.addr >= 0) s.owner.showSoundEffects (s.addr, s.program, s.items[(size_t) i].slot); else s.all(); }
            else
            {
                const int slot = s.items[(size_t) i].slot, at = s.items[(size_t) i].index;
                s.owner.markDirty();
                if (r == 6) s.engine.removeEffect (s.addr, s.program, slot, at);
                else        s.engine.moveEffect (s.addr, s.program, slot, at, r == 3 ? at - 1 : at + 1);
                if (safe != nullptr) safe->sync();
            }
        });
    }

private:
    static constexpr int lightWidth = 18;
    enum class Row { nothing, effect, add, more };
    struct Item
    {
        String name, instrument;        // `instrument`: whose alone it is, in a sound's list
        int slot = -1, index = 0;
        bool on = true, alive = true, loading = false;
        bool operator== (const Item& o) const { return name == o.name && instrument == o.instrument && slot == o.slot && index == o.index && on == o.on && alive == o.alive && loading == o.loading; }
    };

    int rows() const { return getHeight() / slotHeight; }
    int rowAt (Point<int> p) const { return p.y < 0 ? -1 : p.y / slotHeight; }
    Row what (int i) const
    {
        if (i < 0 || i >= rows()) return Row::nothing;
        const bool allFit = count() + 1 <= rows();
        if (! allFit && i == rows() - 1) return Row::more;
        return i < count() ? Row::effect : i == count() ? Row::add : Row::nothing;
    }
    void toggle (int i)
    {
        engine.setEffectBypassed (addr, program, items[(size_t) i].slot, items[(size_t) i].index, items[(size_t) i].on);
        owner.markDirty();
        sync();
    }
    void open (int i)
    {
        const auto it = items[(size_t) i];
        if (it.loading) return;
        if (it.alive) owner.openPluginEditor (addr, program, it.slot, it.index);
        else engine.reloadPlugin (addr, program, it.slot, it.index);
    }

    Engine& engine;
    MainComponent& owner;
    int addr, program, chain;
    bool withInstruments;
    std::function<void()> all;
    EffectChainComponent adder;       // never seen: it has the Add menu
    std::vector<Item> items;
    bool adding = false;
    int before = 0;
};

/** A channel's two kinds of effects in the order the sound goes through them:
    the input's own, which stay whatever it plays, and those of the sound that
    is playing. Always in that order, as StageRig has them everywhere: the input,
    then its sound. */
static EffectSlots::Chain soundChain (int input, int program) { return { input, program, -1, true }; }
static EffectSlots::Chain inputChain (int input)              { return { Engine::inputRackAddress (input), 0, -1, false }; }

/** Both of them, whole, in a callout: for a mixer too low to have them on the
    strip, and behind the last slot when there are more than fit. */
class ChannelEffectsBox : public Component, private Timer
{
public:
    ChannelEffectsBox (Engine& e, MainComponent& o, int input, int program)
        : inputs (e, o, inputChain (input), [&o, input] { o.showInputEffects (input); }),
          sound (e, o, soundChain (input, program), [&o, input, program] { o.showSoundEffects (input, program, -1); })
    {
        addAndMakeVisible (inputs);
        addAndMakeVisible (sound);
        fit();
        startTimerHz (5);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        for (auto* s : { &inputs, &sound })
        {
            r.removeFromTop (caption);
            s->setBounds (r.removeFromTop ((s->count() + 1) * EffectSlots::slotHeight));
            r.removeFromTop (6);
        }
    }
    void paint (Graphics& g) override
    {
        g.setColour (textDim);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawFittedText (tr ("INPUT EFFECTS") + ": " + tr ("every sound"), inputs.getBounds().translated (0, -caption).withHeight (caption), Justification::centredLeft, 1, 0.7f);
        g.drawFittedText (tr ("SOUND EFFECTS") + ": " + tr ("this sound"), sound.getBounds().translated (0, -caption).withHeight (caption), Justification::centredLeft, 1, 0.7f);
    }
private:
    static constexpr int caption = 18;
    void fit() { setSize (230, 12 + 2 * (caption + 6) + (inputs.count() + sound.count() + 2) * EffectSlots::slotHeight); }
    void timerCallback() override
    {
        const int before = inputs.count(), was = sound.count();
        inputs.sync();
        sound.sync();
        if (inputs.count() != before || sound.count() != was) { fit(); resized(); repaint(); }
    }
    EffectSlots inputs, sound;
};

/** A channel's sends in a callout, for a mixer too low to have them on the strip. */
class ChannelSendsBox : public Component, private Timer
{
public:
    ChannelSendsBox (Engine& e, MainComponent& o, int input)
    {
        for (int k : sendsWithEffect (e.getSetup()))
            addAndMakeVisible (bars.emplace_back (std::make_unique<ChannelSendKnob> (e, o, input, k)).get());
        setSize (200, 12 + captionHigh + (ChannelSendKnob::height + 4) * (int) bars.size());
        startTimerHz (5);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        r.removeFromTop (captionHigh);
        for (auto& b : bars) b->setBounds (r.removeFromTop (ChannelSendKnob::height + 4).reduced (0, 2));
    }
    void paint (Graphics& g) override
    {
        g.setColour (textDim);
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawFittedText (tr ("SHARED EFFECTS"), getLocalBounds().reduced (8, 6).withHeight (captionHigh), Justification::centredLeft, 1, 0.7f);
    }
private:
    static constexpr int captionHigh = 14;
    void timerCallback() override { for (auto& b : bars) b->sync(); }
    std::vector<std::unique_ptr<ChannelSendKnob>> bars;
};

/** The channels a mixer group has in it. */
static StringArray channelsInGroup (const Setup& setup, int group)
{
    StringArray names;
    for (const auto& in : setup.inputs) if ((in.groups >> group) & 1) names.add (in.name);
    return names;
}

/** A group's name, and a tick for each channel in it, in a callout: as it is made, and from its strip. */
class GroupBox : public Component
{
public:
    GroupBox (Engine& e, MainComponent& o, int which) : engine (e), owner (o), group (which)
    {
        const auto& setup = engine.getSetup();
        addAndMakeVisible (name);
        name.setText (group < (int) setup.mixGroups.size() ? setup.mixGroups[(size_t) group].name : String(), dontSendNotification);
        name.setSelectAllWhenFocused (true);
        name.setTooltip (tr ("The group's name"));
        name.onTextChange = [this] { if (name.getText().trim().isNotEmpty()) { engine.setMixGroupName (group, name.getText().trim()); owner.markDirty(); } };
        name.onReturnKey = [this] { close(); };
        addAndMakeVisible (about);
        about.setText (tr ("Tick the inputs its fader and mute work on:"), dontSendNotification);
        about.setFont (FontOptions (13.0f));
        about.setColour (Label::textColourId, textDim);
        about.setMinimumHorizontalScale (0.75f);
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
        {
            auto* t = ticks.emplace_back (std::make_unique<ToggleButton> (setup.inputs[(size_t) i].name)).get();
            t->setToggleState (((setup.inputs[(size_t) i].groups >> group) & 1) != 0, dontSendNotification);
            t->onClick = [this, i, t]
            {
                const auto& inputs = engine.getSetup().inputs;
                if (i >= (int) inputs.size()) return;
                const int was = inputs[(size_t) i].groups;
                engine.setInputGroups (i, t->getToggleState() ? was | (1 << group) : was & ~(1 << group));
                owner.markDirty();
            };
            list.addAndMakeVisible (t);
        }
        addAndMakeVisible (view);
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (done);
        done.onClick = [this] { close(); };
        setSize (290, 12 + 26 + 24 + jmin (12, (int) ticks.size()) * rowHeight + 34);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        name.setBounds (r.removeFromTop (26));
        about.setBounds (r.removeFromTop (24));
        done.setBounds (r.removeFromBottom (28).removeFromRight (90));
        r.removeFromBottom (6);
        view.setBounds (r);
        list.setSize (view.getMaximumVisibleWidth(), (int) ticks.size() * rowHeight);
        list.setSize (view.getMaximumVisibleWidth(), (int) ticks.size() * rowHeight);
        for (int i = 0; i < (int) ticks.size(); ++i) ticks[(size_t) i]->setBounds (0, i * rowHeight, list.getWidth(), rowHeight);
    }
private:
    static constexpr int rowHeight = 26;
    void close() { if (auto* box = findParentComponentOfClass<CallOutBox>()) box->dismiss(); }
    Engine& engine;
    MainComponent& owner;
    int group;
    TextEditor name;
    Label about;
    Component list;
    Viewport view;
    std::vector<std::unique_ptr<ToggleButton>> ticks;
    TextButton done { tr ("Done") };
};

/** The mixer: the rig as a mixing desk. Each input is a channel -- its fader,
    mute, pan and groups, whatever sound it is on -- with the current sound's
    instruments beside it; then the groups (one fader and one mute over several
    channels), the click, the send effects' returns and the outputs' volumes.
    The instruments' faders are the same levels the rest of the app shows, so a
    part's level is still for the part. Shown in a window of its own, or along
    the bottom of the main one (the Mixer button). */
class MixerComponent : public Component,
                       private Engine::Listener,
                       private Timer
{
public:
    MixerComponent (Engine& e, MainComponent& o) : engine (e), owner (o)
    {
        engine.addListener (this);
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&strips, false);
        viewport.setScrollBarsShown (false, true);
        addAndMakeVisible (hint);
        hint.setFont (FontOptions (13.0f));
        hint.setColour (Label::textColourId, textDim);
        hint.setJustificationType (Justification::centredLeft);
        hint.setMinimumHorizontalScale (0.75f);
        for (const auto& n : StringArray::fromTokens (owner.getSettings().getValue ("mixerOpenSounds"), ",", {})) if (n.isNotEmpty()) openSounds.insert (n.getIntValue());
        addChildComponent (recordInputs);
        recordInputs.setTooltip (tr ("A recording also keeps every input in a file of its own, as it was before its fader: the night as a multitrack"));
        recordInputs.onClick = [this] { engine.setRecordInputs (recordInputs.getToggleState()); owner.markDirty(); };
        addChildComponent (songMix);
        songMix.setTooltip (tr ("This song keeps the main mix's faders and mutes as you set them while it is up, and brings them back each time it is chosen. Songs without their own mix play on the setup's."));
        songMix.onClick = [this]
        {
            engine.setSongOwnMix (engine.currentSongIndex(), songMix.getToggleState());
            owner.markDirty();
        };
        addChildComponent (findFeedback);
        findFeedback.setClickingTogglesState (true);
        findFeedback.setColour (TextButton::buttonOnColourId, accentDim);
        findFeedback.setTooltip (tr ("Listens to every microphone and audio input for a ring -- feedback starting -- and offers to cut it. Bring the microphones up slowly with this on to ring out a room."));
        findFeedback.onClick = [this] { engine.setFindFeedback (findFeedback.getToggleState()); };
        addChildComponent (notchIt);
        notchIt.setColour (TextButton::buttonColourId, Colours::red.darker (0.25f));
        notchIt.onClick = [this]
        {
            const auto r = engine.ringing();
            if (r.input < 0) return;
            engine.addInputNotch (r.input, r.hz);
            owner.markDirty();
        };
        addChildComponent (mixFor);
        mixFor.setFont (FontOptions (12.0f));
        mixFor.setColour (Label::textColourId, textDim);
        mixFor.setJustificationType (Justification::centredRight);
        mixFor.setBorderSize ({ 0, 0, 0, 2 });
        addChildComponent (mixPick);
        mixPick.setColour (TextButton::buttonColourId, accentDim);
        mixPick.setTooltip (tr ("Whose mix the faders are: the main one, or a player's monitor mix"));
        mixPick.onClick = [this]
        {
            PopupMenu m;
            for (int k = 0; k < (int) views.size(); ++k)
                m.addItem (1 + k, views[(size_t) k].longName, true, isShown (views[(size_t) k]));
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&mixPick), [self = SafePointer<MixerComponent> (this)] (int r)
            {
                if (self != nullptr && r > 0 && r <= (int) self->views.size()) self->show (self->views[(size_t) r - 1]);
            });
        };
        addAndMakeVisible (addMix);
        addMix.setTooltip (tr ("Add to the mixer: an input, a group, a shared effect or a monitor mix"));
        addMix.onClick = [this]
        {
            showAddToDesk();
        };
        addChildComponent (soloTo);
        soloTo.setTooltip (tr ("Where a soloed input is heard"));
        soloTo.onClick = [this] { pickSoloOutput(); };
        addAndMakeVisible (tools);
        tools.setTooltip (tr ("Tools you need now and then: where solo is heard, finding feedback, and recording each input"));
        tools.onClick = [this] { showTools(); };
        addAndMakeVisible (help);
        help.setFont (FontOptions (13.0f));
        help.setColour (Label::textColourId, textDim);
        help.setMinimumHorizontalScale (0.75f);
        help.setInterceptsMouseClicks (false, false);
        addChildComponent (backBtn);
        backBtn.setColour (TextButton::buttonColourId, accentDim);
        backBtn.onClick = [this] { MessageManager::callAsync ([self = SafePointer<MixerComponent> (this)] { if (self != nullptr) self->show ({}); }); };
        addChildComponent (clearSolo);
        clearSolo.setColour (TextButton::buttonColourId, amber.darker (0.2f));
        clearSolo.onClick = [this] { engine.clearSolos(); };
        addChildComponent (notches);
        notches.setTooltip (tr ("The cuts made against feedback, to take out again"));
        notches.onClick = [this] { showNotches(); };
        rebuild();
        startTimerHz (15);
    }
    ~MixerComponent() override { engine.removeListener (this); }

    /** Along the bottom of the main window: a button gives it the whole of it, and back. */
    void canFill (bool full, std::function<void (bool)> changed)
    {
        fills = full;
        addAndMakeVisible (fillBtn);
        fillBtn.onClick = [this, changed] { fills = ! fills; sayFill(); changed (fills); };
        sayFill();
    }

    void paint (Graphics& g) override { g.fillAll (bgPanel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6);
        auto foot = r.removeFromBottom (24);
        layoutTabs (r.removeFromTop (26));
        r.removeFromTop (4);
        const auto wide = [] (TextButton& b, int designed) { return i18n::current() == "en" ? designed : roomFor (b, designed, 24); };
        const auto wideTick = [] (ToggleButton& b, int designed)
        {
            return i18n::current() == "en" ? designed : jmax (designed, GlyphArrangement::getStringWidthInt (Font (FontOptions (15.0f)), b.getButtonText()) + 34);
        };
        // Beside the line that says what the faders are, while there is room for both
        if (songMix.isVisible())
        {
            const int w = wideTick (songMix, 178);
            if (hint.getWidth() >= w + 230) songMix.setBounds (hint.getBounds().withLeft (hint.getRight() - w).withHeight (24)), hint.setBounds (hint.getBounds().withTrimmedRight (w + 8));
            else songMix.setBounds (foot.removeFromLeft (w));
        }
        // The tools are behind one button; what is on or in force stands beside it, to see and to stop
        tools.setBounds (foot.removeFromRight (roomFor (tools, 74, 24)));
        foot.removeFromRight (8);
        const auto beside = [&foot] (Component& c, int width) { if (c.isVisible()) { c.setBounds (foot.removeFromRight (jmin (width, foot.getWidth()))); foot.removeFromRight (8); } };
        beside (recordInputs, wideTick (recordInputs, 190));
        beside (findFeedback, wide (findFeedback, 104));
        beside (soloTo, wide (soloTo, 150));
        beside (clearSolo, wide (clearSolo, 90));
        beside (notches, wide (notches, 96));
        beside (notchIt, 330);
        help.setBounds (foot);
        r.removeFromBottom (4);
        viewport.setBounds (r);
        layoutStrips();
    }

private:
    enum class What { channel, instrument, trim, group, click, send, output, monitor, toSend };

    struct Strip;
    //------------------------------------------------------------ whose mix the faders are
    /** What the faders are: the main mix or a player's monitor mix, a tab each; or how much of one
        shared effect every input gets, opened from the effect's own strip. */
    struct View { String name, longName; int mix = 0, send = -1; };
    bool isShown (const View& v) const { return v.mix == shownMix && v.send == shownSend; }
    void show (const View& v)
    {
        const int mix = v.mix, send = v.send;        // v may be one of the tabs this makes again
        shownMix = mix;
        shownSend = send;
        rebuild();
    }

    /** The first output's own name: what the audience hears. */
    String mainName() const
    {
        const auto& outs = engine.getSetup().outputs;
        return outs.empty() || outs[0].name.trim().isEmpty() ? String (tr ("Main mix")) : outs[0].name;
    }

    void makeTabs()
    {
        const auto& setup = engine.getSetup();
        views.clear();
        tabs.clear();
        views.push_back ({ mainName(), mainName(), 0, -1 });
        for (int k = 1; k < (int) setup.outputs.size(); ++k)
            if (setup.outputs[(size_t) k].monitor) views.push_back ({ setup.outputs[(size_t) k].name, tr ("Monitor mix: {name}", { { "name", setup.outputs[(size_t) k].name } }), k, -1 });
        for (int k = 0; k < (int) views.size(); ++k)
        {
            auto* b = tabs.emplace_back (std::make_unique<TextButton> (views[(size_t) k].name)).get();
            b->setColour (TextButton::buttonOnColourId, accentDim);
            b->setToggleState (isShown (views[(size_t) k]), dontSendNotification);
            b->setTooltip (k == 0 ? tr ("{name}: what the audience hears", { { "name", views[(size_t) k].name } })
                                  : tr ("The faders become what {name} hears; the main mix does not change", { { "name", views[(size_t) k].name } }));
            b->onClick = [self = SafePointer<MixerComponent> (this), k]
            {
                // Later: showing it makes the tabs again, this button among them
                MessageManager::callAsync ([self, k] { if (self != nullptr && k < (int) self->views.size()) self->show (self->views[(size_t) k]); });
            };
            addAndMakeVisible (b);
            if (isShown (views[(size_t) k])) mixPick.setButtonText (views[(size_t) k].longName);
        }
        backBtn.setButtonText (tr ("Back to {name}", { { "name", mainName() } }));
        sayWhat();
    }

    /** What the faders are now, in a line. */
    void sayWhat()
    {
        const auto& setup = engine.getSetup();
        const int song = engine.currentSongIndex();
        String line;
        if (shownSend >= 0 && shownSend < (int) setup.sends.size())
            line = tr ("How much {name} each input gets. The same for every sound and song.", { { "name", setup.sends[(size_t) shownSend].name } });
        else if (shownMix > 0 && shownMix < (int) setup.outputs.size())
            line = tr ("What {name} hears. The main mix does not change. The same for every sound and song.", { { "name", setup.outputs[(size_t) shownMix].name } });
        else if (engine.songHasOwnMix (song) && song < (int) setup.songs.size())
            line = tr ("What the audience hears, in {song} only.", { { "song", setup.songs[(size_t) song].name } });
        else line = tr ("What the audience hears. The same for every sound and song.");
        if (hint.getText() != line) hint.setText (line, dontSendNotification);
    }

    void layoutTabs (Rectangle<int> r)
    {
        const auto widthOf = [] (const TextButton& b) { return jlimit (54, 150, GlyphArrangement::getStringWidthInt (Font (FontOptions (15.0f)), b.getButtonText()) + 22); };
        const auto labelWidth = [] (const Label& l) { return GlyphArrangement::getStringWidthInt (l.getFont(), l.getText()) + 10; };
        int needs = labelWidth (mixFor) + roomFor (addMix, 60, 24) + 4;
        for (const auto& t : tabs) needs += widthOf (*t) + 4;
        if (fillBtn.isVisible()) { fillBtn.setBounds (r.removeFromRight (roomFor (fillBtn, 90, 24))); r.removeFromRight (8); }
        // One shared effect on the faders: whose mix does not come into it, only the way back
        const bool one = shownSend >= 0;
        // All in a row while they leave room for a few words after them; else one button with a menu
        const bool row = needs + 120 <= r.getWidth();
        backBtn.setVisible (one);
        addMix.setVisible (! one);
        mixPick.setVisible (! one && ! row);
        mixFor.setVisible (! one);
        for (auto& t : tabs) t->setVisible (! one && row);
        if (one)
        {
            backBtn.setBounds (r.removeFromLeft (roomFor (backBtn, 110, 24)));
            r.removeFromLeft (10);
            hint.setBounds (r);
            return;
        }
        mixFor.setBounds (r.removeFromLeft (labelWidth (mixFor)));
        if (row)
            for (auto& t : tabs) { t->setBounds (r.removeFromLeft (widthOf (*t))); r.removeFromLeft (4); }
        else { mixPick.setBounds (r.removeFromLeft (jmin (220, r.getWidth() / 2))); r.removeFromLeft (4); }
        addMix.setBounds (r.removeFromLeft (roomFor (addMix, 60, 24)));
        r.removeFromLeft (10);
        hint.setBounds (r);
    }

    /** What + Add offers: the things a desk is made of, each asking for what it needs before it is made. */
    void showAddToDesk()
    {
        const auto& setup = engine.getSetup();
        PopupMenu ears, kinds, m;
        const auto channels = engine.getAudioOutputChannelNames();
        const auto taken = [&setup] (int c)
        {
            for (const auto& o : setup.outputs) if (o.left == c || o.right == c) return true;
            return false;
        };
        ears.addSectionHeader (tr ("Which of the interface's outputs does it play on?"));
        bool anyFree = false;
        for (int c = 0; c + 1 < channels.size(); c += 2)
            if (! taken (c) && ! taken (c + 1)) { anyFree = true; ears.addItem (1000 + c, channelText (channels, c, true)); }
        if (! anyFree) ears.addItem (-1, tr ("None are free: tick more output channels in Audio..., or use an interface with more"), false);
        kinds.addItem (11, tr ("Keyboard (MIDI)"));
        kinds.addItem (12, tr ("Audio input (microphone, guitar, hardware synth)"));
        // In the order the desk has them, each with what it is for
        m.addSubMenu (tr ("Input:  a keyboard, a microphone, an instrument"), kinds);
        m.addItem (3, tr ("Group:  one fader and one mute for several inputs..."), (int) setup.mixGroups.size() < Setup::maxMixGroups);
        m.addItem (2, tr ("Shared effect:  one reverb or delay for several inputs..."), (int) setup.sends.size() < Setup::maxSends);
        m.addSubMenu (tr ("Monitor mix:  levels of its own, for in-ears or a wedge"), ears);
        m.addSeparator();
        m.addItem (1, tr ("All outputs..."));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&addMix), [self = SafePointer<MixerComponent> (this)] (int r)
        {
            if (self == nullptr || r <= 0) return;
            if (r == 1) self->owner.showOutputs();
            else if (r == 2) self->owner.pickSendEffect (self->addMix, -1, [self] (int k) { if (self != nullptr) self->show ({ {}, {}, 0, k }); });      // next: how much of each channel goes there
            else if (r == 3) self->newGroup();
            else if (r == 11 || r == 12)
            {
                // Its keyboard or its interface channel is chosen under INPUTS, which the full-size desk covers
                self->show ({});
                if (self->fillBtn.isVisible() && self->fills) self->fillBtn.triggerClick();
                self->owner.addInput (r == 12);
            }
            else if (r >= 1000) self->newEars (r - 1000);
        });
    }

    void newEars (int channel)
    {
        auto* w = new AlertWindow (tr ("New monitor mix"), tr ("Who is it for? It starts with every input as it arrives. Set it on its own tab; the main mix does not change."), MessageBoxIconType::NoIcon, this);
        int n = 1;
        for (const auto& o : engine.getSetup().outputs) n += o.monitor ? 1 : 0;
        w->addTextEditor ("name", tr ("Monitor {n}", { { "n", String (n) } }));
        perf::theme::focusTypingBox (*w);
        w->addButton (tr ("Create"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<MixerComponent> (this), w, channel] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (self == nullptr || r != 1 || name.isEmpty()) return;
            const int k = self->engine.addOutput (name, channel, channel + 1);
            if (k < 0) return;
            self->engine.setOutputMonitor (k, true);
            self->owner.markDirty();
            self->show ({ {}, {}, k, -1 });
        }), true);
    }

    /** The strip of the send effect a knob under the mouse feeds lights up. */
    void pointAt (int send)
    {
        if (pointed == send) return;
        pointed = send;
        for (auto& s : strips_) if (s->what == What::send) s->repaint();
    }
    int pointed = -1;

    /** A send effect's name, right-clicked. */
    void sendMenu (int send, Component& under)
    {
        const auto& setup = engine.getSetup();
        if (send >= (int) setup.sends.size()) return;
        PopupMenu m;
        m.addItem (1, tr ("Rename, level and output..."));
        m.addItem (2, tr ("Remove this shared effect..."));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&under), [self = SafePointer<MixerComponent> (this), send, was = setup.sends[(size_t) send].name] (int r)
        {
            if (self == nullptr || r <= 0) return;
            const auto still = [self, send, was] { const auto& s = self->engine.getSetup().sends; return send < (int) s.size() && s[(size_t) send].name == was; };
            if (! still()) return;
            if (r == 1) { self->owner.showSends (send); return; }
            self->askRemoveSend (send);
        });
    }

    void askRemoveSend (int send)
    {
        const auto& setup = engine.getSetup();
        if (send >= (int) setup.sends.size()) return;
        const String was = setup.sends[(size_t) send].name;
        confirm (tr ("Remove shared effect"), tr ("Remove \"{name}\"?\n\nEvery sound and input forgets how much of it they used. There is no undo.", { { "name", was } }), tr ("Remove"),
                 [self = SafePointer<MixerComponent> (this), send, was]
        {
            if (self == nullptr) return;
            const auto& s = self->engine.getSetup().sends;
            if (send >= (int) s.size() || s[(size_t) send].name != was) return;
            self->engine.removeSend (send);
            self->owner.markDirty();
        });
    }

    /** Which output a send effect comes back on. The monitor mixes are not offered: they hear it anyway, each at its own level. */
    void sendOutputMenu (int send, Component& under)
    {
        const auto& setup = engine.getSetup();
        if (send >= (int) setup.sends.size()) return;
        PopupMenu m;
        const int now = setup.sends[(size_t) send].output;
        bool monitors = false;
        for (int o = 0; o < (int) setup.outputs.size(); ++o)
        {
            monitors = monitors || setup.outputs[(size_t) o].monitor;
            if (o == now || ! setup.outputs[(size_t) o].monitor)
                m.addItem (o + 1, setup.outputs[(size_t) o].name + "  (" + outputKind (setup, o) + ", " + outputChannels (setup, o) + ")", true, o == now);
        }
        if (monitors)
        {
            m.addSeparator();
            m.addItem (9999, tr ("Every monitor mix hears it too, at a level of its own"), false);
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&under), [self = SafePointer<MixerComponent> (this), send, was = setup.sends[(size_t) send].name] (int r)
        {
            if (self == nullptr || r <= 0) return;
            const auto& s = self->engine.getSetup();
            if (send >= (int) s.sends.size() || s.sends[(size_t) send].name != was || r > (int) s.outputs.size()) return;
            self->engine.setSendOutput (send, r - 1);
            self->owner.markDirty();
        });
    }

    void newGroup()
    {
        const int k = engine.addMixGroup (tr ("Group {n}", { { "n", String (engine.getSetup().mixGroups.size() + 1) } }));
        if (k < 0) { owner.showStatus (tr ("The mixer has room for {n} groups", { { "n", String (Setup::maxMixGroups) } })); return; }
        owner.markDirty();
        show ({});              // on the house's faders, where the groups are
        fillGroup (k, addMix);  // and at once: which channels
    }

    void fillGroup (int group, Component& under)
    {
        CallOutBox::launchAsynchronously (std::make_unique<GroupBox> (engine, owner, group), under.getScreenBounds(), nullptr);
    }

    /** The button with the sound a channel plays, and whether its instruments are shown; in a low mixer the arrow alone. */
    void nameSound (Strip& s)
    {
        const auto& inputs = engine.getSetup().inputs;
        if (s.a >= (int) inputs.size()) return;
        const auto& in = inputs[(size_t) s.a];
        const String arrow (CharPointer_UTF8 (openSounds.count (s.a) > 0 ? "\xe2\x97\x82" : "\xe2\x96\xb8"));
        const auto playing = in.currentProgram >= 0 && in.currentProgram < (int) in.programs.size() ? in.programs[(size_t) in.currentProgram].name : String();
        s.soundBtn.setButtonText (plan.slotRows > 0 ? (playing.isEmpty() ? String (tr ("Sound")) : playing) + " " + arrow : arrow);
    }

    /** A sound's instruments, beside their channel or put away. */
    void openSound (int input, bool open)
    {
        if (open) openSounds.insert (input); else openSounds.erase (input);
        StringArray all;
        for (int n : openSounds) all.add (String (n));
        owner.getSettings().setValue ("mixerOpenSounds", all.joinIntoString (","));
        MessageManager::callAsync ([self = SafePointer<MixerComponent> (this)] { if (self != nullptr) self->rebuild(); });      // its button goes with it
    }

    /** What the strips have room for at this height, the same on all of them, so the faders stand in line. */
    struct Plan { int slotRows = 0, inputRows = 0, soundRows = 0; bool sends = false; int head = 0; };      // slotRows: a channel's two lists together
    Plan plan;
    static constexpr int captionHeight = 14, fxCaptionHeight = 25, panHigh = 50;       // an effects list says what it is and when it applies, in two lines

    void makePlan (int stripHeight)
    {
        plan = {};
        if (shownMix > 0 || shownSend >= 0) return;
        const auto& setup = engine.getSetup();
        const int sends = (int) sendsWithEffect (setup).size();
        const int groupsRow = setup.mixGroups.empty() ? 0 : 22;
        // What is left over a fader that can still be set with care
        const int room = stripHeight - 8 - 26 - 24 - 140 - 22 - groupsRow - panHigh;
        // The sound's list has room for the longest of any sound, so the faders stay put as sounds change
        int inputs = 0, sounds = 0, others = 0;
        for (const auto& s : strips_)
            if (s->what == What::channel && s->a < (int) setup.inputs.size())
            {
                inputs = jmax (inputs, (int) setup.inputs[(size_t) s->a].rack.effects.size());
                for (const auto& p : setup.inputs[(size_t) s->a].programs)
                {
                    int n = (int) p.effects.size();
                    for (const auto& sl : p.slots) n += (int) sl.effects.size();
                    sounds = jmax (sounds, n);
                }
            }
            else if (s->slots != nullptr) others = jmax (others, s->slots->count());
        const int captions = 2 * fxCaptionHeight, sendsHigh = captionHeight + (sends == 0 ? 22 : sends * ChannelSendKnob::height);
        if (room >= captions + 3 * EffectSlots::slotHeight + 22)
        {
            plan.sends = room >= captions + 4 * EffectSlots::slotHeight + sendsHigh;
            const int fits = (room - (plan.sends ? sendsHigh : 22) - captions) / EffectSlots::slotHeight;
            plan.inputRows = jlimit (2, 6, inputs + 1);
            plan.soundRows = jlimit (2, 6, sounds + 1);
            while (plan.inputRows + plan.soundRows > fits) --(plan.inputRows > plan.soundRows ? plan.inputRows : plan.soundRows);
            // An output with more on it than the channels have: the room is there for all, or it is behind its last slot
            plan.inputRows += jmax (0, jmin (fits, 6, others + 1) - plan.inputRows - plan.soundRows);
            plan.slotRows = plan.inputRows + plan.soundRows;
            plan.head = 22 + captions + plan.slotRows * EffectSlots::slotHeight + (plan.sends ? sendsHigh : 22) + panHigh + groupsRow;
        }
        else plan.head = 22 + 22 + 20 + groupsRow;       // low: buttons, and the pan as a bar
    }

    struct Strip : public Component, public TooltipClient
    {
        Strip (MixerComponent& m, What w, int a_, int b_, int c_, const String& title) : mixer (m), what (w), a (a_), b (b_), c (c_), empty (w == What::send && sendIsEmpty (m.engine.getSetup(), a_))
        {
            addAndMakeVisible (name);
            name.setText (title, dontSendNotification);
            name.setFont (FontOptions (13.0f, what == What::channel || what == What::group ? Font::bold : Font::plain));
            name.setJustificationType (Justification::centred);
            name.setMinimumHorizontalScale (0.7f);
            name.setTooltip (what == What::group ? tr ("{title} (double-click to rename; right-click to remove)", { { "title", title } }) : title);
            if (what == What::send && mixer.shownSend < 0)
            {
                name.setTooltip (tr ("{title} (right-click: rename, settings, remove)", { { "title", title } }));
                name.addMouseListener (this, false);
            }
            if (what == What::group)
            {
                name.setEditable (false, true, false);
                name.onTextChange = [this] { mixer.engine.setMixGroupName (a, name.getText()); mixer.owner.markDirty(); };
                name.addMouseListener (this, false);
            }
            addAndMakeVisible (fader);
            fader.setSliderStyle (Slider::LinearVertical);
            fader.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 20);
            fader.setRange (-60.0, 12.0, 0.1);
            fader.setScrollWheelEnabled (false);
            fader.setSkewFactorFromMidPoint (-12.0);
            fader.setDoubleClickReturnValue (true, 0.0);
            fader.textFromValueFunction = [] (double v) { return v <= -59.95 ? String (tr ("Off")) : tr ("{v} dB", { { "v", String (v, 1) } }); };
            fader.valueFromTextFunction = [] (const String& t) { return t.trim().equalsIgnoreCase ("off") ? -60.0 : t.retainCharacters ("-.0123456789").getDoubleValue(); };
            fader.updateText();
            fader.onValueChange = [this] { mixer.setLevel (*this, (float) fader.getValue()); };
            if (what == What::instrument)  fader.onLearn = [this] { mixer.owner.learnSlotLevel (a, b, c); };
            else if (what == What::output) fader.onLearn = [this] { mixer.owner.learnOutputVolume (a); };
            if (what == What::instrument)
            {
                addAndMakeVisible (on);
                on.setTooltip (tr ("Whether this instrument plays"));
                on.onClick = [this] { mixer.setOn (*this, on.getToggleState()); };
                addAndMakeVisible (openBtn);
                openBtn.setTooltip (tr ("Open this instrument"));
                openBtn.onClick = [this] { mixer.owner.openPluginEditor (a, b, c); };
                const auto* d = mixer.engine.programAt (a, b);
                const bool plugin = d != nullptr && c < (int) d->slots.size() && d->slots[(size_t) c].isPlugin();
                openBtn.setVisible (plugin);
                /* A sound of one instrument: its effects are the sound's, wherever they were put, and an
                   empty list here would say there are none. With several, what is on this one alone. */
                only = d != nullptr && std::count_if (d->slots.begin(), d->slots.end(), [] (const SlotDef& sl) { return ! sl.isInput(); }) == 1;
                if (only)
                {
                    makeSlots (soundChain (a, b), [this] { mixer.owner.showSoundEffects (a, b, -1); });
                    slots->onMore = [this] { showBoth (*slots); };
                    fxBtn.onClick = [this] { showBoth (fxBtn); };
                }
                else if (plugin) makeSlots ({ a, b, c, false }, [this] { mixer.owner.showSoundEffects (a, b, c); });
                fxBtn.setTooltip (only ? tr ("The effects of the sound that is playing") : tr ("The effects on this instrument alone, in this sound"));
            }
            if (what == What::channel || what == What::group)
            {
                addAndMakeVisible (mute);
                mute.setClickingTogglesState (true);
                mute.setColour (TextButton::buttonOnColourId, Colours::red.darker (0.25f));
                mute.setTooltip (what == What::channel ? tr ("Silences this input in the main mix, and its shared effects with it. The monitor mixes keep it.")
                                                       : tr ("Silences every input in this group in the main mix. The monitor mixes keep them."));
                mute.onClick = [this] { mixer.setMuted (*this, mute.getToggleState()); };
            }
            if (what == What::group)
            {
                addAndMakeVisible (more);
                more.setTooltip (tr ("Which inputs are in this group"));
                more.onClick = [this] { mixer.fillGroup (a, more); };
            }
            if (what == What::channel)
            {
                addAndMakeVisible (solo);
                solo.setClickingTogglesState (true);
                solo.setColour (TextButton::buttonOnColourId, amber.darker (0.2f));
                solo.setTooltip (tr ("Hear this input alone. In the main mix the others go quiet; to listen on your headphones instead, choose their output under More..., Solo to."));
                solo.onClick = [this] { mixer.engine.setInputSolo (a, solo.getToggleState()); };
                addAndMakeVisible (pan);
                pan.colour = textDim;           // no send's colour, and not the blue of a level
                pan.setRange (-1.0, 1.0, 0.01);
                pan.setDoubleClickReturnValue (true, 0.0);
                pan.setTooltip (tr ("Where this input sits, left to right. Double-click for the centre."));
                pan.onValueChange = [this] { mixer.engine.setInputPan (a, (float) pan.getValue()); mixer.owner.markDirty(); repaint(); };
                makeSlots (inputChain (a), [this] { mixer.owner.showInputEffects (a); });
                soundSlots = std::make_unique<EffectSlots> (mixer.engine, mixer.owner, soundChain (a, b), [this] { mixer.owner.showSoundEffects (a, b, -1); });
                addChildComponent (*soundSlots);
                slots->onMore      = [this] { showBoth (*slots); };
                soundSlots->onMore = [this] { showBoth (*soundSlots); };
                fxBtn.onClick      = [this] { showBoth (fxBtn); };
                fxBtn.setTooltip (tr ("The input's own effects, which stay whatever sound it is on, and those of the sound it is playing"));
                addAndMakeVisible (soundBtn);
                soundBtn.setTooltip (tr ("Shows or puts away the instruments of the sound this input is playing, each with a fader. They change with the sound; the input's own fader does not."));
                soundBtn.onClick = [this] { mixer.openSound (a, mixer.openSounds.count (a) == 0); };
                for (int k : sendsWithEffect (mixer.engine.getSetup()))
                {
                    addAndMakeVisible (sendKnobs.emplace_back (std::make_unique<ChannelSendKnob> (mixer.engine, mixer.owner, a, k)).get());
                    sendKnobs.back()->onPointed = [this] (int send) { mixer.pointAt (send); };
                }
                addAndMakeVisible (sendsBtn);
                sendsBtn.setTooltip (sendKnobs.empty() ? tr ("Add a reverb or a delay the whole band shares. Each input then has a knob for how much of it to use.")
                                                       : tr ("How much of each shared effect goes on this input, whatever sound it is on"));
                sendsBtn.onClick = [this]
                {
                    if (sendKnobs.empty()) ChannelSendKnob::chooseFor (mixer.engine, mixer.owner, a, sendsBtn, firstEmptySend (mixer.engine.getSetup()));
                    else CallOutBox::launchAsynchronously (std::make_unique<ChannelSendsBox> (mixer.engine, mixer.owner, a), sendsBtn.getScreenBounds(), nullptr);
                };
                addAndMakeVisible (groupsBtn);
                groupsBtn.setTooltip (tr ("The groups this input is in. A group is one fader over several inputs."));
                groupsBtn.onClick = [this] { mixer.pickGroups (*this); };
            }
            if (what == What::output || (what == What::send && ! empty))
            {
                if (what == What::output) makeSlots ({ Engine::outputAddress (a) }, [this] { mixer.owner.showOutputEffects (a); });
                else                      makeSlots ({ Engine::sendAddress (a) }, [this] { mixer.owner.showSendEffects (a); });
                fxBtn.setTooltip (what == What::output ? tr ("This output's master effects: an EQ for the room, a compressor, a limiter")
                                                       : tr ("The shared effect itself: the reverb or the delay every input can use"));
            }
            if (empty)
            {
                // No effect on it: that is all there is to say, and the two things to do about it
                fader.setVisible (false);
                addAndMakeVisible (more);
                more.setButtonText (tr ("Choose an effect"));
                more.setTooltip (tr ("No plugin is chosen here yet, so no input can use it"));
                more.onClick = [this] { mixer.owner.pickSendEffect (more, a, {}); };
                addAndMakeVisible (drop);
                drop.setTooltip (tr ("Remove this shared effect..."));
                drop.onClick = [this] { mixer.askRemoveSend (a); };
            }
            else if (what == What::send)
            {
                addAndMakeVisible (from);
                from.setFont (FontOptions (10.0f));
                from.setBorderSize (BorderSize<int> (0));
                from.setMinimumHorizontalScale (0.95f);        // a second line before narrow letters
                from.setJustificationType (Justification::centred);
                from.setColour (Label::textColourId, textDim);
                from.setInterceptsMouseClicks (true, false);
                sayFrom();
                addAndMakeVisible (to);
                const auto& setup = mixer.engine.getSetup();
                const int out = a < (int) setup.sends.size() ? setup.sends[(size_t) a].output : 0;
                to.setButtonText (tr ("To {name}", { { "name", out < (int) setup.outputs.size() ? setup.outputs[(size_t) out].name : String() } }));
                to.setTooltip (tr ("The output this shared effect plays on. Press to choose another."));
                to.onClick = [this] { mixer.sendOutputMenu (a, to); };
                if (mixer.shownSend < 0)
                {
                    addAndMakeVisible (more);
                    more.setButtonText (tr ("Each input..."));
                    more.setTooltip (tr ("How much {name} each input gets, side by side on the faders", { { "name", title } }));
                    more.onClick = [this] { MessageManager::callAsync ([m = SafePointer<MixerComponent> (&mixer), k = a] { if (m != nullptr) m->show ({ {}, {}, 0, k }); }); };      // later: it makes the strips again
                }
            }
            if (what == What::toSend)
            {
                addAndMakeVisible (more);
                more.setClickingTogglesState (true);
                more.setColour (TextButton::buttonOnColourId, accentDim);
                sayFixed (false);
                more.onClick = [this] { sayFixed (more.getToggleState()); mixer.engine.setInputSendPre (b, a, more.getToggleState()); mixer.owner.markDirty(); };
            }
            if (what == What::output)
            {
                // An in-ear output's own mix, or where the output is set up: one press from its fader
                const auto& outs = mixer.engine.getSetup().outputs;
                const bool monitorMix = a < (int) outs.size() && outs[(size_t) a].monitor;
                addAndMakeVisible (more);
                if (c == 1)
                {
                    // In the mix's own view: these ears on the house, to check it from the stage
                    more.setButtonText (tr ("Hear the main mix"));
                    more.setClickingTogglesState (true);
                    more.setColour (TextButton::buttonOnColourId, amber.darker (0.2f));
                    more.setToggleState (mixer.engine.outputHearsHouse (a), dontSendNotification);
                    more.setTooltip (tr ("Hear the main mix in these ears. While this is on they play exactly what the audience hears, at their own volume, and not their own mix."));
                    more.onClick = [this] { mixer.engine.setOutputHearsHouse (a, more.getToggleState()); };
                }
                else {
                more.setButtonText (monitorMix ? tr ("Open this mix") : tr ("Output settings"));
                more.setTooltip (monitorMix ? tr ("How loud each input, the backing track and each shared effect are in this monitor mix")
                                 : a == 0   ? tr ("This output's channels, master effects and volume pedal")
                                            : tr ("It plays only what is sent to it. To make it a player's monitor mix, choose its channels and tick the box for a monitor mix there."));
                if (const auto same = mixer.engine.getSetup().outputsSharing (a); ! same.empty())
                    name.setTooltip (sharedChannelsText (mixer.engine.getSetup(), a));
                more.onClick = [this, monitorMix]
                {
                    // Its own tab, on the faders. Later: that makes the strips again, this one among them
                    if (monitorMix) MessageManager::callAsync ([m = SafePointer<MixerComponent> (&mixer), out = a] { if (m != nullptr) m->show ({ {}, {}, out, -1 }); });
                    else mixer.owner.showOutputs (a);
                };
                }
            }
            fader.setTooltip (what == What::channel      ? tr ("How loud this input is in the main mix, whatever sound it is on. The monitor mixes do not follow it.")
                              : what == What::instrument ? tr ("This instrument's level in the sound. Right-click: Learn a knob or pedal for it.")
                              : what == What::trim       ? tr ("The input's level before its effects")
                              : what == What::group      ? tr ("The level of every input in this group, on top of their own")
                              : what == What::click      ? tr ("The click's and the count-in's level")
                              : what == What::send       ? tr ("How loud this shared effect is on its output. The monitor mixes do not follow it: each has its own fader for it.")
                              : what == What::monitor && Engine::sendOfMonitor (b) >= 0 ? tr ("How loud this shared effect is in this monitor mix. Its fader in the main mix does not change it.")
                              : what == What::monitor    ? tr ("How loud this is in this monitor mix. The main mix does not change.")
                              : what == What::toSend     ? tr ("How much of the shared effect goes on this input, whatever sound it is on")
                                                         : tr ("This output's volume. Right-click: Learn a knob or pedal for it."));
        }
        /** An amount's button says how it is, not what it could be: "Fixed" on one that follows its fader read as if it were. */
        void sayFixed (bool fixed)
        {
            const auto words = fixed ? tr ("Fixed") : tr ("Follows");
            if (words == more.getButtonText()) return;
            more.setButtonText (words);
            more.setTooltip (fixed ? tr ("This effect stays as it is when the input's fader moves. Click for Follows: it then goes down with the input.")
                                   : tr ("This effect goes down with the input's fader. Click for Fixed: it then stays as it is when the fader moves."));
        }
        /** What is drawn rather than a control, a caption, the meter, the words beside a knob, says what it is too. */
        String getTooltip() override
        {
            const auto at = getMouseXYRelative();
            if (panWords.contains (at)) return pan.getTooltip();
            if (meterArea.contains (at)) return tr ("How loud this is right now. Amber is loud, and red is too loud.");
            if (what != What::channel) return {};
            if (fxCaption.contains (at)) return tr ("These effects stay on the input, whatever sound it is playing.");
            if (soundCaption.contains (at)) return tr ("These effects belong to the sound this input is playing now. Another sound has its own.");
            if (sendCaption.contains (at)) return tr ("How much of each shared effect this input gets. There is one of each, for the whole band.");
            return {};
        }
        /** A send effect's: the channels it hears now. */
        void sayFrom()
        {
            if (what != What::send || empty) return;
            const auto names = mixer.engine.getSetup().feeding (a).joinIntoString (", ");
            const auto words = names.isEmpty() ? String (tr ("Used by: nothing yet")) : tr ("Used by: {names}", { { "names", names } });
            if (words == from.getText()) return;
            from.setText (words, dontSendNotification);
            from.setTooltip (names.isEmpty() ? String (tr ("No input uses it. Turn up its knob under SHARED EFFECTS on an input.")) : words);
        }
        void showBoth (Component& under)
        {
            CallOutBox::launchAsynchronously (std::make_unique<ChannelEffectsBox> (mixer.engine, mixer.owner, a, b), under.getScreenBounds(), nullptr);
        }
        void makeSlots (EffectSlots::Chain whose, std::function<void()> all)
        {
            fxBtn.onClick = all;
            slots = std::make_unique<EffectSlots> (mixer.engine, mixer.owner, whose, std::move (all));
            addChildComponent (*slots);
            addChildComponent (fxBtn);
        }
        void mouseDown (const MouseEvent& e) override
        {
            if (what == What::send && e.mods.isPopupMenu()) { mixer.sendMenu (a, name); return; }
            if (what != What::group || ! e.mods.isPopupMenu()) return;
            PopupMenu m;
            m.addItem (1, tr ("Rename..."));
            m.addItem (2, tr ("Remove this group"));
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&name), [safe = SafePointer<Strip> (this)] (int r)
            {
                if (safe == nullptr) return;
                if (r == 1) safe->name.showEditor();
                if (r == 2) { auto& mx = safe->mixer; const int k = safe->a; mx.owner.markDirty(); mx.engine.removeMixGroup (k); }
            });
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4);
            name.setBounds (r.removeFromTop (26));
            const auto& plan = mixer.plan;
            auto head = r.removeFromTop (plan.head).reduced (2, 0);
            fxCaption = soundCaption = sendCaption = panWords = kindWords = {};
            if (slots != nullptr)
            {
                const bool asSlots = plan.slotRows > 0;
                slots->setVisible (asSlots);
                fxBtn.setVisible (! asSlots);
                auto top = head;
                if (soundSlots != nullptr) soundSlots->setVisible (asSlots);
                if (asSlots)
                {
                    const auto line = top.removeFromTop (22).withTrimmedBottom (2);
                    if (what == What::channel)         soundBtn.setBounds (line);
                    else if (what == What::instrument) openBtn.setBounds (line);
                    else if (what == What::output)     kindWords = line;
                    else if (what == What::send)       from.setBounds (line);
                    if (what == What::channel)
                    {
                        const auto place = [&] (EffectSlots& list, Rectangle<int>& caption, int rows)
                        {
                            caption = top.removeFromTop (fxCaptionHeight);
                            list.setBounds (top.removeFromTop (rows * EffectSlots::slotHeight));
                        };
                        place (*slots, fxCaption, plan.inputRows);
                        place (*soundSlots, soundCaption, plan.soundRows);
                    }
                    else
                    {
                        fxCaption = top.removeFromTop (fxCaptionHeight);
                        // A shared effect's last line is the button for how much of it each input gets
                        const int spare = what == What::send ? 1 : 0;
                        slots->setBounds (top.removeFromTop ((plan.slotRows - spare) * EffectSlots::slotHeight));
                        if (spare) more.setBounds (top.removeFromTop (EffectSlots::slotHeight).withTrimmedTop (1));
                    }
                }
                else
                {
                    if (what == What::send) { from.setBounds (top.removeFromTop (20)); top.removeFromTop (2); }
                    auto line = top.removeFromTop (20);
                    if (what == What::channel) { soundBtn.setBounds (line.removeFromRight (22)); line.removeFromRight (2); }
                    if (what == What::instrument) { openBtn.setBounds (line); top.removeFromTop (2); line = top.removeFromTop (20); }
                    fxBtn.setBounds (line);
                    top.removeFromTop (2);
                    if (what == What::output) kindWords = top.removeFromTop (20);
                    if (what == What::send) more.setBounds (top.removeFromTop (20));
                }
                if (what == What::channel)
                {
                    const bool knobs = plan.sends && ! sendKnobs.empty();
                    if (plan.sends) sendCaption = top.removeFromTop (captionHeight);
                    for (auto& k : sendKnobs) { k->setVisible (knobs); if (knobs) k->setBounds (top.removeFromTop (ChannelSendKnob::height)); }
                    sendsBtn.setVisible (! knobs);
                    if (! knobs) { sendsBtn.setBounds (top.removeFromTop (20)); top.removeFromTop (2); }
                    if (groupsBtn.isVisible()) { groupsBtn.setBounds (top.removeFromTop (20)); top.removeFromTop (2); }
                    pan.asBar = ! asSlots;
                    if (asSlots)
                    {
                        top.removeFromTop (12);
                        auto line = top.removeFromTop (34);
                        pan.setBounds (line.removeFromLeft (34));
                        panWords = line.withTrimmedLeft (4);
                    }
                    else pan.setBounds (top.removeFromTop (20).withTrimmedBottom (2));
                }
            }
            membersArea = {};
            if (what == What::group)
            {
                auto top = head;
                more.setBounds (top.removeFromTop (20));
                top.removeFromTop (4);
                membersArea = top;
            }
            if (empty)
            {
                auto top = head.withHeight (64);
                more.setBounds (top.removeFromTop (36));        // two lines, in a narrow strip
                top.removeFromTop (4);
                drop.setBounds (top.removeFromTop (22));
                return;
            }
            if (what == What::send) to.setBounds (r.removeFromBottom (24).reduced (2, 1));       // under the fader: where it goes from there
            else if (what == What::instrument) on.setBounds (r.removeFromBottom (24).withSizeKeepingCentre (i18n::current() == "en" ? 56 : jmin (84, r.getWidth()), 22));
            else if (what == What::channel)
            {
                auto row = r.removeFromBottom (24).withSizeKeepingCentre (jmin (80, r.getWidth()), 22);
                mute.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (1, 0));
                solo.setBounds (row.reduced (1, 0));
            }
            else if (what == What::group) mute.setBounds (r.removeFromBottom (24).withSizeKeepingCentre (jmin (70, r.getWidth()), 22));
            else if (what == What::output || what == What::toSend) more.setBounds (r.removeFromBottom (24).withSizeKeepingCentre (r.getWidth() - 2, 22));
            else r.removeFromBottom (24);
            meterArea = r.removeFromRight (14).withTrimmedBottom (22).withTrimmedTop (4);
            clipArea = meterArea.removeFromTop (7);
            meterArea.removeFromTop (2);
            fader.setBounds (r);
        }
        void paint (Graphics& g) override
        {
            const bool lead = what == What::channel || what == What::group;
            g.setColour (lead ? bgRaised : bgRow);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f);
            if (lead)
            {
                g.setColour (mute.getToggleState() ? Colours::red.darker (0.25f) : accentDim);
                g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 5.0f, 1.0f);
            }
            if (const int bus = what == What::send || what == What::toSend ? a : what == What::monitor ? Engine::sendOfMonitor (b) : -1; bus >= 0)
            {
                // Its colour along the top, as on the knobs that feed it; and all round it while one is pointed at
                g.setColour (sendColour (bus));
                g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f).withHeight (4.0f), 2.0f);
                if (what == What::send && mixer.pointed == a) g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 5.0f, 2.0f);
            }
            if (! panWords.isEmpty())
            {
                g.setColour (perf::theme::border);
                g.fillRect (panWords.withLeft (6).withRight (getWidth() - 6).withHeight (1).translated (0, -4));
            }
            g.setColour (textDim);
            g.setFont (FontOptions (10.0f, Font::bold));
            const auto caption = [&g] (Rectangle<int> at, const String& title, const String& when)
            {
                if (at.isEmpty()) return;
                g.setFont (FontOptions (10.0f, Font::bold));
                g.drawFittedText (title, at.removeFromTop (at.getHeight() / 2), Justification::bottomLeft, 1, 0.7f);
                g.setFont (FontOptions (10.0f));
                g.drawFittedText (when, at, Justification::topLeft, 1, 0.7f);
            };
            if (what == What::channel)         caption (fxCaption, tr ("INPUT EFFECTS"), tr ("every sound"));
            else if (what != What::instrument) g.drawFittedText (tr ("EFFECTS"), fxCaption, Justification::bottomLeft, 1, 0.7f);
            else if (only)                     caption (fxCaption, tr ("SOUND EFFECTS"), tr ("this sound"));
            else                               caption (fxCaption, tr ("INSTRUMENT EFFECTS"), tr ("this one only"));
            caption (soundCaption, tr ("SOUND EFFECTS"), tr ("this sound"));
            g.setFont (FontOptions (10.0f, Font::bold));
            if (! membersArea.isEmpty())
            {
                // Who is in the group, a line each; more than fit are counted
                const int lines = membersArea.getHeight() / 15;
                g.setFont (FontOptions (11.0f));
                for (int i = 0; i < jmin (lines, members.size()); ++i)
                    g.drawFittedText (i == lines - 1 && members.size() > lines ? tr ("{n} more...", { { "n", String (members.size() - i) } }) : members[i],
                                      membersArea.withTrimmedTop (i * 15).withHeight (15), Justification::centred, 1, 0.7f);
            }
            if (! kindWords.isEmpty())
            {
                // What the output is for; and in amber when another plays on the same channels
                const auto& setup = mixer.engine.getSetup();
                const auto same = setup.outputsSharing (a);
                g.setColour (same.empty() ? textDim : amber);
                g.setFont (FontOptions (11.0f));
                g.drawFittedText (outputKind (setup, a) + ", " + outputChannels (setup, a), kindWords, Justification::centred, 2, 0.75f);
                g.setColour (textDim);
            }
            g.drawFittedText (tr ("SHARED EFFECTS"), sendCaption, Justification::centredLeft, 1, 0.7f);
            if (! panWords.isEmpty())
            {
                g.setFont (FontOptions (11.0f));
                g.drawFittedText (tr ("Pan"), panWords.withTrimmedBottom (panWords.getHeight() / 2), Justification::bottomLeft, 1, 0.7f);
                g.drawFittedText (panText (pan.getValue()), panWords.withTrimmedTop (panWords.getHeight() / 2), Justification::topLeft, 1, 0.7f);
            }
            if (empty || what == What::click || (what == What::monitor && b < 0)) return;
            g.setColour (bgDark);
            g.fillRect (meterArea);
            auto yOf = [this] (float db) { return meterArea.getBottom() - roundToInt (jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * (float) meterArea.getHeight()); };
            // In three bands, as a desk's: green to -9, amber to -1, red above
            auto band = [&] (float from, float to, Colour c)
            {
                if (shownDb <= from) return;
                g.setColour (c);
                g.fillRect (meterArea.withTop (yOf (jmin (shownDb, to))).withBottom (yOf (from)));
            };
            band (-60.0f, -9.0f, accent);
            band (-9.0f, -1.0f, amber);
            band (-1.0f, 0.0f, Colours::red);
            // The loudest it has been lately, held as a line
            if (heldDb > -59.0f)
            {
                g.setColour (heldDb > -1.0f ? Colours::red : heldDb > -9.0f ? amber : text);
                g.fillRect (meterArea.withTop (yOf (heldDb)).withHeight (2));
            }
            // Marks at -6, -12, -24 and -48 dB
            g.setColour (bgPanel.withAlpha (0.8f));
            for (float mark : { -6.0f, -12.0f, -24.0f, -48.0f }) g.fillRect (meterArea.withTop (yOf (mark)).withHeight (1));
            // The clip light: it reached the top, and stays lit until clicked
            g.setColour (clipped ? Colours::red : bgDark);
            g.fillRect (clipArea);
        }
        void meter (float peak)
        {
            const float db = Decibels::gainToDecibels (peak, -60.0f);
            const float next = jmax (db, shownDb - 1.5f, -60.0f);      // falls about 20 dB a second
            const auto now = Time::getMillisecondCounter();
            bool changed = std::abs (next - shownDb) > 0.05f;
            shownDb = next;
            if (db >= heldDb) { if (db > heldDb) changed = true; heldDb = db; heldAt = now; }
            else if (now - heldAt > 1500 && heldDb > -60.0f) { heldDb = jmax (-60.0f, heldDb - 1.5f); changed = true; }   // held a second and a half, then it falls
            if (db >= -0.1f && ! clipped) { clipped = true; changed = true; }
            if (changed) repaint (meterArea.getUnion (clipArea));
        }
        void mouseUp (const MouseEvent& e) override
        {
            if (clipped && clipArea.getUnion (meterArea).contains (e.getPosition())) { clipped = false; repaint (clipArea); }
        }
        MixerComponent& mixer;
        What what;
        int a, b, c;
        bool empty;             // a send with no effect on it
        Label name;
        LearnSlider fader;
        static String panText (double v)
        {
            const int p = roundToInt (std::abs (v) * 100.0);
            return p == 0 ? tr ("Centre") : v < 0 ? tr ("L {n}", { { "n", String (p) } }) : tr ("R {n}", { { "n", String (p) } });
        }
        /** The pan: a knob, or in a low mixer a bar with the words on it. Dragged either way, never typed in. */
        struct Pan : public DeskKnob
        {
            Pan() : DeskKnob (true) {}
            void paint (Graphics& g) override
            {
                if (! asBar) { DeskKnob::paint (g); return; }
                const auto r = getLocalBounds().toFloat();
                g.setColour (bgDark);
                g.fillRoundedRectangle (r, 4.0f);
                const float mid = r.getCentreX(), at = mid + (float) getValue() * r.getWidth() * 0.5f;
                g.setColour (accentDim);
                g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (mid, at), r.getY() + 1.0f, jmax (mid, at) + 1.0f, r.getBottom() - 1.0f));
                g.setColour (text);
                g.setFont (FontOptions (11.0f));
                g.drawFittedText (panText (getValue()), getLocalBounds(), Justification::centred, 1, 0.7f);
            }
            bool asBar = false;
        } pan;
        std::unique_ptr<EffectSlots> slots,       // an input's own, an instrument's, a send effect's or an output's
                                     soundSlots;  // a channel's: the effects of the sound it is playing
        TextButton soundBtn, openBtn { tr ("Open") };
        Rectangle<int> fxCaption, soundCaption, sendCaption, panWords, kindWords, membersArea;
        StringArray members;
        bool only = false;      // an instrument's: the sound has no other
        ToggleButton on { tr ("On") };
        TextButton mute { tr ("Mute") }, solo { tr ("Solo") }, groupsBtn { tr ("No group") }, fxBtn { tr ("Effects...") }, sendsBtn { tr ("Shared...") }, more,
                   to,          // a send effect's: the output it comes back on
                   drop { tr ("Remove...") };
        Label from;             // ...and the channels that feed it
        std::vector<std::unique_ptr<ChannelSendKnob>> sendKnobs;
        Rectangle<int> meterArea, clipArea;
        float shownDb = -60.0f, heldDb = -60.0f;
        uint32 heldAt = 0;
        bool clipped = false;
    };

    struct Group { String title; int first = 0, count = 0; };

    /** The strips side by side, each group under its name. */
    struct Strips : public Component
    {
        explicit Strips (MixerComponent& m) : mixer (m) {}
        void paint (Graphics& g) override
        {
            for (const auto& gr : mixer.groups)
            {
                if (gr.count <= 0) continue;
                const auto first = mixer.strips_[(size_t) gr.first]->getBounds();
                const auto last = mixer.strips_[(size_t) (gr.first + gr.count - 1)]->getBounds();
                const Rectangle<int> head (first.getX(), 0, last.getRight() - first.getX(), 24);
                g.setColour (bgRaised);
                g.fillRoundedRectangle (head.toFloat().reduced (1.0f), 4.0f);
                g.setColour (text);
                g.setFont (FontOptions (13.0f, Font::bold));
                g.drawFittedText (gr.title, head.reduced (6, 0), Justification::centredLeft, 1, 0.7f);
            }
        }
        MixerComponent& mixer;
    };

    /** What the window is made of: when it changes, the strips are made again. */
    String shape() const
    {
        String s;
        const auto& setup = engine.getSetup();
        for (const auto& in : setup.inputs)
        {
            s << "|" << in.name << "#" << in.currentProgram << (in.isAudio() ? "a" : "");
            if (in.currentProgram >= 0 && in.currentProgram < (int) in.programs.size())
            {
                s << in.programs[(size_t) in.currentProgram].name;
                for (const auto& sl : in.programs[(size_t) in.currentProgram].slots) s << ";" << sl.displayName();
            }
        }
        for (const auto& gr : setup.mixGroups) s << "|g" << gr.name;
        for (const auto& sd : setup.sends) s << "|s" << sd.name << (sd.chain.effects.empty() ? "#empty" : "") << ">" << sd.output;
        for (const auto& o : setup.outputs) s << "|o" << o.name << (o.monitor ? "m" : "") << o.left << "+" << o.right;
        s << "|mix" << shownMix << "|send" << shownSend;
        for (int n : openSounds) s << "|open" << n;
        return s;
    }

    void rebuild()
    {
        builtShape = shape();
        strips_.clear();
        groups.clear();
        const auto& setup = engine.getSetup();
        auto add = [this] (What w, int a, int b, int c, const String& title)
        {
            auto* s = strips_.emplace_back (std::make_unique<Strip> (*this, w, a, b, c, title)).get();
            strips.addAndMakeVisible (s);
        };
        /* A monitor mix on the faders: its own level, then every input, the backing
           track and the send effects as they are heard there. Nothing here moves the house. */
        if (shownMix >= (int) setup.outputs.size() || (shownMix > 0 && ! setup.outputs[(size_t) shownMix].monitor)) shownMix = 0;
        if (shownSend >= (int) setup.sends.size() || sendIsEmpty (setup, shownSend)) shownSend = -1;
        makeTabs();
        if (shownSend >= 0)
        {
            /* One send effect on the faders: its own level, then how much of every channel goes there. */
            builtShape = shape();
            Group g; g.title = tr ("{name} on each input", { { "name", setup.sends[(size_t) shownSend].name } }); g.first = 0;
            add (What::send, shownSend, 0, 0, tr ("{name} level", { { "name", setup.sends[(size_t) shownSend].name } }));
            for (const bool track : { false, true })
                for (int i = 0; i < (int) setup.inputs.size(); ++i)
                    if (setup.inputs[(size_t) i].isTrack() == track) add (What::toSend, shownSend, i, 0, setup.inputs[(size_t) i].name);
            g.count = (int) strips_.size();
            groups.push_back (g);
            sync();
            layoutStrips();
            resized();
            return;
        }
        if (shownMix > 0)
        {
            builtShape = shape();
            Group g; g.title = tr ("Monitor mix: {name}", { { "name", setup.outputs[(size_t) shownMix].name } }); g.first = 0;
            add (What::output, shownMix, 0, 1, tr ("Its level"));
            for (int i = 0; i < (int) setup.inputs.size(); ++i)
                if (! setup.inputs[(size_t) i].isTrack()) add (What::monitor, shownMix, i, 0, setup.inputs[(size_t) i].name);
            add (What::monitor, shownMix, Engine::monitorTrack, 0, tr ("Backing track"));
            for (int k = 0; k < (int) setup.sends.size(); ++k)
                if (! sendIsEmpty (setup, k)) add (What::monitor, shownMix, Engine::monitorSend (k), 0, setup.sends[(size_t) k].name);
            add (What::monitor, shownMix, Engine::monitorClick, 0, tr ("Click"));
            g.count = (int) strips_.size();
            groups.push_back (g);
            sync();
            layoutStrips();
            resized();
            return;
        }
        bool channelsOnly = false;      // the last group is a run of channels with their sounds put away
        auto addInput = [&] (int i)
        {
            const auto& in = setup.inputs[(size_t) i];
            const int p = in.currentProgram;
            if (p < 0 || p >= (int) in.programs.size()) return;
            const auto& prog = in.programs[(size_t) p];
            if (in.isTrack() && prog.slots.empty()) return;      // no song's MIDI file in play: nothing to mix
            // Channels stand together; one whose sound is open has its instruments beside it, under the sound's name
            const bool open = openSounds.count (i) > 0;
            if (! open && ! groups.empty() && channelsOnly) { add (What::channel, i, p, 0, in.name); ++groups.back().count; return; }
            channelsOnly = ! open;
            Group g;
            g.title = open ? in.name + (prog.name.isNotEmpty() ? ": " + prog.name : String()) : tr ("Inputs");
            g.first = (int) strips_.size();
            add (What::channel, i, p, 0, in.name);
            if (! open) { g.count = 1; groups.push_back (g); return; }
            if (in.isAudio()) add (What::trim, i, p, 0, tr ("Input level"));
            for (int k = 0; k < (int) prog.slots.size(); ++k)
                if (! prog.slots[(size_t) k].isInput()) add (What::instrument, i, p, k, prog.slots[(size_t) k].displayName());
            g.count = (int) strips_.size() - g.first;
            if (g.count > 0) groups.push_back (g);
        };
        // The players first; what plays the songs' MIDI files is nobody's input, and comes after them
        for (const bool track : { false, true })
            for (int i = 0; i < (int) setup.inputs.size(); ++i)
                if (setup.inputs[(size_t) i].isTrack() == track) addInput (i);
        if (! setup.mixGroups.empty())
        {
            Group g; g.title = tr ("Groups"); g.first = (int) strips_.size(); g.count = (int) setup.mixGroups.size();
            for (int k = 0; k < (int) setup.mixGroups.size(); ++k) add (What::group, k, 0, 0, setup.mixGroups[(size_t) k].name);
            groups.push_back (g);
        }
        {
            Group g; g.title = tr ("Click"); g.first = (int) strips_.size(); g.count = 1;
            add (What::click, 0, 0, 0, tr ("Click and count-in"));
            groups.push_back (g);
        }
        if (! setup.sends.empty())
        {
            Group g; g.title = tr ("Shared effects"); g.first = (int) strips_.size(); g.count = (int) setup.sends.size();
            for (int k = 0; k < (int) setup.sends.size(); ++k) add (What::send, k, 0, 0, setup.sends[(size_t) k].name);
            groups.push_back (g);
        }
        {
            Group g; g.title = tr ("Outputs"); g.first = (int) strips_.size(); g.count = (int) setup.outputs.size();
            for (int k = 0; k < (int) setup.outputs.size(); ++k) add (What::output, k, 0, 0, setup.outputs[(size_t) k].name);
            groups.push_back (g);
        }
        sync();
        resized();          // the Mix button may have come or gone
    }

    void layoutStrips (bool again = false)
    {
        const int gap = 14;
        const int h = jmax (200, viewport.getMaximumVisibleHeight());
        makePlan (h - 28);
        int x = 0;
        for (const auto& g : groups)
        {
            // Wide enough for the group's name: a lone strip under a long name is a wider strip.
            const bool withSends = g.count > 0 && strips_[(size_t) g.first]->what == What::channel && ! strips_[(size_t) g.first]->sendKnobs.empty();
            int w = jmax (withSends || plan.slotRows > 0 ? 110 : 88, (g.title.length() * 8 + 16 + g.count - 1) / jmax (1, g.count));
            // One mix, or one shared effect, is on its own here: its strips take the room there is, and their names are read in full
            if (groups.size() == 1) w = jmax (w, jmin (138, viewport.getMaximumVisibleWidth() / jmax (1, g.count)));
            for (int k = 0; k < g.count; ++k)
            {
                auto& s = *strips_[(size_t) (g.first + k)];
                const Rectangle<int> place (x, 28, w, h - 28);
                if (s.getBounds() == place) s.resized(); else s.setBounds (place);       // the plan may have changed where the size did not
                if (s.what == What::channel) nameSound (s);
                x += w;
            }
            x += gap;
        }
        strips.setSize (jmax (0, x - gap), h);
        // The scroll bar along the bottom may have come or gone with that: the strips again, to what is left
        if (! again && jmax (200, viewport.getMaximumVisibleHeight()) != h) { layoutStrips (true); return; }
        strips.repaint();
    }

    static void showCount (TextButton& b, int effects) { b.setButtonText (effects > 0 ? tr ("Effects ({n})...", { { "n", String (effects) } }) : tr ("Effects...")); }

    /** The faders and switches as things are now, leaving alone one being dragged. */
    void sync()
    {
        const auto& setup = engine.getSetup();
        recordInputs.setToggleState (setup.recordInputs, dontSendNotification);
        {
            // The song that is up may keep a mix of its own: offered on the house's faders only
            const int song = engine.currentSongIndex();
            const bool offer = shownMix == 0 && shownSend < 0 && song >= 0;
            songMix.setToggleState (engine.songHasOwnMix (song), dontSendNotification);
            if (offer != songMix.isVisible()) { songMix.setVisible (offer); resized(); }
            sayWhat();
        }
        {
            // Finding feedback: what rings now, as a button that cuts it; and the cuts made so far
            findFeedback.setToggleState (engine.isFindingFeedback(), dontSendNotification);
            const auto r = engine.ringing();
            const bool ring = r.input >= 0 && r.input < (int) setup.inputs.size();
            int cuts = 0;
            for (const auto& in : setup.inputs) cuts += (int) in.notches.size();
            if (ring) notchIt.setButtonText (tr ("{name} rings at {hz}: cut it", { { "name", setup.inputs[(size_t) r.input].name }, { "hz", hzText (r.hz) } }));
            notches.setButtonText (trn (cuts, "{n} cut...", "{n} cuts..."));
            const int so = setup.soloOutput;
            const bool elsewhere = so >= 0 && so < (int) setup.outputs.size();
            if (elsewhere) soloTo.setButtonText (tr ("Solo to: {name}", { { "name", setup.outputs[(size_t) so].name } }));
            bool changed = false;
            const auto want = [&changed] (Component& c, bool shown) { if (c.isVisible() != shown) { c.setVisible (shown); changed = true; } };
            want (recordInputs, setup.recordInputs);
            want (findFeedback, engine.isFindingFeedback());
            want (soloTo, elsewhere);
            want (clearSolo, engine.anySolo());
            want (notchIt, ring);
            want (notches, cuts > 0);
            if (changed) resized();
        }
        for (auto& s : strips_)
        {
            float dB = 0.0f;
            switch (s->what)
            {
                case What::channel:
                    if (s->a < (int) setup.inputs.size())
                    {
                        const auto& in = setup.inputs[(size_t) s->a];
                        dB = in.levelDb;
                        if (s->mute.getToggleState() != in.muted) { s->mute.setToggleState (in.muted, dontSendNotification); s->repaint(); }
                        s->solo.setToggleState (engine.isInputSolo (s->a), dontSendNotification);
                        if (! s->pan.isMouseButtonDown (true) && ! approximatelyEqual ((float) s->pan.getValue(), in.pan)) { s->pan.setValue (in.pan, dontSendNotification); s->repaint(); }
                        // Which groups it is in, by name
                        String names;
                        for (int k = 0; k < (int) setup.mixGroups.size(); ++k)
                            if ((in.groups >> k) & 1) names << (names.isEmpty() ? "" : ", ") << setup.mixGroups[(size_t) k].name;
                        s->groupsBtn.setButtonText (names.isEmpty() ? tr ("No group") : names);
                        if (s->groupsBtn.isVisible() != ! setup.mixGroups.empty()) { s->groupsBtn.setVisible (! setup.mixGroups.empty()); s->resized(); }
                        showCount (s->fxBtn, s->slots->count() + s->soundSlots->count());
                        nameSound (*s);
                        {
                            for (auto& bar : s->sendKnobs) bar->sync();
                            int used = 0;
                            for (int k : sendsWithEffect (setup)) used += in.channelSend (k).isUsed() ? 1 : 0;
                            s->sendsBtn.setButtonText (used > 0 ? tr ("Shared ({n})...", { { "n", String (used) } }) : s->sendKnobs.empty() ? tr ("+ Shared effect") : tr ("Shared..."));
                        }
                    }
                    break;
                case What::instrument:
                    dB = engine.slotGainDbNow (s->a, s->b, s->c);
                    s->on.setToggleState (engine.slotEnabledNow (s->a, s->b, s->c), dontSendNotification);
                    if (s->slots != nullptr) showCount (s->fxBtn, s->slots->count());
                    break;
                case What::trim:
                    if (s->a < (int) setup.inputs.size() && s->b < (int) setup.inputs[(size_t) s->a].programs.size())
                        dB = setup.inputs[(size_t) s->a].programs[(size_t) s->b].inputGainDb;
                    break;
                case What::group:
                    if (s->a < (int) setup.mixGroups.size())
                    {
                        const auto& gr = setup.mixGroups[(size_t) s->a];
                        dB = gr.levelDb;
                        if (s->mute.getToggleState() != gr.muted) { s->mute.setToggleState (gr.muted, dontSendNotification); s->repaint(); }
                        if (! s->name.isBeingEdited()) s->name.setText (gr.name, dontSendNotification);
                        if (const auto in = channelsInGroup (setup, s->a); in != s->members || s->more.getButtonText().isEmpty())
                        {
                            s->members = in;
                            s->more.setButtonText (in.isEmpty() ? tr ("Add inputs...") : tr ("Inputs..."));
                            s->repaint();
                        }
                    }
                    break;
                case What::click:  dB = setup.clickDb; break;
                case What::send:
                    if (s->a < (int) setup.sends.size())
                    {
                        dB = setup.sends[(size_t) s->a].returnDb;
                        showCount (s->fxBtn, (int) setup.sends[(size_t) s->a].chain.effects.size());
                        s->sayFrom();
                    }
                    break;
                case What::toSend:
                    if (s->b < (int) setup.inputs.size())
                    {
                        const auto cs = setup.inputs[(size_t) s->b].channelSend (s->a);
                        dB = cs.db;
                        s->more.setToggleState (cs.pre, dontSendNotification); s->sayFixed (cs.pre);
                    }
                    break;
                case What::output:
                    if (s->a < (int) setup.outputs.size())
                    {
                        dB = setup.outputs[(size_t) s->a].gainDb;
                        showCount (s->fxBtn, (int) setup.outputs[(size_t) s->a].chain.effects.size());
                    }
                    if (s->c == 1) s->more.setToggleState (engine.outputHearsHouse (s->a), dontSendNotification);
                    break;
                case What::monitor: dB = engine.getMonitorLevel (s->a, s->b); break;
            }
            if (! s->fader.isMouseButtonDown (true)) s->fader.setValue (dB, dontSendNotification);
        }
    }

    void setLevel (Strip& s, float dB)
    {
        switch (s.what)
        {
            case What::channel:    engine.setInputLevelDb (s.a, dB); break;
            case What::instrument: engine.setSlotGainDb (s.a, s.b, s.c, dB); break;
            case What::trim:       engine.setProgramInputGainDb (s.a, s.b, dB); break;
            case What::group:      engine.setMixGroupLevelDb (s.a, dB); break;
            case What::click:      engine.setClickDb (dB); break;
            case What::send:       engine.setSendReturnDb (s.a, dB); break;
            case What::output:     engine.setOutputGainDb (s.a, dB); break;
            case What::monitor:    engine.setMonitorLevel (s.a, s.b, dB); break;
            case What::toSend:     engine.setInputSendDb (s.b, s.a, dB); break;
        }
        owner.markDirty();
    }

    void setOn (Strip& s, bool on)
    {
        engine.setSlotEnabled (s.a, s.b, s.c, on);
        owner.markDirty();
    }

    void setMuted (Strip& s, bool muted)
    {
        if (s.what == What::channel) engine.setInputMuted (s.a, muted);
        else if (s.what == What::group) engine.setMixGroupMuted (s.a, muted);
        s.repaint();
        owner.markDirty();
    }

    /** What is needed now and then, out of the way until then. What is on stands beside the button. */
    void showTools()
    {
        PopupMenu m;
        m.addSubMenu (tr ("Solo to"), soloMenu());
        m.addItem (9001, tr ("Find feedback"), true, engine.isFindingFeedback());
        m.addItem (9002, tr ("Record each input too"), true, engine.getSetup().recordInputs);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&tools), [self = SafePointer<MixerComponent> (this)] (int r)
        {
            if (self == nullptr || r <= 0) return;
            if (r == 9001) self->engine.setFindFeedback (! self->engine.isFindingFeedback());
            else if (r == 9002) { self->engine.setRecordInputs (! self->engine.getSetup().recordInputs); self->owner.markDirty(); }
            else self->soloChosen (r);
            self->sync();
        });
    }

    /** Where solos are listened to. */
    void pickSoloOutput()
    {
        soloMenu().showMenuAsync (PopupMenu::Options().withTargetComponent (&soloTo), [self = SafePointer<MixerComponent> (this)] (int r)
        {
            if (self != nullptr && r > 0) { self->soloChosen (r); self->sync(); }
        });
    }
    void soloChosen (int r)
    {
        engine.setSoloOutput (r - 2);
        owner.markDirty();
    }
    PopupMenu soloMenu() const
    {
        const auto& setup = engine.getSetup();
        PopupMenu m;
        m.addSectionHeader (tr ("A soloed input is heard"));
        m.addItem (1, tr ("In the main mix: the other inputs go quiet"), true, setup.soloOutput < 0);
        for (int k = 1; k < (int) setup.outputs.size(); ++k)       // never the first output: that is the main mix
            m.addItem (2 + k, tr ("On {name} alone: the main mix is left as it was", { { "name", setup.outputs[(size_t) k].name } }), true, setup.soloOutput == k);
        if (setup.outputs.size() < 2) m.addItem (99, tr ("(add an output for your headphones in Options > Outputs to listen there)"), false);
        return m;
    }

    static String hzText (float hz) { return hz >= 1000.0f ? String (hz / 1000.0f, 2) + " kHz" : String (roundToInt (hz)) + " Hz"; }

    /** The cuts against feedback, each to take out again. */
    void showNotches()
    {
        const auto& setup = engine.getSetup();
        PopupMenu m;
        m.addSectionHeader (tr ("Take a cut out again"));
        for (int i = 0; i < (int) setup.inputs.size(); ++i)
            for (int k = 0; k < (int) setup.inputs[(size_t) i].notches.size(); ++k)
            {
                const auto& n = setup.inputs[(size_t) i].notches[(size_t) k];
                m.addItem (1 + i * 16 + k, setup.inputs[(size_t) i].name + ": " + hzText (n.hz) + ", " + String (roundToInt (n.db)) + " dB");
            }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&notches), [this] (int r)
        {
            if (r <= 0) return;
            engine.removeInputNotch ((r - 1) / 16, (r - 1) % 16);
            owner.markDirty();
        });
    }

    /** A channel's groups, ticked in a menu; the menu stays the engine's to change. */
    void pickGroups (Strip& s)
    {
        const auto& setup = engine.getSetup();
        if (s.a >= (int) setup.inputs.size()) return;
        PopupMenu m;
        const int mask = setup.inputs[(size_t) s.a].groups;
        for (int k = 0; k < (int) setup.mixGroups.size(); ++k)
            m.addItem (k + 1, setup.mixGroups[(size_t) k].name, true, ((mask >> k) & 1) != 0);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&s.groupsBtn), [this, input = s.a] (int r)
        {
            if (r <= 0 || input >= (int) engine.getSetup().inputs.size()) return;
            engine.setInputGroups (input, engine.getSetup().inputs[(size_t) input].groups ^ (1 << (r - 1)));
            owner.markDirty();
        });
    }

    /** Along the bottom: in a sentence, what the thing under the mouse is for. */
    void sayHelp()
    {
        String tip;
        auto* under = Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        if (under != nullptr && (under == this || isParentOf (under)))
            for (auto* c = under; c != nullptr && c != this && tip.isEmpty(); c = c->getParentComponent())
                if (auto* t = dynamic_cast<TooltipClient*> (c)) tip = t->getTooltip();
        // The first sentence; the rest is in the tooltip itself
        if (const int end = tip.indexOf (". "); end > 0) tip = tip.substring (0, end + 1);
        if (tip.isEmpty()) tip = tr ("Point at anything here to see what it does.");
        if (help.getText() != tip) help.setText (tip, dontSendNotification);
    }

    void timerCallback() override
    {
        if (ticks % 2 == 0) sayHelp();
        if (stale.exchange (false))
        {
            if (shape() != builtShape) rebuild(); else sync();
        }
        // An effect that finished loading, or was switched from its window or a pedal
        if (++ticks % 4 == 0)
        {
            bool more = false;
            for (auto& s : strips_) s->sayFrom();       // a sound's own send, which a pedal may switch
            for (auto& s : strips_)
                for (auto* list : { s->slots.get(), s->soundSlots.get() })
                    if (list != nullptr) { const int before = list->count(); list->sync(); more = more || list->count() != before; }
            if (more) { sync(); layoutStrips(); }
        }
        // A group's meter is the loudest of its channels, which already carry its fader
        float groupPeak[Setup::maxMixGroups] = {};
        const auto& inputs = engine.getSetup().inputs;
        for (auto& s : strips_)
        {
            float peak = 0.0f;
            switch (s->what)
            {
                case What::channel:
                    peak = engine.takeInputPeak (s->a);
                    if (s->a < (int) inputs.size())
                        for (int k = 0; k < Setup::maxMixGroups; ++k)
                            if ((inputs[(size_t) s->a].groups >> k) & 1) groupPeak[k] = jmax (groupPeak[k], peak);
                    break;
                case What::instrument: peak = engine.takeSlotPeak (s->a, s->b, s->c); break;
                case What::trim:       { const auto l = engine.getInputLevel (s->a); peak = jmax (l.left, l.right); break; }
                case What::send:       peak = engine.takeSendPeak (s->a); break;
                case What::output:     peak = engine.takeOutputPeak (s->a); break;
                case What::group:      peak = s->a < Setup::maxMixGroups ? groupPeak[s->a] : 0.0f; break;     // the channels come before the groups
                case What::monitor:     // an input as it reaches this mix: ahead of its fader, at its level here
                    if (s->b < 0) continue;
                    peak = engine.takeInputPrePeak (s->b) * Decibels::decibelsToGain (engine.getMonitorLevel (s->a, s->b), -59.9f);
                    break;
                case What::toSend:      // what the channel gives the effect: after its fader, or ahead of it
                    if (s->b < (int) inputs.size())
                    {
                        const auto cs = inputs[(size_t) s->b].channelSend (s->a);
                        const float pre = engine.takeInputPrePeak (s->b), post = engine.takeInputPeak (s->b);
                        peak = cs.isUsed() ? (cs.pre ? pre : post) * Decibels::decibelsToGain (cs.db, -59.9f) : 0.0f;
                    }
                    break;
                case What::click: continue;
            }
            s->meter (peak);
        }
    }

    // Anything that may have changed what is shown: looked at on the next tick, on the message thread.
    void setupChanged() override                       { stale = true; }
    void outputsChanged() override                     { stale = true; }
    void sendsChanged() override                       { stale = true; }
    void deskChanged() override                        { stale = true; }
    void programChanged (int, int) override            { stale = true; }
    void programContentChanged (int, int) override     { stale = true; }
    void slotLiveChanged (int, int, int) override      { stale = true; }

    Engine& engine;
    MainComponent& owner;
    Viewport viewport;
    Strips strips { *this };
    std::vector<std::unique_ptr<Strip>> strips_;
    std::vector<Group> groups;
    Label hint;
    void sayFill()
    {
        fillBtn.setButtonText (fills ? tr ("Back to the sounds") : tr ("Full size"));
        fillBtn.setTooltip (fills ? tr ("The mixer along the bottom again, with the inputs and sounds above it") : tr ("The mixer over the whole window: longer faders, and every effect on its input"));
        resized();
    }
    TextButton addMix { tr ("+ Add") }, fillBtn;
    bool fills = false;
    Label mixFor { {}, tr ("Mix for:") }, help;
    std::vector<View> views;
    std::vector<std::unique_ptr<TextButton>> tabs;
    std::set<int> openSounds;     // the inputs whose sound's instruments are shown beside their channel
    int ticks = 0;
    ToggleButton recordInputs { tr ("Record each input too") }, songMix { tr ("This song's own mix") };
    TextButton findFeedback { tr ("Find feedback") }, notchIt, notches, soloTo, clearSolo { tr ("Clear solos") };
    TextButton mixPick, backBtn, tools { tr ("More...") };
    int shownMix = 0;             // 0: the main mix; else the in-ear output whose mix the faders are
    int shownSend = -1;           // the send effect whose sends the faders are, else none
    String builtShape;
    std::atomic<bool> stale { false };
};

/** The mixer along the bottom of the main window, made when first shown. */
void MainComponent::showMixerPane (bool show)
{
    if (show && mixerPane == nullptr)
    {
        auto desk = std::make_unique<MixerComponent> (engine, *this);
        desk->canFill (settings.getBoolValue ("mixerFills", false), [this] (bool full) { settings.setValue ("mixerFills", full); resized(); });
        mixerPane = std::move (desk);
        addChildComponent (mixerPane.get());
    }
    if (mixerPane != nullptr) mixerPane->setVisible (show);
    settings.setValue ("showMixer", show);
    resized();
}

void MainComponent::showMidiMonitor()
{
    if (midiMonitorWindow != nullptr) { midiMonitorWindow->toFront (true); return; }
    midiMonitorWindow = perf::theme::launchDialog (new perf::MidiMonitorComponent (engine), tr ("MIDI monitor"), 860, 420);
}

void MainComponent::showMixer()
{
    if (mixerWindow != nullptr) { mixerWindow->toFront (true); return; }
    auto* content = new MixerComponent (engine, *this);
    int w = 1080, h = 660;
    if (const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())) { w = jmin (w, d->userArea.getWidth() - 40); h = jmin (h, d->userArea.getHeight() - 80); }
    content->setSize (w, h);
    mixerWindow = perf::theme::launchDialog (content, tr ("Mixer"), 0, 0);
}

void MainComponent::showSends (int select)
{
    auto* content = new SendsComponent (engine, *this, select);
    content->setSize (760, 460);
    perf::theme::launchDialog (content, tr ("Shared effects"), 0, 0);
}

int MainComponent::putOnSend (int into, const String& wasNamed, const String& title, const std::function<bool (int address)>& add)
{
    const auto& sends = engine.getSetup().sends;
    if (into >= 0 && (! sendIsEmpty (engine.getSetup(), into) || sends[(size_t) into].name != wasNamed))
    {
        showStatus (tr ("The shared effect this was for has changed or gone. Choose again."));
        return -1;
    }
    const int k = into >= 0 ? into : engine.addSend (title);
    if (k < 0) { showStatus (tr ("That is as many shared effects as there can be ({maxSends}).", { { "maxSends", String (Setup::maxSends) } })); return -1; }
    if (! add (Engine::sendAddress (k)) || sendIsEmpty (engine.getSetup(), k))
    {
        if (into < 0) engine.removeSend (k);         // no send without its effect
        return -1;
    }
    nameSendByEffect (engine, k, title);
    setAllWetOnceLoaded (k, (int) sends[(size_t) k].chain.effects.size() - 1, -1, -1);
    engine.sendsWereChanged();
    markDirty();
    return k;
}

int MainComponent::putOnSend (int into, const String& wasNamed, const PluginDescription& plugin)
{
    return putOnSend (into, wasNamed, sendTitle (plugin, engine.getSetup(), into), [this, &plugin] (int address)
    {
        String error;
        const bool ok = engine.addEffect (address, 0, -1, plugin, error);
        showStatus (ok ? tr ("Added effect {name}", { { "name", plugin.name } }) : tr ("Could not load {name}: {error}", { { "name", plugin.name }, { "error", error } }));
        return ok;
    });
}

void MainComponent::pickSendEffect (Component& under, int into, std::function<void (int)> made)
{
    const auto& setup = engine.getSetup();
    if (into < 0 && (int) setup.sends.size() >= Setup::maxSends)
    {
        showStatus (tr ("That is as many shared effects as there can be ({maxSends}).", { { "maxSends", String (Setup::maxSends) } }));
        return;
    }
    const String wasNamed = into >= 0 && into < (int) setup.sends.size() ? setup.sends[(size_t) into].name : String();
    Array<PluginDescription> effects;
    for (const auto& d : engine.getPluginHost().getKnownPlugins().getTypes()) if (! d.isInstrument) effects.add (d);
    constexpr int readyBase = 400000, findId = 399993;
    auto& icons = engine.getPluginHost().getIcons();
    PopupMenu menu;
    if (effects.isEmpty()) menu.addItem (-1, tr ("No effect plugins known yet: scan under Plugins..."), false);
    else
    {
        // The player's own plugins, and nothing put forward: which reverb it is, is theirs to say
        menu.addSectionHeader (tr ("Which effect is it for?"));
        menu.addItem (findId, tr ("Find an effect...  (type to search every effect plugin, and star your favorites)"));
    }
    const auto ready = EffectChains::installed (settingsFolder(), engine.getPluginHost());
    PopupMenu sets;
    for (const auto& kind : EffectChains::kinds())
    {
        PopupMenu sub;
        for (int i = 0; i < ready.size(); ++i)
            if (ready[i].kind == kind && ready[i].needs.isEmpty()) sub.addItem (readyBase + i, ready[i].name);
        if (sub.getNumItems() > 0) sets.addSubMenu (tr (kind), sub);
    }
    if (sets.getNumItems() > 0) menu.addSubMenu (tr ("Ready effects"), sets);
    if (! effects.isEmpty())
    {
        menu.addSeparator();
        addPluginsToMenu (menu, effects, icons, 1, favoriteSounds (settings, pluginFavorites));
    }
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&under),
                        [self = SafePointer<MainComponent> (this), effects, ready, into, wasNamed, made = std::move (made)] (int r)
    {
        if (self == nullptr || r <= 0) return;
        auto put = [self, into, wasNamed, made] (const PluginDescription& d)
        {
            if (self == nullptr) return;
            if (const int k = self->putOnSend (into, wasNamed, d); k >= 0 && made) made (k);
        };
        if (r == findId) { self->showPluginFinder (false, -1, -1, -1, put); return; }
        if (r >= readyBase && r < readyBase + ready.size())
        {
            const auto& set = ready[r - readyBase];
            const int k = self->putOnSend (into, wasNamed, set.name, [&] (int address) { self->addReadyEffects (address, 0, -1, set.file); return true; });
            if (k >= 0 && made) made (k);
            return;
        }
        if (r <= effects.size()) put (effects[r - 1]);
    });
}

void MainComponent::sendsChanged()
{
    markDirty();
    MessageManager::callAsync ([self = SafePointer<MainComponent> (this)] { if (self != nullptr) { self->slotsPanel->refresh(); if (self->mappingsPanel != nullptr) self->mappingsPanel->refresh(); } });
}

void MainComponent::showInputEffects (int input)
{
    const auto& inputs = engine.getSetup().inputs;
    if (input < 0 || input >= (int) inputs.size()) return;
    auto* content = new EffectsWindow (engine, *this, EffectsWindow::Of::input, input);
    perf::theme::launchDialog (content, tr ("{name}: effects", { { "name", inputs[(size_t) input].name } }), 0, 0);
}

void MainComponent::showSoundEffects (int input, int program, int slot)
{
    const auto* d = engine.programAt (input, program);
    if (d == nullptr || d->chainFor (slot) == nullptr) return;
    auto* content = new EffectsWindow (engine, *this, EffectsWindow::Of::sound, input, program, slot);
    perf::theme::launchDialog (content, tr ("{name}: effects", { { "name", soundTitle (*d, program, slot) } }), 0, 0);
}

void MainComponent::showOutputEffects (int output)
{
    const auto& outs = engine.getSetup().outputs;
    if (output < 0 || output >= (int) outs.size()) return;
    auto* content = new EffectsWindow (engine, *this, EffectsWindow::Of::output, output);
    perf::theme::launchDialog (content, tr ("{name}: effects", { { "name", outs[(size_t) output].name } }), 0, 0);
}

void MainComponent::showSendEffects (int send)
{
    const auto& sends = engine.getSetup().sends;
    if (send < 0 || send >= (int) sends.size()) return;
    auto* content = new EffectsWindow (engine, *this, EffectsWindow::Of::send, send);
    perf::theme::launchDialog (content, tr ("{name}: effects", { { "name", sends[(size_t) send].name } }), 0, 0);
}

void MainComponent::playInstrumentFromKeyboard (int slot)
{
    if (keyboardPanel != nullptr && keyboardPanel->isVisible()) keyboardPanel->playInstrument (slot);
}

void MainComponent::inputEffectsChanged (int)
{
    markDirty();
    MessageManager::callAsync ([self = SafePointer<MainComponent> (this)] { if (self != nullptr) self->inputsPanel->refresh(); });
}

void MainComponent::outputsChanged()
{
    markDirty();
    MessageManager::callAsync ([self = SafePointer<MainComponent> (this)]
    {
        if (self == nullptr) return;
        self->inputsPanel->refresh();
        if (self->slotsPanel != nullptr) self->slotsPanel->refresh();     // the instruments' TO OUTPUT shows with a second output
    });
}

//==============================================================================
void MainComponent::showAudioSettings()
{
    auto* content = new AudioSettingsComponent (engine, settings, [this] (const String& s) { showStatus (s); });
    // ALSA shows less (no sound-system buffer, no computer volume): a shorter window, not the same one half empty.
    content->setSize (640, engine.getDeviceManager().getCurrentAudioDeviceType() == "ALSA" ? 616 : 798);
    perf::theme::launchDialog (content, tr ("Audio settings"), 0, 0);
}

/** Ask which wifi adapter should serve the hotspot, and remember the answer.

    Asked once per machine, because the answer is a property of the hardware and
    never changes: a laptop with one radio has one honest option, a laptop with a
    spare USB adapter has an obviously better one. We only ask when there is a
    real choice to make; with a single candidate there is nothing to ask about.

    `done (true)` means we have a usable configuration saved. */
void MainComponent::chooseHotspotAdapter (std::function<void (bool)> done)
{
    auto cfg = Hotspot::load (settings);

    auto list = Hotspot::adapters();
    Array<Hotspot::Adapter> usable;
    for (auto& a : list) if (a.supportsAccessPoint) usable.add (a);

    if (usable.isEmpty())
    {
        auto why = list.isEmpty()
            ? String (tr ("No wifi adapter was found, so this computer cannot serve its own network."))
            : String (tr ("This computer's wifi adapter cannot act as an access point. A USB wifi "
                      "adapter is the usual fix; most cost very little and work without drivers."));
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("Cannot create a wifi network"), why, tr ("OK"));
        done (false);
        return;
    }

    // Already answered, and the adapter is still present: nothing to ask.
    for (auto& a : usable)
        if (a.interfaceName == cfg.interfaceName)
            { done (true); return; }

    if (usable.size() == 1)
    {
        cfg.interfaceName = usable[0].interfaceName;
        Hotspot::save (settings, cfg);
        done (true);
        return;
    }

    // A real choice. Spell out the consequence rather than the hardware, since
    // "this one will drop your internet" is the part that matters.
    auto* w = new AlertWindow (tr ("Which wifi adapter should serve the network?"),
                              tr ("Tablets will join a wifi network created by this computer."),
                              MessageBoxIconType::NoIcon);
    StringArray choices;
    for (auto& a : usable)
        choices.add (a.description + (a.inUseAsClient ? tr ("  (in use: this computer would leave its current network)")
                                                     : tr ("  (free)")));
    w->addComboBox ("adapter", choices, tr ("Adapter"));
    if (auto* box = w->getComboBoxComponent ("adapter")) box->setSelectedItemIndex (0);

    w->addTextEditor ("network", cfg.networkName, tr ("Network name"));
    w->addTextEditor ("password", cfg.password, tr ("Password"));
    perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
    w->addButton (tr ("Use this adapter"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));

    w->enterModalState (true, ModalCallbackFunction::create (
        [this, w, usable, cfg, done] (int result) mutable
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (result == 0) { done (false); return; }

            const auto idx = w->getComboBoxComponent ("adapter")->getSelectedItemIndex();
            cfg.interfaceName = usable[jlimit (0, usable.size() - 1, idx)].interfaceName;
            cfg.networkName   = w->getTextEditorContents ("network").trim();
            cfg.password      = w->getTextEditorContents ("password").trim();

            if (cfg.networkName.isEmpty()) cfg.networkName = tr ("StageRig");
            if (cfg.password.length() < 8)
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Password too short"),
                                                  tr ("Wifi passwords must be at least 8 characters."), tr ("OK"));
                done (false);
                return;
            }
            Hotspot::save (settings, cfg);
            done (true);
        }), false);
}

/** Bring up our own network, then show the tablet dialog against it. */
void MainComponent::startHotspot()
{
    chooseHotspotAdapter ([this] (bool ok)
    {
        if (! ok) return;

        const auto cfg = Hotspot::load (settings);
        showStatus (tr ("Starting the wifi network..."));

        if (const auto err = Hotspot::start (cfg); err.isNotEmpty())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Wifi network"), err, tr ("OK"));
            showStatus (tr ("The wifi network did not start."));
            return;
        }
        showStatus (tr ("Wifi network \"{networkName}\" is on. Its password: {password}  (also in the Tablets window)", { { "networkName", cfg.networkName }, { "password", cfg.password } }));
        refreshTablets();
    });
}

/* Just the server, no dialog. At startup we want the previous session's choice
   honoured quietly; a dialog appearing on its own every launch would be an
   interruption, not a help. */
/** What the tablets' server asks of this window. */
void MainComponent::wireRemote()
{
    {
        remote->setHub (surfaceHub.get());
        remote->onEdited = [this] { markDirty(); };       // a knob or a scene changed on the stand: unsaved, and the autosave takes it
        /* The setup's file, from the stand. The tablet names a setup, never a
           path: it saves and opens beside the open one (the home folder for a
           setup never saved), among the files listed to it. */
        auto setupsHere = [this]
        {
            Array<File> files;
            for (const auto& f : setupsFolder().findChildFiles (File::findFiles, false, "*.stagerig.json;*.performer.json"))
                if (f != getAutosaveFile()) files.add (f);
            files.sort();
            return files;
        };
        /* A plugin's sounds, from the stand: the same list Sounds... shows, for
           the instrument on that keyboard's current program. */
        remote->onSoundList = [this] (int input, int slot)
        {
            DynamicObject::Ptr o (new DynamicObject());
            const auto& inputs = engine.getSetup().inputs;
            if (input < 0 || input >= (int) inputs.size()) return var (o.get());
            const int program = inputs[(size_t) input].currentProgram;
            const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
            if (slot < 0 || slot >= (int) slots.size() || ! (slots[(size_t) slot].isPlugin() || slots[(size_t) slot].isGm())) return var (o.get());
            const auto& sd = slots[(size_t) slot];
            const auto gmNow = gmSlotSoundName (sd);
            o->setProperty ("plugin", sd.isGm() ? tr ("General MIDI player") : sd.plugin.name);
            // What it plays now: a sampler with no kept sound chosen is playing its instrument.
            o->setProperty ("current", sd.isGm() ? gmNow.substring (0, 1).toUpperCase() + gmNow.substring (1)
                                                 : sd.soundName.isNotEmpty() ? sd.soundName : sd.plugin.name);
            o->setProperty ("program", program);
            Array<var> list;
            // As on the computer's Presets...: Hide INIT leaves out blank presets. Choosing below asks for the same list.
            auto choices = soundChoicesFor (input, program, slot);
            if (settings.getBoolValue ("hideInitPresets", false)) choices = withoutBlankPresets (std::move (choices));
            const auto favorites = favoriteSounds (settings, sd.plugin);     // the stars, as on the computer
            for (const auto& c : choices)
            {
                DynamicObject::Ptr e (new DynamicObject());
                e->setProperty ("name", c.name);
                if (favorites.contains (favoriteKey (c))) e->setProperty ("favorite", true);
                e->setProperty ("detail", c.detail);
                Array<var> group;
                for (const auto& g : shownGroups (c)) group.add (g);
                e->setProperty ("group", group);
                list.add (var (e.get()));
            }
            o->setProperty ("sounds", list);
            return var (o.get());
        };
        remote->onSoundChoose = [this] (int input, int program, int slot, int index, const String& name) -> String
        {
            const auto& inputs = engine.getSetup().inputs;
            // A tap that arrives after the program changed belongs to the old one.
            if (input < 0 || input >= (int) inputs.size() || inputs[(size_t) input].currentProgram != program) return tr ("The program changed: open Sounds again.");
            auto all = soundChoicesFor (input, program, slot);
            if (settings.getBoolValue ("hideInitPresets", false)) all = withoutBlankPresets (std::move (all));
            const SoundChoice* pick = index >= 0 && index < (int) all.size() && all[(size_t) index].name == name ? &all[(size_t) index] : nullptr;
            if (pick == nullptr) for (const auto& c : all) if (c.name == name) { pick = &c; break; }
            if (pick == nullptr) return tr ("{name} is not in the list any more.", { { "name", name } });
            return giveSound (input, program, slot, *pick, {}, {});
        };
        /* A star set (or taken off) on the stand: the same favorites as Presets... on the computer. */
        remote->onSoundFavorite = [this] (int input, int program, int slot, int index, const String& name, bool on) -> String
        {
            const auto& inputs = engine.getSetup().inputs;
            // As choosing: a tap that arrives after the program changed belongs to the old one.
            if (input < 0 || input >= (int) inputs.size() || inputs[(size_t) input].currentProgram != program) return tr ("The program changed: open Sounds again.");
            const auto& slots = inputs[(size_t) input].programs[(size_t) program].slots;
            if (slot < 0 || slot >= (int) slots.size()) return tr ("The program changed: open Sounds again.");
            auto all = soundChoicesFor (input, program, slot);
            if (settings.getBoolValue ("hideInitPresets", false)) all = withoutBlankPresets (std::move (all));
            const SoundChoice* pick = index >= 0 && index < (int) all.size() && all[(size_t) index].name == name ? &all[(size_t) index] : nullptr;
            if (pick == nullptr) for (const auto& c : all) if (c.name == name) { pick = &c; break; }
            if (pick == nullptr) return tr ("{name} is not in the list any more.", { { "name", name } });
            setFavoriteSound (settings, slots[(size_t) slot].plugin, *pick, on);
            return {};
        };
        remote->onSetupName = [this] { return currentFile != File() ? setupNameOf (currentFile) : String(); };
        remote->onSetupList = [this, setupsHere]
        {
            DynamicObject::Ptr o (new DynamicObject());
            o->setProperty ("name", currentFile != File() ? setupNameOf (currentFile) : String());
            Array<var> list;
            for (const auto& f : setupsHere())
            {
                DynamicObject::Ptr e (new DynamicObject());
                e->setProperty ("name", setupNameOf (f));
                e->setProperty ("when", f.getLastModificationTime().formatted ("%e %b %Y").trim());
                e->setProperty ("current", f == currentFile);
                list.add (var (e.get()));
            }
            o->setProperty ("files", list);
            return var (o.get());
        };
        remote->onSetupSave = [this] (const String& asked, bool over) -> String
        {
            File f = currentFile;
            if (asked.isNotEmpty())
            {
                auto name = File::createLegalFileName (asked).trim();
                if (name.endsWithIgnoreCase (".stagerig.json")) name = name.dropLastCharacters (14).trim();
                if (name.isEmpty() || name.startsWithChar ('.')) return tr ("That name cannot be used for a file. Try another.");
                f = setupsFolder().getChildFile (name + ".stagerig.json");
                if (f.existsAsFile() && f != currentFile && ! over) return "exists";
            }
            else if (f == File()) return "name";
            if (newerFile && f == currentFile && ! overwriteWarned)
                return tr ("This setup was saved by a newer StageRig, and saving over it would lose what this version did not load. Use Save as... to keep both.");
            if (f == currentFile ? writeSetupFile (f) : saveSetupTo (f))
            {
                if (f == currentFile) showStatus (tr ("Saved {fileName} (from the tablet)", { { "fileName", f.getFileName() } }));
                return {};
            }
            return statusText.isNotEmpty() ? statusText : String (tr ("The setup could not be saved."));
        };
        remote->onSetupOpen = [this, setupsHere] (const String& asked) -> String
        {
            if (unnamedWork()) return tr ("The setup on the computer has never been saved. Save it under a name first (Save as, here or there).");
            for (const auto& f : setupsHere())
                if (setupNameOf (f) == asked)
                    return loadSetupFile (f) ? String() : (statusText.isNotEmpty() ? statusText : tr ("{asked} could not be opened.", { { "asked", asked } }));
            return tr ("{asked} is not there any more.", { { "asked", asked } });
        };
    }
}

bool MainComponent::startRemote()
{
    if (remote == nullptr)
    {
        remote = std::make_unique<RemoteServer> (engine, settings);
        wireRemote();
    }
    const int port = settings.getIntValue ("remotePort", 7777);

    if (! remote->start (port))
    {
        remoteBtn.setToggleState (false, dontSendNotification);
        settings.setValue ("remoteOn", false);
        showStatus (tr ("Could not listen on port {port} — is another copy of StageRig running?", { { "port", String (port) } }));
        return false;
    }

    settings.setValue ("remotePort", port);
    settings.setValue ("remoteOn", true);
    settings.saveIfNeeded();
    remoteBtn.setToggleState (true, dontSendNotification);     // lit while it is on
    return true;
}

void MainComponent::updateTempoLabel()
{
    const int st = engine.getTranspose();
    // The dot as UTF-8, said to be so: a plain string literal is read as Latin-1, and showed "Â·".
    const String linkText = engine.isLinkEnabled() ? tr ("   Link{linkPeers}", { { "linkPeers", (engine.getLinkPeers() > 0 ? String::fromUTF8 (" \xc2\xb7 ") + String (engine.getLinkPeers()) : String()) } }) : String();
    // Following a device's MIDI clock: said while it ticks, and that it is waited for while it does not.
    const String clockText = engine.getClockFrom().name.isEmpty() ? String() : engine.isClockArriving() ? "   " + tr ("Clock") : "   " + tr ("No clock");
    shownClockArriving = engine.isClockArriving();
    if (const int tag = engine.getClockFrom().name.isEmpty() ? 0 : shownClockArriving ? 1 : 2; tag != shownClockTag) { shownClockTag = tag; resized(); }
    tempoLabel.setText (tr ("{tempoBpm} bpm{st}{linkText}{clockText}", { { "tempoBpm", String (engine.getTempoBpm(), 1) }, { "st", (st != 0 ? tr ("   {st}{st2} st", { { "st", String (st > 0 ? "+" : "") }, { "st2", String (st) } }) : String()) }, { "linkText", linkText }, { "clockText", clockText } }), dontSendNotification);
    tempoLabel.setTooltip (st != 0 ? (st > 0 ? trn (st, "The tempo, and the song's transpose: the keyboards play {n} semitone up", "The tempo, and the song's transpose: the keyboards play {n} semitones up")
                                             : trn (-st, "The tempo, and the song's transpose: the keyboards play {n} semitone down", "The tempo, and the song's transpose: the keyboards play {n} semitones down"))
                                   : tr ("The tempo. Tap it, or set it on the song."));
    if (clockText.isNotEmpty())
        tempoLabel.setTooltip (shownClockArriving ? tr ("The tempo, taken from {name}'s MIDI clock while it runs.", { { "name", engine.getClockFrom().name } })
                                                  : tr ("The tempo. {name} is followed, but its clock is not arriving: start it, or switch on its clock output.", { { "name", engine.getClockFrom().name } }));
}

/** Choosing what taps the tempo. Behind a right-click because it is set up
    once and then left alone: on stage you tap, or type into the readout. */
void MainComponent::showTempoMenu()
{
    PopupMenu m;
    /* No "Type a tempo..." here any more: the readout itself is the text box,
       which is one click instead of three. */
    const int tapCC = engine.getTapTempoCC();
    m.addSectionHeader (tapCC > 0 ? tr ("Tap from a pedal: CC {tapCC}", { { "tapCC", String (tapCC) } }) : String (tr ("Tap from a pedal")));
    // Taught where every pedal is, by pressing it; typing the number is for a pedal that is not to hand.
    m.addItem (5, tr ("Pedals and buttons  (the Controls panel)"));
    m.addItem (2, tr ("Type a controller number..."));

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (tapButton), [this] (int choice)
    {
        if (choice == 2)
        {
            auto* w = new AlertWindow (tr ("Tap tempo"),
                                       tr ("Which controller taps the tempo? A pedal usually sends "
                                       "CC 64 (sustain) or CC 80.\n\nIt works on any input and in any "
                                       "sound, and only the press counts."),
                                       MessageBoxIconType::NoIcon);
            w->addTextEditor ("cc", String (jmax (1, engine.getTapTempoCC())), tr ("Controller number (CC)"));
            perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
            w->addButton (tr ("Use it"), 1, KeyPress (KeyPress::returnKey));
            w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r)
            {
                std::unique_ptr<AlertWindow> owned (w);
                if (r == 0) return;
                const int cc = w->getTextEditorContents ("cc").getIntValue();
                if (cc < 1 || cc > 127) { showStatus (tr ("A controller number is 1 to 127.")); return; }
                engine.setTapTempoCC (cc);
                showStatus (tr ("CC {cc} now taps the tempo.", { { "cc", String (cc) } }));
                markDirty();
            }), false);
        }
        else if (choice == 5) showPedals();
    });
}

bool MainComponent::tabletControlOn() const { return remote != nullptr && remote->isRunning(); }

/** Tablet control on or off, from the Tablets window. */
void MainComponent::setTabletControl (bool on)
{
    if (on)
    {
        if (startRemote())
        {
            showStatus (tr ("Tablet control on: {url}  code {token}", { { "url", remote->getUrl() }, { "token", remote->getToken() } }));
            /* A blocked port looks exactly like a broken app from the tablet's side: the
               address is right, the server is listening, and the desktop can load the
               page because local traffic never passes the firewall. Say so here rather
               than leaving someone to discover it at a gig. */
            if (const auto warn = Hotspot::firewallWarning (remote->getPort()); warn.isNotEmpty())
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Tablets"), warn, tr ("OK"));
        }
    }
    else
    {
        if (remote != nullptr) remote->stop();
        settings.setValue ("remoteOn", false);
        settings.saveIfNeeded();
        showStatus (tr ("Tablet control off."));
    }
    remoteBtn.setToggleState (tabletControlOn(), dontSendNotification);
    refreshTablets();
}

// Two steps, big type: read off a screen at arm's length while standing up.
struct TabletJoinView : public Component
{
    TabletJoinView (String u, String c, String net)
        : url (std::move (u)), code (std::move (c)), network (std::move (net)),
          qr (QrCode::encode (url)) {}
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().reduced (18);
        g.fillAll (bgDark);

        // Point a camera at this and skip the typing entirely.
        if (qr.isValid())
        {
            auto box = r.removeFromRight (128);
            qr.draw (g, box.removeFromTop (128), Colours::black, Colours::white);
            g.setColour (textDim);
            g.setFont (FontOptions (11.5f));
            g.drawFittedText (tr ("or scan this"), box.removeFromTop (18), Justification::centred, 1);
            r.removeFromRight (14);
        }

        g.setColour (textDim);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawFittedText (tr ("1.  OPEN THIS ON YOUR TABLET"), r.removeFromTop (20), Justification::centredLeft, 1);
        g.setColour (Colours::white);
        g.setFont (FontOptions (20.0f, Font::bold));
        g.drawFittedText (url, r.removeFromTop (34), Justification::centredLeft, 1);

        r.removeFromTop (18);
        g.setColour (textDim);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawFittedText (tr ("2.  ENTER THIS CODE"), r.removeFromTop (20), Justification::centredLeft, 1);
        auto codeBox = r.removeFromTop (74);
        g.setColour (bgPane);
        g.fillRoundedRectangle (codeBox.toFloat(), 8.0f);
        g.setColour (accent);
        g.setFont (FontOptions (48.0f, Font::bold));
        g.drawFittedText (code, codeBox, Justification::centred, 1);

        r.removeFromTop (14);
        g.setColour (textDim);
        g.setFont (FontOptions (12.5f));

        const auto note = network.isNotEmpty()
            ? tr ("The tablet must join this computer's wifi network, {network}. It remembers the code, and the code does not change when StageRig restarts, so \"Add to Home Screen\" gives you a one-tap sound selector.\n\nAnyone on that network who has the code can change your sounds.", { { "network", network } })
            : tr ("The tablet must be on the same wifi as this computer. It remembers the code, "
              "and the code does not change when StageRig restarts, so \"Add to Home Screen\" "
              "gives you a one-tap sound selector.\n\n"
              "No wifi at the venue? Use \"Create a wifi network\" below and the tablet joins this "
              "computer directly.");
        g.drawFittedText (note, r.removeFromBottom (r.getHeight() - 4), Justification::topLeft, 7);
    }
    String url, code, network;
    QrCode qr;
};


/** The Tablets window: everything about the tablets in one place. Tablet
    control on or off and how a tablet joins, the wifi network, whether a tablet
    may edit, and the bookmarks every tablet shows -- those are the setup's, so
    they can be made before any tablet is on, and are saved as they are typed. */
struct TabletsPanel : public Component, private Engine::Listener
{
    explicit TabletsPanel (MainComponent& o) : owner (o)
    {
        onBtn.setColour (ToggleButton::textColourId, Colours::white);
        onBtn.setColour (ToggleButton::tickColourId, accent);
        onBtn.setTooltip (tr ("Play StageRig from tablets and phones on the same wifi: songs, sounds, charts, the mixer"));
        onBtn.onClick = [this] { owner.setTabletControl (onBtn.getToggleState()); };
        addAndMakeVisible (onBtn);

        offNote.setText (tr ("Turn it on to play StageRig from tablets and phones on the same wifi: the set list, "
                         "each keyboard's sounds, charts, the mixer. Its address and code show here."), dontSendNotification);
        offNote.setColour (Label::textColourId, textDim);
        offNote.setJustificationType (Justification::topLeft);
        addChildComponent (offNote);

        hotspotBtn.onClick = [this]
        {
            hotspotBtn.setEnabled (false);
            hotspotBtn.setButtonText (tr ("One moment..."));
            // After a repaint: starting or stopping a network takes a moment, and a frozen button reads as a crash.
            MessageManager::callAsync ([safe = Component::SafePointer<TabletsPanel> (this)]
            {
                if (safe == nullptr) return;
                auto& owner = safe->owner;
                if (Hotspot::state().active)
                {
                    if (const auto err = Hotspot::stop(); err.isNotEmpty()) owner.showStatus (err);
                    else owner.showStatus (tr ("The wifi network is off."));
                    owner.refreshTablets();
                }
                else owner.startHotspot();           // refreshes the window itself once the network is up
                if (safe != nullptr) safe->refresh();
            });
        };
        if (Hotspot::available()) addAndMakeVisible (hotspotBtn);

        /* What the tablet may change: the show, always; the set lists, parts and
           bookmarks only when allowed, so a gig cannot be rearranged by an elbow
           on a tablet left unlocked on a stand. */
        editBtn.setColour (ToggleButton::textColourId, Colours::white);
        editBtn.setColour (ToggleButton::tickColourId, accent);
        editBtn.setTooltip (tr ("Off: the tablets still pick songs, sounds, keys and parts, but cannot change set lists, parts or bookmarks"));
        editBtn.onClick = [this]
        {
            owner.settings.setValue ("remoteEditing", editBtn.getToggleState());
            owner.settings.saveIfNeeded();
            if (owner.remote != nullptr) owner.remote->touch();     // every tablet redraws with Edit shown or gone
        };
        addAndMakeVisible (editBtn);

        marksHead.setText (tr ("BOOKMARKS"), dontSendNotification);
        marksHead.setFont (FontOptions (13.0f, Font::bold));
        marksHead.setColour (Label::textColourId, textDim);
        addAndMakeVisible (marksHead);
        // What a bookmark is, a click away rather than a paragraph always in the way.
        marksHelp.setTooltip (tr ("What bookmarks are"));
        marksHelp.onClick = [this]
        {
            auto text = std::make_unique<Label>();
            text->setText (tr (
                "A bookmark puts another web page one tap away on every tablet: usually the mixer's page, "
                "where each player sets their own monitor mix in the middle of a song.\n\n"
                "On the tablet, each bookmark is a button beside the setup's name. A tap opens the page over "
                "StageRig; {back} above it, or the tablet's back gesture, comes back to the same song "
                "and the same place in the chart.\n\n"
                "Type the address as the browser shows it, such as http://10.10.1.1. Tick \"Its own tab\" for a "
                "page that stays blank over StageRig.\n\n"
                "Bookmarks are saved with the setup, so every tablet has them.",
                { { "back", String::fromUTF8 ("\xe2\x97\x80 StageRig") } }), dontSendNotification);
            text->setJustificationType (Justification::topLeft);
            text->setColour (Label::textColourId, Colours::white);
            text->setBorderSize ({ 10, 12, 10, 12 });
            text->setSize (400, 230);
            CallOutBox::launchAsynchronously (std::move (text), marksHelp.getScreenBounds(), nullptr);
        };
        addAndMakeVisible (marksHelp);
        for (const String& h : { tr ("Name"), tr ("Address"), tr ("Its own tab") })
        {
            auto* l = heads.add (new Label ({}, h));
            l->setColour (Label::textColourId, textDim);
            l->setFont (FontOptions (12.0f, Font::bold));
            addAndMakeVisible (l);
        }
        addBtn.onClick = [this]
        {
            if ((int) rows.size() >= Setup::maxBookmarks) return;
            addRow ({});
            layout();
            rows.back().name->grabKeyboardFocus();
        };
        addAndMakeVisible (addBtn);
        marksNote.setColour (Label::textColourId, amber);
        addAndMakeVisible (marksNote);

        owner.engine.addListener (this);
        loadMarks();
        refresh();
    }
    ~TabletsPanel() override { owner.engine.removeListener (this); }

    /** On or off, the address and code, the network: as they are now. */
    void refresh()
    {
        const bool on = owner.tabletControlOn();
        onBtn.setToggleState (on, dontSendNotification);
        onBtn.setButtonText (on ? tr ("Tablet control is on") : tr ("Tablet control is off"));
        offNote.setVisible (! on);
        const auto hs = Hotspot::state();
        hotspotBtn.setEnabled (true);
        hotspotBtn.setButtonText (hs.active ? tr ("Stop the wifi network") : tr ("Create a wifi network"));
        editBtn.setToggleState (owner.settings.getBoolValue ("remoteEditing", true), dontSendNotification);
        join.reset();
        if (on)
        {
            /* The network's password with its name: on a computer with one wifi adapter
               nothing was asked, the password was made up, and this is the only place
               a player can read it to type into the tablet. */
            const auto wifiPassword = owner.settings.getValue ("hotspotPassword");
            join = std::make_unique<TabletJoinView> (owner.remote->getUrl(), owner.remote->getToken(),
                       hs.active ? "\"" + hs.networkName + "\"" + (wifiPassword.isNotEmpty() ? " (" + tr ("password: {password}", { { "password", wifiPassword } }) + ")" : String()) : String());
            addAndMakeVisible (*join);
        }
        layout();
    }

private:
    struct Row
    {
        std::unique_ptr<TextEditor> name, url;
        std::unique_ptr<ToggleButton> tab;
        std::unique_ptr<TextButton> remove;
    };

    void addRow (const Setup::Bookmark& b)
    {
        Row r;
        r.name = std::make_unique<TextEditor>();
        r.name->setText (b.name, false);
        r.name->setTextToShowWhenEmpty (tr ("My in-ears"), textDim);
        r.url = std::make_unique<TextEditor>();
        r.url->setText (b.url, false);
        r.url->setTextToShowWhenEmpty ("http://10.10.1.1", textDim);
        for (auto* t : { r.name.get(), r.url.get() })
        {
            // Saved as it is typed: when the box is left, or Return pressed.
            t->onFocusLost = [this] { commit(); };
            t->onReturnKey = [this] { commit(); };
        }
        r.tab = std::make_unique<ToggleButton>();
        r.tab->setToggleState (b.ownTab, dontSendNotification);
        r.tab->setTooltip (tr ("Opened in a tab of its own, for a page that stays blank over StageRig"));
        r.tab->onClick = [this] { commit(); };
        r.remove = std::make_unique<TextButton> (tr ("Remove"));
        auto* raw = r.remove.get();
        r.remove->onClick = [this, raw]
        {
            // After the click: the button is one of the things removed.
            MessageManager::callAsync ([safe = Component::SafePointer<TabletsPanel> (this), raw]
            {
                if (safe == nullptr) return;
                auto& rs = safe->rows;
                for (size_t i = 0; i < rs.size(); ++i)
                    if (rs[i].remove.get() == raw) { rs.erase (rs.begin() + (long) i); break; }
                safe->commit();
                safe->layout();
            });
        };
        for (Component* c : { (Component*) r.name.get(), (Component*) r.url.get(), (Component*) r.tab.get(), (Component*) r.remove.get() })
            addAndMakeVisible (c);
        rows.push_back (std::move (r));
    }

    /** The rows, from the setup: when the window opens, and when the bookmarks
        change elsewhere (a tablet, another setup opened) while none is being typed in. */
    void loadMarks()
    {
        rows.clear();
        for (const auto& b : owner.engine.getSetup().bookmarks) addRow (b);
        marksNote.setText ({}, dontSendNotification);
    }

    /** The rows into the setup, every tablet seeing them at once. A row with no
        address is one being filled in; one that is not a web page is held back,
        said, and the rest kept. */
    void commit()
    {
        std::vector<Setup::Bookmark> list;
        String wrong;
        for (auto& row : rows)
        {
            const auto typed = row.url->getText().trim();
            const bool bad = typed.isNotEmpty() && Setup::cleanBookmarkUrl (typed).isEmpty();
            row.url->setColour (TextEditor::outlineColourId, bad ? Colours::red : findColour (TextEditor::outlineColourId));
            row.url->repaint();
            if (typed.isEmpty()) continue;
            if (bad) { if (wrong.isEmpty()) wrong = tr ("\"{typed}\" is not a web page's address. Type it as the browser shows it, such as http://10.10.1.1", { { "typed", typed } }); continue; }
            list.push_back ({ row.name->getText(), typed, row.tab->getToggleState() });
        }
        marksNote.setText (wrong, dontSendNotification);
        if (! same (list, owner.engine.getSetup().bookmarks))
            owner.engine.setBookmarks (list);
    }

    static bool same (const std::vector<Setup::Bookmark>& a, const std::vector<Setup::Bookmark>& b)
    {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].name.trim() != b[i].name || Setup::cleanBookmarkUrl (a[i].url) != b[i].url || a[i].ownTab != b[i].ownTab) return false;
        return true;
    }

    // Engine::Listener: the setup changed -- maybe the bookmarks, from a tablet or another setup opened.
    void setupChanged() override
    {
        for (auto& row : rows)
            if (row.name->hasKeyboardFocus (false) || row.url->hasKeyboardFocus (false)) return;   // not under someone's typing
        std::vector<Setup::Bookmark> shown;
        for (auto& row : rows)
            if (row.url->getText().trim().isNotEmpty()) shown.push_back ({ row.name->getText(), row.url->getText().trim(), row.tab->getToggleState() });
        if (same (shown, owner.engine.getSetup().bookmarks)) return;
        loadMarks();
        layout();
    }

    void layout()
    {
        addBtn.setEnabled ((int) rows.size() < Setup::maxBookmarks);
        int h = 16 + 32 + (owner.tabletControlOn() ? 300 : 56) + 8;
        if (hotspotBtn.isVisible()) h += 38;
        for (auto* l : heads) l->setVisible (! rows.empty());      // no column titles over no rows
        h += 30 + 16 + 26 + (rows.empty() ? 0 : 22) + (int) rows.size() * 34 + 40 + 24 + 12;
        setSize (600, h);
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 16);
        onBtn.setBounds (r.removeFromTop (32));
        if (join != nullptr) join->setBounds (r.removeFromTop (300).withX (0).withWidth (getWidth()));
        else                 offNote.setBounds (r.removeFromTop (56));
        r.removeFromTop (8);
        if (hotspotBtn.isVisible()) { hotspotBtn.setBounds (r.removeFromTop (30)); r.removeFromTop (8); }
        editBtn.setBounds (r.removeFromTop (30));
        r.removeFromTop (16);
        {
            auto line = r.removeFromTop (26);
            marksHead.setBounds (line.removeFromLeft (96));
            marksHelp.setBounds (line.removeFromLeft (22).withSizeKeepingCentre (22, 22));
        }
        auto hd = rows.empty() ? Rectangle<int>() : r.removeFromTop (22);
        heads[0]->setBounds (hd.removeFromLeft (160));
        hd.removeFromLeft (8);
        hd.removeFromRight (88);
        heads[2]->setBounds (hd.removeFromRight (82));
        heads[1]->setBounds (hd);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (34).reduced (0, 3);
            row.name->setBounds (line.removeFromLeft (160));
            line.removeFromLeft (8);
            row.remove->setBounds (line.removeFromRight (80));
            line.removeFromRight (8);
            row.tab->setBounds (line.removeFromRight (82).withTrimmedLeft (28));
            row.url->setBounds (line);
        }
        r.removeFromTop (6);
        addBtn.setBounds (r.removeFromTop (30).removeFromLeft (160));
        marksNote.setBounds (r.removeFromTop (24));
    }

    void paint (Graphics& g) override { g.fillAll (bgDark); }

    MainComponent& owner;
    ToggleButton onBtn, editBtn { tr ("Allow editing from the tablet  (set lists, parts, bookmarks)") };
    Label offNote, marksHead, marksNote;
    TextButton hotspotBtn, addBtn { tr ("Add a bookmark") }, marksHelp { "?" };
    std::unique_ptr<TabletJoinView> join;
    OwnedArray<Label> heads;
    std::vector<Row> rows;
};

//==============================================================================
/* OSC control: started from the saved ports, so the toggle in Options and the
   start-up use the same numbers the window shows. */
String MainComponent::startOsc()
{
    if (osc == nullptr)
    {
        osc = std::make_unique<OscControl> (engine);
        osc->onEdited = [this] { markDirty(); };
    }
    const auto err = osc->start (settings.getIntValue ("oscPort", OscControl::defaultPort),
                                 settings.getIntValue ("oscReplyPort", OscControl::defaultReplyPort),
                                 settings.getValue ("oscReplyHost"));
    if (err.isNotEmpty()) osc.reset();
    return err;
}

/** Options, Audio and sync, OSC: on or off, the ports, where to send what is
    playing, and every address it takes, to copy into a controller's layout. */
class OscSettingsPanel : public Component
{
public:
    explicit OscSettingsPanel (MainComponent& m) : owner (m)
    {
        auto& s = owner.getSettings();
        onBtn.setToggleState (owner.osc != nullptr && owner.osc->isRunning(), dontSendNotification);
        onBtn.onClick = [this] { apply(); };
        addAndMakeVisible (onBtn);

        auto field = [this] (Label& l, TextEditor& e, const String& label, const String& value, bool digits)
        {
            l.setText (label, dontSendNotification);
            addAndMakeVisible (l);
            e.setText (value, false);
            if (digits) e.setInputRestrictions (5, "0123456789");
            e.onReturnKey = [this] { apply(); };
            e.onFocusLost = [this] { apply(); };
            addAndMakeVisible (e);
        };
        field (portLabel, port, tr ("StageRig listens on port"), String (s.getIntValue ("oscPort", OscControl::defaultPort)), true);
        field (hostLabel, host, tr ("Send what is playing to (the controller's address)"), s.getValue ("oscReplyHost"), false);
        field (replyLabel, replyPort, tr ("on its port"), String (s.getIntValue ("oscReplyPort", OscControl::defaultReplyPort)), true);
        host.setTextToShowWhenEmpty (tr ("for example 192.168.1.20; empty sends nothing back"), textDim);

        here.setText (tr ("In the controller, send to {hostAddress}, port {port}.", { { "hostAddress", RemoteServer::getHostAddress() }, { "port", port.getText() } }), dontSendNotification);
        here.setColour (Label::textColourId, textDim);
        addAndMakeVisible (here);
        status.setColour (Label::textColourId, amber);
        addAndMakeVisible (status);

        list.setMultiLine (true);
        list.setReadOnly (true);
        list.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain));
        list.setText (OscControl::addressList(), false);
        addAndMakeVisible (list);
        setSize (760, 560);
    }

    void apply()
    {
        auto& s = owner.getSettings();
        const bool changed = s.getIntValue ("oscPort", OscControl::defaultPort) != port.getText().getIntValue()
                          || s.getIntValue ("oscReplyPort", OscControl::defaultReplyPort) != replyPort.getText().getIntValue()
                          || s.getValue ("oscReplyHost") != host.getText().trim();
        s.setValue ("oscPort", port.getText().getIntValue());
        s.setValue ("oscReplyPort", replyPort.getText().getIntValue());
        s.setValue ("oscReplyHost", host.getText().trim());
        const bool want = onBtn.getToggleState();
        const bool running = owner.osc != nullptr && owner.osc->isRunning();
        String err;
        if (want && (! running || changed)) err = owner.startOsc();
        if (! want && running) owner.osc.reset();
        s.setValue ("oscOn", want && err.isEmpty());
        onBtn.setToggleState (want && err.isEmpty(), dontSendNotification);
        status.setText (err, dontSendNotification);
        here.setText (tr ("In the controller, send to {hostAddress}, port {port}.", { { "hostAddress", RemoteServer::getHostAddress() }, { "port", port.getText() } }), dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        onBtn.setBounds (r.removeFromTop (28));
        r.removeFromTop (8);
        auto row = [&r] (Label& l, TextEditor& e, int w)
        {
            auto line = r.removeFromTop (28);
            l.setBounds (line.removeFromLeft (360));
            e.setBounds (line.removeFromLeft (w));
            r.removeFromTop (6);
        };
        row (portLabel, port, 90);
        row (hostLabel, host, 260);
        row (replyLabel, replyPort, 90);
        here.setBounds (r.removeFromTop (24));
        status.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        list.setBounds (r);
    }
    void paint (Graphics& g) override { g.fillAll (bgDark); }

private:
    MainComponent& owner;
    ToggleButton onBtn { tr ("Take orders from OSC  (TouchOSC, Open Stage Control, a lighting desk)") };
    Label portLabel, hostLabel, replyLabel, here, status;
    TextEditor port, host, replyPort, list;
};

void MainComponent::showOscSettings()
{
    perf::theme::launchDialog (new OscSettingsPanel (*this), tr ("OSC control"), 0, 0, false);
}

//==============================================================================
/** An input's Controls...: every controller the setup gives a job to on this
    keyboard, with a name the player gives it and what it does, and -- for a
    keyboard swapped for another whose pedal or knob sends another number --
    a Teach button: move that control on the new keyboard, and it does what the
    old one did, in every sound. */
class KeyboardControlsPanel : public Component,
                              private Engine::Listener
{
public:
    KeyboardControlsPanel (MainComponent& m, int inputIndex) : owner (m), input (inputIndex)
    {
        intro.setJustificationType (Justification::topLeft);
        intro.setColour (Label::textColourId, textDim);
        addAndMakeVisible (intro);
        status.setColour (Label::textColourId, amber);
        addAndMakeVisible (status);
        addOne.onClick = [this] { startTeach (-1); };
        addAndMakeVisible (addOne);
        forgetAll.onClick = [this]
        {
            owner.engine.armControlTeach (-1);
            teaching = -2;
            owner.engine.setInputControlSwaps (input, {});
            owner.markDirty();
            say (tr ("This keyboard's controllers are heard as they are again."));
            rebuild();
        };
        addAndMakeVisible (forgetAll);
        view.setViewedComponent (&rowsHolder, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        owner.engine.addListener (this);
        rebuild();
        setSize (860, 560);
    }
    ~KeyboardControlsPanel() override
    {
        if (owner.engine.getControlTeachInput() == input) owner.engine.armControlTeach (-1);
        owner.engine.removeListener (this);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        intro.setBounds (r.removeFromTop (54));
        auto bottom = r.removeFromBottom (30);
        addOne.setBounds (bottom.removeFromLeft (300));
        bottom.removeFromLeft (8);
        forgetAll.setBounds (bottom.removeFromLeft (260));
        status.setBounds (r.removeFromBottom (26));
        view.setBounds (r);
        layoutRows();
    }
    void paint (Graphics& g) override { g.fillAll (bgDark); }

private:
    struct Row
    {
        int cc = 0;
        std::unique_ptr<Label> number, jobs, from;
        std::unique_ptr<TextEditor> name;
        std::unique_ptr<TextButton> teach, undo;
    };

    const InputDef* def() const
    {
        const auto& inputs = owner.engine.getSetup().inputs;
        return input >= 0 && input < (int) inputs.size() ? &inputs[(size_t) input] : nullptr;
    }

    void say (const String& t) { status.setText (t, dontSendNotification); }

    void rebuild()
    {
        rows.clear();
        rowsHolder.removeAllChildren();
        const auto* d = def();
        if (d == nullptr) return;
        intro.setText (tr ("The pedals, knobs and buttons this setup uses on {name}, and what each does. Playing another keyboard whose pedal or knob sends another number? Press Teach beside it and move that control on the new keyboard: it then does what the old one did, in every sound.", { { "name", d->name } }), dontSendNotification);
        for (const auto& use : owner.engine.controlUses (input))
        {
            auto row = std::make_unique<Row>();
            row->cc = use.cc;
            row->number = std::make_unique<Label> (String(), tr ("CC {cc}", { { "cc", String (use.cc) } }));
            row->number->setFont (FontOptions (13.0f, Font::bold));
            row->name = std::make_unique<TextEditor>();
            row->name->setText (d->controlNames.count (use.cc) ? d->controlNames.at (use.cc) : String(), false);
            row->name->setTextToShowWhenEmpty (tr ("a name: Expression pedal"), textDim);
            const int cc = use.cc;
            auto keep = [this, cc, ed = row->name.get()]
            {
                const auto* dd = def();
                if (dd == nullptr) return;
                auto names = dd->controlNames;
                const auto t = ed->getText().trim();
                if (t.isEmpty()) names.erase (cc); else names[cc] = t;
                if (names == dd->controlNames) return;
                owner.engine.setInputControlNames (input, names);
                owner.markDirty();
            };
            row->name->onReturnKey = keep;
            row->name->onFocusLost = keep;
            row->jobs = std::make_unique<Label> (String(), use.jobs.isEmpty() ? String (tr ("No job in the setup: passed on to the plugins as it is."))
                                                                               : use.jobs.joinIntoString ("; "));
            row->jobs->setColour (Label::textColourId, textDim);
            row->jobs->setFont (FontOptions (12.0f));
            row->jobs->setMinimumHorizontalScale (1.0f);
            int from = -1;
            for (const auto& [f, t] : d->controlSwaps) if (t == cc) from = f;
            row->from = std::make_unique<Label> (String(), teaching == cc ? String (tr ("Move it now..."))
                                                         : from >= 0 ? tr ("comes from CC {from}", { { "from", String (from) } }) : String (tr ("as it is")));
            row->from->setColour (Label::textColourId, from >= 0 || teaching == cc ? accent : textDim);
            row->teach = std::make_unique<TextButton> (teaching == cc ? tr ("Stop") : tr ("Teach"));
            row->teach->onClick = [this, cc] { if (teaching == cc) stopTeach(); else startTeach (cc); };
            row->undo = std::make_unique<TextButton> (tr ("Undo"));
            row->undo->setVisible (from >= 0);
            row->undo->onClick = [this, cc]
            {
                const auto* dd = def();
                if (dd == nullptr) return;
                auto swaps = dd->controlSwaps;
                for (auto it = swaps.begin(); it != swaps.end();) it = it->second == cc ? swaps.erase (it) : std::next (it);
                owner.engine.setInputControlSwaps (input, swaps);
                owner.markDirty();
                say (tr ("CC {cc} is heard as it is again.", { { "cc", String (cc) } }));
                rebuild();
            };
            for (auto* c : std::initializer_list<Component*> { row->number.get(), row->name.get(), row->jobs.get(), row->from.get(), row->teach.get(), row->undo.get() })
                rowsHolder.addChildComponent (c);
            for (auto* c : std::initializer_list<Component*> { row->number.get(), row->name.get(), row->jobs.get(), row->from.get(), row->teach.get() })
                c->setVisible (true);
            rows.push_back (std::move (row));
        }
        if (rows.empty())
            say (tr ("No controller has a job in this setup yet. Add one to name it, or to teach a new keyboard's pedal."));
        forgetAll.setEnabled (! d->controlSwaps.empty());
        addOne.setButtonText (teaching == -1 ? tr ("Move the control now... (click to stop)") : tr ("Add one: move it on the keyboard"));
        layoutRows();
    }

    void layoutRows()
    {
        const int w = jmax (400, view.getMaximumVisibleWidth());
        int y = 0;
        for (auto& r : rows)
        {
            Rectangle<int> line (0, y, w, 30);
            r->number->setBounds (line.removeFromLeft (64));
            r->name->setBounds (line.removeFromLeft (180).reduced (2, 3));
            r->undo->setBounds (line.removeFromRight (60).reduced (2, 3));
            r->teach->setBounds (line.removeFromRight (70).reduced (2, 3));
            r->from->setBounds (line.removeFromRight (130));
            r->jobs->setBounds (line.reduced (6, 0));
            r->jobs->setTooltip (r->jobs->getText());
            y += 32;
        }
        rowsHolder.setSize (w, jmax (y, 10));
    }

    void startTeach (int cc)
    {
        teaching = cc;
        owner.engine.armControlTeach (input);
        say (cc < 0 ? tr ("Move the pedal, knob or button on the keyboard...")
                    : tr ("Move the control on the keyboard that should do what CC {cc} does...", { { "cc", String (cc) } }));
        rebuild();
    }
    void stopTeach()
    {
        owner.engine.armControlTeach (-1);
        teaching = -2;
        say ({});
        rebuild();
    }

    void controlTaught (int inputIndex, int incoming) override
    {
        if (inputIndex != input || teaching == -2) return;
        const auto* d = def();
        if (d == nullptr) return;
        const int target = teaching;
        teaching = -2;
        if (target < 0)
        {
            // Added: a controller of its own, named so it is listed; it does nothing new.
            auto names = d->controlNames;
            const int heardAs = d->controlSwaps.count (incoming) ? d->controlSwaps.at (incoming) : incoming;
            if (! names.count (heardAs)) names[heardAs] = tr ("CC {heardAs}", { { "heardAs", String (heardAs) } });
            owner.engine.setInputControlNames (input, names);
            owner.markDirty();
            say (tr ("CC {heardAs} is listed: give it a name.", { { "heardAs", String (heardAs) } }));
            rebuild();
            return;
        }
        auto swaps = d->controlSwaps;
        swaps.erase (incoming);
        for (auto it = swaps.begin(); it != swaps.end();) it = it->second == target ? swaps.erase (it) : std::next (it);
        if (incoming != target) swaps[incoming] = target;
        owner.engine.setInputControlSwaps (input, swaps);
        owner.markDirty();
        say (incoming == target ? tr ("That control already sends CC {target}: nothing to change.", { { "target", String (target) } })
                                : tr ("CC {incoming} on this keyboard now does what {target} did, in every sound.", { { "incoming", String (incoming) }, { "target", d->controlName (target) } }));
        rebuild();
    }
    void setupChanged() override { if (def() == nullptr) { teaching = -2; } rebuild(); }

    MainComponent& owner;
    const int input;
    int teaching = -2;            // the controller waiting to be taught, -1 for a new one, -2 for none
    Label intro, status;
    TextButton addOne, forgetAll { tr ("Hear every controller as it is again") };
    Viewport view;
    Component rowsHolder;
    std::vector<std::unique_ptr<Row>> rows;
};

void MainComponent::showKeyboardControls (int inputIndex)
{
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size()) return;
    perf::theme::launchDialog (new KeyboardControlsPanel (*this, inputIndex), tr ("{name}: its controls", { { "name", inputs[(size_t) inputIndex].name } }), 0, 0, true);
}

/** The toolbar's Tablet button: the Tablets window, or the open one to the front. */
void MainComponent::showTablets()
{
    if (tabletsPanel != nullptr)
    {
        if (auto* dw = tabletsPanel->findParentComponentOfClass<DialogWindow>()) { dw->toFront (true); return; }
    }
    auto* panel = new TabletsPanel (*this);
    tabletsPanel = panel;
    perf::theme::launchDialog (panel, tr ("Tablets"), 0, 0, false);
}

void MainComponent::refreshTablets()
{
    if (auto* p = dynamic_cast<TabletsPanel*> (tabletsPanel.getComponent())) p->refresh();
}

/** The soundfont backing-track MIDI files play through. GeneralUser GS from the
    Plugins pack, else FluidR3_GM where distributions put it, is found by itself;
    this is for another one. */
void MainComponent::chooseGmSoundfont()
{
    const auto current = GmSynth::findSoundfont (engine.getGmSoundfont());
    gmChooser = std::make_unique<FileChooser> (tr ("General MIDI soundfont for backing-track MIDI files"),
                                               current != File() ? current : File ("/usr/share/sounds/sf2"), "*.sf2;*.sf3");
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == File()) return;
        engine.setGmSoundfont (f);
        showStatus (tr ("MIDI files now play through {fileName}{available}", { { "fileName", f.getFileName() }, { "available", (GmSynth::isAvailable() ? String() : String (tr (" -- once FluidSynth is installed (libfluidsynth3)"))) } }));
    });
}

void MainComponent::chooseSlotSoundfont (int inputIndex, int program, int slot)
{
    const auto current = GmSynth::findSoundfont (engine.getGmSoundfont());
    gmChooser = std::make_unique<FileChooser> (tr ("Soundfont for this General MIDI player"),
                                               current != File() ? current : File ("/usr/share/sounds/sf2"), "*.sf2;*.sf3");
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, inputIndex, program, slot] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == File()) return;
        engine.setGmSlotSoundfont (inputIndex, program, slot, f);
        markDirty();
        showStatus (tr ("This General MIDI player now plays {fileNameWithoutExtension}", { { "fileNameWithoutExtension", f.getFileNameWithoutExtension() } }));
    });
}

void MainComponent::chooseSampleLibrary()
{
    gmChooser = std::make_unique<FileChooser> (tr ("A sample library: the folder you downloaded and unpacked"),
                                               File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"));
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc)
    {
        const auto dir = fc.getResult();
        if (dir == File() || ! dir.isDirectory()) return;
        /* Decent Sampler libraries often come packed, as .dslibrary files:
           unpacked beside themselves first, off the message thread (a
           library can be gigabytes), then the folder is added. */
        showStatus (tr ("Looking for instruments in {fileName}...", { { "fileName", dir.getFileName() } }));
        Component::SafePointer<MainComponent> safe (this);
        Thread::launch ([safe, dir]
        {
            const int unpacked = DecentSampler::unpackLibraries (dir).size();
            const String how = unpacked > 0 ? tr ("Its packed Decent Sampler files (.dslibrary) were unpacked into folders beside them.") : "";
            MessageManager::callAsync ([safe, dir, how] { if (safe != nullptr) safe->sampleLibraryChosen (dir, how); });
        });
    });
}

void MainComponent::chooseSampleZip()
{
    gmChooser = std::make_unique<FileChooser> (tr ("A sample library you downloaded (a .zip file)"),
                                               File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"), "*.zip;*.dslibrary");
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto zip = fc.getResult();
        if (! zip.existsAsFile()) return;
        showStatus (tr ("Unpacking {fileName}...", { { "fileName", zip.getFileName() } }));
        Component::SafePointer<MainComponent> safe (this);
        Thread::launch ([safe, zip]
        {
            String error;
            const auto dir = SfzSynth::unpackDownload (zip, error);
            if (dir != File()) DecentSampler::unpackLibraries (dir);
            MessageManager::callAsync ([safe, zip, dir, error]
            {
                if (safe == nullptr) return;
                if (dir == File())
                {
                    safe->showStatus (error);
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("Could not add the sample library"), error, tr ("OK"));
                    return;
                }
                safe->sampleLibraryChosen (dir, tr ("It was unpacked into {fileName}/{fileName2}. Once it plays, {fileName3} can be deleted.", { { "fileName", dir.getParentDirectory().getFileName() }, { "fileName2", dir.getFileName() }, { "fileName3", zip.getFileName() } }));
            });
        });
    });
}

void MainComponent::sampleLibraryChosen (const File& dir, const String& how)
{
    {
        const auto settingsFolder = settings.getFile().getParentDirectory();
        if (! SfzSynth::addLibrary (settingsFolder, dir)) { showStatus (tr ("Could not write the list of sample libraries beside the settings.")); return; }
        /* Said in a box, not the status line: it is the moment the player
           needs to know whether it worked and where to find what was added. */
        StringArray families, kinds;
        std::map<String, int> perKind;
        for (const auto& f : SfzSynth::installedInstruments (settingsFolder))
            if (f.file.isAChildOf (dir) && ! families.contains (f.category + "/" + f.family))
            {
                families.add (f.category + "/" + f.family);
                ++perKind[f.category];
            }
        for (const auto& k : SfzSynth::categories())
            if (perKind.count (k) != 0) kinds.add ("    " + tr (k) + "  (" + String (perKind[k]) + ")");
        if (families.isEmpty())
        {
            SfzSynth::removeLibrary (settingsFolder, dir);
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, tr ("No instruments in that folder"),
                tr ("StageRig found no instruments (SFZ or Decent Sampler) in {fileName}, so it was not added.\n\nChoose the folder the library unpacked into: the one with the .sfz or .dspreset files in it, or above them.", { { "fileName", dir.getFileName() } }), tr ("OK"));
            return;
        }
        showStatus (tr ("Added the sample library {fileName}", { { "fileName", dir.getFileName() } }));
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, tr ("Sample library added"),
            trn ((int) (families.size()), "{fileName}: {n} instrument, ready to play.\n\nFind them under Add instrument > Sampled instrument (built in), sorted by kind of sound:\n\n{joinIntoString}\n\n{how}Leave the folder where it is: StageRig plays the instruments from there.", "{fileName}: {n} instruments, ready to play.\n\nFind them under Add instrument > Sampled instrument (built in), sorted by kind of sound:\n\n{joinIntoString}\n\n{how}Leave the folder where it is: StageRig plays the instruments from there.", { { "fileName", dir.getFileName() }, { "joinIntoString", kinds.joinIntoString ("\n") }, { "how", (how.isNotEmpty() ? how + "\n\n" : String()) } }), tr ("OK"));
    }
}

void MainComponent::openSound (int inputIndex, int program, const File& file)
{
    const auto settingsFolder = settings.getFile().getParentDirectory();
    ProgramDef def;
    StringArray left, standIns;
    String error;
    Array<PluginDescription> missing;
    if (! SoundFiles::read (file, settingsFolder, engine.getPluginHost(), def, left, error, &missing, &standIns))
    {
        showStatus (error);
        return;
    }
    /* Where the opened sound lands: in place of the sound, or -- alongside --
       its instruments added after the ones already there (the same sound an
       octave down, a pad under a piano). Every way in below lands it the same. */
    auto put = [this, inputIndex, program, file, def, left, missing, standIns] (bool alongside)
    {
        const String num = String (program).paddedLeft ('0', 3);
        const auto& progs = engine.getSetup().inputs[(size_t) inputIndex].programs;
        const int base = (int) progs[(size_t) program].slots.size();      // where added instruments start
        const auto ownMessages = progs[(size_t) program].messages;
        // Takes back what an earlier landing added, before the sound lands again whole or with stand-ins.
        auto unland = [this, inputIndex, program, alongside, base, ownMessages]
        {
            if (! alongside) return;
            for (int k = (int) engine.getSetup().inputs[(size_t) inputIndex].programs[(size_t) program].slots.size() - 1; k >= base; --k)
                engine.removeSlot (inputIndex, program, k);
            engine.setSoundMessages (inputIndex, program, ownMessages);
        };
        auto land = [this, inputIndex, program, alongside, num] (const ProgramDef& d) -> String
        {
            String said;
            if (alongside)
            {
                const int leftOut = engine.addProgramAlongside (inputIndex, program, d);
                said = tr ("{name} added to sound {sound}", { { "name", d.name }, { "sound", num } });
                if (leftOut > 0) said << " " << trn (leftOut, "(without its effect on the whole sound, which would have changed yours too)", "(without its {n} effects on the whole sound, which would have changed yours too)");
            }
            else
            {
                engine.replaceProgram (inputIndex, program, d);
                said = tr ("Sound {num} is now {name}", { { "num", num }, { "name", d.name } });
            }
            programsPanel->refresh();       // its name and group in the boxes below the list
            markDirty();
            return said;
        };
        const String said = land (def);
        if (left.isEmpty())
        {
            showStatus (said + (standIns.isEmpty() ? (alongside ? String (".") : ". " + tr ("Change anything: it is your sound now."))
                                                   : ". " + standIns.joinIntoString ("; ") + "."));
            return;
        }
        /* What is missing: for each instrument the sound named that is not
           here, a choice of what to play it with instead, from what this
           computer has -- a missing sampled instrument offers your sampled
           ones of its kind first, then every instrument plugin, then the rest;
           a missing plugin offers the plugins first -- or to leave it out.
           And, for the free plugins whose packages StageRig knows, a button
           that installs them, looks for them, and opens the sound again,
           whole. The rest is pointed at its maker's page. */
        struct Gap { int slot = -1; String wanted; StringArray names; std::vector<PluginDescription> options; int suggested = -1; };
        std::vector<Gap> gaps;
        {
            const auto sampled = SfzSynth::installedInstruments (settings.getFile().getParentDirectory());
            std::vector<PluginDescription> plugins;
            for (const auto& d : engine.getPluginHost().getKnownPlugins().getTypes()) if (d.isInstrument) plugins.push_back (d);
            std::sort (plugins.begin(), plugins.end(), [] (const PluginDescription& a, const PluginDescription& b) { return a.name.compareNatural (b.name) < 0; });
            for (int i = 0; i < (int) def.slots.size(); ++i)
            {
                const auto& s = def.slots[(size_t) i];
                if (s.kind != SlotDef::Kind::plugin) continue;
                bool gone = false;
                for (const auto& m : missing) gone = gone || (m.name == s.plugin.name && m.pluginFormatName == s.plugin.pluginFormatName);
                if (! gone) continue;
                Gap g;
                g.slot = i;
                g.wanted = s.plugin.name;
                const bool sampler = s.plugin.pluginFormatName == SamplerPluginFormat::getFormatName();
                const auto kind = SfzSynth::categoryOf (s.plugin.name);
                auto addSampled = [&] (bool ofItsKind)
                {
                    for (const auto& in : sampled)
                        if ((in.category == kind) == ofItsKind)
                        {
                            g.names.add (tr ("{name}  (sampled: {in})", { { "name", in.name }, { "in", SfzSynth::whereOf (in) } }));
                            g.options.push_back (SamplerPluginFormat::describe (in.file));
                        }
                };
                auto addPlugins = [&] { for (const auto& d : plugins) { g.names.add (tr ("{name}  ({pluginFormatName} plugin)", { { "name", d.name }, { "pluginFormatName", d.pluginFormatName } })); g.options.push_back (d); } };
                if (sampler) { addSampled (true); if (! g.options.empty()) g.suggested = 0; addPlugins(); addSampled (false); }
                else { addPlugins(); addSampled (true); addSampled (false); }
                if (! g.options.empty()) gaps.push_back (std::move (g));
            }
        }
        StringArray packages, formats, sites;
        for (const auto& d : missing)
        {
            if (d.pluginFormatName == SamplerPluginFormat::getFormatName()) { sites.addIfNotAlreadyThere ("https://github.com/dguedry/stagerig-sounds"); continue; }
            if (const auto pkg = PluginInstall::packageFor (d.name, d.manufacturerName); pkg.isNotEmpty()) { packages.addIfNotAlreadyThere (pkg); formats.addIfNotAlreadyThere (d.pluginFormatName); }
            else if (const auto site = PluginInstall::siteFor (d.name, d.manufacturerName); site.isNotEmpty()) sites.addIfNotAlreadyThere (site);
        }
        const bool canInstall = ! packages.isEmpty() && ! PluginInstall::installCommand (packages).isEmpty();
        String text = tr ("These parts of the sound did not come with it:") + "\n\n    " + left.joinIntoString ("\n    ") + "\n\n";
        if (! gaps.empty()) text << tr ("Pick what plays each one instead, from what this computer has, or leave it out: the sound's levels, ranges and effects stay as they are.") << "\n\n";
        if (canInstall) text << tr (gaps.empty() ? "Install them now?" : "Or install them:") << " " << tr ("The system asks for your password; StageRig then looks for them and opens the sound again, whole.")
                             << (sites.isEmpty() ? String() : " " + tr ("What is not in a package is pointed to on its maker's page."));
        else if (! sites.isEmpty()) text << tr (gaps.empty() ? "Get what is missing from its maker's page (it opens in your browser), then open the sound again."
                                                              : "Or get what is missing from its maker's page (it opens in your browser), then open the sound again.");
        else if (gaps.empty()) text << tr ("Install what is missing, then open the sound again. The manual's Good free plugins to start with has the commands.");
        auto* w = new AlertWindow (tr ("{name}: not everything is on this computer", { { "name", def.name } }), text, MessageBoxIconType::WarningIcon);
        for (size_t i = 0; i < gaps.size(); ++i)
        {
            StringArray items = gaps[i].names;
            items.insert (0, tr ("Leave it out"));
            w->addComboBox ("gap" + String (i), items, tr ("Play {wanted} with", { { "wanted", gaps[i].wanted } }));
            w->getComboBoxComponent ("gap" + String (i))->setSelectedId (gaps[i].suggested + 2, dontSendNotification);   // 1 = leave it out
        }
        ToggleButton* remember = nullptr;
        if (! gaps.empty())
        {
            remember = new ToggleButton (tr ("Remember these choices: a sound that names the same instrument opens with them, without asking"));
            remember->setName ({});
            remember->setToggleState (true, dontSendNotification);
            remember->setSize (560, 24);
            w->addCustomComponent (remember);
            w->addButton (tr ("Use these"), 3, KeyPress (KeyPress::returnKey));
        }
        if (canInstall) w->addButton (tr ("Install them"), 1, gaps.empty() ? KeyPress (KeyPress::returnKey) : KeyPress());
        else if (! sites.isEmpty()) w->addButton (tr ("Open the maker's page"), 2, gaps.empty() ? KeyPress (KeyPress::returnKey) : KeyPress());
        w->addButton (canInstall || ! sites.isEmpty() || ! gaps.empty() ? tr ("Not now") : tr ("OK"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w, remember, inputIndex, program, file, packages, formats, sites, gaps, def, land, unland] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            std::unique_ptr<ToggleButton> ownedRemember (remember);
            if (r == 2) { for (const auto& s : sites) OpenOutside::web (s); return; }
            if (r == 3)
            {
                // What was chosen takes the missing instrument's place, with that slot's settings; its old plugin's state goes
                ProgramDef swapped = def;
                StringArray said;
                for (size_t i = 0; i < gaps.size(); ++i)
                {
                    const int sel = w->getComboBoxComponent ("gap" + String (i))->getSelectedId() - 2;
                    if (sel < 0 || sel >= (int) gaps[i].options.size() || gaps[i].slot >= (int) swapped.slots.size()) continue;
                    auto& slot = swapped.slots[(size_t) gaps[i].slot];
                    if (remember != nullptr && remember->getToggleState())
                        SoundFiles::rememberStandIn (settings.getFile().getParentDirectory(), slot.plugin, gaps[i].options[(size_t) sel]);
                    slot.plugin = gaps[i].options[(size_t) sel];
                    slot.state.reset();
                    slot.soundName.clear();
                    said.add (tr ("{name} plays in place of {wanted}", { { "name", slot.plugin.name }, { "wanted", gaps[i].wanted } }));
                }
                unland();
                showStatus (land (swapped) + (said.isEmpty() ? String (".") : ". " + said.joinIntoString ("; ") + "."));
                return;
            }
            if (r != 1) return;
            showStatus (tr ("Installing {joinIntoString}: the system asks for your password, then StageRig looks for the new plugins...", { { "joinIntoString", packages.joinIntoString (", ") } }));
            /* The install and the look for new plugins take minutes, and the
               answer comes back to whatever is there by then: the window may
               be closing, another setup may be open, the keyboard may have
               been removed. The sound lands only where it was meant to. */
            PluginInstall::installAndScan (engine.getPluginHost(), packages, formats,
                                           [self = SafePointer<MainComponent> (this), this, file, sites, land, unland, inputIndex, program,
                                            asLoaded = engine.getSongNumbering()] (bool ok, String output)
            {
                if (self == nullptr) return;
                if (ok)
                {
                    const auto& ins = engine.getSetup().inputs;
                    if (asLoaded != engine.getSongNumbering() || inputIndex < 0 || inputIndex >= (int) ins.size()
                        || program < 0 || program >= (int) ins[(size_t) inputIndex].programs.size())
                    {
                        showStatus (tr ("Installed. The setup changed meanwhile: open the sound again to have it whole."));
                        return;
                    }
                }
                if (! ok) { showStatus (tr ("Not installed: {substring}", { { "substring", output.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 160) } })); return; }
                for (const auto& s : sites) OpenOutside::web (s);
                // Opened again, whole this time; its own copy is what is being replaced, so no asking.
                ProgramDef again;
                StringArray stillLeft;
                String err;
                if (! SoundFiles::read (file, settings.getFile().getParentDirectory(), engine.getPluginHost(), again, stillLeft, err)) { showStatus (err); return; }
                unland();
                const String said = land (again);
                showStatus (stillLeft.isEmpty() ? tr ("Installed, and the sound is whole.") + " " + said + "."
                                                : tr ("Installed what could be; still missing: {names}.", { { "names", stillLeft.joinIntoString (", ") } }) + " " + said + ".");
            });
        }), false);
    };
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size()) return;
    const auto& now = inputs[(size_t) inputIndex].programs[(size_t) program];
    if (now.isEmpty()) { put (false); return; }
    /* A sound already there: the opened one in its place, or its instruments
       added to what is there -- the same sound again an octave down, a pad
       under a piano -- each then on its own row with its own level and transpose. */
    const String num = String (program).paddedLeft ('0', 3) + (now.name.isNotEmpty() ? " " + now.name : String());
    auto* w = new AlertWindow (tr ("Add or replace"),
                               tr ("Sound {num} already has instruments.\n\nAdd alongside: {name}'s instruments are added to them, each on a row of its own, so you can layer it (transpose one an octave, set their levels).\n\nReplace: {name2} takes the sound's place; its instruments, effects and mappings go. There is no undo.", { { "num", num }, { "name", def.name }, { "name2", def.name } }),
                               MessageBoxIconType::QuestionIcon);
    w->addButton (tr ("Add alongside"), 2, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Replace"), 1);
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([w, put] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r > 0) put (r == 2);
    }), false);
}

void MainComponent::chooseSoundFile (int inputIndex, int program)
{
    gmChooser = std::make_unique<FileChooser> (tr ("A StageRig sound"), File::getSpecialLocation (File::userHomeDirectory),
                                               String ("*") + SoundFiles::extension);
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, inputIndex, program] (const FileChooser& fc)
    {
        if (const auto f = fc.getResult(); f.existsAsFile()) openSound (inputIndex, program, f);
    });
}

void MainComponent::saveProgramAsSound (int inputIndex, int program)
{
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size()) return;
    const auto current = inputs[(size_t) inputIndex].programs[(size_t) program].name;
    auto* w = new AlertWindow (tr ("Save as a sound"), tr ("Its name, as the Ready sound menu will list it. It is kept in My sounds, beside the settings, "
                                                  "and can be opened into any sound."), MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", current.isNotEmpty() ? current : String (tr ("My sound")));
    perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
    w->addButton (tr ("Save"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, inputIndex, program] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        const auto name = w->getTextEditorContents ("name").trim();
        if (r != 1 || name.isEmpty()) return;
        const auto folder = SoundFiles::mySoundsFolder (settings.getFile().getParentDirectory());
        const auto file = folder.getChildFile (File::createLegalFileName (name) + SoundFiles::extension);
        auto save = [this, inputIndex, program, name, file]
        {
            auto def = engine.captureProgram (inputIndex, program);
            def.name = name;
            const auto kind = SfzSynth::categories().contains (def.group) ? def.group : SfzSynth::categoryOf (name);
            String error;
            if (SoundFiles::write (file, def, kind, {}, error))
                showStatus (tr ("Saved {name} as a sound, under Ready sound > {kind}.", { { "name", name }, { "kind", kind } }));
            else
                showStatus (error);
        };
        if (file.existsAsFile())
            confirm (tr ("Replace the saved sound"), tr ("There is a sound called {name} already. Replace it with this sound?", { { "name", name } }), tr ("Replace"), save);
        else
            save();
    }), false);
}

/** A chain's panel, being made: its knobs and switches, each one's name, the
    keyboard knob or pedal that turns it too, and what it turns -- one or more
    settings of the chain's effects, each between two ends of its own. Every
    change is in place at once, so it is set by ear. */
class PanelEditor : public Component
{
public:
    PanelEditor (Engine& e, MainComponent& o, int a, int p, int s, int first) : engine (e), owner (o), address (a), program (p), slot (s)
    {
        for (auto* c : std::initializer_list<Component*> { &knobBox, &newKnobBtn, &newSwitchBtn, &removeBtn, &nameLabel, &nameEd, &ccLabel, &ccBox, &learnBtn, &latchBox, &turnsLabel, &view, &addBtn, &windowsBtn, &hint, &tryLabel, &trySlider })
            addAndMakeVisible (c);
        /* On the tablet or not: a sound's and an input's knobs are unless unticked, a send's only once ticked;
           an output's never (nobody turns the master limiter from a music stand by accident). */
        if (! Engine::isOutputAddress (address))
        {
            addAndMakeVisible (tabletBox);
            tabletBox.setToggleState (engine.panelOnTablet (address, program), dontSendNotification);
            tabletBox.setTooltip (Engine::isSendAddress (address) ? tr ("Ticked: this shared effect's knobs are on every tablet, under the inputs, folded away until tapped")
                                  : Engine::isInputRackAddress (address) ? tr ("Ticked: these knobs are on the tablet under this input, folded away until tapped")
                                  : tr ("Ticked: this sound's knobs are on the tablet, under its level and pan"));
            tabletBox.onClick = [this] { engine.setPanelOnTablet (address, program, tabletBox.getToggleState()); owner.markDirty(); };
        }

        windowsBtn.setTooltip (tr ("Opens the windows of the effects this knob turns, to set each where an end of the knob should put it"));
        windowsBtn.onClick = [this]
        {
            // Those this knob turns; every effect's when it turns nothing yet
            std::set<int> wanted;
            if (auto* k = now())
                for (const auto& t : k->targets) wanted.insert (t.effect);
            if (const auto* def = engine.programAt (address, program))
                if (const auto* chain = def->chainFor (slot))
                    for (int e = 0; e < (int) chain->size(); ++e)
                        if ((*chain)[(size_t) e].kind == EffectDef::Kind::plugin && engine.isPluginAlive (address, program, slot, e)
                            && (wanted.empty() || wanted.count (e) > 0))
                            owner.openPluginEditor (address, program, slot, e);
            // And the instruments': the ones it turns, or the one instrument this is for
            if (const auto* def = engine.programAt (address, program))
                for (int s = 0; s < (int) def->slots.size(); ++s)
                    if (def->slots[(size_t) s].isPlugin() && engine.isPluginAlive (address, program, s)
                        && (wanted.count (PanelKnob::Target::instrumentTarget (s)) > 0 || (wanted.empty() && s == slot)))
                        owner.openPluginEditor (address, program, s, -1);
        };
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);
        nameLabel.setText (tr ("Name"), dontSendNotification);
        ccLabel.setText (tr ("Physical knob or pedal"), dontSendNotification);
        turnsLabel.setText (tr ("WHAT IT TURNS"), dontSendNotification);
        turnsLabel.setFont (FontOptions (12.0f, Font::bold));
        tryLabel.setText (tr ("Try it"), dontSendNotification);
        hint.setFont (FontOptions (13.0f));
        hint.setColour (Label::textColourId, textDim);
        hint.setJustificationType (Justification::topLeft);
        hint.setText (tr ("Each setting has two ends: where the knob's bottom leaves it, and where its top does. Drag a bar, or double-click it and type. "
                      "Or set the plugin in its own window and click Low = now or High = now."), dontSendNotification);
        trySlider.setSliderStyle (Slider::LinearHorizontal);
        trySlider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        trySlider.setRange (0.0, 1.0);
        ccBox.addItem (tr ("None"), 1);
        for (int i = 1; i <= 127; ++i) ccBox.addItem (tr ("CC {i}", { { "i", String (i) } }), 1 + i);
        learnBtn.setTooltip (tr ("Choose the keyboard's knob, slider or pedal that should turn it, by moving it"));
        learnBtn.onClick = [this]
        {
            if (now() == nullptr) return;
            owner.learnPanelKnob (address, program, slot, current, [self = SafePointer<PanelEditor> (this)]
            {
                if (self == nullptr) return;
                self->knobs = self->engine.getPanel (self->address, self->program, self->slot);
                self->showCurrent();
            });
        };
        ccBox.setTooltip (tr ("A controller on this input that turns it too: a keyboard's knob, a fader, a pedal"));

        knobBox.onChange      = [this] { current = knobBox.getSelectedItemIndex(); showCurrent(); };
        newKnobBtn.onClick    = [this] { addKnob (false); };
        newSwitchBtn.onClick  = [this] { addKnob (true); };
        removeBtn.onClick     = [this] { if (auto* k = now()) { knobs.erase (knobs.begin() + current); current = jmin (current, (int) knobs.size() - 1); commit(); ignoreUnused (k); } };
        nameEd.onTextChange   = [this] { if (auto* k = now()) { k->name = nameEd.getText().trim(); commit (false); } };
        nameEd.onFocusLost    = [this] { fillKnobBox(); };
        nameEd.onReturnKey    = [this] { fillKnobBox(); };
        ccBox.onChange        = [this]
        {
            auto* k = now();
            if (k == nullptr) return;
            const int cc = jmax (0, ccBox.getSelectedId() - 1);
            if (const auto busy = engine.givePanelController (address, program, slot, current, cc); busy.isNotEmpty())
            {
                ccBox.setSelectedId (1 + k->cc, dontSendNotification);
                hint.setText (tr ("{busy} Pick another, or take it off that one first.", { { "busy", busy } }), dontSendNotification);
                return;
            }
            if (cc > 0 && (Engine::isOutputAddress (address) || Engine::isSendAddress (address)))
                hint.setText (tr ("CC {cc} now turns it from any keyboard, and still reaches the sounds too.", { { "cc", String (cc) } }), dontSendNotification);
            owner.markDirty();
            showCurrent();
        };
        latchBox.setTooltip (tr ("On: a footswitch or a button that comes up again by itself switches it on with one press and off with the next. "
                             "Off: it is on only while the controller is down, or past half way on a wheel"));
        latchBox.onClick = [this] { if (auto* k = now()) { k->latch = latchBox.getToggleState(); commit (false); } };
        trySlider.onValueChange = [this] { if (auto* k = now()) { k->value = (float) trySlider.getValue(); engine.setPanelKnob (address, program, slot, current, k->value); owner.markDirty(); } };
        addBtn.onClick        = [this] { showAddMenu(); };

        knobs = engine.getPanel (address, program, slot);
        current = knobs.empty() ? -1 : jlimit (0, (int) knobs.size() - 1, first);
        fillKnobBox();
        showCurrent();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (26);
        removeBtn.setBounds (top.removeFromRight (80));     top.removeFromRight (6);
        newSwitchBtn.setBounds (top.removeFromRight (100)); top.removeFromRight (6);
        newKnobBtn.setBounds (top.removeFromRight (90));    top.removeFromRight (10);
        knobBox.setBounds (top);
        r.removeFromTop (10);
        auto row = r.removeFromTop (24);
        nameLabel.setBounds (row.removeFromLeft (150)); nameEd.setBounds (row.removeFromLeft (220));
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        ccLabel.setBounds (row.removeFromLeft (150)); ccBox.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (6); learnBtn.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (12); latchBox.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        tryLabel.setBounds (row.removeFromLeft (150)); trySlider.setBounds (row.removeFromLeft (220));
        row.removeFromLeft (12); tabletBox.setBounds (row);
        r.removeFromTop (12);
        turnsLabel.setBounds (r.removeFromTop (18));
        auto bottom = r.removeFromBottom (26);
        addBtn.setBounds (bottom.removeFromLeft (200)); bottom.removeFromLeft (8);
        windowsBtn.setBounds (bottom.removeFromLeft (200));
        hint.setBounds (r.removeFromBottom (40).withTrimmedTop (6));
        view.setBounds (r);
        layoutList();
    }

private:
    struct TargetRow : public Component
    {
        TargetRow (PanelEditor& ed, int i, const PanelKnob::Target& t, const String& effectName) : editor (ed), index (i), onOff (t.isOnOff())
        {
            name.setText (effectName + ": " + (onOff ? String (tr ("on / off")) : t.paramName), dontSendNotification);
            name.setFont (FontOptions (13.0f));
            name.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (name);
            addAndMakeVisible (removeBtn);
            removeBtn.onClick = [this] { editor.removeTarget (index); };
            if (onOff)
            {
                reversed.setButtonText (tr ("Off when the switch is on"));
                reversed.setToggleState (t.maxValue < t.minValue, dontSendNotification);
                reversed.onClick = [this] { editor.setEnds (index, reversed.getToggleState() ? 1.0f : 0.0f, reversed.getToggleState() ? 0.0f : 1.0f, -1.0f); };
                addAndMakeVisible (reversed);
                return;
            }
            for (auto* sl : { &low, &high })
            {
                sl->setSliderStyle (Slider::LinearBar);
                sl->setRange (0.0, 100.0);
                // As the plugin's own window words it ("+5.0 dB"); a plugin that will not say gets a percentage
                sl->textFromValueFunction = [this] (double v)
                {
                    auto text = editor.textAt (index, (float) v / 100.0f).trim();
                    if (text.isEmpty()) return String (v, 1) + " %";
                    // A bare number with a long tail ("0.0000000") reads better short: "0", "2.5"
                    if (text.containsOnly ("0123456789.-") && text.containsChar ('.'))
                    {
                        text = String (text.getDoubleValue(), 3);
                        if (text.containsChar ('.')) text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
                        if (text == "-0") text = "0";
                    }
                    return text;
                };
                // Typed in the plugin's own terms too: double-click, then "2.5" or "+5 dB"
                sl->valueFromTextFunction = [this] (const String& text)
                {
                    float v = 0.0f;
                    if (editor.valueFor (index, text, v)) return (double) v * 100.0;
                    return jlimit (0.0, 100.0, text.retainCharacters ("0123456789.-").getDoubleValue());
                };
                sl->setTextBoxIsEditable (true);
                sl->setSliderSnapsToMousePosition (false);
                addAndMakeVisible (sl);
            }
            low.setValue (t.minValue * 100.0, dontSendNotification);
            high.setValue (t.maxValue * 100.0, dontSendNotification);
            low.updateText(); high.updateText();     // an end at 0 is no change of value, so it would keep the bar's first "0.0000000"
            low.setTooltip (tr ("Where the knob's bottom puts it. Drag, or double-click and type it as the plugin shows it."));
            high.setTooltip (tr ("Where the knob's top puts it (below the other, and the knob turns it the other way). Drag, or double-click and type."));
            low.onValueChange  = [this] { editor.setEnds (index, (float) low.getValue() / 100.0f, (float) high.getValue() / 100.0f, -1.0f); };
            high.onValueChange = [this] { editor.setEnds (index, (float) low.getValue() / 100.0f, (float) high.getValue() / 100.0f, -1.0f); };
            lowNow.onClick  = [this] { float v = 0.0f; if (editor.valueNow (index, v)) { low.setValue (v * 100.0, dontSendNotification);  editor.setEnds (index, v, (float) high.getValue() / 100.0f, 0.0f); } };
            highNow.onClick = [this] { float v = 0.0f; if (editor.valueNow (index, v)) { high.setValue (v * 100.0, dontSendNotification); editor.setEnds (index, (float) low.getValue() / 100.0f, v, 1.0f); } };
            lowNow.setTooltip (tr ("The knob's bottom is where the plugin has this now"));
            highNow.setTooltip (tr ("The knob's top is where the plugin has this now"));
            addAndMakeVisible (lowNow);
            addAndMakeVisible (highNow);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 2);
            removeBtn.setBounds (r.removeFromRight (26)); r.removeFromRight (6);
            if (onOff) { reversed.setBounds (r.removeFromRight (200)); name.setBounds (r); return; }
            highNow.setBounds (r.removeFromRight (84)); r.removeFromRight (4);
            high.setBounds (r.removeFromRight (90));    r.removeFromRight (10);
            lowNow.setBounds (r.removeFromRight (80));  r.removeFromRight (4);
            low.setBounds (r.removeFromRight (90));     r.removeFromRight (8);
            name.setBounds (r);
        }

        PanelEditor& editor;
        int index;
        bool onOff;
        Label name;
        /** A bar dragged from where it stands: the whole range in 500 pixels (Shift: ten
            times finer), the pointer left where it is. A level's useful travel is often
            a few hundredths of the whole, and a pointer hidden and held still, as the
            toolkit's own fine drag has it, does not move at all on some screens. */
        struct FineBar : public Slider
        {
            void mouseDown (const MouseEvent& e) override { from = getValue(); Slider::mouseDown (e); }
            void mouseDrag (const MouseEvent& e) override
            {
                if (! isEnabled() || e.mouseWasClicked()) return;
                const double per = (getMaximum() - getMinimum()) / (e.mods.isShiftDown() ? 5000.0 : 500.0);
                setValue (from + e.getDistanceFromDragStartX() * per, sendNotificationSync);
            }
            double from = 0.0;
        };
        FineBar low, high;
        TextButton lowNow { tr ("Low = now") }, highNow { tr ("High = now") }, removeBtn { "X" };
        ToggleButton reversed;
    };

    PanelKnob* now() { syncValues(); return current >= 0 && current < (int) knobs.size() ? &knobs[(size_t) current] : nullptr; }

    /** Where each knob stands now, and its controller: one may have been turned, or learned, since the
        window opened, and a change made here must not put it back. */
    void syncValues()
    {
        const auto live = engine.getPanel (address, program, slot);
        if (live.size() != knobs.size()) return;
        for (size_t i = 0; i < knobs.size(); ++i) { knobs[i].value = live[i].value; knobs[i].cc = live[i].cc; knobs[i].latch = live[i].latch; }
    }

    String effectName (int effect) const
    {
        PanelKnob::Target t;
        t.effect = effect;
        if (const auto* def = engine.programAt (address, program); def != nullptr && t.instrument() >= 0)
            return t.instrument() < (int) def->slots.size() ? def->slots[(size_t) t.instrument()].displayName() : String ("?");
        if (const auto* def = engine.programAt (address, program))
            if (const auto* chain = def->chainFor (slot); chain != nullptr && effect >= 0 && effect < (int) chain->size())
                return (*chain)[(size_t) effect].plugin.name;
        return "?";
    }

    /** Puts the knobs as they are here in place, and each thing the current one turns where the knob now stands. */
    void commit (bool redraw = true)
    {
        engine.setPanel (address, program, slot, knobs);
        knobs = engine.getPanel (address, program, slot);      // as the engine took them
        if (auto* k = now()) engine.setPanelKnob (address, program, slot, current, k->value);
        owner.markDirty();
        if (redraw) { fillKnobBox(); showCurrent(); }
    }

    void addKnob (bool isSwitch)
    {
        syncValues();
        PanelKnob k;
        k.isSwitch = isSwitch;
        k.value = isSwitch ? 1.0f : 0.5f;
        int n = 1;
        for (const auto& have : knobs) n += have.isSwitch == isSwitch ? 1 : 0;
        k.name = (isSwitch ? tr ("Switch ") : tr ("Knob ")) + String (n);
        knobs.push_back (k);
        current = (int) knobs.size() - 1;
        commit();
        nameEd.grabKeyboardFocus();
        nameEd.selectAll();
    }

    void fillKnobBox()
    {
        knobBox.clear (dontSendNotification);
        for (int i = 0; i < (int) knobs.size(); ++i)
            knobBox.addItem ((knobs[(size_t) i].name.isNotEmpty() ? knobs[(size_t) i].name : String (tr ("(no name)"))) + (knobs[(size_t) i].isSwitch ? tr ("   (switch)") : ""), i + 1);
        knobBox.setSelectedItemIndex (current, dontSendNotification);
        knobBox.setTextWhenNothingSelected (tr ("No knobs yet: New knob or New switch"));
    }

    void showCurrent()
    {
        auto* k = now();
        for (auto* c : std::initializer_list<Component*> { &nameEd, &ccBox, &learnBtn, &trySlider, &addBtn, &removeBtn }) c->setEnabled (k != nullptr);
        if (Engine::isOutputAddress (address) || Engine::isSendAddress (address))
            ccBox.setTooltip (tr ("A controller that turns it too, from any keyboard: an output's and a shared effect's knobs belong to the rig, as an output's volume does"));
        targetRows.clear();
        if (k != nullptr)
        {
            if (! nameEd.hasKeyboardFocus (true)) nameEd.setText (k->name, dontSendNotification);
            ccBox.setSelectedId (1 + k->cc, dontSendNotification);
            latchBox.setVisible (k->isSwitch);
            latchBox.setToggleState (k->latch, dontSendNotification);
            trySlider.setValue (k->value, dontSendNotification);
            for (int i = 0; i < (int) k->targets.size(); ++i)
            {
                targetRows.push_back (std::make_unique<TargetRow> (*this, i, k->targets[(size_t) i], effectName (k->targets[(size_t) i].effect)));
                list.addAndMakeVisible (targetRows.back().get());
            }
        }
        else
        {
            nameEd.setText ({}, dontSendNotification);
            latchBox.setVisible (false);
        }
        layoutList();
    }

    void layoutList()
    {
        const int w = jmax (100, view.getWidth() - view.getScrollBarThickness());
        list.setSize (w, jmax (1, (int) targetRows.size() * 30));
        for (int i = 0; i < (int) targetRows.size(); ++i) targetRows[(size_t) i]->setBounds (0, i * 30, w, 30);
    }

    void removeTarget (int index)
    {
        // after the click that asked: the row is in its own callback
        MessageManager::callAsync ([self = SafePointer<PanelEditor> (this), index]
        {
            if (self == nullptr) return;
            if (auto* k = self->now(); k != nullptr && index >= 0 && index < (int) k->targets.size())
            {
                k->targets.erase (k->targets.begin() + index);
                self->commit();
            }
        });
    }

    /** A setting's two ends; `knobAt` >= 0 puts the knob there too (an end taken from the plugin as it is: the knob is at that end). */
    void setEnds (int index, float low, float high, float knobAt)
    {
        auto* k = now();
        if (k == nullptr || index < 0 || index >= (int) k->targets.size()) return;
        k->targets[(size_t) index].minValue = jlimit (0.0f, 1.0f, low);
        k->targets[(size_t) index].maxValue = jlimit (0.0f, 1.0f, high);
        if (knobAt >= 0.0f) { k->value = knobAt; trySlider.setValue (knobAt, dontSendNotification); }
        commit (false);
    }

    String textAt (int index, float v)
    {
        auto* k = now();
        if (k == nullptr || index < 0 || index >= (int) k->targets.size()) return {};
        const auto& t = k->targets[(size_t) index];
        if (auto* plugin = engine.panelTargetPlugin (address, program, slot, t))
            if (const int i = engine.panelTargetParam (address, program, slot, t); i >= 0)
                return plugin->parameterText (i, v);
        return {};
    }

    bool valueFor (int index, const String& text, float& v)
    {
        auto* k = now();
        if (k == nullptr || index < 0 || index >= (int) k->targets.size()) return false;
        const auto& t = k->targets[(size_t) index];
        if (auto* plugin = engine.panelTargetPlugin (address, program, slot, t))
            if (const int i = engine.panelTargetParam (address, program, slot, t); i >= 0)
                return plugin->parameterValueForText (i, text, v);
        return false;
    }

    bool valueNow (int index, float& v)
    {
        auto* k = now();
        if (k == nullptr || index < 0 || index >= (int) k->targets.size()) return false;
        const auto& t = k->targets[(size_t) index];
        if (auto* plugin = engine.panelTargetPlugin (address, program, slot, t))
            if (const int i = engine.panelTargetParam (address, program, slot, t); i >= 0)
                return plugin->fetchParameterValue (i, v);
        owner.showStatus (tr ("That plugin is not answering: Reload on its row."));
        return false;
    }

    void showAddMenu()
    {
        const auto* def = engine.programAt (address, program);
        const auto* chain = def != nullptr ? def->chainFor (slot) : nullptr;
        if (chain == nullptr || now() == nullptr) return;
        constexpr int perEffect = 100000;
        PopupMenu m;
        // The instruments first, numbered after the effects: any in the sound on its own row, the one on an instrument's
        std::vector<int> instruments;
        for (int s = 0; s < (int) def->slots.size(); ++s)
            if (def->slots[(size_t) s].isPlugin() && (slot < 0 || s == slot)) instruments.push_back (s);
        const int firstInstrument = (int) chain->size();
        for (int n = 0; n < (int) instruments.size(); ++n)
        {
            PopupMenu sub;
            int listed = 0;
            if (auto* plugin = engine.getPlugin (address, program, instruments[(size_t) n]))
                for (const auto& p : plugin->getParameters())
                    if (p.midiController < 0 && p.index + 2 < perEffect) { sub.addItem (2 + p.index + (firstInstrument + n) * perEffect, p.name.isNotEmpty() ? p.name : p.id); ++listed; }
            if (listed == 0) sub.addItem (-1, tr ("It offers no settings to turn from outside its window"), false);
            m.addSubMenu (def->slots[(size_t) instruments[(size_t) n]].displayName(), sub);
        }
        if (! instruments.empty() && ! chain->empty()) m.addSeparator();
        for (int e = 0; e < (int) chain->size(); ++e)
        {
            if ((*chain)[(size_t) e].kind != EffectDef::Kind::plugin) continue;
            PopupMenu sub;
            sub.addItem (1 + e * perEffect, tr ("On / off  (the effect itself)"));
            sub.addSeparator();
            if (auto* plugin = engine.getPlugin (address, program, slot, e))
                for (const auto& p : plugin->getParameters())
                    if (p.index + 2 < perEffect) sub.addItem (2 + p.index + e * perEffect, p.name.isNotEmpty() ? p.name : p.id);
            m.addSubMenu ((*chain)[(size_t) e].plugin.name, sub);
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&addBtn), [self = SafePointer<PanelEditor> (this), instruments, firstInstrument] (int r)
        {
            if (self == nullptr || r <= 0) return;
            auto* k = self->now();
            if (k == nullptr) return;
            PanelKnob::Target t;
            t.effect = (r - 1) / perEffect;
            if (t.effect >= firstInstrument)
            {
                if (t.effect - firstInstrument >= (int) instruments.size()) return;
                t.effect = PanelKnob::Target::instrumentTarget (instruments[(size_t) (t.effect - firstInstrument)]);
            }
            const int which = (r - 1) % perEffect;
            if (which == 0) { t.paramId = "#on"; t.paramName = tr ("on / off"); t.minValue = 0.0f; t.maxValue = 1.0f; }
            else if (auto* plugin = self->engine.panelTargetPlugin (self->address, self->program, self->slot, t))
            {
                for (const auto& p : plugin->getParameters())
                    if (p.index == which - 1) { t.paramId = p.id; t.paramName = p.name.isNotEmpty() ? p.name : p.id; }
                if (t.paramId.isEmpty()) return;
                /* It starts doing nothing, at where the plugin has it: nothing
                   jumps, and the two ends are then set by ear. A switch has two
                   places to be, so its ends start as the setting's own. */
                float v = 0.5f;
                plugin->fetchParameterValue (which - 1, v);
                t.minValue = k->isSwitch ? 0.0f : v;
                t.maxValue = k->isSwitch ? 1.0f : v;
            }
            else return;
            k->targets.push_back (t);
            self->commit();
        });
    }

    Engine& engine;
    MainComponent& owner;
    SafePointer<MainComponent> ownerAlive { &owner };      // the window may outlast it as StageRig quits
    int address, program, slot;
    std::vector<PanelKnob> knobs;
    int current = -1;
    ComboBox knobBox, ccBox;
    TextButton learnBtn { tr ("Learn...") };
    TextButton newKnobBtn { tr ("New knob") }, newSwitchBtn { tr ("New switch") }, removeBtn { tr ("Remove") }, addBtn { tr ("+ Add a setting it turns...") }, windowsBtn { tr ("Open their windows") };
    Label nameLabel, ccLabel, turnsLabel, hint, tryLabel;
    TextEditor nameEd;
    Slider trySlider;
    ToggleButton latchBox { tr ("Each press switches it") };
    ToggleButton tabletBox { tr ("Show these knobs on the tablet") };
    Viewport view;
    Component list;
    std::vector<std::unique_ptr<TargetRow>> targetRows;
};

void MainComponent::matchLevel (int input, int program, int slot)
{
    if (engine.levelMatch().input >= 0) { engine.cancelLevelMatch(); showStatus (tr ("Stopped listening: the level is as it was.")); return; }
    const auto* def = engine.programAt (input, program);
    if (def == nullptr || slot < 0 || slot >= (int) def->slots.size()) return;
    if (! engine.startLevelMatch (input, program, slot)) { showStatus (tr ("That instrument is not loaded yet: try again in a moment.")); return; }
    followLevelMatch (def->slots[(size_t) slot].displayName(), 0);
}

/** Four times a second: how much of the playing it has heard, and the level once it has enough. */
void MainComponent::followLevelMatch (const String& name, int ticks)
{
    const auto m = engine.levelMatch();
    if (m.input < 0) return;                    // stopped, or the instrument went
    if (m.done)
    {
        engine.setSlotMatchDb (m.input, m.program, m.slot, m.matchDb);
        markDirty();
        if (slotsPanel != nullptr) slotsPanel->refresh();
        showStatus (std::abs (m.matchDb) < 0.05f ? tr ("{name} is as loud as your other sounds already.", { { "name", name } })
                                                  : tr (m.matchDb > 0.0f ? "{name} is turned up {db} dB to match your other sounds. Its level is still yours to set."
                                                                         : "{name} is turned down {db} dB to match your other sounds. Its level is still yours to set.",
                                                        { { "name", name }, { "db", String (std::abs (m.matchDb), 1) } }));
        return;
    }
    if (ticks > 240) { engine.cancelLevelMatch(); showStatus (tr ("Nothing more was played, so {name} is as it was.", { { "name", name } })); return; }
    showStatus (tr ("Play {name} the way you would in a song... {heard} %   (Match again to stop)", { { "name", name }, { "heard", String (roundToInt (m.heard * 100.0f)) } }));
    Timer::callAfterDelay (250, [self = SafePointer<MainComponent> (this), name, ticks] { if (self != nullptr) self->followLevelMatch (name, ticks + 1); });
}

void MainComponent::editPanel (int address, int program, int slot, int knob)
{
    const auto* def = engine.programAt (address, program);
    const auto* chain = def != nullptr ? def->chainFor (slot) : nullptr;
    if (chain == nullptr) return;
    const bool anyInstrument = std::any_of (def->slots.begin(), def->slots.end(), [] (const SlotDef& s) { return s.isPlugin(); });
    if (chain->empty() && ! anyInstrument) { showStatus (tr ("Add an instrument or an effect first: the knobs turn their settings.")); return; }
    auto* content = new PanelEditor (engine, *this, address, program, slot, knob);
    content->setSize (700, 430);
    // How far they reach, said on the window: one sound's, one input's in every sound, or the whole rig's.
    const String title = Engine::isInputRackAddress (address) ? tr ("On-screen knobs  (this input, in every sound)")
                       : Engine::isSharedAddress (address)    ? tr ("On-screen knobs  (every sound that uses this shared instrument)")
                       : address < 0                          ? tr ("On-screen knobs  (the whole rig, in every sound)")
                                                              : tr ("On-screen knobs  (this sound only)");
    perf::theme::launchDialog (content, title, 0, 0);
}

void MainComponent::keepEffects (int address, int program, int slot)
{
    std::vector<EffectDef> now;
    std::vector<MappingDef> maps;
    if (const auto* def = engine.programAt (address, program))
        if (const auto* chain = def->chainFor (slot)) now = *chain;
    StringArray names;
    for (const auto& e : now)
        if (e.kind == EffectDef::Kind::plugin) names.add (e.plugin.name);
    if (names.isEmpty()) { showStatus (tr ("There are no effects here to keep yet.")); return; }

    auto* w = new AlertWindow (tr ("Keep these effects"), trn (names.size(), "{names}, as it is set now, with the knobs and pedals on it. Add effect > Ready effects then puts it on any instrument, sound, input, shared effect or output.",
                                        "{names}, in this order and as they are set now, with the knobs and pedals on them. Add effect > Ready effects then puts them on any instrument, sound, input, shared effect or output.",
                                        { { "names", names.joinIntoString (", ") } }),
                               MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", names.size() == 1 ? names[0] : String (tr ("My effects")), tr ("Name"));
    w->addComboBox ("kind", trAll (EffectChains::kinds()), tr ("Kind"));
    if (auto* box = w->getComboBoxComponent ("kind")) box->setSelectedItemIndex (jmax (0, EffectChains::kinds().indexOf (EffectChains::kindOf (now))), dontSendNotification);
    perf::theme::focusTypingBox (*w);
    w->addButton (tr ("Keep"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, address, program, slot] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        const auto name = w->getTextEditorContents ("name").trim();
        if (r != 1 || name.isEmpty()) return;
        auto* box = w->getComboBoxComponent ("kind");
        const auto kind = box != nullptr && box->getSelectedItemIndex() >= 0 ? EffectChains::kinds()[box->getSelectedItemIndex()] : String ("Other");
        const auto file = EffectChains::myEffectsFolder (settingsFolder()).getChildFile (File::createLegalFileName (name) + EffectChains::extension);
        auto save = [this, address, program, slot, name, kind, file]
        {
            std::vector<EffectDef> effects;
            std::vector<MappingDef> mappings;
            std::vector<PanelKnob> panel;
            String error;
            if (! engine.captureEffects (address, program, slot, effects, mappings, &panel)) { showStatus (tr ("Those effects are no longer there.")); return; }
            if (EffectChains::write (file, name, kind, {}, effects, mappings, error, panel))
                showStatus (tr ("Kept {name}: it is under Add effect > Ready effects > {kind}.", { { "name", name }, { "kind", kind } }));
            else
                showStatus (error);
        };
        if (file.existsAsFile())
            confirm (tr ("Replace the kept effects"), tr ("There are effects kept as {name} already. Replace them with these?", { { "name", name } }), tr ("Replace"), save);
        else
            save();
    }), false);
}

void MainComponent::openEffectsFile (int address, int program, int slot)
{
    gmChooser = std::make_unique<FileChooser> (tr ("A set of effects (a .stagerig-effects file)"), File::getSpecialLocation (File::userHomeDirectory),
                                               String ("*") + EffectChains::extension);
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, address, program, slot] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        // Kept as well, so it is under Ready effects from now on
        auto kept = EffectChains::myEffectsFolder (settingsFolder()).getChildFile (f.getFileName());
        if (! f.isAChildOf (EffectChains::myEffectsFolder (settingsFolder())))
        {
            // One of the same name kept already and different: this one is kept beside it, not lost and not over it
            if (kept.existsAsFile() && kept.loadFileAsString() != f.loadFileAsString()) kept = kept.getNonexistentSibling (true);
            if (! kept.existsAsFile()) { kept.getParentDirectory().createDirectory(); f.copyFileTo (kept); }
        }
        addReadyEffects (address, program, slot, f);
    });
}

void MainComponent::showEffectsLibrary (int address, int program, int slot, bool shareNow)
{
    if (library == nullptr) library = std::make_unique<Library> (settings);
    LibraryWindow::Context ctx;
    ctx.effects = true;
    ctx.shareNow = shareNow;
    ctx.library = library.get();
    ctx.host = &engine.getPluginHost();
    ctx.settingsFolder = settingsFolder();
    /* What the window was opened for, told apart from what may sit at the same
       place later: the library window stays open while the main one is used, and
       removing an instrument or an input moves the ones after it up. */
    auto chainKey = [this, address, program, slot]
    {
        const auto* def = engine.programAt (address, program);
        if (def == nullptr || def->chainFor (slot) == nullptr) return String();
        String key = def->name + "|" + String ((int) def->slots.size());
        if (slot >= 0 && slot < (int) def->slots.size()) key << "|" << def->slots[(size_t) slot].displayName();
        if (address >= 0 && address < (int) engine.getSetup().inputs.size()) key << "|" << engine.getSetup().inputs[(size_t) address].name;
        return key;
    };
    const auto openedFor = chainKey();
    const String moved = tr ("The effects this window was opened for have moved or gone. Open it again from their + Add effect... or Share... button.");
    ctx.openIntoProgram = [this, address, program, slot, chainKey, openedFor, moved] (const File& f) -> String
    {
        if (chainKey() != openedFor || openedFor.isEmpty()) return moved;
        addReadyEffects (address, program, slot, f);
        return {};
    };
    ctx.writeProgramAsSound = [this, address, program, slot, chainKey, openedFor, moved] (const File& f, String& error)
    {
        if (chainKey() != openedFor || openedFor.isEmpty()) { error = moved; return false; }
        std::vector<EffectDef> effects;
        std::vector<MappingDef> mappings;
        std::vector<PanelKnob> panel;
        if (! engine.captureEffects (address, program, slot, effects, mappings, &panel) || effects.empty())
        {
            error = tr ("There are no effects here to share yet: add some, set them, then share.");
            return false;
        }
        String name;
        for (const auto& e : effects) name << (name.isEmpty() ? "" : " + ") << e.plugin.name;
        return EffectChains::write (f, name.substring (0, 60), EffectChains::kindOf (effects), {}, effects, mappings, error, panel);
    };
    LibraryWindow::show (ctx);
}

void MainComponent::showSongLibrary (bool shareNow)
{
    if (library == nullptr) library = std::make_unique<Library> (settings);
    LibraryWindow::Context ctx;
    ctx.songs = true;
    ctx.shareNow = shareNow;
    ctx.library = library.get();
    ctx.host = &engine.getPluginHost();
    ctx.settingsFolder = settingsFolder();
    ctx.openIntoProgram = [this] (const File& f) -> String
    {
        if (songsPanel == nullptr) return tr ("The songs panel is gone.");
        songsPanel->openSongFile (f);
        return {};
    };
    // The song selected when Share is pressed: the panel stays in use while the library is open
    ctx.writeProgramAsSound = [this] (const File& f, String& error)
    {
        const int song = songsPanel != nullptr ? songsPanel->getSelectedSong() : -1;
        if (song < 0 || song >= (int) engine.getSongs().size()) { error = tr ("Select a song in the songs panel first, then share it."); return false; }
        SongFiles::Song taken;
        StringArray notes;
        if (! SongFiles::take (engine, song, settingsFolder(), taken, notes, error) || ! SongFiles::write (f, taken, error)) return false;
        error = notes.joinIntoString ("\n");          // said in the share form: what does not go with it
        return true;
    };
    LibraryWindow::show (ctx);
}

void MainComponent::addReadyEffects (int address, int program, int slot, const File& file)
{
    String name, error;
    std::vector<EffectDef> effects;
    std::vector<MappingDef> mappings;
    StringArray left, standIns;
    std::vector<PanelKnob> panel;
    if (! EffectChains::read (file, settingsFolder(), engine.getPluginHost(), name, effects, mappings, left, error, nullptr, &standIns, &panel))
    {
        showStatus (error);
        return;
    }
    /* A knob or pedal already at work here keeps its job: the set's own use of
       it is left out and said, as a second job on one knob is a surprise on stage. */
    int taken = 0;
    if (const auto* def = engine.programAt (address, program))
        mappings.erase (std::remove_if (mappings.begin(), mappings.end(), [&] (const MappingDef& m)
        {
            for (const auto& have : def->mappings)
                if (have.source == m.source && (m.source != MappingDef::Source::CC || have.number == m.number)) { ++taken; return true; }
            return false;
        }), mappings.end());
    /* The same for its panel's knobs: one whose controller is already at work
       here comes without it, and can be given another. */
    if (const auto* def = engine.programAt (address, program))
        for (auto& k : panel)
        {
            if (k.cc <= 0) continue;
            bool used = false;
            for (const auto& have : def->mappings) used = used || (have.source == MappingDef::Source::CC && have.number == k.cc);
            for (const auto& have : def->panel) used = used || have.cc == k.cc;
            if (used) { k.cc = 0; ++taken; }
        }
    /* On an output or a send no sound's mappings run: a kept knob or pedal
       mapping becomes a knob of the panel there, which works from any keyboard,
       and pitch bend or pressure, which a panel cannot take, is left out. */
    const bool rigChain = Engine::isOutputAddress (address) || Engine::isSendAddress (address);
    int dropped = 0;
    if (rigChain)
    {
        for (const auto& m : mappings)
        {
            if (m.source != MappingDef::Source::CC || m.effect < 0) { ++dropped; continue; }
            PanelKnob k;
            k.name = m.paramName.isNotEmpty() ? m.paramName : tr ("CC {number}", { { "number", String (m.number) } });
            k.cc = m.number;
            k.slot = slot;
            k.targets.push_back ({ m.effect, m.paramId, m.paramName, m.minValue, m.maxValue });
            panel.push_back (k);
        }
        mappings.clear();
        // A controller already turning another output's or send's knob, or an output's volume, stays with that
        for (auto& k : panel)
            if (k.cc > 0 && rigControllerInUse (k.cc, address)) { k.cc = 0; ++taken; }
    }
    StringArray alsoSounds;
    if (rigChain)
        for (const auto& k : panel)
            if (k.cc > 0) alsoSounds.addIfNotAlreadyThere (tr ("CC {cc}", { { "cc", String (k.cc) } }));
    const int added = engine.addEffects (address, program, slot, effects, mappings, panel);
    if (added == 0) { showStatus (tr ("Could not add {name} here.", { { "name", name } })); return; }
    markDirty();
    String said = trn (added, "Added {name} ({n} effect)", "Added {name} ({n} effects)", { { "name", name } });
    if (const int n = (int) (mappings.size() + panel.size()); n > 0) said << ", " << trn (n, "with its knob", "with its {n} knobs");
    said << ".";
    if (taken > 0) said << " " << trn (taken, "One knob it uses is already in use here and left as it was.", "{n} knobs it uses are already in use here and left as they were.");
    if (dropped > 0) said << " " << trn (dropped, "A pitch bend or pressure control cannot work here and was left out.", "{n} pitch bend or pressure controls cannot work here and were left out.");
    if (! alsoSounds.isEmpty()) said << " " << trn (alsoSounds.size(), "{controls} turns its knob from any keyboard, and still reaches the sounds too.",
                                                    "{controls} turn its knobs from any keyboard, and still reach the sounds too.", { { "controls", alsoSounds.joinIntoString (", ") } });
    if (! left.isEmpty()) said << " " << tr ("Left out: {names}.", { { "names", left.joinIntoString (", ") } });
    if (! standIns.isEmpty()) said << " " << standIns.joinIntoString ("; ") << ".";
    showStatus (said);
}

bool MainComponent::rigControllerInUse (int cc, int exceptAddress) const { return engine.rigControllerInUse (cc, exceptAddress); }

void MainComponent::showLibrary (int inputIndex, int program)
{
    if (library == nullptr) library = std::make_unique<Library> (settings);
    const auto& inputs = engine.getSetup().inputs;
    if (inputIndex < 0 || inputIndex >= (int) inputs.size()) return;
    const auto& in = inputs[(size_t) inputIndex];
    const auto& pd = in.programs[(size_t) program];
    LibraryWindow::Context ctx;
    ctx.library = library.get();
    ctx.host = &engine.getPluginHost();
    ctx.settingsFolder = settings.getFile().getParentDirectory();
    ctx.programLabel = in.name + " " + String (program).paddedLeft ('0', 3) + (pd.name.isNotEmpty() ? " \"" + pd.name + "\"" : String());
    ctx.programHasSomething = ! pd.isEmpty();
    ctx.openIntoProgram = [this, inputIndex, program] (const File& f) -> String { openSound (inputIndex, program, f); return {}; };
    ctx.writeProgramAsSound = [this, inputIndex, program] (const File& f, String& error)
    {
        auto def = engine.captureProgram (inputIndex, program);
        if (def.isEmpty()) { error = tr ("This sound is empty: nothing to share"); return false; }
        const auto kind = SfzSynth::categories().contains (def.group) ? def.group : SfzSynth::categoryOf (def.name);
        return SoundFiles::write (f, def, kind, {}, error);
    };
    LibraryWindow::show (ctx);
}

void MainComponent::chooseSamplerFile (int inputIndex, int program)
{
    gmChooser = std::make_unique<FileChooser> (tr ("A sampled instrument (an SFZ file or a Decent Sampler preset)"),
                                               File::getSpecialLocation (File::userHomeDirectory), "*.sfz;*.dspreset");
    gmChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, inputIndex, program] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == File()) return;
        String error;
        if (engine.addSlot (inputIndex, program, SamplerPluginFormat::describe (f), error))
            showStatus (tr ("Added {fileNameWithoutExtension}, a sampled instrument", { { "fileNameWithoutExtension", f.getFileNameWithoutExtension() } }));
        else
            showStatus (error);
        markDirty();
    });
}

void MainComponent::printProgramMap()
{
    const auto setup = engine.captureSetup();
    const auto title = currentFile.existsAsFile() ? currentFile.getFileNameWithoutExtension() : String (tr ("StageRig"));
    // JUCE cannot print on Linux; write HTML styled for paper and let the browser print it.
    auto out = File::getSpecialLocation (File::tempDirectory)
                   .getChildFile ("stagerig-program-map-" + String (Time::currentTimeMillis()) + ".html");
    // Include the tablet address only while the server is actually running: a
    // printed code pointing at a closed port would be worse than none.
    const auto tabletUrl = (remote != nullptr && remote->isRunning()) ? remote->getUrl() : String();
    if (! out.replaceWithText (ProgramMap::toHtml (setup, title, tabletUrl)))
    {
        showStatus (tr ("Could not write the sound map to {fullPathName}", { { "fullPathName", out.getFullPathName() } }));
        return;
    }
    OpenOutside::file (out);
    showStatus (tr ("Sound map opened in your browser — print it from there (Ctrl+P)."));
}

void MainComponent::showRateMenu (const PluginDescription& d, Component* target, std::function<void()> rated)
{
    if (! PluginRatings::canRate (d)) { showStatus (tr ("StageRig's own players are not rated: only VST, VST3, CLAP and LV2 plugins.")); return; }
    const int mine = pluginRatings->mine (d);
    PopupMenu m;
    m.addSectionHeader (tr ("How good is {name}?  {d}", { { "name", d.name }, { "d", PluginRatings::longText (pluginRatings->of (d)) } }));
    const String words[] = { tr ("Poor"), tr ("Fair"), tr ("Good"), tr ("Very good"), tr ("Excellent") };
    for (int n = 5; n >= 1; --n)
        m.addItem (n, tr ("{n} of 5: {n2}", { { "n", String (n) }, { "n2", words[n - 1] } }), true, n == mine);
    if (mine > 0) { m.addSeparator(); m.addItem (100, tr ("Take back my rating")); }
    m.addSeparator();
    m.addItem (-1, tr ("Shared with other players, without your name (one rating per computer)."), false);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [self = SafePointer<MainComponent> (this), d, rated] (int r)
    {
        if (self == nullptr || r <= 0) return;
        const int stars = r == 100 ? 0 : r;
        if (! UpdateCheck::isOn (self->settings))
        {
            self->showStatus (tr ("Ratings go with the update check, which tells the library this computer is real. Turn it on under Options > StageRig, then rate."));
            return;
        }
        self->pluginRatings->rate (d, stars, self->settings.getValue ("installId"), runningVersion(), [self, d, stars, rated] (const String& error)
        {
            if (self == nullptr) return;
            if (error.isNotEmpty()) { self->showStatus (tr ("Could not rate {name}: {error}", { { "name", d.name }, { "error", error } })); return; }
            if (rated) rated();
            self->showStatus (stars == 0 ? tr ("Your rating of {name} is taken back.", { { "name", d.name } })
                                         : tr ("Thanks: you rated {name} {stars} of 5. {d}.", { { "name", d.name }, { "stars", String (stars) }, { "d", PluginRatings::longText (self->pluginRatings->of (d)) } }));
        });
    });
}

void MainComponent::showPluginManager()
{
    auto* content = new PluginManagerComponent (engine.getPluginHost(), [this] (const String& s) { showStatus (s); });
    content->ratings = pluginRatings.get();
    content->rate = [self = SafePointer<MainComponent> (this)] (const PluginDescription& d, Component* target, std::function<void()> rated)
    {
        if (self != nullptr) self->showRateMenu (d, target, std::move (rated));
    };
    content->setSize (1080, 600);
    perf::theme::launchDialog (content, tr ("Plugins"), 0, 0);
}


//==============================================================================
/* What each option in the Options window does, by its number (OptionsWindow
   lists them; the numbers are the ones the old Options menu used). */
void MainComponent::runOption (int r)
{
    const auto& s = engine.getSetup();
    if (r == 6000)
    {
        openOrInstallVstenv ([self = SafePointer<MainComponent> (this)] (const String& t) { if (self != nullptr) self->showStatus (t); });
        return;
    }
    if (r == 6001) { showAudioSettings(); return; }
    if (r == 6002) { showPluginManager(); return; }
    if (r == 6003)
    {
        const bool show = ! settings.getBoolValue ("showOutputMeter", true);
        settings.setValue ("showOutputMeter", show);
        resized();
        showStatus (show ? tr ("The output's level is in the toolbar") : tr ("The output's level is hidden: Options, Audio and sync brings it back"));
        return;
    }
    if (r == 6010)
    {
        if (osc != nullptr) { osc.reset(); settings.setValue ("oscOn", false); showStatus (tr ("OSC control off")); return; }
        const auto err = startOsc();
        settings.setValue ("oscOn", err.isEmpty());
        showStatus (err.isEmpty() ? tr ("OSC control on: send to {hostAddress}, port {port}", { { "hostAddress", RemoteServer::getHostAddress() }, { "port", String (osc->getPort()) } })
                                  : tr ("OSC control is off: {err}", { { "err", err } }));
        return;
    }
    if (r == 6011) { showOscSettings(); return; }
    if (r == 8) { toggleRecording(); return; }
    if (r >= 3000 && r < 4000)
    {
        // The clock to follow: one device at most. Ticking the one already followed stops following it.
        const auto sources = Engine::midiClockSources();
        const auto was = engine.getClockFrom().name;
        if (r == 3999 || (r - 3000 < sources.size() && sources[r - 3000].name == was))
        {
            engine.setClockFrom ({});
            showStatus (tr ("No longer following {was}'s clock: the tempo is the rig's own again", { { "was", was } }));
        }
        else if (r - 3000 < sources.size())
        {
            engine.setClockFrom (sources[r - 3000]);
            showStatus (tr ("Following {name}'s MIDI clock: the tempo is taken from it while it runs", { { "name", sources[r - 3000].name } }));
        }
        updateTempoLabel();
        return;
    }
    if (r >= 7100 && r < 7100 + (int) std::size (perf::theme::uiSizes))
    {
        const int percent = perf::theme::uiSizes[r - 7100];
        if (percent > perf::theme::largestUiSizeThatFits()) return;
        settings.setValue ("uiSize", percent);
        settings.saveIfNeeded();
        /* After this click has been dealt with: the Options window is drawn at
           the new size too, and the menu that was clicked is part of it. */
        MessageManager::callAsync ([self = SafePointer<MainComponent> (this), percent]
        {
            perf::theme::applyUiSize (percent);
            if (self == nullptr) return;
            // The window keeps its size in its own units, so it grew or shrank on the screen: back inside the screen.
            if (auto* w = dynamic_cast<ResizableWindow*> (self->getTopLevelComponent()); w != nullptr && ! w->isFullScreen())
                if (const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds()))
                    w->setBounds (w->getBounds().constrainedWithin (d->userArea.reduced (0, 16)));
            self->showStatus (tr ("Everything is drawn at {percent}%. Options > StageRig > Size changes it.", { { "percent", String (percent) } }));
        });
        return;
    }
    if (r >= 7200 && r <= 7200 + (int) std::size (perf::i18n::languages) + 1)
    {
        // 7200 automatic, then each language, then the test language.
        const int k = r - 7200;
        const String code = k == 0 ? String() : k <= (int) std::size (perf::i18n::languages) ? String (perf::i18n::languages[k - 1].code)
                                                                                         : String (perf::i18n::testLanguage);
        settings.setValue ("language", code);
        settings.saveIfNeeded();
        /* After this click has been dealt with: words are read as windows are made, so every window is made again,
           this one and the Options window with the menu that was clicked among them. */
        MessageManager::callAsync ([self = SafePointer<MainComponent> (this)] { if (self != nullptr && self->onLanguageChosen) { auto go = self->onLanguageChosen; go(); } });
        return;
    }
    if (r >= 7000 && r <= 7002)
    {
        engine.setProgramChangesPick ((Setup::PcPicks) (r - 7000));
        markDirty();
        showStatus (r == 7000 ? tr ("Program changes now pick a sound, 000-127, on the input they come in on")
                  : r == 7001 ? tr ("Program changes now pick the part of the song in play (1 the first)")
                              : tr ("Program changes now pick the song in the set list (1 the first)"));
        return;
    }
    if (r == 5000) { chooseSampleLibrary(); return; }
    if (r == 5001) { chooseSampleZip(); return; }
    if (r >= 5100 && r < 5200)
    {
        const auto folder = settings.getFile().getParentDirectory();
        const auto libs = SfzSynth::libraries (folder);
        if (r - 5100 < libs.size())
        {
            SfzSynth::removeLibrary (folder, libs[r - 5100]);
            showStatus (tr ("{fileName} is off the list. Sounds that use its instruments keep them while the folder is there.", { { "fileName", libs[r - 5100].getFileName() } }));
        }
        return;
    }
    if (r >= 200)
    {
        const auto looks = perf::theme::allLooks (settings.getFile().getParentDirectory());
        if (r - 200 < (int) looks.size())
        {
            settings.setValue ("look", looks[(size_t) (r - 200)].name);
            settings.saveIfNeeded();
            perf::theme::changeLook (looks[(size_t) (r - 200)]);
            showStatus (tr ("Colours: {name}. The tablet takes them when its page is opened again.", { { "name", perf::theme::lookName (looks[(size_t) (r - 200)]) } }));
        }
        return;
    }
    if (r == 9)
    {
        engine.setLinkEnabled (! engine.isLinkEnabled());
        showStatus (engine.isLinkEnabled() ? tr ("Link on: the tempo and the beat are shared with everything on the network that has Link. Play waits for the next shared bar.")
                                           : tr ("Link off"));
        updateTempoLabel();
        return;
    }
    if (r == 10) { engine.setLinkStartStopSync (! engine.isLinkStartStopSync()); return; }
    if (r == 23) { engine.setClockStartStop (! engine.isClockStartStop()); return; }
    if (r == 24)
    {
        const bool on = ! perf::Autostart::isOn();
        if (! perf::Autostart::set (on))
            showStatus (tr (on ? "Could not write {file}" : "Could not remove {file}", { { "file", perf::Autostart::file().getFullPathName() } }));
        else
            showStatus (on ? tr ("StageRig now starts by itself when you log in to this computer.")
                           : tr ("StageRig no longer starts by itself."));
        return;
    }
    if (r >= 100)
    {
        const auto devices = engine.midiOutputDevices();
        if (r - 100 < devices.size())
        {
            const auto& d = devices[r - 100];
            engine.setClockTo (d, ! engine.sendsClockTo (d.identifier));
            showStatus (engine.sendsClockTo (d.identifier) ? tr ("Sending MIDI clock to {name} at the rig's tempo; Start and Stop with the backing track", { { "name", d.name } })
                                                            : tr ("No longer sending MIDI clock to {name}", { { "name", d.name } }));
        }
        return;
    }
    switch (r)
    {
        case 1: engine.setPreloadAllPrograms (! s.preloadAllPrograms); break;
        case 2: engine.setHoldAcrossChange (! s.holdAcrossChange); break;
        case 17:
        {
            const bool on = settings.getValue ("soundsNews") == "0";
            settings.setValue ("soundsNews", on ? "1" : "0");
            if (on) { lastSoundsCheck = -1.0e12; checkForSounds(); }
            showSoundsButton();
            break;
        }
        case 18: openDemo(); break;
        case 16: showSoundsDownload (settings, false, [self = SafePointer<MainComponent> (this)] (const String& t) { if (self != nullptr) self->showStatus (t); }); break;
        case 3: engine.refreshMidiDevices(); showStatus (tr ("MIDI devices rescanned")); break;
        case 4: printProgramMap(); break;
        case 5: showOutputs(); break;
        case 19: showSends (-1); break;
        case 20: showMixer(); break;
        case 21: showMidiMonitor(); break;
        case 7: chooseGmSoundfont(); break;
        case 11: showShowCheck(); break;
        case 12: showControllers(); break;
        case 13: showPedals(); break;
        case 14:
        {
            const bool on = ! UpdateCheck::isOn (settings);
            settings.setValue ("updateCheck", on ? "1" : "0");
            settings.setValue ("updateCheckedDay", String());
            settings.saveIfNeeded();
            lastUpdateAttempt = -1.0e12;
            if (on) checkForUpdates();
            showUpdateButton();
            showStatus (on ? tr ("StageRig looks for a newer version once a day; a button down here says when there is one.")
                           : tr ("StageRig no longer looks for updates. The newest is always on github.com/dguedry/stagerig."));
            break;
        }
        default: break;
    }
}

//==============================================================================
/* The computer's own volume for the interface StageRig plays into (PipeWire's)
   turns StageRig's sound down after it is mixed: level and quality lost for
   nothing, and a level that is not where a player looks for it. The first time
   an interface is found below 100%, StageRig offers once to move that to its
   own outputs: they go down by exactly what the computer took off, then the
   computer's goes to 100%, so nothing gets louder. Never by itself -- on
   headphones a sudden 100% could hurt. */
void MainComponent::checkSystemVolume()
{
    const auto sink = SystemVolume::forDevice (engine.getDeviceManager());
    if (sink.name.isEmpty() || sink.percent <= 0 || sink.percent >= 100) return;      // none, muted on purpose, or already full
    const auto key = "systemVolumeAsked." + sink.name;
    if (settings.containsKey (key)) return;
    settings.setValue (key, "1");
    settings.saveIfNeeded();
    if (engine.getSetup().outputs.empty()) return;
    const double move = jmax (-60.0, sink.db);
    const String by = tr ("{move} dB", { { "move", String (std::abs (move), 1) } });
    perf::confirm (tr ("The computer is turning StageRig down"),
                   tr ("Linux has {description} at {percent}%. That turns StageRig's sound down after StageRig has mixed it, which costs level and quality, and puts the volume where you would not look for it.\n\nMove it to StageRig? StageRig's outputs go down by {by} and the computer's volume for this interface goes to 100%, so the rig sounds just as loud as now. Set the level from then on in Options > Audio and sync > Outputs and master effects. Other programs playing on {description2} will be louder.\n\nCancel leaves it as it is, and StageRig will not ask again for this interface.", { { "description", sink.description }, { "percent", String (sink.percent) }, { "by", by }, { "description2", sink.description } }),
                   tr ("Move it to StageRig"),
                   [self = SafePointer<MainComponent> (this), sink, move]
    {
        if (self == nullptr) return;
        auto& e = self->engine;
        for (int o = 0; o < (int) e.getSetup().outputs.size(); ++o)
            e.setOutputGainDb (o, (float) jlimit (-60.0, 12.0, (double) e.getSetup().outputs[(size_t) o].gainDb + move));
        self->markDirty();
        if (SystemVolume::setPercent (sink.name, 100))
            self->showStatus (tr ("The computer's volume for {description} is 100%; StageRig's outputs went down {move} dB to match. The level is now in Outputs and master effects.", { { "description", sink.description }, { "move", String (std::abs (move), 1) } }));
        else
        {
            for (int o = 0; o < (int) e.getSetup().outputs.size(); ++o)       // the computer said no: put StageRig's back
                e.setOutputGainDb (o, (float) jlimit (-60.0, 12.0, (double) e.getSetup().outputs[(size_t) o].gainDb - move));
            self->showStatus (tr ("Could not change the computer's volume for {description}; nothing was changed.", { { "description", sink.description } }));
        }
    });
}

} // namespace perf
