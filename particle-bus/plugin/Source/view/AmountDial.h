// The main control: a large knob in the middle of the particle field, with its value as a big readout below.
#pragma once
#include <memory>

#include "ParticleField.h"
#include "Theme.h"

namespace view {

class AmountDial : public juce::Component {
public:
    ParticleField field;
    juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};

    explicit AmountDial(juce::AudioProcessorValueTreeState& parameters) {
        addAndMakeVisible(field);
        slider.setLookAndFeel(&look_);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f,
                                   true);
        slider.setMouseDragSensitivity(260);
        attachment_ =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, "amount", slider);
        slider.setDoubleClickReturnValue(true, 100);
        slider.setTextValueSuffix(" %");
        slider.setTitle("Amount");
        slider.setTooltip(
            "How much character: compression, saturation and width in three bands. 100 % is the preset's full "
            "setting.\n\n"
            "Drag (shift for fine), double-click for 100 %, click the value to type.");
        addAndMakeVisible(slider);
    }
    ~AmountDial() override { slider.setLookAndFeel(nullptr); }

    void resized() override {
        field.setBounds(getLocalBounds().reduced(1));
        slider.setBounds(getLocalBounds().withSizeKeepingCentre(kKnob, kKnob + 2 * kReadout));
    }
    void setActive(bool active) { slider.setAlpha(active ? 1.0f : 0.45f); }

    void paint(juce::Graphics& g) override { ui::drawWell(g, getLocalBounds().toFloat().reduced(1), 7); }

    void paintOverChildren(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat();
        ui::legend(g, "Amount", area.withTrimmedTop(14).withHeight(16), ui::col::text, juce::Justification::centred,
                   13);
        g.setColour(ui::col::wellEdge);
        g.drawRoundedRectangle(area.reduced(1), 7, 1);
    }

private:
    static constexpr int kKnob = 178, kReadout = 48;

    struct Look : ui::LookAndFeel {
        juce::Slider::SliderLayout getSliderLayout(juce::Slider& s) override {
            auto area = s.getLocalBounds();
            juce::Slider::SliderLayout layout;
            layout.textBoxBounds = area.removeFromBottom(kReadout).withSizeKeepingCentre(150, 40);
            layout.sliderBounds = area.withTrimmedTop(kReadout);
            return layout;
        }
        juce::Label* createSliderTextBox(juce::Slider& s) override {
            auto* label = ui::LookAndFeel::createSliderTextBox(s);
            label->setFont(ui::mono(30, true));
            return label;
        }
        juce::Font getLabelFont(juce::Label&) override { return ui::mono(30, true); }
    };

    Look look_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

}  // namespace view
