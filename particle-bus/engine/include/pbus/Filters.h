// The tone controls (minimum phase, no latency) and the three-band split (linear phase, a fixed delay).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "osl/Dsp.h"
#include "pbus/Settings.h"

namespace pbus {

using osl::Biquad;

constexpr double kButterworthQ = 0.70710678118654752;

// New coefficients, same state: a filter can be retuned while it runs.
inline void retune(Biquad& filter, const Biquad& design) {
    const double z1 = filter.z1;
    const double z2 = filter.z2;
    filter = design;
    filter.z1 = z1;
    filter.z2 = z2;
}

inline Biquad normalised(double b0, double b1, double b2, double a0, double a1, double a2) {
    Biquad filter;
    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
    return filter;
}

// Shelves and bell: the RBJ Audio EQ Cookbook designs.
inline Biquad lowShelf(double hz, double sampleRate, double gainDb) {
    const double a = std::pow(10.0, gainDb / 40.0);
    const double w = 2 * osl::kPi * hz / sampleRate;
    const double c = std::cos(w);
    const double slope = 2 * std::sqrt(a) * std::sin(w) * kButterworthQ;
    return normalised(a * ((a + 1) - (a - 1) * c + slope), 2 * a * ((a - 1) - (a + 1) * c),
                      a * ((a + 1) - (a - 1) * c - slope), (a + 1) + (a - 1) * c + slope, -2 * ((a - 1) + (a + 1) * c),
                      (a + 1) + (a - 1) * c - slope);
}

inline Biquad highShelf(double hz, double sampleRate, double gainDb) {
    const double a = std::pow(10.0, gainDb / 40.0);
    const double w = 2 * osl::kPi * hz / sampleRate;
    const double c = std::cos(w);
    const double slope = 2 * std::sqrt(a) * std::sin(w) * kButterworthQ;
    return normalised(a * ((a + 1) + (a - 1) * c + slope), -2 * a * ((a - 1) + (a + 1) * c),
                      a * ((a + 1) + (a - 1) * c - slope), (a + 1) - (a - 1) * c + slope, 2 * ((a - 1) - (a + 1) * c),
                      (a + 1) - (a - 1) * c - slope);
}

inline Biquad bell(double hz, double sampleRate, double gainDb, double q) {
    const double a = std::pow(10.0, gainDb / 40.0);
    const double w = 2 * osl::kPi * hz / sampleRate;
    const double alpha = std::sin(w) / (2 * q);
    return normalised(1 + alpha * a, -2 * std::cos(w), 1 - alpha * a, 1 + alpha / a, -2 * std::cos(w), 1 - alpha / a);
}

class ToneEq {
public:
    void configure(const Settings& settings, double sampleRate) {
        retune(low_, lowShelf(200, sampleRate, settings.lowEqDb));
        retune(mid_, bell(1200, sampleRate, settings.midEqDb, 0.5));
        retune(high_, highShelf(10000, sampleRate, settings.highEqDb));
    }
    double process(double x) { return high_.process(mid_.process(low_.process(x))); }

private:
    Biquad low_, mid_, high_;
};

using Bands = std::array<double, kBands>;

// Splits one channel into three bands that add up to exactly the input, `delay` samples later. The high band comes out
// `highLead` samples before the others: it needs shorter filters, and its oversampling uses that time. Every frequency
// gets that same delay, so the click and the body of a drum hit stay together. A split without latency would
// delay the lows more than the highs, which costs drums about 1 dB of punch.
class ThreeBandSplit {
public:
    // The low crossover sets how long the filters must be: 151 samples at 48 kHz, as in the reference plugin.
    static int delayFor(double sampleRate) { return static_cast<int>(std::lround(151 * sampleRate / 48000)); }

    void prepare(double sampleRate, int highLead) {
        delay_ = static_cast<size_t>(delayFor(sampleRate));
        highLead_ = static_cast<size_t>(highLead);
        belowCrossover_[0].prepare(delay_ + 1);
        belowCrossover_[1].prepare(delay_ - highLead_ + 1);
        waiting_.assign(highLead_ + 1, 0.0);
        history_.assign(2 * length(), 0.0);
        reset();
    }

    void configure(const Settings& settings, double sampleRate) {
        belowCrossover_[0].tune(settings.lowCrossoverHz, sampleRate);
        belowCrossover_[1].tune(settings.highCrossoverHz, sampleRate);
    }

    void reset() {
        std::fill(history_.begin(), history_.end(), 0.0);
        std::fill(waiting_.begin(), waiting_.end(), 0.0);
        position_ = waitingPosition_ = 0;
    }

    Bands process(double x) {
        // Written twice, so that the last `length()` samples are always in one piece
        history_[position_] = x;
        history_[position_ + length()] = x;
        position_ = (position_ + 1) % length();
        const double* centre = &history_[position_ + delay_];
        const double belowLow = belowCrossover_[0].process(centre);
        const double* highCentre = centre + highLead_;
        const double belowHighEarly = belowCrossover_[1].process(highCentre);
        waiting_[waitingPosition_] = belowHighEarly;
        waitingPosition_ = (waitingPosition_ + 1) % waiting_.size();
        const double belowHigh = waiting_[waitingPosition_];
        return {belowLow, belowHigh - belowLow, *highCentre - belowHighEarly};
    }

private:
    // Symmetric low pass with the level curve of a fourth-order Linkwitz-Riley filter: 1 / (1 + (f / crossover)^4).
    struct LowPass {
        std::vector<double> weights;  // from the centre outwards
        double crossoverHz = 0;

        void prepare(size_t reach) {
            weights.assign(reach, 0.0);
            crossoverHz = 0;
        }

        void tune(double hz, double sampleRate) {
            if (hz == crossoverHz)
                return;
            crossoverHz = hz;
            const double reach = static_cast<double>(weights.size());
            const double step = std::sqrt(2.0) * osl::kPi * hz / sampleRate;
            double sum = 0;
            for (size_t i = 0; i < weights.size(); ++i) {
                const double n = static_cast<double>(i);
                const double fadeOut = 1 - (n / reach) * (n / reach);
                weights[i] = std::exp(-step * n) * (std::cos(step * n) + std::sin(step * n)) * fadeOut;
                sum += i == 0 ? weights[i] : 2 * weights[i];
            }
            for (double& weight : weights)
                weight /= sum;
        }

        double process(const double* centre) const {
            // Four sums side by side, which the compiler can calculate at once
            std::array<double, 4> sums{};
            const size_t count = weights.size();
            size_t i = 1;
            for (; i + 4 <= count; i += 4)
                for (size_t k = 0; k < 4; ++k)
                    sums[k] += weights[i + k] * (*(centre - (i + k)) + centre[i + k]);
            for (; i < count; ++i)
                sums[0] += weights[i] * (*(centre - i) + centre[i]);
            return weights[0] * *centre + sums[0] + sums[1] + sums[2] + sums[3];
        }
    };

    size_t length() const { return 2 * delay_ + 1; }

    size_t delay_ = 0, highLead_ = 0;
    std::vector<double> waiting_;  // holds the mids back until the lows are ready
    size_t waitingPosition_ = 0;
    std::array<LowPass, 2> belowCrossover_;
    std::vector<double> history_;
    size_t position_ = 0;
};

}  // namespace pbus
