#pragma once
#include <array>
#include <memory>

#include "PluginProcessor.h"
#include "ui/ABBar.h"
#include "ui/Panel.h"
#include "ui/Widgets.h"
#include "view/AmountDial.h"
#include "view/Motion.h"
#include "view/ReductionTrace.h"
#include "view/TargetMeter.h"
#include "view/TuningTable.h"

// The front panel follows the signal from left to right, in os.limiter's look. The tuning table opens below it.
// Everything is laid out at a fixed size and scaled as a whole.
class ParticleBusEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ParticleBusEditor(ParticleBusProcessor&);
    ~ParticleBusEditor() override;
    void resized() override;

    void refresh();  // one frame: takes the readings and moves everything
    void showTuning(bool shown);

private:
    struct Body : juce::Component {
        explicit Body(ParticleBusProcessor&);
        void paint(juce::Graphics&) override;
        void resized() override;

        // Text on the panel that changes with the readings
        struct Text : juce::Component {
            using Draw = void (Body::*)(juce::Graphics&) const;
            Text(const Body&, Draw);
            void paint(juce::Graphics&) override;
            const Body& body;
            const Draw draw;
            juce::String shown;
        };

        void repaintChangedText();
        void paintInputTexts(juce::Graphics&) const;
        void paintSurfaces(juce::Graphics&) const;
        void paintLoudness(juce::Graphics&) const;
        void paintReductionTexts(juce::Graphics&) const;
        void paintFooter(juce::Graphics&) const;
        void addKey(juce::TextButton&, const char* id, const juce::String& tip);

        ParticleBusProcessor& processor;
        std::array<juce::TextButton, 2> presetKeys;
        ui::ABBar abBar;

        ui::Knob input{"LEVEL"};
        view::TargetMeter inputMeter{view::TargetMeter::Shape::column, -36, 6, ui::col::level};
        ui::Knob high{"HIGH"}, mid{"MID"}, low{"LOW"};
        view::AmountDial amount;
        juce::TextButton amountKey{"AMOUNT ON"}, matchKey{"MATCH LOUDNESS"};
        std::vector<std::unique_ptr<view::TargetMeter>> reductionMeters;  // low, mid, high
        std::vector<std::unique_ptr<view::ReductionTrace>> reductionTraces;
        juce::TextButton centreKey{"FROM CENTRE"};
        juce::TextButton limiterKey{"OFF"};
        ui::Knob drive{"DRIVE"}, ceiling{"CEILING"}, character{"CHARACTER"};
        ui::Meter limiterMeter{"GR", ui::Meter::Reduction, 0, 12, ui::col::gr};
        ui::Knob output{"LEVEL"};
        ui::Meter outputMeter{"PEAK", ui::Meter::Level, -36, 6, ui::col::accent};
        juce::TextButton tuningKey{"TUNING"};
        view::TuningTable tuning;

        juce::Rectangle<int> inputSection, toneSection, amountSection, reductionSection, limiterSection, outputSection;
        juce::Rectangle<int> loudnessWell, footer, restartArea;

        // What the text shows
        std::array<float, pbus::kBands> reductionPeakDb{};
        float shortTermLufs = -100, integratedLufs = -100, truePeakMaxDb = -100, inputPeakDb = -100,
              loudnessDifferenceDb = 0;
        juce::String inputHint, guide;
        ui::Plate plate;
        bool inputOnTarget = false;
        Text inputText{*this, &Body::paintInputTexts}, reductionText{*this, &Body::paintReductionTexts},
            loudnessText{*this, &Body::paintLoudness}, footerText{*this, &Body::paintFooter};

        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> attachments;

        void mouseDown(const juce::MouseEvent&) override;
        std::function<void()> onRestartReadings;
    };

    void timerCallback() override { refresh(); }
    void updateInput();
    void updateAmountAndReduction();
    void updateLimiterAndOutput();
    juce::String guideText() const;
    float value(const char* id) const { return processor_.parameters.getRawParameterValue(id)->load(); }

    ParticleBusProcessor& processor_;
    ui::LookAndFeel look_;
    Body body_;
    juce::TooltipWindow tooltips_{this, 600};
    bool tuningShown_ = false;

    view::Motion input_{-100, 24}, output_{-100, 24}, limiter_{0, 18};
    std::array<view::Motion, pbus::kBands> reduction_{view::Motion{0, 12}, view::Motion{0, 12}, view::Motion{0, 12}};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParticleBusEditor)
};
