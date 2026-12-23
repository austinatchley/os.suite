// What the Amount control turns up: three bands of parallel compression and saturation, and more width.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

#include "pbus/Compressor.h"
#include "pbus/Filters.h"
#include "pbus/Saturator.h"

namespace pbus {

class CharacterStage {
public:
    void prepare(double sampleRate) {
        for (auto& split : splits_)
            split.prepare(sampleRate, OversampledSaturator::kDelay);
        for (auto& saturator : highSaturators_)
            saturator.prepare(sampleRate);
        latency_ = ThreeBandSplit::delayFor(sampleRate);
    }

    // Never allocates.
    void configure(const Settings& settings, double sampleRate) {
        for (auto& split : splits_)
            split.configure(settings, sampleRate);
        amountTarget_ = settings.amountOn > 0.5 ? std::clamp(settings.amount / 100, 0.0, 2.0) : 0;
        for (size_t i = 0; i < kBands; ++i) {
            const BandSettings& band = settings.bands[i];
            compressors_[i].configure(settings, band, sampleRate);
            makeupDb_[i] = band.makeupDb;
            saturation_[i] = band.saturation;
            mixTarget_[i] = compressedShare(band.mix, amountTarget_);
        }
        const double beyond100 = std::max(0.0, amountTarget_ - 1);
        sideGainTarget_[1] = osl::dbToGain(settings.midSideLiftAt200Db * beyond100);
        sideGainTarget_[2] = osl::dbToGain(settings.sideLiftDb * std::min(1.0, amountTarget_) +
                                           (settings.sideLiftAt200Db - settings.sideLiftDb) * beyond100);
        bandLink_ = settings.bandLink;
        glideCoef_ = osl::msCoef(20, sampleRate);
    }

    void reset() {
        for (auto& split : splits_)
            split.reset();
        for (auto& saturator : highSaturators_)
            saturator.reset();
        for (auto& compressor : compressors_)
            compressor.reset();
        reductionDb_ = {};
        skipGlides();
    }
    void skipGlides() {
        amount_ = amountTarget_;
        mix_ = mixTarget_;
        sideGain_ = sideGainTarget_;
    }

    void process(double& left, double& right) {
        amount_ = osl::glide(amount_, amountTarget_, glideCoef_);
        Bands leftBands = splits_[0].process(left);
        Bands rightBands = splits_[1].process(right);
        double largest = 0;
        for (size_t i = 0; i < kBands; ++i) {
            reductionDb_[i] = compressors_[i].process(leftBands[i], rightBands[i]);
            largest = std::max(largest, reductionDb_[i]);
        }
        for (size_t i = 0; i < kBands; ++i) {
            reductionDb_[i] += bandLink_ * (largest - reductionDb_[i]);
            processBand(i, leftBands[i], rightBands[i]);
        }
        left = leftBands[0] + leftBands[1] + leftBands[2];
        right = rightBands[0] + rightBands[1] + rightBands[2];
    }

    int latency() const { return latency_; }  // the same at every Amount
    double levelDb(int band) const { return compressors_[static_cast<size_t>(band)].levelDb(); }
    double reductionDb(int band) const { return reductionDb_[static_cast<size_t>(band)]; }

private:
    // Up to Amount 100 the compressed share grows to `mixAt100`; from there to 200 it grows to everything.
    static double compressedShare(double mixAt100, double amount) {
        return amount <= 1 ? mixAt100 * amount : mixAt100 + (1 - mixAt100) * (amount - 1);
    }

    // Dry and compressed signal are blended inside the band, where they are in phase: no comb filtering.
    void processBand(size_t i, double& left, double& right) {
        mix_[i] = osl::glide(mix_[i], mixTarget_[i], glideCoef_);
        const double compressedGain = osl::dbToGain(makeupDb_[i] - reductionDb_[i]);
        const double gain = 1 + mix_[i] * (compressedGain - 1);
        const double drive = saturation_[i] * amount_;
        if (i == 2) {  // its harmonics are the ones that would fold back
            left = highSaturators_[0].process(left * gain, drive);
            right = highSaturators_[1].process(right * gain, drive);
        } else {
            left = saturate(left * gain, drive);
            right = saturate(right * gain, drive);
        }
        if (i > 0)
            widen(i, left, right);
    }

    void widen(size_t i, double& left, double& right) {
        sideGain_[i] = osl::glide(sideGain_[i], sideGainTarget_[i], glideCoef_);
        const double centre = 0.5 * (left + right);
        const double side = 0.5 * (left - right) * sideGain_[i];
        left = centre + side;
        right = centre - side;
    }

    std::array<ThreeBandSplit, 2> splits_;
    std::array<BandCompressor, kBands> compressors_;
    Bands makeupDb_{}, saturation_{}, reductionDb_{};
    double bandLink_ = 0;
    Bands mix_{}, mixTarget_{};
    std::array<OversampledSaturator, 2> highSaturators_;
    Bands sideGain_{1, 1, 1}, sideGainTarget_{1, 1, 1};
    double amount_ = 0, amountTarget_ = 0;
    double glideCoef_ = 0;
    int latency_ = 0;
};

}  // namespace pbus
