// osl::Interpolator - the signal between the samples, for the true-peak detector and meter.
#pragma once
#include "Dsp.h"
#include "TpFir.h"

namespace osl {

// Runs one of the FIR designs in TpFir.h over both channels. Every sample is written twice, so that the newest
// taps() of them are always in one piece: no wrapping around a ring for every tap, which took most of the time.
class Interpolator {
public:
    Interpolator() { prepare(tpfir::kShipped); }

    void prepare(const tpfir::Design& design) {
        factor_ = design.os;
        taps_ = design.taps / design.os;
        weights_.assign(design.taps, 0.0);
        for (int phase = 0; phase < factor_; ++phase)
            for (int j = 0; j < taps_; ++j)
                weights_[phase * taps_ + j] = design.h[phase + factor_ * j];
        for (auto& channel : history_)
            channel.assign(int64_t{2} * taps_, 0.0);
        newest_ = 0;
    }
    void reset() {
        for (auto& channel : history_)
            std::fill(channel.begin(), channel.end(), 0.0);
        newest_ = 0;
    }

    int factor() const { return factor_; }  // points per sample

    void push(double left, double right) {
        newest_ = (newest_ == 0 ? taps_ : newest_) - 1;
        history_[0][newest_] = history_[0][newest_ + taps_] = left;
        history_[1][newest_] = history_[1][newest_ + taps_] = right;
    }

    // One of the newest sample's points; phase 0 is the earliest.
    double point(int channel, int phase) const {
        const double* weight = weights_.data() + ptrdiff_t{phase} * taps_;
        const double* sample = history_[channel].data() + newest_;
        // Four sums side by side, which the compiler can calculate at once
        double sums[4]{};
        int j = 0;
        for (; j + 4 <= taps_; j += 4)
            for (int k = 0; k < 4; ++k)
                sums[k] += weight[j + k] * sample[j + k];
        for (; j < taps_; ++j)
            sums[0] += weight[j] * sample[j];
        return sums[0] + sums[1] + sums[2] + sums[3];
    }

private:
    int factor_ = 1, taps_ = 1;
    IndexedVector<double> weights_;     // phase after phase
    IndexedVector<double> history_[2];  // newest first from newest_ on
    int newest_ = 0;
};

}  // namespace osl
