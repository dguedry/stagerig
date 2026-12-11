#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace perf
{
/** StageRig's look for everything JUCE draws by itself. One change from
    JUCE's own: a bar (a level, a pan, a transpose) whose double-click puts it
    back to a value does just that. JUCE's bar opens its number for typing on
    a click, so the first click of a double-click opened it, the second went
    into the typing, and the reset never came. Here a click opens the typing
    only once the time for a second click has passed; a double-click resets. */
class BarLook : public juce::LookAndFeel_V4
{
public:
    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        std::unique_ptr<juce::Label> plain (LookAndFeel_V4::createSliderTextBox (slider));
        auto* l = new BarLabel (slider);
        l->setJustificationType (plain->getJustificationType());
        l->setKeyboardType (juce::TextInputTarget::decimalKeyboard);
        for (int id : { (int) juce::Label::textColourId, (int) juce::Label::backgroundColourId, (int) juce::Label::outlineColourId,
                        (int) juce::TextEditor::textColourId, (int) juce::TextEditor::backgroundColourId,
                        (int) juce::TextEditor::outlineColourId, (int) juce::TextEditor::highlightColourId })
            if (plain->isColourSpecified (id)) l->setColour (id, plain->findColour (id));
        return l;
    }

private:
    struct BarLabel : public juce::Label, private juce::Timer
    {
        explicit BarLabel (juce::Slider& s) : slider (s) {}

        bool resetsOnDoubleClick() const
        {
            const auto style = slider.getSliderStyle();
            return (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical) && slider.isDoubleClickReturnEnabled();
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            stopTimer();                                // a second click coming: no typing
            juce::Label::mouseDown (e);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! resetsOnDoubleClick()) { juce::Label::mouseUp (e); return; }
            if (isEditableOnSingleClick() && isEnabled() && contains (e.getPosition()) && e.getNumberOfClicks() < 2
                && ! (e.mouseWasDraggedSinceMouseDown() || e.mods.isPopupMenu()))
                startTimer (juce::MouseEvent::getDoubleClickTimeout() + 30);
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (! resetsOnDoubleClick()) { juce::Label::mouseDoubleClick (e); return; }
            stopTimer();                                // the slider, listening, puts the value back
        }
        void timerCallback() override
        {
            stopTimer();
            if (isEnabled() && isShowing()) showEditor();
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}   // as JUCE's own: the slider has the wheel
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return createIgnoredAccessibilityHandler (*this); }

        juce::Slider& slider;
    };
};
}
