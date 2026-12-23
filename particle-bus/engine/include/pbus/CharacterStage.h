// What the Amount control turns up: three bands of parallel compression and saturation, and a wider top.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

#include "pbus/Compressor.h"
#include "pbus/Filters.h"

namespace pbus {

// A sine curve: odd harmonics only, mostly the third. Flat beyond the sine's peak. Small signals keep their
// level whatever the drive.
inline double saturate(double x, double drive) {
    if (drive < 1e-6)
        return x;
    return std::sin(std::clamp(drive * x, -osl::kPi / 2, osl::kPi / 2)) / drive;
}

class CharacterStage {
public:
    void prepare(double sampleRate) {
        for (auto& split : splits_)
            split.prepare(sampleRate);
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
        sideGainTarget_ = osl::dbToGain(settings.sideLiftDb * std::min(1.0, amountTarget_) +
                                        (settings.sideLiftAt200Db - settings.sideLiftDb) * beyond100);
        glideCoef_ = osl::msCoef(20, sampleRate);
    }

    void reset() {
        for (auto& split : splits_)
            split.reset();
        for (auto& compressor : compressors_)
            compressor.reset();
        skipGlides();
    }
    void skipGlides() {
        amount_ = amountTarget_;
        mix_ = mixTarget_;
        sideGain_ = sideGainTarget_;
    }

    void process(double& left, double& right) {
        amount_ = osl::glide(amount_, amountTarget_, glideCoef_);
        sideGain_ = osl::glide(sideGain_, sideGainTarget_, glideCoef_);
        Bands leftBands = splits_[0].process(left);
        Bands rightBands = splits_[1].process(right);
        for (size_t i = 0; i < kBands; ++i)
            processBand(i, leftBands[i], rightBands[i]);
        widen(leftBands[2], rightBands[2]);
        left = leftBands[0] + leftBands[1] + leftBands[2];
        right = rightBands[0] + rightBands[1] + rightBands[2];
    }

    int latency() const { return latency_; }  // the same at every Amount
    double levelDb(int band) const { return compressors_[static_cast<size_t>(band)].levelDb(); }
    double reductionDb(int band) const { return compressors_[static_cast<size_t>(band)].reductionDb(); }

private:
    // Up to Amount 100 the compressed share grows to `mixAt100`; from there to 200 it grows to everything.
    static double compressedShare(double mixAt100, double amount) {
        return amount <= 1 ? mixAt100 * amount : mixAt100 + (1 - mixAt100) * (amount - 1);
    }

    // Dry and compressed signal are blended inside the band, where they are in phase: no comb filtering.
    void processBand(size_t i, double& left, double& right) {
        mix_[i] = osl::glide(mix_[i], mixTarget_[i], glideCoef_);
        const double reductionDb = compressors_[i].process(left, right);
        const double compressedGain = osl::dbToGain(makeupDb_[i] - reductionDb);
        const double gain = 1 + mix_[i] * (compressedGain - 1);
        const double drive = saturation_[i] * amount_;
        left = saturate(left * gain, drive);
        right = saturate(right * gain, drive);
    }

    void widen(double& left, double& right) const {
        const double centre = 0.5 * (left + right);
        const double side = 0.5 * (left - right) * sideGain_;
        left = centre + side;
        right = centre - side;
    }

    std::array<ThreeBandSplit, 2> splits_;
    std::array<BandCompressor, kBands> compressors_;
    Bands makeupDb_{}, saturation_{};
    Bands mix_{}, mixTarget_{};
    double sideGain_ = 1, sideGainTarget_ = 1;
    double amount_ = 0, amountTarget_ = 0;
    double glideCoef_ = 0;
    int latency_ = 0;
};

}  // namespace pbus
