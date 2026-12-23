// Turns the output down to the loudness of the input, so that comparing the two is fair. It never turns up:
// it sits after the limiter. When the output is the quieter one, shortfallDb() says by how much.
#pragma once
#include <algorithm>
#include <cmath>

#include "osl/Dsp.h"
#include "osl/Meters.h"

namespace pbus {

class LoudnessMatch {
public:
    void prepare(double sampleRate) {
        input_.prepare(sampleRate);
        output_.prepare(sampleRate);
        averageFrames_ = kAverageSeconds * sampleRate;
        glideCoef_ = osl::msCoef(200, sampleRate);
        sampleRate_ = sampleRate;
        reset();
    }
    void reset() {
        input_.reset();
        output_.reset();
        gain_ = 1;
        differenceDb_ = 0;
    }

    // One frame of the untouched input.
    void pushInput(double left, double right) { addTo(input_, left, right); }

    // One frame of the processed output. Returns the gain that matches the two.
    double pushOutput(double left, double right) {
        addTo(output_, left, right);
        if (output_.frames > kFirstReadingSeconds * sampleRate_)
            differenceDb_ = 10 * std::log10((output_.average + 1e-20) / (input_.average + 1e-20));
        gain_ = osl::glide(gain_, osl::dbToGain(-std::max(0.0, differenceDb_)), glideCoef_);
        return gain_;
    }

    double differenceDb() const { return differenceDb_; }  // output minus input, before matching
    double shortfallDb() const { return std::max(0.0, -differenceDb_); }

private:
    static constexpr double kAverageSeconds = 8;
    static constexpr double kFirstReadingSeconds = 0.4;
    static constexpr double kSilence = 1e-9;

    struct Side {
        osl::KWeighting left, right;
        double average = 0;
        double frames = 0;

        void prepare(double sampleRate) {
            left = osl::KWeighting(sampleRate);
            right = osl::KWeighting(sampleRate);
        }
        void reset() {
            left.reset();
            right.reset();
            average = 0;
            frames = 0;
        }
        double weightedPower(double l, double r) {
            const double weightedLeft = left.process(l);
            const double weightedRight = right.process(r);
            return weightedLeft * weightedLeft + weightedRight * weightedRight;
        }
    };

    // The first seconds are a plain average, then it becomes a running one. Silence does not count.
    void addTo(Side& side, double left, double right) const {
        const double power = side.weightedPower(left, right);
        if (power < kSilence)
            return;
        side.frames = std::min(side.frames + 1, averageFrames_);
        side.average += (power - side.average) / side.frames;
    }

    Side input_, output_;
    double sampleRate_ = 48000;
    double averageFrames_ = 1;
    double gain_ = 1;
    double glideCoef_ = 0;
    double differenceDb_ = 0;
};

}  // namespace pbus
