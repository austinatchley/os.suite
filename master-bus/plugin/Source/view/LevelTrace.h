// The last few seconds of a band's level against its compressor's threshold, like the pen of a chart recorder.
// Where the level is above the threshold line the band is filled in: that is when the compressor turns it down.
#pragma once
#include <algorithm>
#include <array>

#include "ui/Theme.h"

namespace view {

class LevelTrace : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit LevelTrace(juce::Colour colour) : colour_(colour) {}

    // The band's level minus the threshold, in dB: above 0 the compressor works.
    void push(float overThresholdDb) {
        const float value = std::clamp(overThresholdDb, kBottomDb, kTopDb);
        const bool still = value <= kBottomDb && newest() <= kBottomDb;
        quiet_ = still ? quiet_ + 1 : 0;
        position_ = (position_ + 1) % history_.size();
        history_[position_] = value;
        if (quiet_ <= static_cast<int>(history_.size()))  // an empty chart needs no redrawing
            repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(3);
        ui::drawDisplay(g, area);
        const auto chart = area.reduced(1.5f, 2);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        for (const float db : {6.0f, -6.0f, -12.0f})
            g.fillRect(chart.getX(), y(chart, db), chart.getWidth(), 0.7f);

        juce::Path curve;
        for (size_t i = 0; i < history_.size(); ++i) {
            const float value = history_[(position_ + 1 + i) % history_.size()];
            const float x = chart.getX() + chart.getWidth() * static_cast<float>(i) / (history_.size() - 1);
            if (i == 0)
                curve.startNewSubPath(x, y(chart, value));
            else
                curve.lineTo(x, y(chart, value));
        }
        const float threshold = y(chart, 0);
        g.setColour(colour_.withAlpha(0.45f));
        g.strokePath(curve, juce::PathStrokeType(1.0f));
        {
            // Above the threshold: filled down to the line, and drawn bright
            const juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(chart.withBottom(threshold).getSmallestIntegerContainer());
            juce::Path body(curve);
            body.lineTo(chart.getBottomRight());
            body.lineTo(chart.getBottomLeft());
            body.closeSubPath();
            g.setGradientFill(
                {colour_.withAlpha(0.55f), 0, chart.getY(), colour_.withAlpha(0.15f), 0, threshold, false});
            g.fillPath(body);
            g.setColour(colour_.withAlpha(0.2f));
            g.strokePath(curve, juce::PathStrokeType(3.5f));
            g.setColour(colour_);
            g.strokePath(curve, juce::PathStrokeType(1.3f));
        }
        juce::Path line;
        line.startNewSubPath(chart.getX(), threshold);
        line.lineTo(chart.getRight(), threshold);
        const float dashes[] = {3.0f, 2.5f};
        juce::PathStrokeType(0.9f).createDashedStroke(line, line, dashes, 2);
        g.setColour(ui::col::text.withAlpha(0.6f));
        g.fillPath(line);
        g.setFont(ui::mono(8.0f));
        g.setColour(ui::col::dim);
        g.drawText("THR", chart.withTop(threshold + 1).withHeight(9).reduced(2, 0), juce::Justification::centredRight);
    }

private:
    static constexpr float kTopDb = 12, kBottomDb = -18;  // around the threshold

    static float y(juce::Rectangle<float> chart, float db) {
        return chart.getY() + chart.getHeight() * (kTopDb - db) / (kTopDb - kBottomDb);
    }
    float newest() const { return history_[position_]; }

    juce::Colour colour_;
    std::array<float, 120> history_ = filled(kBottomDb);  // four seconds
    size_t position_ = 0;
    int quiet_ = 0;

    static std::array<float, 120> filled(float value) {
        std::array<float, 120> values{};
        values.fill(value);
        return values;
    }
};

}  // namespace view
