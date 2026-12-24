// Keeps the last input, so that a bypassed plugin can return it as late as the limited signal would arrive.
#pragma once
#include <vector>

class BypassDelay {
public:
    // Allocates. `longest` is the largest delay that can be asked for, in samples.
    void prepare(int longest) {
        for (auto& ring : ring_)
            ring.assign(static_cast<size_t>(longest) + 1, 0.0f);
        next_ = 0;
    }

    // RT-safe. `left` and `right` may be the same buffer (mono).
    void store(const float* left, const float* right, int frames) {
        for (int i = 0; i < frames; ++i) {
            ring_[0][next_] = left[i];
            ring_[1][next_] = right[i];
            next_ = (next_ + 1) % ring_[0].size();
        }
    }

    // RT-safe. The same samples store() takes, delayed.
    void storeAndDelay(float* left, float* right, int frames, int delay) {
        const size_t length = ring_[0].size();
        for (int i = 0; i < frames; ++i) {
            const size_t oldest = (next_ + length - static_cast<size_t>(delay)) % length;
            store(left + i, right + i, 1);
            const float delayedLeft = ring_[0][oldest], delayedRight = ring_[1][oldest];
            left[i] = delayedLeft;
            right[i] = delayedRight;
        }
    }

private:
    std::vector<float> ring_[2];
    size_t next_ = 0;
};
