// One band's stereo-linked dynamics: an RMS compressor, then a faster peak stage on what is left.
#pragma once
#include <algorithm>
#include <cmath>

#include "osl/Dsp.h"
#include "pbus/Settings.h"

namespace pbus {

// Gain reduction in dB that rises with the attack time and falls with the release time.
class Ballistics {
public:
    void configure(double attackMs, double releaseMs, double sampleRate) {
        attackCoef_ = osl::msCoef(attackMs, sampleRate);
        releaseCoef_ = osl::msCoef(releaseMs, sampleRate);
    }
    void reset() { value_ = 0; }
    double process(double target) {
        value_ = osl::glide(value_, target, target > value_ ? attackCoef_ : releaseCoef_);
        return value_;
    }

private:
    double value_ = 0;
    double attackCoef_ = 0;
    double releaseCoef_ = 0;
};

class BandCompressor {
public:
    void configure(const Settings& settings, const BandSettings& band, double sampleRate) {
        detectCentre_ = settings.detectCentre > 0.5;
        thresholdDb_ = band.thresholdDb;
        slope_ = 1 - 1 / band.ratio;
        peakThresholdDb_ = band.peakThresholdDb;
        peakSlope_ = 1 - 1 / settings.peakRatio;
        rmsCoef_ = osl::msCoef(band.rmsMs, sampleRate);
        compressor_.configure(band.attackMs, band.releaseMs, sampleRate);
        peakStage_.configure(0, settings.peakReleaseMs, sampleRate);
    }

    void reset() {
        power_ = 0;
        compressor_.reset();
        peakStage_.reset();
        levelDb_ = -200;
        reductionDb_ = 0;
    }

    // Returns the gain reduction in dB, 0 or more, for both channels.
    double process(double left, double right) {
        const double centre = 0.5 * (left + right);
        const double power = detectCentre_ ? centre * centre : 0.5 * (left * left + right * right);
        const double peak = detectCentre_ ? std::abs(centre) : std::max(std::abs(left), std::abs(right));
        power_ = osl::glide(power_, power, rmsCoef_);

        levelDb_ = 10 * std::log10(2 * power_ + 1e-20);
        const double compressionDb = compressor_.process(std::max(0.0, levelDb_ - thresholdDb_) * slope_);
        const double leftOverDb = 20 * std::log10(peak + 1e-10) - compressionDb;
        const double peakDb = peakStage_.process(std::max(0.0, leftOverDb - peakThresholdDb_) * peakSlope_);
        reductionDb_ = compressionDb + peakDb;
        return reductionDb_;
    }

    double levelDb() const { return levelDb_; }  // RMS, of what the band is measured on
    double reductionDb() const { return reductionDb_; }

private:
    bool detectCentre_ = false;
    double thresholdDb_ = 0;
    double slope_ = 0;
    double peakThresholdDb_ = 0;
    double peakSlope_ = 0;
    double rmsCoef_ = 0;
    double power_ = 0;
    Ballistics compressor_, peakStage_;
    double levelDb_ = -200;
    double reductionDb_ = 0;
};

}  // namespace pbus
