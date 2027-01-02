// Meters with a box that marks where the reading should land. The box lights up while the reading is inside.
#pragma once
#include <cmath>
#include <utility>
#include <vector>

#include "ui/KeptPicture.h"
#include "ui/Theme.h"

namespace view {

class TargetMeter : public juce::Component, public juce::SettableTooltipClient {
public:
    enum class Shape { column, row };  // a level that rises, or a reduction that grows to the right

    TargetMeter(Shape shape, float lowest, float highest, juce::Colour colour)
        : shape_(shape), lowest_(lowest), highest_(highest), colour_(colour) {
        ui::KeptPicture::of(*this);
    }

    std::vector<float> ticks;
    // Where a value sits along the track, 0 to 1. Unset: evenly from lowest to highest.
    float (*scale)(float) = nullptr;

    void set(float shown, float peak) {
        const auto before = segments();
        shown_ = shown;
        peak_ = peak;
        if (std::exchange(paintedOnTarget_, onTarget()) != onTarget())
            repaint();
        else if (segments() != before)
            repaint(trackArea().getSmallestIntegerContainer());
    }
    void setTarget(float low, float high) {
        if (juce::exactlyEqual(low, targetLow_) && juce::exactlyEqual(high, targetHigh_))
            return;
        targetLow_ = low;
        targetHigh_ = high;
        repaint();
    }
    bool hasTarget() const { return targetHigh_ > targetLow_; }
    // A target from 0 counts as reached only once there is a signal: the owner says so.
    void setSignal(bool present) { signal_ = present; }
    bool onTarget() const { return hasTarget() && signal_ && peak_ >= targetLow_ && peak_ <= targetHigh_; }

    // On target without moving: an empty meter next to a box looks like a miss, so the owner says it isn't.
    bool zeroIsFine() const { return onTarget() && targetLow_ <= 0 && peak_ < 0.05f; }

    void paint(juce::Graphics& g) override {
        const auto track = trackArea();
        ui::drawDisplay(g, track.expanded(3));
        paintSegments(g, track);
        paintTicks(g, track);
        if (hasTarget())
            paintTarget(g, track);
    }

private:
    static constexpr float kSegment = 4.0f, kScaleWidth = 22.0f, kScaleHeight = 13.0f;

    juce::Rectangle<float> trackArea() const {
        const auto area = getLocalBounds().toFloat();
        if (shape_ == Shape::row)
            return area.withTrimmedBottom(kScaleHeight).reduced(6, 7);
        return area.withTrimmedLeft(kScaleWidth).reduced(8, 6);
    }
    float share(float value) const {
        return juce::jlimit(0.0f, 1.0f, scale != nullptr ? scale(value) : (value - lowest_) / (highest_ - lowest_));
    }

    // The part of the track from share `from` to share `to`
    juce::Rectangle<float> part(juce::Rectangle<float> track, float from, float to) const {
        if (shape_ == Shape::row)
            return {track.getX() + from * track.getWidth(), track.getY(), (to - from) * track.getWidth(),
                    track.getHeight()};
        return {track.getX(), track.getBottom() - to * track.getHeight(), track.getWidth(),
                (to - from) * track.getHeight()};
    }

    int segmentCount() const {
        const auto track = trackArea();
        const float length = shape_ == Shape::row ? track.getWidth() : track.getHeight();
        return juce::jmax(8, static_cast<int>(length / kSegment));
    }
    // How many segments are lit, and which one marks the peak (-1: none)
    std::pair<int, int> segments() const {
        const auto count = static_cast<float>(segmentCount());
        return {static_cast<int>(std::floor(share(shown_) * count + 0.5f)),
                static_cast<int>(std::ceil(share(peak_) * count)) - 1};
    }

    void paintSegments(juce::Graphics& g, juce::Rectangle<float> track) const {
        const int count = segmentCount();
        const auto [lit, peak] = segments();
        for (int i = 0; i < count; ++i) {
            const float from = static_cast<float>(i) / static_cast<float>(count);
            const float to = static_cast<float>(i + 1) / static_cast<float>(count);
            const float middle = 0.5f * (from + to);
            const bool over = shape_ == Shape::column && lowest_ + middle * (highest_ - lowest_) > 0;
            const juce::Colour colour = over ? ui::col::over : colour_;
            // Lit segments brighten along the scale, so the bar reads as one gradient
            g.setColour(i < lit     ? colour.withMultipliedBrightness(0.62f + 0.38f * middle)
                        : i == peak ? colour.brighter(0.15f)
                                    : colour.withAlpha(0.07f));
            const auto segment = part(track, from, to);
            g.fillRoundedRectangle(shape_ == Shape::row ? segment.reduced(0.6f, 0) : segment.reduced(0, 0.6f), 0.8f);
        }
    }

    void paintTicks(juce::Graphics& g, juce::Rectangle<float> track) const {
        g.setFont(ui::mono(9.0f));
        g.setColour(ui::col::dim);
        for (const float tick : ticks) {
            const auto at = part(track, share(tick), share(tick)).getCentre();
            const juce::String text(std::abs(juce::roundToInt(tick)));
            if (shape_ == Shape::row)
                g.drawText(text, juce::Rectangle<float>(20, 11).withCentre({at.x, track.getBottom() + 12}),
                           juce::Justification::centred);
            else
                g.drawText(text, juce::Rectangle<float>(18, 11).withCentre({track.getX() - 18, at.y}),
                           juce::Justification::centredRight);
        }
    }

    // Four corner brackets around the target, filled with light when the reading is inside.
    void paintTarget(juce::Graphics& g, juce::Rectangle<float> track) const {
        const auto box = part(track, share(targetLow_), share(targetHigh_))
                             .expanded(shape_ == Shape::row ? 1.0f : 6.0f, shape_ == Shape::row ? 6.0f : 1.0f);
        const bool lit = onTarget();
        if (lit) {
            g.setColour(ui::col::accent.withAlpha(0.22f));
            g.fillRoundedRectangle(box, 3.0f);
        }
        const auto colour = lit ? ui::col::accent.brighter(0.3f) : ui::col::accent.withAlpha(0.75f);
        juce::Path outline;
        outline.addRoundedRectangle(box, 3.0f);
        g.setColour(colour.withAlpha(lit ? 0.35f : 0.12f));
        g.strokePath(outline, juce::PathStrokeType(5.0f));
        g.setColour(colour);
        g.strokePath(outline, juce::PathStrokeType(1.5f));
    }

    Shape shape_;
    float lowest_, highest_;
    juce::Colour colour_;
    float shown_ = -200, peak_ = -200;
    float targetLow_ = 0, targetHigh_ = 0;
    bool signal_ = false, paintedOnTarget_ = false;
};

}  // namespace view
