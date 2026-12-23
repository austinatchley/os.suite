// The saturation curve, and an oversampled version of it for the high band.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "osl/Dsp.h"

namespace pbus {

// A sine curve: odd harmonics only, mostly the third. Flat beyond the sine's peak. Small signals keep their
// level whatever the drive.
inline double saturate(double x, double drive) {
    if (drive < 1e-6)
        return x;
    return std::sin(std::clamp(drive * x, -osl::kPi / 2, osl::kPi / 2)) / drive;
}

// Saturates one channel at four times the sample rate (twice from 88.2 kHz, not at all from 176.4 kHz), so that the
// harmonics of high notes don't fold back as false tones. Only what saturation changes passes the filters: the
// signal itself is just delayed, by kDelay samples.
class OversampledSaturator {
public:
    static constexpr int kDelay = 32;  // half going up, half coming down

    void prepare(double sampleRate) {
        factor_ = sampleRate < 80000 ? 4 : sampleRate < 170000 ? 2 : 1;
        const size_t reach = kDelay / 2 * factor_;
        weights_ = osl::firwinKaiser(static_cast<int>(2 * reach + 1), 1.0 / static_cast<double>(factor_), 6.5);
        input_.assign(2 * kInputs, 0.0);
        change_.assign(2 * weights_.size(), 0.0);
        reset();
    }

    void reset() {
        std::fill(input_.begin(), input_.end(), 0.0);
        std::fill(change_.begin(), change_.end(), 0.0);
        inputPosition_ = changePosition_ = 0;
    }

    double process(double x, double drive) {
        push(input_, kInputs, inputPosition_, x);
        const double* inputs = &input_[inputPosition_];  // oldest first
        pushChange(inputs, 0, drive);
        double change = 0;
        const double* changes = &change_[changePosition_];
        for (size_t i = 0; i < weights_.size(); ++i)
            change += weights_[i] * changes[i];
        for (size_t step = 1; step < factor_; ++step)
            pushChange(inputs, step, drive);
        return inputs[0] + change;
    }

private:
    static constexpr size_t kInputs = kDelay + 1;

    // Written twice, so that the last `length` values are always in one piece
    static void push(std::vector<double>& values, size_t length, size_t& position, double value) {
        values[position] = value;
        values[position + length] = value;
        position = (position + 1) % length;
    }

    // What saturation adds to the signal `step` steps of the higher rate after the newest filtered sample.
    void pushChange(const double* inputs, size_t step, double drive) {
        double change = 0;
        if (drive >= 1e-6) {
            double x = 0;
            for (size_t i = 0, tap = step; tap < weights_.size(); ++i, tap += factor_)
                x += weights_[tap] * inputs[kInputs - 1 - i];
            x *= static_cast<double>(factor_);
            change = saturate(x, drive) - x;
        }
        push(change_, weights_.size(), changePosition_, change);
    }

    size_t factor_ = 1;
    std::vector<double> weights_;  // symmetric low pass at the higher rate
    std::vector<double> input_, change_;
    size_t inputPosition_ = 0, changePosition_ = 0;
};

}  // namespace pbus
