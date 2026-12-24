// Blends between the processed and the bypassed sound when bypass is switched, so that a sustained note doesn't click.
// Both must arrive equally late. Outside the blend it isn't used, so each sound is passed on untouched.
#pragma once
#include <cmath>

class BypassFade {
public:
    static constexpr double kSeconds = 0.010;

    void prepare(double sampleRate) {
        length_ = static_cast<int>(std::lround(kSeconds * sampleRate));
        started_ = false;
    }
    int length() const { return length_; }  // samples

    // At the start of each block. The first one after prepare() sets the state without a blend.
    void setBypassed(bool bypassed) {
        if (!started_)
            position_ = bypassed ? length_ : 0;
        started_ = true;
        bypassed_ = bypassed;
    }
    int remaining() const { return bypassed_ ? length_ - position_ : position_; }  // samples left to blend

    // Moves on by one sample while some remain: 0 is processed, 1 is bypassed. Slow at both ends, to leave no corner.
    double next() {
        position_ += bypassed_ ? 1 : -1;
        const double x = static_cast<double>(position_) / length_;
        return x * x * (3 - 2 * x);
    }
    static float blend(float processed, float bypassed, double share) {
        return static_cast<float>(static_cast<double>(processed) +
                                  share * (static_cast<double>(bypassed) - static_cast<double>(processed)));
    }

private:
    int length_ = 1, position_ = 0;
    bool bypassed_ = false, started_ = false;
};
