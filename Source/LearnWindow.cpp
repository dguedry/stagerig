#include "LearnWindow.h"
#include "Theme.h"
#include "FitRow.h"

namespace perf
{
using namespace juce;

namespace
{
    using namespace perf::theme;
    using Job = Engine::ControlJob;
    using Kind = Job::Kind;
    using By = Job::By;
    using Meets = Engine::Meets;

    SurfaceHub* learnHub = nullptr;

    bool isRigAddress (int address) { return Engine::isOutputAddress (address) || Engine::isSendAddress (address); }

    /** What they do, a line each: "Drive  (in 3 sounds)". */
    String listJobs (const std::vector<Job>& jobs)
    {
        // The same thing in many sounds is said once
        std::vector<std::pair<String, std::pair<int, String>>> said;
        for (const auto& j : jobs)
        {
            auto it = std::find_if (said.begin(), said.end(), [&] (const auto& s) { return s.first == j.what; });
            if (it == said.end()) said.push_back ({ j.what, { 1, j.where } });
            else ++it->second.first;
        }
        StringArray lines;
        for (int i = 0; i < (int) said.size() && i < 3; ++i)
            lines.add (said[(size_t) i].first + "  (" + (said[(size_t) i].second.first == 1 ? said[(size_t) i].second.second
                                                          : trn (said[(size_t) i].second.first, "in {n} sound", "in {n} sounds")) + ")");
        if ((int) said.size() > 3) lines.add (tr ("and {n} more", { { "n", String ((int) said.size() - 3) } }));
        return lines.joinIntoString ("\n");
    }

    /** One of two ways: a round mark, not a tick. */
    struct Choice : public ToggleButton
    {
        void paintButton (Graphics& g, bool over, bool) override
        {
            const auto dot = getLocalBounds().toFloat().removeFromLeft (26.0f).withSizeKeepingCentre (16.0f, 16.0f);
            g.setColour (over ? theme::text : textDim);
            g.drawEllipse (dot, 1.4f);
            if (getToggleState()) { g.setColour (accent); g.fillEllipse (dot.reduced (3.5f)); }
            g.setColour (theme::text);
            g.setFont (FontOptions (15.0f));
            g.drawFittedText (getButtonText(), getLocalBounds().withTrimmedLeft (30), Justification::centredLeft, 1, 0.8f);
        }
    };

