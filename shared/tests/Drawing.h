// For the plugins' tests: what a window redraws for each frame, how long that takes, and whether kept pictures of its
// parts look the same as drawing them again.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace drawing {

// Notes every area that asks to be drawn again. Lives as long as the window it is given to.
class Watch : public juce::CachedComponentImage {
public:
    static Watch& on(juce::Component& window) {
        auto* watch = new Watch(window);
        window.setCachedComponentImage(watch);  // which now owns it
        return *watch;
    }
    juce::Rectangle<int> take() { return std::exchange(area_, {}); }

    void paint(juce::Graphics& g) override { window_.paintEntireComponent(g, false); }
    bool invalidateAll() override { return invalidate(window_.getLocalBounds()); }
    bool invalidate(const juce::Rectangle<int>& area) override {
        area_ = area_.getUnion(area);
        return true;
    }
    void releaseResources() override {}

private:
    explicit Watch(juce::Component& window) : window_(window) {}
    juce::Component& window_;
    juce::Rectangle<int> area_;
};

struct Cost {
    double msPerFrame = 0;
    int redrawnFrames = 0;
};

// Draws as macOS does: one rectangle around everything that changed, on a screen with two pixels per point.
inline Cost measure(juce::Component& window, int frames, const std::function<void()>& nextFrame) {
    window.setVisible(true);  // a hidden one never asks to be drawn
    auto& watch = Watch::on(window);
    juce::Image screen(juce::Image::RGB, 2 * window.getWidth(), 2 * window.getHeight(), true);
    const auto draw = [&](juce::Rectangle<int> area) {
        juce::Graphics g(screen);
        g.addTransform(juce::AffineTransform::scale(2));
        g.reduceClipRegion(area);
        window.paintEntireComponent(g, false);
    };
    draw(window.getLocalBounds());
    watch.take();
    Cost cost;
    for (int i = 0; i < frames; ++i) {
        nextFrame();
        const auto area = watch.take();
        if (area.isEmpty())
            continue;
        const double start = juce::Time::getMillisecondCounterHiRes();
        draw(area);
        cost.msPerFrame += (juce::Time::getMillisecondCounterHiRes() - start) / frames;
        ++cost.redrawnFrames;
    }
    window.setCachedComponentImage(nullptr);
    return cost;
}

inline void repaintAll(juce::Component& component) {
    component.repaint();
    for (auto* child : component.getChildren())
        repaintAll(*child);
}
inline void forgetPictures(juce::Component& component) {
    component.setCachedComponentImage(nullptr);
    for (auto* child : component.getChildren())
        forgetPictures(*child);
}

constexpr int kSoftEdge = 24;  // soft edges round differently

// How two pictures of the same size differ, in steps of 255
struct Difference {
    int largest = 0;
    int pixels = 0;             // that differ by more than the limit
    int of = 0;                 // all pixels
    juce::Rectangle<int> area;  // around those

    // Windows places a few letters differently at 125 %, by part of a pixel
    bool looksTheSame() const { return pixels < of / 1000; }
    juce::String text() const {
        return "at most " + juce::String(largest) + " of 255; " + juce::String(pixels) +
               " pixels over the limit, within " + area.toString();
    }
};
inline Difference compare(const juce::Image& a, const juce::Image& b, int limit) {
    const juce::Image::BitmapData left(a, juce::Image::BitmapData::readOnly),
        right(b, juce::Image::BitmapData::readOnly);
    Difference found;
    found.of = a.getWidth() * a.getHeight();
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x) {
            const auto p = left.getPixelColour(x, y), q = right.getPixelColour(x, y);
            const int here = juce::jmax(std::abs(p.getRed() - q.getRed()), std::abs(p.getGreen() - q.getGreen()),
                                        std::abs(p.getBlue() - q.getBlue()));
            found.largest = juce::jmax(found.largest, here);
            if (here > limit) {
                ++found.pixels;
                found.area = found.area.getUnion({x, y, 1, 1});
            }
        }
    return found;
}

}  // namespace drawing
