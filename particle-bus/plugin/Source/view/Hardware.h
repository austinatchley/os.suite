// The physical parts of the panel: knobs, keys, displays and milled panels, from pictures rendered in 3D (art/).
// The light on them stays still. What moves or glows (pointers, lamps, text) is drawn on top.
#pragma once
#include <PanelArt.h>

#include <cmath>
#include <map>
#include <memory>
#include <tuple>

#include "Theme.h"

namespace view {

// A picture that is scaled once per size, with every pixel of the original counted: no shimmer on small knobs.
class Picture {
public:
    Picture(const char* data, int size) : original_(juce::ImageFileFormat::loadFrom(data, static_cast<size_t>(size))) {}

    // Draws the `source` part of the picture into `target`.
    void draw(juce::Graphics& g, juce::Rectangle<int> source, juce::Rectangle<float> target) {
        const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int width = juce::jmax(1, juce::roundToInt(target.getWidth() * pixels));
        const int height = juce::jmax(1, juce::roundToInt(target.getHeight() * pixels));
        const auto key =
            std::make_tuple(source.getX(), source.getY(), source.getWidth(), source.getHeight(), width, height);
        auto found = scaled_.find(key);
        if (found == scaled_.end()) {
            if (scaled_.size() > 400)  // after many window sizes
                scaled_.clear();
            found = scaled_.emplace(key, shrink(original_.getClippedImage(source), width, height)).first;
        }
        g.drawImage(found->second, target);
    }

    // As a frame: the corners keep their shape, the rest is stretched. `corner` is in points, `density` in pixels per point.
    void drawFrame(juce::Graphics& g, juce::Rectangle<float> target, float corner, float density) {
        const int w = original_.getWidth(), h = original_.getHeight();
        const int c = juce::roundToInt(corner * density);
        const int xs[] = {0, c, w - c, w}, ys[] = {0, c, h - c, h};
        const float left[] = {target.getX(), target.getX() + corner, target.getRight() - corner, target.getRight()};
        const float top[] = {target.getY(), target.getY() + corner, target.getBottom() - corner, target.getBottom()};
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
                draw(
                    g, juce::Rectangle<int>::leftTopRightBottom(xs[column], ys[row], xs[column + 1], ys[row + 1]),
                    juce::Rectangle<float>::leftTopRightBottom(left[column], top[row], left[column + 1], top[row + 1]));
    }

    juce::Rectangle<int> bounds() const { return original_.getBounds(); }

private:
    static juce::Image shrink(juce::Image image, int width, int height) {
        image = image.convertedToFormat(juce::Image::ARGB);
        while (image.getWidth() >= 2 * width && image.getHeight() >= 2 * height)
            image =
                image.rescaled(image.getWidth() / 2, image.getHeight() / 2, juce::Graphics::mediumResamplingQuality);
        return image.rescaled(width, height, juce::Graphics::highResamplingQuality);
    }

    juce::Image original_;
    std::map<std::tuple<int, int, int, int, int, int>, juce::Image> scaled_;
};

struct Parts {
    Picture smallKnob{PanelArt::knobsmall_png, PanelArt::knobsmall_pngSize};
    Picture largeKnob{PanelArt::knoblarge_png, PanelArt::knoblarge_pngSize};
    Picture keyUp{PanelArt::keyup_png, PanelArt::keyup_pngSize};
    Picture keyDown{PanelArt::keydown_png, PanelArt::keydown_pngSize};
    Picture keyLit{PanelArt::keylit_png, PanelArt::keylit_pngSize};
    Picture panel{PanelArt::panel_png, PanelArt::panel_pngSize};
    Picture display{PanelArt::display_png, PanelArt::display_pngSize};
    Picture screw{PanelArt::screw_png, PanelArt::screw_pngSize};
    Picture faceplate{PanelArt::faceplate_jpg, PanelArt::faceplate_jpgSize};
};
using SharedParts = juce::SharedResourcePointer<Parts>;  // one set for all open windows

// A window with glass over it, for numbers and meters. `area` is the glass; the bezel lies outside.
inline void drawDisplay(juce::Graphics& g, juce::Rectangle<float> area) {
    SharedParts parts;
    parts->display.drawFrame(g, area.expanded(3), 9, 4);
}

// A lamp's light: a hot core in a soft glow.
inline void drawGlow(juce::Graphics& g, const juce::Path& path, float thickness, juce::Colour colour, float strength) {
    using Stroke = juce::PathStrokeType;
    const auto stroke = [&](float width, float alpha, juce::Colour c) {
        g.setColour(c.withAlpha(alpha));
        g.strokePath(path, Stroke(width, Stroke::curved, Stroke::rounded));
    };
    stroke(thickness * 4.2f, 0.07f * strength, colour);
    stroke(thickness * 2.6f, 0.16f * strength, colour);
    stroke(thickness, 0.95f, colour);
    stroke(thickness * 0.4f, 0.75f * strength, colour.brighter(1.2f));
}

class HardwareLook : public ui::LookAndFeel {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float position, float from, float to,
                          juce::Slider& slider) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(2);
        const float reach = 0.5f * juce::jmin(area.getWidth(), area.getHeight());
        const auto centre = area.getCentre();
        const bool large = reach > 60;
        const float angle = from + position * (to - from);

