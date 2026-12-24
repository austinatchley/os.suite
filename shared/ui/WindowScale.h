#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <cmath>

namespace ui {

// How large the plugin's window is, saved with the project. 1 is the size the panel is drawn at.
// The processor keeps it, because the window comes and goes.
class WindowScale {
public:
    static constexpr float kSmallest = 0.75f, kLargest = 2.0f;

    float get() const { return scale_.load(); }
    void set(float scale) { scale_.store(juce::jlimit(kSmallest, kLargest, scale)); }

    void save(juce::ValueTree& state) const { state.setProperty(kProperty, get(), nullptr); }

    // Takes the size out of `state`. Projects saved before it existed get the normal size.
    void load(juce::ValueTree& state) {
        const float scale = static_cast<float>(state.getProperty(kProperty, 1.0f));
        set(std::isfinite(scale) ? scale : 1.0f);
        state.removeProperty(kProperty, nullptr);
    }

    // The scale at which a panel fits a screen: `wanted`, or less.
    static float fitted(float wanted, int width, int height, juce::Rectangle<int> screen) {
        constexpr float kWindowFrame = 60;  // room for the title bar that the DAW adds
        const float widest = static_cast<float>(screen.getWidth()) / static_cast<float>(width);
        const float highest = (static_cast<float>(screen.getHeight()) - kWindowFrame) / static_cast<float>(height);
        return juce::jmax(kSmallest, juce::jmin(wanted, widest, highest));
    }

    // For a new window, which opens on the screen the pointer is on. A size reduced here isn't remembered, so the
    // project opens at its own size again on a larger screen.
    float forNewWindow(int width, int height) const {
        const auto& desktop = juce::Desktop::getInstance();
        const auto* display = desktop.getDisplays().getDisplayForPoint(juce::Desktop::getMousePosition());
        return display == nullptr ? get() : fitted(get(), width, height, display->userArea);
    }

private:
    static constexpr const char* kProperty = "window_scale";
    std::atomic<float> scale_{1.0f};
};

}  // namespace ui
