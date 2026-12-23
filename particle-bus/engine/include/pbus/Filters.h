// The tone controls and the three-band split. Minimum phase, no latency.
#pragma once
#include <array>
#include <cmath>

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

// The phase that a fourth-order Linkwitz-Riley low and high pass have when added together.
inline Biquad crossoverAllPass(double hz, double sampleRate) {
    const double w = 2 * osl::kPi * hz / sampleRate;
    const double alpha = std::sin(w) * kButterworthQ;
    return normalised(1 - alpha, -2 * std::cos(w), 1 + alpha, 1 + alpha, -2 * std::cos(w), 1 - alpha);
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

// Fourth-order Linkwitz-Riley split. The bands add up to the input with an all-pass phase: flat in level.
class ThreeBandSplit {
public:
    void configure(const Settings& settings, double sampleRate) {
        const double low = settings.lowCrossoverHz;
        const double high = settings.highCrossoverHz;
        for (size_t i = 0; i < 2; ++i) {
            retune(belowLow_[i], Biquad::lowpass(low, sampleRate, kButterworthQ));
            retune(aboveLow_[i], Biquad::highpass(low, sampleRate, kButterworthQ));
            retune(belowHigh_[i], Biquad::lowpass(high, sampleRate, kButterworthQ));
            retune(aboveHigh_[i], Biquad::highpass(high, sampleRate, kButterworthQ));
        }
        retune(lowBandPhase_, crossoverAllPass(high, sampleRate));
    }

    void reset() {
        for (Pair* pair : {&belowLow_, &aboveLow_, &belowHigh_, &aboveHigh_})
            for (Biquad& filter : *pair)
                filter.reset();
        lowBandPhase_.reset();
    }

    Bands process(double x) {
        const double rest = twice(aboveLow_, x);
        return {lowBandPhase_.process(twice(belowLow_, x)), twice(belowHigh_, rest), twice(aboveHigh_, rest)};
    }

private:
    using Pair = std::array<Biquad, 2>;
    static double twice(Pair& filters, double x) { return filters[1].process(filters[0].process(x)); }

    Pair belowLow_, aboveLow_, belowHigh_, aboveHigh_;
    Biquad lowBandPhase_;
};

}  // namespace pbus
