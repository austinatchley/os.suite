// The last few seconds of a band's compression, hanging from the top like the needle of a chart recorder.
#pragma once
#include <array>

#include "ui/Theme.h"

namespace view {

class ReductionTrace : public juce::Component {
public:
    explicit ReductionTrace(juce::Colour colour) : colour_(colour) { setInterceptsMouseClicks(false, false); }

    void push(float reductionDb) {
        const bool still = reductionDb < 0.01f && newest() < 0.01f;
        quiet_ = still ? quiet_ + 1 : 0;
        position_ = (position_ + 1) % history_.size();
        history_[position_] = reductionDb;
        if (quiet_ <= static_cast<int>(history_.size()))  // an empty chart needs no redrawing
            repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(3);
        ui::drawDisplay(g, area);
        const auto chart = area.reduced(1.5f, 2);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        for (int line = 1; line < 4; ++line)
            g.fillRect(chart.getX(), chart.getY() + chart.getHeight() * 0.25f * static_cast<float>(line),
                       chart.getWidth(), 0.7f);
        juce::Path curve;
        for (size_t i = 0; i < history_.size(); ++i) {
            const float value = history_[(position_ + 1 + i) % history_.size()];
            const float x = chart.getX() + chart.getWidth() * static_cast<float>(i) / (history_.size() - 1);
            const float y = chart.getY() + chart.getHeight() * depth(value);
            if (i == 0)
                curve.startNewSubPath(x, y);
            else
                curve.lineTo(x, y);
        }
        juce::Path body(curve);
        body.lineTo(chart.getTopRight());
        body.lineTo(chart.getTopLeft());
        body.closeSubPath();
        g.setGradientFill(
            {colour_.withAlpha(0.10f), 0, chart.getY(), colour_.withAlpha(0.45f), 0, chart.getBottom(), false});
        g.fillPath(body);
        g.setColour(colour_.withAlpha(0.18f));
        g.strokePath(curve, juce::PathStrokeType(3.5f));
        g.setColour(colour_);
        g.strokePath(curve, juce::PathStrokeType(1.2f));
    }

private:
    // The first few dB get the most room, and there is no end to the scale
    static float depth(float reductionDb) { return 1 - std::exp(-reductionDb / 4.5f); }
    float newest() const { return history_[position_]; }

    juce::Colour colour_;
    std::array<float, 120> history_{};  // four seconds
    size_t position_ = 0;
    int quiet_ = 0;
};

}  // namespace view
