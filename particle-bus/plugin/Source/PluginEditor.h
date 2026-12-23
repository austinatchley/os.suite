#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>
#include <vector>

#include "PluginProcessor.h"

// A level or reduction bar. Its value rises at once and falls back slowly; a box marks where it should land.
class MeterBar : public juce::Component {
public:
    enum class Direction { up, down, left };  // reduction grows down or to the left, away from 0 dB
    MeterBar(Direction direction, float lowestDb, float highestDb)
        : direction_(direction), lowestDb_(lowestDb), highestDb_(highestDb) {}

    void push(float db);
    float heldDb() const { return heldDb_; }
    void setTarget(float lowDb, float highDb);
    void setOverIsFault(bool isFault) { overIsFault_ = isFault; }  // colour levels above 0 dB as a warning
    void restartHold() { heldDb_ = lowestDb_; }
    void paint(juce::Graphics&) override;

private:
    juce::Rectangle<float> between(float fromDb, float toDb) const;

    Direction direction_;
    float lowestDb_, highestDb_;
    float shownDb_ = -200, heldDb_ = -200;
    bool overIsFault_ = true;
    float targetLowDb_ = 0, targetHighDb_ = 0;  // equal: no box
};

// Laid out in the order of the signal: input, EQ, Amount, reduction, limiter, output. Tuning values below.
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

    std::unique_ptr<Control> makeControl(const std::string& id, juce::Slider::SliderStyle, juce::Component& parent);
    void addSwitch(const std::string& id, const juce::String& text);
    void addText(juce::Label&, float height, juce::Justification, juce::Colour);
    void timerCallback() override;
    void updateMeters();
    void layOutPanel(juce::Rectangle<int>);
    void layOutTuning(juce::Rectangle<int>);
    Control& main(const std::string& id);

    ParticleBusProcessor& processor_;
    Look look_;
    juce::ComboBox presets_;
    juce::TextButton restartLoudness_{"Restart LUFS"};
    std::map<std::string, std::unique_ptr<Control>> mainControls_;
    std::vector<std::unique_ptr<Control>> tuningControls_;
    std::vector<std::unique_ptr<Switch>> switches_;
    MeterBar inputMeter_{MeterBar::Direction::up, -40, 6};
    MeterBar bandMeters_[pbus::kBands]{
        {MeterBar::Direction::left, 0, 18}, {MeterBar::Direction::left, 0, 18}, {MeterBar::Direction::left, 0, 18}};
    MeterBar limiterMeter_{MeterBar::Direction::down, 0, 18};
    MeterBar outputMeter_{MeterBar::Direction::up, -40, 6};
    juce::Label inputText_, bandTexts_[pbus::kBands], limiterText_, outputText_, statusText_, tuningTitle_;
    std::vector<juce::Rectangle<int>> sections_;
    juce::Component tuningList_;
    juce::Viewport tuningView_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParticleBusEditor)
};