    class LearnWindow : public Component, private Engine::Listener
    {
    public:
        LearnWindow (Engine& e, Job j, std::function<void (const String&)> d, MappingDef f)
            : engine (e), hub (learnHub), job (std::move (j)), fresh (std::move (f)), done (std::move (d))
        {
            for (const auto& has : engine.controlJobs())
                if (has.isSame (job)) { now = has; if (job.what.isEmpty()) job.what = has.what; }

            title.setText (tr ("What should control \"{name}\"?", { { "name", job.what } }), dontSendNotification);
            title.setFont (FontOptions (17.0f, Font::bold));
            ask.setText (job.kind == Kind::songPart ? tr ("Press a key you do not play in this song, a pad, a button or a pedal.")
                         : job.kind == Kind::pedal || job.kind == Kind::button ? tr ("Press a pedal, a pad or a button.")
                                                                              : tr ("Move a knob, slider, wheel or pedal."), dontSendNotification);
            ask.setColour (Label::textColourId, textDim);
            heard.setFont (FontOptions (19.0f, Font::bold));
            heard.setJustificationType (Justification::centred);
            for (auto* l : { &title, &ask, &heard, &reach, &clash })
            {
                l->setMinimumHorizontalScale (0.8f);
                addAndMakeVisible (l);
            }
            for (auto* l : { &reach, &clash }) l->setJustificationType (Justification::topLeft);
            reach.setColour (Label::textColourId, textDim);
            clash.setColour (Label::textColourId, amber);

            // The same knob in the input's other sounds: the only place there is a choice of how far it reaches
            if (job.kind == Kind::panelKnob && job.a >= 0)
            {
                const auto mine = engine.getPanel (job.a, job.b, job.c);
                const bool isSwitch = isPositiveAndBelow (job.d, (int) mine.size()) && mine[(size_t) job.d].isSwitch;
                const auto& programs = engine.getSetup().inputs[(size_t) job.a].programs;
                for (int p = 0; p < (int) programs.size(); ++p)
                {
                    if (p == job.b) continue;
                    std::map<int, int> places;
                    for (const auto& k : programs[(size_t) p].panel)
                    {
                        const int place = places[k.slot]++;
                        if (k.isSwitch != isSwitch || ! k.name.trim().equalsIgnoreCase (job.what.trim())) continue;
                        Job other = job;
                        other.b = p; other.c = k.slot; other.d = place;
                        alike.push_back (other);
                        break;                          // one a sound: two knobs of one name are two things
                    }
                }
            }
            for (auto* b : { &here, &everywhere }) { b->setRadioGroupId (1); b->onClick = [this] { refresh(); }; addChildComponent (b); }
            here.setButtonText (tr ("In this sound only"));
            here.setToggleState (true, dontSendNotification);
            if (! alike.empty())
                everywhere.setButtonText (tr ("In all {n} sounds on {input} that have a \"{name}\"", { { "n", String ((int) alike.size() + 1) },
                                          { "input", engine.getSetup().inputs[(size_t) job.a].name }, { "name", job.what } }));
            reach.setText (reachText(), dontSendNotification);

            for (auto* b : { &replace, &both }) { b->setRadioGroupId (2); addChildComponent (b); }
            replace.setToggleState (true, dontSendNotification);
            both.setButtonText (tr ("From now on it does both"));

            onKnobBtn.onClick = [this] { putOnKnob(); };
            addChildComponent (onKnobBtn);
            forgetBtn.setButtonText (tr ("Forget"));
            forgetBtn.setTooltip (tr ("Nothing on the keyboard controls it any more"));
            forgetBtn.onClick = [this]
            {
                for (const auto& j : targets()) for (const auto& has : engine.controlJobs()) if (has.isSame (j)) { engine.forgetControlJob (has); break; }
                finish (tr ("Nothing on the keyboard controls {name} any more.", { { "name", job.what } }));
            };
            cancelBtn.onClick = [this] { close(); };
            okBtn.onClick = [this] { apply(); };
            okBtn.addShortcut (KeyPress (KeyPress::returnKey));
            okBtn.setColour (TextButton::buttonColourId, accentDim);
            for (auto* b : { &forgetBtn, &cancelBtn, &okBtn }) addAndMakeVisible (b);

            engine.addListener (this);
            engine.catchControls (job.kind == Kind::songPart ? Engine::Catching::presses
                                  : job.kind == Kind::pedal || job.kind == Kind::button ? Engine::Catching::pedals : Engine::Catching::controls);
            if (hub != nullptr)
                hub->caught = [this] (int input, int knob, const String& button) { if (knob >= 0) ownKnob (input, knob); else ownButton (input, button); };
            refresh();
        }

        ~LearnWindow() override
        {
            if (hub != nullptr) hub->caught = nullptr;
            engine.catchControls (Engine::Catching::none);
            engine.removeListener (this);
        }

