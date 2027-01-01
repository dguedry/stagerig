#pragma once

#include "Engine.h"
#include "Theme.h"
#include "LowLatency.h"
#include "I18n.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace perf
{

/** Audio settings: a live-latency section (PipeWire quantum, clock takeover,
    realtime status) above JUCE's device selector. */
class AudioSettingsComponent : public juce::Component,
                               private juce::Timer,
                               private juce::ChangeListener
{
public:
    AudioSettingsComponent (Engine& e, juce::PropertiesFile& s, std::function<void (const juce::String&)> statusCb)
        : engine (e), settings (s), onStatus (std::move (statusCb)),
          selector (e.getDeviceManager(), 0, 64, 1, 64, false, false, true, false)
    {
        addAndMakeVisible (title);
        title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, juce::Colours::white);

        addAndMakeVisible (quantumLabel);
        addAndMakeVisible (quantumBox);
        for (int q : { 32, 64, 128, 256, 512, 1024 })
            quantumBox.addItem (tr ("{n} samples  ({ms} ms @ 48 kHz)", { { "n", juce::String (q) }, { "ms", juce::String (1000.0 * q / 48000.0, 2) } }), q);
        quantumBox.setSelectedId (settings.getIntValue ("pipewireQuantum", 128), juce::dontSendNotification);
        quantumBox.setTooltip (tr ("Buffer size StageRig asks PipeWire for. Smaller = lower latency, more CPU headroom needed. 128 is a good live default; 64 if the machine is quiet."));

        addAndMakeVisible (takeover);
        takeover.setToggleState (settings.getBoolValue ("pipewireTakeover", true), juce::dontSendNotification);
        takeover.setTooltip (tr ("Every audio app on this computer is held at this buffer size and 48 kHz while StageRig is open, and put back when it quits. Turn this on when another app has forced a big buffer and StageRig cannot get a small one."));

        addAndMakeVisible (performance);
        performance.setToggleState (settings.getBoolValue ("performanceMode", true), juce::dontSendNotification);
        performance.setTooltip (tr ("Holds the computer in its performance power mode while StageRig runs, so the processor "
                                    "does not slow down between notes and answer late (a cause of crackle). Put back when StageRig quits."));
        performance.onClick = [this]
        {
            auto apply = [this] (bool on)
            {
                settings.setValue ("performanceMode", on);
                settings.saveIfNeeded();
                const bool ok = LowLatency::holdPerformanceMode (on);
                std::fprintf (stderr, "[audio] performance power mode turned %s in Audio...\n", on ? "on" : "OFF");
                if (on && ! ok && onStatus) onStatus (tr ("This computer has no performance power mode to hold (power-profiles-daemon)."));
                refreshStatus();
            };
            if (performance.getToggleState()) { apply (true); return; }
            // Off is asked about: one stray click here was an evening of crackle, with nothing to say why.
            performance.setToggleState (true, juce::dontSendNotification);
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, tr ("Turn performance power mode off?"),
                tr ("Without it the processor slows down between notes, plugins answer late and the sound can crackle. Leave it on for playing live."),
                tr ("Turn it off"), tr ("Leave it on"), this,
                juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<AudioSettingsComponent> (this), apply] (int r)
                {
                    if (safe == nullptr || r != 1) return;
                    safe->performance.setToggleState (false, juce::dontSendNotification);
                    apply (false);
                }));
        };

        addAndMakeVisible (volumeLabel);
        addAndMakeVisible (volumeSlider);
        volumeSlider.setRange (0.0, 100.0, 1.0);
        volumeSlider.setScrollWheelEnabled (false);
        volumeSlider.setTextValueSuffix ("%");
        volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
        volumeSlider.setTooltip (tr ("Linux's own volume for this interface (the desktop's volume slider), for every program on it, applied after StageRig's levels. "
                                     "100% passes StageRig through untouched: set loudness with StageRig and your amplifier."));
        volumeSlider.onValueChange = [this] { volumeWanted (juce::roundToInt (volumeSlider.getValue())); };
        addAndMakeVisible (fullBtn);
        fullBtn.setTooltip (tr ("Pass StageRig's sound through at full level. Turn your speakers or headphones down first: this can be a big jump."));
        fullBtn.onClick = [this] { volumeSlider.setValue (100.0, juce::sendNotificationSync); };
        addAndMakeVisible (volumeNote);
        volumeNote.setFont (juce::FontOptions (12.0f));
        volumeNote.setColour (juce::Label::textColourId, perf::theme::textDim);

        addAndMakeVisible (applyBtn);
        applyBtn.setTooltip (tr ("Close and reopen the audio device. Use it when the sound has stopped: after the computer's "
                                 "sound system restarted, or an audio device came back."));
        quantumBox.onChange = [this] { whileBusy ([this] { apply(); }); };
        takeover.onClick = [this] { whileBusy ([this] { holdSystem (takeover.getToggleState()); apply(); }); };
        addAndMakeVisible (keptNote);
        keptNote.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (typeNote);
        typeNote.setFont (juce::FontOptions (12.5f));
        typeNote.setJustificationType (juce::Justification::topLeft);
        typeNote.setColour (juce::Label::textColourId, perf::theme::text.withAlpha (0.85f));
        keptNote.setColour (juce::Label::textColourId, perf::theme::textDim);
        applyBtn.onClick = [this] { whileBusy ([this] { apply(); }); };

        addAndMakeVisible (status);
        status.setFont (juce::FontOptions (12.0f));
        status.setColour (juce::Label::textColourId, perf::theme::textDim);
        status.setJustificationType (juce::Justification::topLeft);

        addAndMakeVisible (selector);
        addChildComponent (busy);
        busy.setAlwaysOnTop (true);
        watchLists (selector);
        engine.getDeviceManager().addChangeListener (this);
        /* A click here, or in a list dropped down from here, is someone
           choosing: the engine keeps what is chosen and leaves the device
           alone meanwhile. The window merely left open is not (a rig played
           with it open must recover as any other), so every click anywhere is
           looked at, and those in this window or in a menu count. */
        juce::Desktop::getInstance().addGlobalMouseListener (this);
        lastType = engine.getDeviceManager().getCurrentAudioDeviceType();
        engine.setAudioWindowOpen (true);
        showForType();
        refreshStatus();
        refreshVolume();
        startTimer (1000);
    }

    ~AudioSettingsComponent() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener (this);
        engine.getDeviceManager().removeChangeListener (this);
        engine.setAudioWindowOpen (false);
    }

    void mouseDown (const juce::MouseEvent& e) override       { touched (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override { touched (e); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        title.setBounds (r.removeFromTop (22));
        if (onPipeWire())       // PipeWire's buffer: only there when StageRig plays through it
        {
            auto row = r.removeFromTop (26);
            quantumLabel.setBounds (row.removeFromLeft (120));
            quantumBox.setBounds (row.removeFromLeft (260));
            r.removeFromTop (6);
            takeover.setBounds (r.removeFromTop (24));
        }
        performance.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        if (onPipeWire())       // the computer's volume for the output: PipeWire's, as the buffer above
        {
            auto vol = r.removeFromTop (26);
            volumeLabel.setBounds (vol.removeFromLeft (120));
            fullBtn.setBounds (vol.removeFromRight (70)); vol.removeFromRight (8);
            volumeSlider.setBounds (vol);
            volumeNote.setBounds (r.removeFromTop (18).withTrimmedLeft (120));
            r.removeFromTop (4);
        }
        // As tall as what it says: on ALSA that is a line or two, not the eight JACK can need.
        status.setBounds (r.removeFromTop (onPipeWire() ? 118 : 62));
        r.removeFromTop (8);
        typeNote.setBounds (r.removeFromTop (80));
        r.removeFromTop (4);
        auto bottom = r.removeFromBottom (28);
        applyBtn.setBounds (bottom.removeFromRight (150));
        bottom.removeFromRight (10);
        keptNote.setBounds (bottom);
        r.removeFromBottom (6);
        selector.setBounds (r);
        busy.setBounds (getLocalBounds());
    }

private:
    void touched (const juce::MouseEvent& e)
    {
        auto* at = e.eventComponent != nullptr ? e.eventComponent->getTopLevelComponent() : nullptr;
        if (at == nullptr) return;
        // This window, or a top-level thing that is no window of the app's: a dropped-down list.
        if (at == getTopLevelComponent() || dynamic_cast<juce::TopLevelWindow*> (at) == nullptr)
            engine.noteAudioWindowTouched();
    }

    /** The top buffer size and the system takeover are PipeWire's: on ALSA, StageRig
       has the interface to itself and its buffer is the one in the device section below. */
    bool onPipeWire() const { return engine.getDeviceManager().getCurrentAudioDeviceType() != "ALSA"; }

    void showForType()
    {
        const bool pw = onPipeWire();
        quantumLabel.setVisible (pw);
        quantumBox.setVisible (pw);
        takeover.setVisible (pw);
        for (auto* c : std::initializer_list<juce::Component*> { &volumeLabel, &volumeSlider, &fullBtn, &volumeNote }) c->setVisible (pw);
        resized();
    }

    /** Ticked: the whole computer is held at StageRig's buffer size, the clock as it was
        kept until StageRig quits (Main puts it back). Unticked: put back now. */
    void holdSystem (bool hold)
    {
        if (hold)
        {
            if (! settings.getBoolValue ("clockSaved", false))
            {
                const auto was = LowLatency::readClock();
                settings.setValue ("clockForceQuantum", was.forceQuantum);
                settings.setValue ("clockForceRate", was.forceRate);
                settings.setValue ("clockQuantum", was.quantum);
                settings.setValue ("clockRate", was.rate);
                settings.setValue ("clockSaved", true);
            }
        }
        else if (settings.getBoolValue ("clockSaved", false))
        {
            LowLatency::restoreClock ({ settings.getValue ("clockForceQuantum"), settings.getValue ("clockForceRate"),
                                        settings.getValue ("clockQuantum"), settings.getValue ("clockRate") });
            settings.removeValue ("clockSaved");
        }
        settings.saveIfNeeded();
    }

    void apply()
    {
        const int q = quantumBox.getSelectedId();
        settings.setValue ("pipewireQuantum", q);
        settings.setValue ("pipewireTakeover", takeover.getToggleState());
        settings.saveIfNeeded();
        LowLatency::setRequestedQuantum (q, 48000);
        if (takeover.getToggleState()) LowLatency::forceClock (q, 48000);
        engine.reopenAudioAsChosen();
        refreshStatus();
        if (onStatus) onStatus (tr ("Audio reopened, at {n} samples.", { { "n", juce::String (q) } }));
    }

    void refreshStatus()
    {
        juce::String txt;
        if (auto* d = engine.getDeviceManager().getCurrentAudioDevice())
        {
            const double sr = d->getCurrentSampleRate();
            const int smp = engine.getLastBlockSize() > 0 ? engine.getLastBlockSize() : d->getCurrentBufferSizeSamples();
            // By the name it is chosen by below, not the driver's ("SL, USB Audio; Direct hardware device without any conversions").
            const auto chosen = engine.getDeviceManager().getAudioDeviceSetup().outputDeviceName;
            txt << tr ("{type} / {device}:  {rate} kHz, {n} samples per block ({ms} ms), output latency {latency} ms",
                       { { "type", d->getTypeName() }, { "device", chosen.isNotEmpty() ? chosen : d->getName() }, { "rate", juce::String (sr / 1000.0, 1) },
                         { "n", juce::String (smp) }, { "ms", juce::String (1000.0 * smp / sr, 1) },
                         { "latency", juce::String (1000.0 * d->getOutputLatencyInSamples() / sr, 1) } });
            if (d->getTypeName() == "JACK")
                txt << (LowLatency::pipeWireJackLoaded() ? tr ("  (PipeWire graph)") : tr ("  (JACK server)"));
            else if (d->getTypeName() == "ALSA")
                txt << tr ("  (direct to the interface; its buffer size is set below)");
        }
        else txt << tr ("no audio device open");
        for (const auto& w : engine.deviceWarnings()) txt << "\n" << tr ("WARNING: {warning}", { { "warning", w } });
        txt << "\n" << LowLatency::realtimeSchedulingHint();
        if (settings.getBoolValue ("performanceMode", true))
            txt << "\n" << (LowLatency::performanceModeHeld() ? tr ("Processor held at full speed (performance power mode)")
                                                               : tr ("WARNING: the processor could not be held at full speed: no performance power mode here"))
                << (LowLatency::processorHeldAwake() ? "\n" + tr ("Processor kept out of deep sleep") : juce::String());
        else
            txt << "\n" << tr ("WARNING: performance power mode is off, so the processor can slow down between notes and the sound crackle");
        // The rest is the computer's sound system's, which StageRig does not play through on ALSA.
        if (! onPipeWire())
        {
            status.setText (txt, juce::dontSendNotification);
            status.setColour (juce::Label::textColourId, LowLatency::realtimeSchedulingAvailable() ? perf::theme::textDim : juce::Colours::orange);
            return;
        }
        const auto clock = LowLatency::readClock();
        if (clock.forceQuantum.isNotEmpty() && clock.forceQuantum != "0")
            txt << "\n" << (clock.forceRate.isNotEmpty() && clock.forceRate != "0"
                                    ? tr ("System buffer forced to {n} samples at {rate} Hz", { { "n", clock.forceQuantum }, { "rate", clock.forceRate } })
                                    : tr ("System buffer forced to {n} samples", { { "n", clock.forceQuantum } }));
        const int wanted = settings.getBoolValue ("pipewireTakeover", true) ? settings.getIntValue ("pipewireQuantum", 128) : 0;
        if (onPipeWire() && wanted > 0 && engine.getLastBlockSize() > wanted)
            txt << "\n" << tr ("WARNING: the system is running a {now}-sample buffer, not the {wanted} you asked for. "
                               "Another application (Bitwig, for example) has forced it: close it, or set its buffer to {wanted2}.",
                               { { "now", juce::String (engine.getLastBlockSize()) }, { "wanted", juce::String (wanted) }, { "wanted2", juce::String (wanted) } });
        else if (clock.quantum.isNotEmpty())
            txt << "\n" << tr ("System buffer {n} samples at {rate} Hz (not forced)", { { "n", clock.quantum }, { "rate", clock.rate } });
        status.setText (txt, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, LowLatency::realtimeSchedulingAvailable() ? perf::theme::textDim : juce::Colours::orange);
    }

    //==============================================================================
    /* The computer's volume for the chosen output (PipeWire's, through pactl): the
       JACK output's name is the output's description there, and ALSA's default
       device is the system's default output. Anything else has no such volume. */
    static juce::String runPactl (const juce::StringArray& args)
    {
        juce::ChildProcess p;
        juce::StringArray cmd { "pactl" };
        cmd.addArray (args);
        if (! p.start (cmd)) return {};
        auto out = p.readAllProcessOutput();
        return p.getExitCode() == 0 ? out : juce::String();
    }

    /** The system output StageRig plays into, as { name, description }, or empty. */
    std::pair<juce::String, juce::String> systemOutput() const
    {
        auto& dm = engine.getDeviceManager();
        const auto type = dm.getCurrentAudioDeviceType();
        const auto out = dm.getAudioDeviceSetup().outputDeviceName;
        juce::String wantName, wantDesc;
        if (type == "JACK") wantDesc = out;
        else if (type == "ALSA" && out.contains ("PipeWire")) wantName = runPactl ({ "get-default-sink" }).trim();
        else return {};
        if (wantDesc.isEmpty() && wantName.isEmpty()) return {};
        for (const auto& sink : sinks)
            if ((wantDesc.isNotEmpty() && sink.second == wantDesc) || (wantName.isNotEmpty() && sink.first == wantName))
                return sink;
        return {};
    }

    void refreshVolume()
    {
        sinks.clear();
        volumes.clear();
        const auto parsed = juce::JSON::parse (runPactl ({ "-f", "json", "list", "sinks" }));
        if (auto* arr = parsed.getArray())
            for (const auto& s : *arr)
            {
                const juce::String name = s["name"].toString(), desc = s["description"].toString();
                int percent = -1;
                if (auto* chans = s["volume"].getDynamicObject())
                    for (const auto& ch : chans->getProperties())
                    {
                        percent = ch.value["value_percent"].toString().upToFirstOccurrenceOf ("%", false, false).getIntValue();
                        break;
                    }
                sinks.push_back ({ name, desc });
                volumes.push_back (percent);
            }

        const auto out = systemOutput();
        sinkName = out.first;
        int percent = -1;
        for (size_t i = 0; i < sinks.size(); ++i)
            if (sinks[i].first == sinkName) percent = volumes[i];

        const bool known = sinkName.isNotEmpty() && percent >= 0;
        volumeSlider.setEnabled (known);
        fullBtn.setEnabled (known && percent != 100);
        if (! known)
        {
            volumeNote.setText (tr ("This interface has no Linux volume of its own: StageRig's outputs set the level."), juce::dontSendNotification);
            return;
        }
        if (! volumeSlider.isMouseButtonDown() && pendingVolume < 0)
            volumeSlider.setValue (juce::jmin (100, percent), juce::dontSendNotification);
        volumeNote.setText (percent >= 100 ? tr ("{device}: 100%, StageRig's sound untouched. Set the level in StageRig's outputs.", { { "device", out.second } })
                                           : tr ("{device}: turned down by Linux, for every program on it. 100% is best: set the level in StageRig's outputs.", { { "device", out.second } }),
                            juce::dontSendNotification);
    }

    void volumeWanted (int percent)
    {
        if (sinkName.isEmpty()) return;
        const bool waiting = pendingVolume >= 0;
        pendingVolume = percent;
        if (waiting) return;        // one pactl at a time while the slider moves
        juce::Timer::callAfterDelay (60, [sp = juce::Component::SafePointer<AudioSettingsComponent> (this)]
        {
            if (sp == nullptr) return;
            const int v = sp->pendingVolume;
            runPactl ({ "set-sink-volume", sp->sinkName, juce::String (v) + "%" });
            sp->pendingVolume = -1;
            if (juce::roundToInt (sp->volumeSlider.getValue()) != v) sp->volumeWanted (juce::roundToInt (sp->volumeSlider.getValue()));
            else sp->refreshVolume();
        });
    }

    void timerCallback() override { refreshStatus(); refreshVolume(); watchLists (selector); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        /* Just switched to ALSA: no input to start with. An input on another card
           than the output is two clocks drifting apart (crackle), and it takes
           that card from the desktop too; choose one if you use a mic or line in. */
        const auto type = engine.getDeviceManager().getCurrentAudioDeviceType();
        if (type == "ALSA" && lastType.isNotEmpty() && lastType != "ALSA")
        {
            auto& dm = engine.getDeviceManager();
            auto setup = dm.getAudioDeviceSetup();
            if (setup.inputDeviceName.isNotEmpty())
            {
                setup.inputDeviceName = {};
                setup.useDefaultInputChannels = false;
                setup.inputChannels.clear();
                lastType = type;
                dm.setAudioDeviceSetup (setup, true);
            }
        }
        lastType = type;
        showForType();
        refreshStatus();
        refreshVolume();
        // The device section has made its lists anew: they say "reopening" as well.
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AudioSettingsComponent> (this)]
                                         { if (sp != nullptr) sp->watchLists (sp->selector); });
    }
    juce::String lastType;

    //==============================================================================
    /* Changing the device type, the device, its rate or its buffer closes the
       audio and opens it again, and every plugin is prepared for the new rate
       and buffer in turn: seconds, on this thread, with the window unable to
       draw. So the window says what it is doing first. The notice is drawn at
       once (nothing is painted again until the work is done, which is why it
       stands still) and taken away when the audio is open. */
    struct BusyNotice final : juce::Component
    {
        BusyNotice() { setInterceptsMouseClicks (true, true); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (perf::theme::bgPane.withAlpha (0.82f));
            auto box = getLocalBounds().withSizeKeepingCentre (300, 96);
            g.setColour (perf::theme::bgPanel);
            g.fillRoundedRectangle (box.toFloat(), 8.0f);
            g.setColour (perf::theme::border.brighter (0.25f));
            g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 8.0f, 1.0f);
            auto wheel = box.removeFromLeft (84).withSizeKeepingCentre (36, 36);
            getLookAndFeel().drawSpinningWaitAnimation (g, juce::Colours::white, wheel.getX(), wheel.getY(), wheel.getWidth(), wheel.getHeight());
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (tr ("Reopening audio..."), box.removeFromTop (54).withTrimmedTop (22), juce::Justification::centredLeft);
            g.setColour (perf::theme::textDim);
            g.setFont (juce::FontOptions (12.5f));
            g.drawText (tr ("Getting every plugin ready."), box.withTrimmedBottom (20), juce::Justification::centredLeft);
        }
    };

    /** Does `work` with the notice up. `work` may delete the list it was called from. */
    void whileBusy (std::function<void()> work)
    {
        if (busy.isVisible()) { work(); return; }      // already inside one: the notice is up
        juce::Component::SafePointer<AudioSettingsComponent> sp (this);
        busy.setVisible (true);
        busy.toFront (false);
        if (auto* peer = getPeer()) peer->performAnyPendingRepaintsNow();
        work();
        if (sp != nullptr) sp->busy.setVisible (false);
    }

    /** A list's own work, done with the notice up. */
    struct BusyCall
    {
        juce::Component::SafePointer<AudioSettingsComponent> owner;
        std::function<void()> then;
        void operator()() const
        {
            auto work = then;       // copies: the list, and this with it, may be gone before the work is done
            auto sp = owner;
            if (auto* self = sp.getComponent()) self->whileBusy (work);
            else work();
        }
    };

    /** Every list in the device section does its work with the notice up. JUCE
        makes these lists again, or gives them their work again, as devices
        change, so this is asked again after each change and once a second;
        a list that already has the notice is left as it is. */
    void watchLists (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            if (auto* box = dynamic_cast<juce::ComboBox*> (child))
                if (box->onChange && box->onChange.target<BusyCall>() == nullptr)
                    box->onChange = BusyCall { this, std::move (box->onChange) };
            watchLists (*child);
        }
    }
    BusyNotice busy;

    Engine& engine;
    juce::PropertiesFile& settings;
    std::function<void (const juce::String&)> onStatus;
    juce::Label title { {}, tr ("LEVEL AND LATENCY") }, quantumLabel { {}, tr ("Buffer size") }, status;
    juce::ComboBox quantumBox;
    juce::ToggleButton performance { tr ("Keep the processor at full speed while StageRig runs") };
    juce::ToggleButton takeover { tr ("Make the whole system use this buffer size while StageRig runs") };
    juce::TextButton applyBtn { tr ("Reopen audio") }, fullBtn { "100%" };
    juce::Label volumeLabel { {}, tr ("Linux volume") }, volumeNote,
                keptNote { {}, tr ("Every change here takes effect at once and is kept.") },
                typeNote { {}, tr ("Device type: choose JACK for the least delay. It plays through the computer's sound system, "
                               "which keeps little sound waiting and shares the interface with other apps. ALSA gives StageRig "
                               "the interface to itself, with nothing in between, but keeps four buffers of sound waiting: more "
                               "delay at the same buffer size. Use it when the sound system itself is the trouble. Either way "
                               "StageRig reconnects a device switched off and on.") };
    juce::Slider volumeSlider;
    std::vector<std::pair<juce::String, juce::String>> sinks;   // { name, description }
    std::vector<int> volumes;
    juce::String sinkName;
    int pendingVolume = -1;
    juce::AudioDeviceSelectorComponent selector;
};

} // namespace perf
