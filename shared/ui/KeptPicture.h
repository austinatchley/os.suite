// Keeps a picture of a component, so that drawing its surroundings again doesn't draw all of it again.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>

namespace ui {

// macOS redraws one rectangle around everything that moved, at every frame. Only what a component itself asked to have
// redrawn is drawn anew here. Unlike setBufferedToImage(), the picture's pixels match the screen's at every window size,
// so text stays as sharp.
class KeptPicture : public juce::CachedComponentImage {
public:
    static void of(juce::Component& component) { component.setCachedComponentImage(new KeptPicture(component)); }

    static inline int mode = 0;
    static inline bool log = false;
    void paint(juce::Graphics& g) override {
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto offset = pixelOffset(scale);
        const int width = static_cast<int>(std::ceil(scale * static_cast<float>(owner_.getWidth()))) + 1;
        const int height = static_cast<int>(std::ceil(scale * static_cast<float>(owner_.getHeight()))) + 1;
        if (log) std::printf("PIC scale %.9f offset %.9f %.9f clip %s size %d %d %s\n", scale, offset.x, offset.y, g.getClipBounds().toString().toRawUTF8(), owner_.getWidth(), owner_.getHeight(), owner_.getName().toRawUTF8());
        const bool moved = !juce::exactlyEqual(scale, scale_) || offset != offset_;
        if (moved || image_.getWidth() != width || image_.getHeight() != height) {
            image_ = juce::Image(juce::Image::ARGB, width, height, false);
            scale_ = scale;
            offset_ = offset;
            outdated_ = owner_.getLocalBounds();
        }
        const auto toImage = juce::AffineTransform::scale(scale).translated(offset);
        for (const auto& area : outdated_)
            draw(area, toImage);
        outdated_.clear();
        g.setOpacity(owner_.getAlpha());
        g.drawImageTransformed(image_, toImage.inverted());
    }

    bool invalidateAll() override { return invalidate(owner_.getLocalBounds()); }
    bool invalidate(const juce::Rectangle<int>& area) override {
        outdated_.add(area.getIntersection(owner_.getLocalBounds()));
        return true;
    }
    void releaseResources() override { image_ = {}; }

private:
    explicit KeptPicture(juce::Component& owner) : owner_(owner) {}

    // How far the component's corner lies from the corner of a pixel of the screen, at sizes such as 125 %
    juce::Point<float> pixelOffset(float scale) const {
        const auto* window = owner_.getTopLevelComponent();
        const auto corner = window->getLocalPoint(&owner_, juce::Point<float>());
        const float zoom = (window->getLocalPoint(&owner_, juce::Point<float>(1000, 0)).x - corner.x) / 1000;
        if (zoom <= 0)
            return {};
        const auto pixel = corner * (scale / zoom);
        const auto part = [](float v) { const float n = std::round(v); return mode == 1 && std::abs(v - n) < 0.01f ? 0.0f : v - std::floor(v); };
        return {part(pixel.x), part(pixel.y)};
    }

    void draw(juce::Rectangle<int> area, const juce::AffineTransform& toImage) {
        const auto pixels =
            area.toFloat().transformedBy(toImage).getSmallestIntegerContainer().getIntersection(image_.getBounds());
        if (pixels.isEmpty())
            return;
        image_.clear(pixels);
        juce::Graphics g(image_);
        g.reduceClipRegion(pixels);
        g.addTransform(toImage);
        owner_.paintEntireComponent(g, true);
    }

    juce::Component& owner_;
    juce::Image image_;
    juce::RectangleList<int> outdated_;
    juce::Point<float> offset_;
    float scale_ = 0;
};

}  // namespace ui