        void paint (Graphics& g) override
        {
            g.fillAll (bgPanel);
            g.setColour (got.isTaught() ? accentDim : bgRow);
            g.fillRoundedRectangle (heard.getBounds().toFloat(), 6.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (margin, 14);
            title.setBounds (r.removeFromTop (26));
            ask.setBounds (r.removeFromTop (22)); r.removeFromTop (6);
            heard.setBounds (r.removeFromTop (54)); r.removeFromTop (8);
            if (here.isVisible())
                for (auto* b : { &here, &everywhere }) b->setBounds (r.removeFromTop (26));
            else reach.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            if (clash.isVisible()) { clash.setBounds (r.removeFromTop (heightOf (clash))); r.removeFromTop (2); }
            if (both.isVisible()) for (auto* b : { &replace, &both }) b->setBounds (r.removeFromTop (26));
            if (onKnobBtn.isVisible()) onKnobBtn.setBounds (r.removeFromTop (30).withTrimmedLeft (4));
            auto row = getLocalBounds().reduced (margin, 14).removeFromBottom (30);
            okBtn.setBounds (row.removeFromRight (90)); row.removeFromRight (8);
            cancelBtn.setBounds (row.removeFromRight (roomFor (cancelBtn, 90, 30)));
            if (forgetBtn.isVisible()) forgetBtn.setBounds (row.removeFromLeft (roomFor (forgetBtn, 90, 30)));
        }

    private:
        static constexpr int margin = 18, width = 520;

        int heightOf (const Label& l) const
        {
            AttributedString s;
            s.append (l.getText(), l.getFont());
            TextLayout t;
            t.createLayout (s, (float) (width - 2 * margin - 14));
            return roundToInt (t.getHeight()) + 10;
        }

        String reachText() const
        {
            const auto& su = engine.getSetup();
            auto nameOf = [&] (int input) { return isPositiveAndBelow (input, (int) su.inputs.size()) ? su.inputs[(size_t) input].name : String(); };
            switch (job.kind)
            {
                case Kind::songPart: return tr ("Works while this song is up, and is itself again in every other song.");
                case Kind::pedal:
                case Kind::outputVolume: return tr ("Works from any keyboard, in every sound.");
                case Kind::physicalKnob:
                case Kind::button: return tr ("Works in every sound on {input}.", { { "input", nameOf (job.input) } });
                case Kind::mapping:
                case Kind::panelKnob: break;
            }
            if (isRigAddress (job.a))                  return tr ("Works from any keyboard, in every sound.");
            if (Engine::isSharedAddress (job.a))       return tr ("Works in every sound that plays this shared instrument.");
            if (Engine::isInputRackAddress (job.a))    return tr ("Works in every sound on {input}.", { { "input", nameOf (Engine::inputFromRackAddress (job.a)) } });
            return tr ("Works in this sound only.");
        }

        /** The input whose keyboard has to send it, or -1: any will do. */
        int wantedInput() const
        {
            if (job.kind == Kind::physicalKnob || job.kind == Kind::button) return job.input;
            if (job.kind != Kind::mapping && job.kind != Kind::panelKnob) return -1;
            return Engine::isInputRackAddress (job.a) ? Engine::inputFromRackAddress (job.a) : job.a >= 0 ? job.a : -1;
        }

        std::vector<Job> targets() const
        {
            std::vector<Job> t { job };
            if (everywhere.getToggleState()) t.insert (t.end(), alike.begin(), alike.end());
            return t;
        }

        //==============================================================================
        void controlHeard (int input, By by, int number, bool onChannel) override
        {
            const auto& inputs = engine.getSetup().inputs;
            if (! isPositiveAndBelow (input, (int) inputs.size())) return;
            // Two inputs on one keyboard both hear it: the one that can use it is the one meant, whichever came first
            const auto at = Time::getMillisecondCounter();
            const bool justGood = got.isTaught() && at - goodAt < 400;
            const int wanted = wantedInput();
            const bool usable = wanted < 0 ? true : input == wanted && onChannel;
            if (! usable || by == By::none || (wanted < 0 && justGood && number == got.number && by == got.by && ! onChannel))
            {
                if (justGood) return;
                if (input != wanted && wanted >= 0)
                    say (tr ("That was on {name}, and this is for {name2}. Move one on {name2}.", { { "name", inputs[(size_t) input].name }, { "name2", inputs[(size_t) wanted].name } }));
                else if (by == By::none) say (tr ("The pitch wheel springs back, so it cannot do this. Move another control."));
                else say (tr ("That came on another MIDI channel than {name} plays on. Move another control.", { { "name", inputs[(size_t) input].name } }));
                return;
            }
            /* One of the keyboard's eight knobs, which StageRig told what to send: they turn the
               instrument in play, and no setting of their own can be put on what they send. */
            if (const int knob = by == By::controller ? engine.keyboardKnobFor (input, number) : -1;
                knob >= 0 && inputs[(size_t) input].controls.knobCC[(size_t) knob] != number && job.kind != Kind::songPart)
            {
                ownKnob (input, knob);
                return;
            }
            Job j = job;
            j.input = input; j.by = by; j.number = number; j.button.clear();
            take (j);
        }

        void ownButton (int input, const String& id)
        {
            if (job.kind == Kind::button && input == job.input)
            {
                Job j = job;
                j.by = By::none; j.number = 0; j.button = id;
                take (j);
            }
            else say (tr ("{button} works StageRig itself: give it a job under Controls, Everywhere. Move another control.", { { "button", SurfaceHub::describeControl (id) } }));
        }

        void ownKnob (int input, int knob)
        {
            if (shownKnob == std::make_pair (input, knob) && ! got.isTaught()) return;       // still turning
            say (tr ("Physical knob {n} always turns a setting of the instrument you are playing.", { { "n", String (knob + 1) } }));
            offerKnob (input, knob);
        }

        /** Where this turns one setting of one instrument, that setting can go on the physical knob itself. */
        void offerKnob (int input, int knob)
        {
            shownKnob = { input, knob };
            setting = settingOfInstrument();
            onKnobBtn.setVisible (hub != nullptr && ! setting.isEmpty() && input == job.a);
            if (onKnobBtn.isVisible())
                onKnobBtn.setButtonText (tr ("Put {setting} on physical knob {n}, in every sound with {instrument}",
                                             { { "setting", setting.paramName }, { "n", String (knob + 1) }, { "instrument", settingPlugin } }));
            fit();
        }

        /** The one setting of one instrument this turns, or an empty one. */
        ControlKnob settingOfInstrument()
        {
            const auto* def = job.a >= 0 ? engine.programAt (job.a, job.b) : nullptr;
            if (def == nullptr) return {};
            ControlKnob k;
            settingSlot = -1;
            if (job.kind == Kind::panelKnob)
            {
                const auto knobs = engine.getPanel (job.a, job.b, job.c);
                if (! isPositiveAndBelow (job.d, (int) knobs.size()) || knobs[(size_t) job.d].targets.size() != 1) return {};
                const auto& t = knobs[(size_t) job.d].targets[0];
                if (t.instrument() < 0 || t.isOnOff()) return {};
                settingSlot = t.instrument();
                k.paramId = t.paramId; k.paramName = t.paramName; k.label = job.what != t.paramName ? job.what : String(); k.isSwitch = knobs[(size_t) job.d].isSwitch;
            }
            if (! isPositiveAndBelow (settingSlot, (int) def->slots.size()) || ! def->slots[(size_t) settingSlot].isPlugin()) return {};
            settingPlugin = def->slots[(size_t) settingSlot].plugin.name;
            return k;
        }

        void putOnKnob()
        {
            const auto error = hub->putOnKnob (job.a, job.b, settingSlot, shownKnob.second, setting);
            if (error.isNotEmpty()) { say (error); return; }
            finish (tr ("Physical knob {n} now turns {setting}, in every sound with {instrument}.", { { "n", String (shownKnob.second + 1) }, { "setting", setting.paramName }, { "instrument", settingPlugin } }));
        }

        //==============================================================================
        /** What was moved cannot do it: why, in place of what was heard. */
        void say (const String& why)
        {
            got = {};
            shownKnob = { -1, -1 };
            onKnobBtn.setVisible (false);
            refresh();
            clash.setText (why, dontSendNotification);
            clash.setVisible (true);
            fit();
        }

        void take (const Job& j)
        {
            got = j;
            goodAt = Time::getMillisecondCounter();
            shownKnob = { -1, -1 };
            onKnobBtn.setVisible (false);
            refresh();
            if (const int knob = j.by == By::controller ? engine.keyboardKnobFor (j.input, j.number) : -1; knob >= 0) offerKnob (j.input, knob);
        }

        void refresh()
        {
            const bool have = got.isTaught();
            heard.setText (have ? tr ("{control} on {input}", { { "control", controlText (engine, got.input, got.by, got.number, got.button) }, { "input", engine.getSetup().inputs[(size_t) got.input].name } })
                                : now.isTaught() ? tr ("Now: {control}. Waiting for another...", { { "control", controlText (engine, now.input, now.by, now.number, now.button) } })
                                                 : tr ("Waiting..."), dontSendNotification);
            heard.setColour (Label::textColourId, have ? Colours::white : textDim);
            here.setVisible (! alike.empty());
            everywhere.setVisible (! alike.empty());
            reach.setVisible (alike.empty());
            forgetBtn.setVisible (now.isTaught());
            okBtn.setEnabled (have);

            loses.clear(); shares.clear();
            std::vector<Job> waits, waitFor;
            if (have)
                for (const auto& other : engine.controlJobs())
                {
                    bool own = false;
                    auto meets = Meets::no;
                    for (const auto& t : targets())
                    {
                        own = own || t.isSame (other);
                        meets = jmax (meets, engine.howTheyMeet (t, got.input, got.by, got.number, other));
                    }
                    if (own) continue;
                    if (meets == Meets::takes) loses.push_back (other);
                    else if (meets == Meets::together) shares.push_back (other);
                    else if (meets == Meets::otherWaits) waits.push_back (other);
                    else if (meets == Meets::thisWaits) waitFor.push_back (other);
                }
            // A keyboard's own button, by its id
            if (have && got.button.isNotEmpty())
                for (const auto& other : engine.controlJobs())
                    if (other.kind == Kind::button && other.input == got.input && other.button == got.button && ! other.isSame (job)) loses.push_back (other);

            StringArray text;
            if (! shares.empty())  text.add (tr ("It already controls:") + "\n" + listJobs (shares));
            if (! loses.empty())   text.add (tr ("It will stop doing this:") + "\n" + listJobs (loses));
            if (! waits.empty())   text.add ((job.kind == Kind::songPart ? tr ("While this song is up it will not do this:") : tr ("While it has this job it will not do this:")) + "\n" + listJobs (waits));
            if (! waitFor.empty()) text.add (tr ("It will not do this while a song it has a part in is up:") + "\n" + listJobs (waitFor));
            clash.setText (text.joinIntoString ("\n"), dontSendNotification);
            clash.setVisible (! text.isEmpty());
            replace.setButtonText (tr ("From now on it controls only \"{name}\"", { { "name", job.what } }));
            replace.setVisible (! shares.empty());
            both.setVisible (! shares.empty());
            fit();
        }

        void fit()
        {
            int h = 14 + 26 + 22 + 6 + 54 + 8 + (here.isVisible() ? 52 : 22) + 6 + 12 + 30 + 14;
            if (clash.isVisible()) h += heightOf (clash) + 2;
            if (both.isVisible()) h += 52;
            if (onKnobBtn.isVisible()) h += 30;
            setSize (width, h);
            resized();
            repaint();
        }

        //==============================================================================
        void apply()
        {
            if (! got.isTaught()) return;
            const auto all = targets();
            const auto g = got;                       // what follows tells the listeners, and this one hears them
            const bool only = both.isVisible() && replace.getToggleState();
            auto gone = loses;
            if (only) gone.insert (gone.end(), shares.begin(), shares.end());
            // From the last back: taking a mapping away moves those after it
            for (auto it = gone.rbegin(); it != gone.rend(); ++it) engine.forgetControlJob (*it);

            switch (job.kind)
            {
                case Kind::panelKnob:
                    for (const auto& t : all) engine.givePanelController (t.a, t.b, t.c, t.d, g.number, true);
                    break;
                case Kind::mapping:
                {
                    const auto* def = engine.programAt (job.a, job.b);
                    if (def == nullptr) break;
                    int place = job.c;
                    for (const auto& x : gone) if (x.kind == Kind::mapping && x.a == job.a && x.b == job.b && x.c < job.c) --place;
                    auto m = isPositiveAndBelow (place, (int) def->mappings.size()) ? def->mappings[(size_t) place] : fresh;
                    m.source = MappingDef::Source::CC;
                    m.number = g.number;
                    if (job.c >= 0) engine.updateMapping (job.a, job.b, place, m); else engine.addMapping (job.a, job.b, m);
                    break;
                }
                case Kind::pedal:        engine.setPedalCC ((Engine::Pedal) job.a, g.number); break;
                case Kind::outputVolume: engine.setOutputVolumeCC (job.a, g.number); break;
                case Kind::songPart:
                {
                    MarkerDef::Trigger t;
                    t.kind = g.by; t.input = g.input; t.number = g.number;
                    engine.setPartTrigger (job.a, job.b, t);
                    break;
                }
                case Kind::physicalKnob:
                case Kind::button:
                    if (hub != nullptr) hub->give (job.input, job.kind == Kind::button ? 100 + job.a : job.a, g.button.isNotEmpty() ? g.button : "cc:" + String (g.number), g.number);
                    break;
            }
            const auto control = controlText (engine, g.input, g.by, g.number, g.button);
            finish (all.size() > 1 ? tr ("{control} now controls {name} in {n} sounds.", { { "control", control }, { "name", job.what }, { "n", String ((int) all.size()) } })
                                   : tr ("{control} now controls {name}.", { { "control", control }, { "name", job.what } }));
        }

        void finish (const String& said)
        {
            const auto tell = done;
            close();
            if (tell) tell (said);
        }

        /** The window goes a moment later; it stops listening now, so the control just taught works at once. */
        void close()
        {
            engine.catchControls (Engine::Catching::none);
            if (hub != nullptr) hub->caught = nullptr;
            if (auto* w = findParentComponentOfClass<DialogWindow>()) w->exitModalState (0);
        }

        Engine& engine;
        SurfaceHub* hub;
        Job job, now, got;                  // what is taught; the control it has; the one just moved
        MappingDef fresh;
        std::function<void (const String&)> done;
        std::vector<Job> alike;             // the same knob in the input's other sounds
        std::vector<Job> loses, shares;
        uint32 goodAt = 0;
        std::pair<int, int> shownKnob { -1, -1 };
        ControlKnob setting;
        int settingSlot = -1;
        String settingPlugin;
        Label title, ask, heard, reach, clash;
        Choice here, everywhere, replace, both;
        TextButton onKnobBtn, forgetBtn, cancelBtn { tr ("Cancel") }, okBtn { tr ("OK") };
    };

