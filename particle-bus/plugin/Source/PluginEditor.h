#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PluginProcessor.h"

// A plain working editor for the prototype: the main controls, readouts, and every tuning value below them.
class ParticleBusEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ParticleBusEditor(ParticleBusProcessor&);
    ~ParticleBusEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using Parameters = juce::AudioProcessorValueTreeState;

    struct Control {
        juce::Label name;
        juce::Slider slider;
        std::unique_ptr<Parameters::SliderAttachment> attachment;
    };
    struct Switch {
        juce::ToggleButton button;
        std::unique_ptr<Parameters::ButtonAttachment> attachment;
    };
    struct Look : juce::LookAndFeel_V4 {
        Look();
    };

    void addControl(const std::string& id, juce::Slider::SliderStyle, juce::Component& parent,
                    std::vector<std::unique_ptr<Control>>& list);
    void addSwitch(const std::string& id, const juce::String& text);
    void timerCallback() override;
    juce::String readoutText();

    ParticleBusProcessor& processor_;
    Look look_;
    juce::ComboBox presets_;
    juce::TextButton restartLoudness_{"Restart LUFS"};
    std::vector<std::unique_ptr<Control>> mainControls_, tuningControls_;
    std::vector<std::unique_ptr<Switch>> switches_;
    juce::Label readouts_;
    juce::Label tuningTitle_;
    juce::Component tuningList_;
    juce::Viewport tuningView_;
    float heldTruePeakDb_ = -100;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParticleBusEditor)
};
