// Every value a preset sets, as a table: one row per value, one column per band, and the shared ones beside it.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "ParticleField.h"
#include "ui/Theme.h"

namespace view {

class TuningTable : public juce::Component {
public:
    static constexpr int kHeight = 336;

    explicit TuningTable(juce::AudioProcessorValueTreeState& parameters) {
        for (const auto& row : kBandRows)
            for (const char* band : pbus::kBandNames)
                bandFields_.push_back(makeField(parameters, std::string(band) + "_" + row.id, row.tip));
        for (const auto& row : kSharedRows)
            sharedFields_.push_back(makeField(parameters, row.id, row.tip));
    }

    void resized() override {
        for (size_t i = 0; i < bandFields_.size(); ++i) {
            const int row = static_cast<int>(i) / pbus::kBands;
            const int column = static_cast<int>(i) % pbus::kBands;
            bandFields_[i]->slider.setBounds(kBandX + column * kColumn, rowY(row), kColumn - 10, kRow - 5);
        }
        for (size_t i = 0; i < sharedFields_.size(); ++i)
            sharedFields_[i]->slider.setBounds(kSharedX + 172, rowY(static_cast<int>(i)), kColumn - 10, kRow - 5);
    }

    void paint(juce::Graphics& g) override {
        for (const auto* fields : {&bandFields_, &sharedFields_})
            for (const auto& field : *fields)
                ui::drawDisplay(g, field->slider.getBounds().toFloat().reduced(2, 1));
        for (int band = 0; band < pbus::kBands; ++band)
            ui::legend(g, pbus::kBandNames[band],
                       juce::Rectangle<int>(kBandX + band * kColumn, 6, kColumn - 10, 16).toFloat(), bandColour(band));
        ui::legend(g, "All bands", juce::Rectangle<int>(kSharedX, 6, 200, 16).toFloat(), ui::col::dim,
                   juce::Justification::centredLeft);
        int row = 0;
        for (const auto& item : kBandRows)
            paintName(g, item.name, 14, row++);
        row = 0;
        for (const auto& item : kSharedRows)
            paintName(g, item.name, kSharedX, row++);
    }

private:
    static constexpr int kRow = 26, kColumn = 126, kBandX = 170, kSharedX = 640;
    static int rowY(int row) { return 28 + row * kRow; }

    struct Row {
        const char* id;
        const char* name;
        const char* tip;
    };
    static constexpr Row kBandRows[] = {
        {"threshold", "Threshold", "Compression starts here, on the band's RMS level."},
        {"ratio", "Ratio", "How firmly the band is held above the threshold."},
        {"attack", "Attack", "Longer lets more of each hit through."},
        {"release", "Release", "How fast the band comes back up."},
        {"rms", "Averaging", "How long the level is averaged before the compressor sees it."},
        {"makeup", "Makeup", "Gain of the compressed signal: what lifts the quiet parts."},
        {"mix", "Blend at 100 %", "Share of the compressed signal at Amount 100. At 200 it is all compressed."},
        {"saturation", "Saturation", "Odd harmonics that grow with the level."},
        {"peak_threshold", "Peak stage", "A second, instant compressor on what is left. +24 dB is off."},
        {"target_from", "Target from", "Lower edge of the reduction box on the front panel."},
        {"target_to", "Target to", "Upper edge of the reduction box. Both at 0: no box."},
    };
    static constexpr Row kSharedRows[] = {
        {"low_crossover", "Low / mid crossover", "Where the low band ends."},
        {"high_crossover", "Mid / high crossover", "Where the high band starts."},
        {"side_lift", "Side lift at 100 %", "Widens the highs: level of their sides at Amount 100."},
        {"side_lift_200", "Side lift at 200 %", "Level of the highs' sides at Amount 200."},
        {"mid_side_lift_200", "Mid side lift at 200 %", "Level of the mids' sides at Amount 200. None up to 100."},
        {"band_link", "Band link",
         "Glue. 0: each band is turned down on its own. 1: all move together, with the busiest one."},
        {"peak_ratio", "Peak stage ratio", "For the peak stage of all three bands."},
        {"peak_release", "Peak stage release", "For the peak stage of all three bands."},
        {"target_peak_low", "Input target from", "Lower edge of the box on the input meter."},
        {"target_peak_high", "Input target to", "Upper edge of the box on the input meter."},
    };

    struct Field {
        juce::Slider slider{juce::Slider::LinearBar, juce::Slider::TextBoxLeft};
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    std::unique_ptr<Field> makeField(juce::AudioProcessorValueTreeState& parameters, const std::string& id,
                                     const char* tip) {
        auto field = std::make_unique<Field>();
        auto& slider = field->slider;
        const auto* parameter = parameters.getParameter(id);
        const auto unit = parameter->getLabel();
        field->attachment =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, id, slider);
        slider.setTextValueSuffix(unit.isEmpty() ? unit : " " + unit);
        slider.setColour(juce::Slider::trackColourId, ui::col::accentDim.withAlpha(0.65f));
        slider.setColour(juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
        slider.setTitle(parameter->getName(64));
        slider.setTooltip(juce::String(tip) +
                          "\n\nDrag (shift for fine), click to type, double-click for the default.");
        slider.setDoubleClickReturnValue(true,
                                         static_cast<double>(parameter->convertFrom0to1(parameter->getDefaultValue())));
        addAndMakeVisible(slider);
        return field;
    }

    static void paintName(juce::Graphics& g, const char* name, int x, int row) {
        g.setFont(ui::sans(12.5f));
        g.setColour(ui::col::text.withAlpha(0.85f));
        g.drawText(name, x, rowY(row), 170, kRow - 5, juce::Justification::centredLeft);
    }

    std::vector<std::unique_ptr<Field>> bandFields_, sharedFields_;
};

}  // namespace view