    //==============================================================================
    class LearnedList : public Component, private Timer
    {
    public:
        LearnedList (Engine& e, std::function<void (const String&)> c) : engine (e), changed (std::move (c))
        {
            none.setText (tr ("Nothing has been learned yet.\n\nRight-click an on-screen knob, or an instrument's or an output's level, and choose Learn. "
                              "Pedals and buttons are taught under Everywhere, and a song's parts beside each part."), dontSendNotification);
            none.setColour (Label::textColourId, textDim);
            none.setJustificationType (Justification::centred);
            addChildComponent (none);
            view.setViewedComponent (&list, false);
            view.setScrollBarsShown (true, false);
            addAndMakeVisible (view);
            startTimer (500);
        }
        void resized() override
        {
            view.setBounds (getLocalBounds().reduced (12, 6));
            none.setBounds (getLocalBounds().reduced (20));
            layoutRows();
        }
        void visibilityChanged() override { if (isShowing()) refresh(); }

    private:
        /** What works what, and under it where. One control doing the same in several sounds is one row that opens on them. */
        struct Row : public Component
        {
            Row (LearnedList& o, Job j, int sounds, bool open, bool under)
                : owner (o), job (std::move (j)), indent (under ? 22 : 0), control (controlText (o.engine, job.input, job.by, job.number, job.button))
            {
                what.setText (under ? job.where : control + "   >   " + job.what, dontSendNotification);
                what.setFont (FontOptions (13.5f, under ? Font::plain : Font::bold));
                where.setText (under ? String() : sounds > 1 ? trn (sounds, "in {n} sound", "in {n} sounds") : job.where, dontSendNotification);
                where.setFont (FontOptions (12.0f));
                where.setColour (Label::textColourId, textDim);
                for (auto* l : { &what, &where }) { l->setMinimumHorizontalScale (0.85f); l->setTooltip (l->getText()); addAndMakeVisible (l); }
                if (sounds > 1)
                {
                    change.setButtonText (open ? tr ("Close") : tr ("Show"));
                    change.setTooltip (tr ("The sounds it does this in, each to change or forget"));
                    change.onClick = [this]
                    {
                        auto& o2 = owner;
                        const auto key = keyOf (o2.engine, job);
                        if (o2.opened.contains (key)) o2.opened.removeString (key); else o2.opened.add (key);
                        MessageManager::callAsync ([self = SafePointer<LearnedList> (&o2)] { if (self != nullptr) { self->first = true; self->refresh(); } });
                    };
                    addAndMakeVisible (change);
                    return;
                }
                change.setButtonText (tr ("Change..."));
                change.setTooltip (tr ("Give this job to another control"));
                change.onClick = [this] { showLearn (owner.engine, job, owner.said()); };
                forget.setTooltip (tr ("The control stops doing this. Its other jobs stay."));
                forget.onClick = [this]
                {
                    // Its row goes: not while its own button is being pressed
                    const auto text = tr ("{control} no longer controls {name}.", { { "control", control }, { "name", job.what } });
                    MessageManager::callAsync ([self = SafePointer<LearnedList> (&owner), j = job, text]
                    {
                        if (self == nullptr) return;
                        self->engine.forgetControlJob (j);
                        self->said() (text);
                    });
                };
                addAndMakeVisible (change);
                addAndMakeVisible (forget);
            }
            static String keyOf (const Engine& e, const Job& j)
            {
                return controlText (e, j.input, j.by, j.number, j.button) + "|" + String (j.input) + "|" + j.what + "|" + String ((int) j.kind);
            }
            int height() const { return indent > 0 ? 28 : 42; }
            void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().withTrimmedLeft (indent).toFloat().reduced (0, 1), 3.0f); }
            void resized() override
            {
                auto r = getLocalBounds().withTrimmedLeft (indent).reduced (4, 2);
                if (forget.isVisible()) { forget.setBounds (r.removeFromRight (roomFor (forget, 64, 24)).withSizeKeepingCentre (roomFor (forget, 64, 24), 24)); r.removeFromRight (4); }
                const int w = roomFor (change, 78, 24);
                change.setBounds (r.removeFromRight (w).withSizeKeepingCentre (w, 24)); r.removeFromRight (4);
                if (indent == 0) where.setBounds (r.removeFromBottom (17));
                what.setBounds (r);
            }
            LearnedList& owner;
            Job job;
            int indent;
            String control;
            Label what, where;
            TextButton change, forget { tr ("Forget") };
        };

