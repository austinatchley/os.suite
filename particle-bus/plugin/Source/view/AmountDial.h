// The main control: a large knob in the middle of the particle field, with its value as a big readout below.
#pragma once
#include <memory>

#include "ui/KeptPicture.h"
#include "ui/Theme.h"
#include "ParticleField.h"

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
        glass_.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(glass_);
        ui::KeptPicture::of(slider);
        ui::KeptPicture::of(glass_);
    }
    ~AmountDial() override { slider.setLookAndFeel(nullptr); }

    void resized() override {
        field.setBounds(getLocalBounds().reduced(3));
        glass_.setBounds(getLocalBounds());
        slider.setBounds(getLocalBounds().withSizeKeepingCentre(kKnob, kKnob + 2 * kReadout));
    }
    void setActive(bool active) { slider.setAlpha(active ? 1.0f : 0.45f); }

    void paint(juce::Graphics& g) override { ui::drawDisplay(g, getLocalBounds().toFloat().reduced(3)); }

private:
    static constexpr int kKnob = 196, kReadout = 46;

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

    // The title and the glass over everything
    struct Glass : juce::Component {
        void paint(juce::Graphics& g) override {
            const auto area = getLocalBounds().toFloat();
            ui::legend(g, "Amount", area.withTrimmedTop(14).withHeight(16), ui::col::text, juce::Justification::centred,
                       13);
            // The glass: a soft reflection from the top left, and the shadow of the frame
            const auto glass = area.reduced(3);
            juce::Path pane;
            pane.addRoundedRectangle(glass, 5);
            g.setGradientFill(
                {juce::Colours::white.withAlpha(0.055f), glass.getTopLeft(), juce::Colours::transparentWhite,
                 glass.getTopLeft().translated(0.34f * glass.getWidth(), 0.42f * glass.getHeight()), false});
            g.fillPath(pane);
            g.setGradientFill({juce::Colours::black.withAlpha(0.6f), 0, glass.getY(), juce::Colours::transparentBlack,
                               0, glass.getY() + 9, false});
            g.fillPath(pane);
            g.setColour(juce::Colours::black.withAlpha(0.8f));
            g.strokePath(pane, juce::PathStrokeType(1));
        }
    };

    Look look_;
    Glass glass_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

}  // namespace view
