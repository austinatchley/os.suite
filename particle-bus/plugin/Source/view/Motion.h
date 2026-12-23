// How a reading moves on screen: up at once, down at a steady rate. The peak mark waits before it falls.
#pragma once
#include <algorithm>

namespace view {

constexpr int kFramesPerSecond = 30;

struct Motion {
    float shown, peak, highest;  // highest: since the last restart
    float fallPerFrame;
    int holdFrames = 0;

    Motion(float floor, float fallPerSecond)
        : shown(floor), peak(floor), highest(floor), fallPerFrame(fallPerSecond / kFramesPerSecond) {}

    void update(float value) {
        highest = std::max(highest, value);
        shown = std::max(value, shown - fallPerFrame);
        if (shown >= peak) {
            peak = shown;
            holdFrames = 2 * kFramesPerSecond;
        } else if (holdFrames > 0) {
            --holdFrames;
        } else {
            peak = std::max(shown, peak - fallPerFrame);
        }
    }
};

}  // namespace view