        std::function<void (const String&)> said()
        {
            return [self = SafePointer<LearnedList> (this)] (const String& text)
            {
                if (self == nullptr) return;
                self->refresh();
                if (self->changed) self->changed (text);
            };
        }

        void timerCallback() override { if (isShowing()) refresh(); }

        void refresh()
        {
            auto jobs = engine.controlJobs();
            // By control: what one pedal does stands together
            std::stable_sort (jobs.begin(), jobs.end(), [] (const Job& x, const Job& y)
            {
                return std::make_tuple ((int) x.by, x.number, x.button, x.input) < std::make_tuple ((int) y.by, y.number, y.button, y.input);
            });
            String sig;
            for (const auto& j : jobs) sig << controlText (engine, j.input, j.by, j.number, j.button) << "|" << j.what << "|" << j.where << "|" << j.a << "," << j.b << "," << j.c << "," << j.d << "\n";
            if (sig == shown && ! first) return;
            first = false;
            shown = sig;
            rows.clear();
            std::vector<std::pair<String, std::vector<Job>>> groups;
            for (auto& j : jobs)
            {
                const auto key = Row::keyOf (engine, j);
                auto it = std::find_if (groups.begin(), groups.end(), [&] (const auto& g) { return g.first == key; });
                if (it == groups.end()) groups.push_back ({ key, { std::move (j) } }); else it->second.push_back (std::move (j));
            }
            for (auto& [key, same] : groups)
            {
                const bool open = opened.contains (key) && same.size() > 1;
                rows.push_back (std::make_unique<Row> (*this, same.front(), (int) same.size(), open, false));
                if (open) for (auto& j : same) rows.push_back (std::make_unique<Row> (*this, std::move (j), 1, false, true));
            }
            for (auto& row : rows) list.addAndMakeVisible (*row);
            none.setVisible (rows.empty());
            view.setVisible (! rows.empty());
            layoutRows();
        }