        paintScale(g, centre, reach, from, to, large);
        const auto start = static_cast<float>(slider.valueToProportionOfLength(
            slider.getProperties().getWithDefault("bipolarFrom", slider.getMinimum())));
        paintRing(g, centre, reach * 0.88f, from, to, from + start * (to - from), angle, slider);
        paintKnob(g, centre, reach * (large ? 0.70f : 0.72f), angle, large, slider.isMouseOverOrDragging());
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&, bool over,
                              bool down) override {
        const auto area = button.getLocalBounds().toFloat();
        const bool on = button.getToggleState();
        auto& cap = on ? parts_->keyLit : down ? parts_->keyDown : parts_->keyUp;
        const float density = static_cast<float>(cap.bounds().getHeight()) / 30;
        cap.drawFrame(g, area, 8, density);
        const auto top = capTop(area, on || down);
        g.setGradientFill({juce::Colours::white.withAlpha(over ? 0.13f : 0.08f), 0, top.getY(),
                           juce::Colours::black.withAlpha(0.16f), 0, top.getBottom(), false});
        g.fillRoundedRectangle(top, 2.5f);

        // The lamp: a slot in the cap
        const float width = juce::jlimit(12.0f, 44.0f, 0.3f * area.getWidth());
        const float lampY = top.getY() + 0.19f * top.getHeight();
        juce::Path slot;
        slot.startNewSubPath(area.getCentreX() - width / 2, lampY);
        slot.lineTo(area.getCentreX() + width / 2, lampY);
        const juce::PathStrokeType round(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.strokePath(slot, round);
        if (on)
            drawGlow(g, slot, 2.0f, ui::col::accent, 1);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool down) override {
        const bool on = button.getToggleState();
        const auto top =
            capTop(button.getLocalBounds().toFloat(), on || down).withTrimmedTop(0.30f * button.getHeight() * 0.68f);
        g.setFont(getTextButtonFont(button, button.getHeight()));
        const auto text = button.getButtonText();
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.drawText(text, top.translated(0, -0.8f), juce::Justification::centred, false);
        g.setColour(on ? ui::col::accent.brighter(0.5f) : ui::col::text.withAlpha(0.72f));
        g.drawText(text, top, juce::Justification::centred, false);
    }

private:
    // The flat top of a key cap, which sits lower when it is down
    static juce::Rectangle<float> capTop(juce::Rectangle<float> area, bool down) {
        const float h = area.getHeight();
        const float y = (down ? 0.155f : 0.125f) * h;
        return {area.getX() + 3.5f, area.getY() + y, area.getWidth() - 7, 0.68f * h};
    }

    static void paintScale(juce::Graphics& g, juce::Point<float> centre, float reach, float from, float to,
                           bool large) {
        const int count = large ? 21 : 11;
        for (int i = 0; i < count; ++i) {
            const float angle = from + (to - from) * static_cast<float>(i) / static_cast<float>(count - 1);
            const bool major = i % 5 == 0;
            g.setColour(ui::col::text.withAlpha(major ? 0.60f : 0.30f));
            g.drawLine({centre.getPointOnCircumference(reach * (major ? 0.95f : 0.965f), angle),
                        centre.getPointOnCircumference(reach, angle)},
                       major ? 1.3f : 0.9f);
        }
    }

    // A light pipe set into the panel around the knob
    static void paintRing(juce::Graphics& g, juce::Point<float> centre, float radius, float from, float to, float start,
                          float angle, juce::Slider& slider) {
        const juce::PathStrokeType round(3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path groove, light;
        groove.addCentredArc(centre.x, centre.y, radius, radius, 0, from, to, true);
        g.setColour(juce::Colours::white.withAlpha(0.09f));
        g.strokePath(groove, round, juce::AffineTransform::translation(0, 0.8f));
        g.setColour(juce::Colour(0xff050607));
        g.strokePath(groove, round);
        if (std::abs(angle - start) < 0.001f)
            return;
        light.addCentredArc(centre.x, centre.y, radius, radius, 0, juce::jmin(start, angle), juce::jmax(start, angle),
                            true);
        drawGlow(g, light, 2.4f, ui::col::accent, slider.isMouseOverOrDragging() ? 1.5f : 1.0f);
    }

    // `radius` is that of the knob's foot. The numbers describe the 3D models in art/parts.html.
    void paintKnob(juce::Graphics& g, juce::Point<float> centre, float radius, float angle, bool large, bool over) {
        constexpr int kTurns = 8;  // pictures from one tooth of the grip to the next
        constexpr float kPictureSize = 2.9f, kPictureCentre = 0.12f, kLean = 0.34f, kCapRadius = 0.828f;
        const float teeth = large ? 64 : 36, height = large ? 0.50f : 0.72f;
        auto& picture = large ? parts_->largeKnob : parts_->smallKnob;
        const float inTeeth = angle / juce::MathConstants<float>::twoPi * teeth;
        const int turn = static_cast<int>((inTeeth - std::floor(inTeeth)) * kTurns) % kTurns;
        const int side = picture.bounds().getHeight();
        const float rise = kLean * height * radius;  // seen from above, the cap sits higher than the foot
        const auto foot = centre.translated(0, 0.35f * rise);
        const auto target = juce::Rectangle<float>(kPictureSize * radius, kPictureSize * radius)
                                .withCentre(foot.translated(0, -kPictureCentre * radius));
        picture.draw(g, {turn * side, 0, side, side}, target);

        const auto cap = foot.translated(0, -rise);
        if (over) {
            g.setColour(juce::Colours::white.withAlpha(0.05f));
            g.fillEllipse(juce::Rectangle<float>(2 * kCapRadius * radius, 2 * kCapRadius * radius).withCentre(cap));
        }
        // The pointer: a lamp in a slot milled into the cap
        juce::Path slot;
        slot.startNewSubPath(cap.getPointOnCircumference(radius * 0.40f, angle));
        slot.lineTo(cap.getPointOnCircumference(radius * 0.70f, angle));
        const float width = juce::jmax(1.8f, radius * 0.055f);
        g.setColour(juce::Colours::black.withAlpha(0.75f));
        g.strokePath(slot,
                     juce::PathStrokeType(width * 1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        drawGlow(g, slot, width, ui::col::accent.brighter(0.25f), over ? 1.4f : 1.0f);
    }

    SharedParts parts_;
};

// A titled knob with its value in a display below.
class Knob : public juce::Component {
public:
    juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};

    explicit Knob(juce::String title) : title_(std::move(title)) {
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f,
                                   true);
        slider.setMouseDragSensitivity(220);
        addAndMakeVisible(slider);
    }
    void attach(juce::AudioProcessorValueTreeState& parameters, const juce::String& id, double normal,
                const juce::String& tip) {
        attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, id, slider);
        slider.setDoubleClickReturnValue(true, normal);
        slider.setTitle(parameters.getParameter(id)->getName(64));
        slider.setTooltip(tip + "\n\nDrag (shift for fine), double-click to reset, click the value to type.");
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedTop(16)); }
    void paint(juce::Graphics& g) override {
        ui::legend(g, title_, getLocalBounds().removeFromTop(14).toFloat(), ui::col::text, juce::Justification::centred,
                   11);
        drawDisplay(g, getLocalBounds().removeFromBottom(20).toFloat().withSizeKeepingCentre(74, 18));
    }

private:
    juce::String title_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

}  // namespace view
