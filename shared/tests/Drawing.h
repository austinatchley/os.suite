// For the plugins' tests: what a window redraws for each frame, how long that takes, and whether kept pictures of its
// parts look the same as drawing them again.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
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

// The window as it looks on a screen. createComponentSnapshot() stretches it to whole pixels instead: 1024 x 458 points
// at 125 % come out 0.1 % too low, and a kept picture then doesn't line up with the window.
inline juce::Image picture(juce::Component& window, float scale) {
    const auto pixels = [scale](int points) {
        return static_cast<int>(std::ceil(scale * static_cast<float>(points)));
    };
    juce::Image image(juce::Image::RGB, pixels(window.getWidth()), pixels(window.getHeight()), true);
    juce::Graphics g(image);
    g.addTransform(juce::AffineTransform::scale(scale));
    window.paintEntireComponent(g, true);
    return image;
}

constexpr int kSoftEdge = 24;  // soft edges round differently
// For a kept picture against the window itself. At 125 % Windows moves letters by up to a pixel between the two and
// smooths them differently, not the same on every run: up to 40 were left with this reach. A misplaced picture gives 220.
#if JUCE_WINDOWS
constexpr int kReach = 1, kLook = 100;
#else
constexpr int kReach = 0, kLook = kSoftEdge;
#endif

// How two pictures of the same size differ, in steps of 255
struct Difference {
    int largest = 0;
    int pixels = 0;             // that differ by more than the limit
    juce::Rectangle<int> area;  // around those
    juce::String text() const {
        return "at most " + juce::String(largest) + " of 255; " + juce::String(pixels) +
               " pixels over the limit, within " + area.toString();
    }
};
// With a reach, a pixel may be anything between the darkest and the brightest of the other picture's pixels around it.
inline Difference compare(const juce::Image& a, const juce::Image& b, int limit, int reach = 0) {
    const juce::Image::BitmapData left(a, juce::Image::BitmapData::readOnly),
        right(b, juce::Image::BitmapData::readOnly);
    Difference found;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x) {
            const auto p = left.getPixelColour(x, y);
            int low[3] = {255, 255, 255}, high[3] = {0, 0, 0};
            for (int v = juce::jmax(0, y - reach); v <= juce::jmin(b.getHeight() - 1, y + reach); ++v)
                for (int u = juce::jmax(0, x - reach); u <= juce::jmin(b.getWidth() - 1, x + reach); ++u) {
                    const auto q = right.getPixelColour(u, v);
                    const int parts[3] = {q.getRed(), q.getGreen(), q.getBlue()};
                    for (int i = 0; i < 3; ++i) {
                        low[i] = juce::jmin(low[i], parts[i]);
                        high[i] = juce::jmax(high[i], parts[i]);
                    }
                }
            const int own[3] = {p.getRed(), p.getGreen(), p.getBlue()};
            int here = 0;
            for (int i = 0; i < 3; ++i)
                here = juce::jmax(here, low[i] - own[i], own[i] - high[i]);
            found.largest = juce::jmax(found.largest, here);
            if (here > limit) {
                ++found.pixels;
                found.area = found.area.getUnion({x, y, 1, 1});
            }
        }
    return found;
}

}  // namespace drawing