        void layoutRows()
        {
            const int w = jmax (300, view.getWidth() - view.getScrollBarThickness());
            int y = 0;
            for (auto& r : rows) { r->setBounds (0, y, w, r->height()); y += r->height(); }
            list.setSize (w, jmax (30, y));
        }

        Engine& engine;
        std::function<void (const String&)> changed;
        Label none;
        Viewport view;
        Component list;
        std::vector<std::unique_ptr<Row>> rows;
        String shown;
        StringArray opened;                 // the rows that show their sounds
        bool first = true;
    };
}

String controlText (const Engine& engine, int input, Engine::ControlJob::By by, int number, const String& button)
{
    if (button.isNotEmpty()) return SurfaceHub::describeControl (button);
    switch (by)
    {
        case By::none:    return {};
        case By::key:     return tr ("Key {name}", { { "name", MidiMessage::getMidiNoteName (number, true, true, 4) } });
        case By::program: return tr ("Program button {n}", { { "n", String (number + 1) } });
        case By::controller: break;
    }
    const auto cc = "CC " + String (number);
    String name;
    const auto& inputs = engine.getSetup().inputs;
    if (isPositiveAndBelow (input, (int) inputs.size()))
        if (const auto it = inputs[(size_t) input].controlNames.find (number); it != inputs[(size_t) input].controlNames.end()) name = it->second;
    if (name.isEmpty())
        switch (number)
        {
            case 1:  name = tr ("Mod wheel"); break;
            case 2:  name = tr ("Breath"); break;
            case 4:  name = tr ("Foot pedal"); break;
            case 11: name = tr ("Expression pedal"); break;
            case 64: name = tr ("Sustain pedal"); break;
            case 66: name = tr ("Sostenuto pedal"); break;
            case 67: name = tr ("Soft pedal"); break;
            default: return cc;
        }
    return name + " (" + cc + ")";
}

static Component::SafePointer<DialogWindow> openLearn;

void setLearnHub (SurfaceHub* hub)
{
    if (hub != learnHub) openLearn.deleteAndZero();
    learnHub = hub;
}

void showLearn (Engine& engine, Engine::ControlJob job, std::function<void (const String&)> done, MappingDef fresh)
{
    openLearn.deleteAndZero();
    openLearn = perf::theme::launchDialog (new LearnWindow (engine, std::move (job), std::move (done), std::move (fresh)), tr ("Learn"), 0, 0, false);
}

Component* createLearnedList (Engine& engine, std::function<void (const String&)> changed)
{
    return new LearnedList (engine, std::move (changed));
}

} // namespace perf
