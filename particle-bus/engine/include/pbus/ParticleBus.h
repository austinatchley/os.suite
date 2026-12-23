// pbus::ParticleBus - the chain:
//   Input -> three-band EQ -> character stage (Amount) -> limiter (os.limiter) -> Output, loudness match
// prepare() may allocate and must run off the audio thread. configure() and process() never allocate.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "osl/Limiter.h"
#include "pbus/CharacterStage.h"
#include "pbus/Filters.h"
#include "pbus/LoudnessMatch.h"
#include "pbus/Settings.h"

namespace pbus {

class ParticleBus {
public:
    void prepare(double sampleRate, int maxBlock, const Settings& settings) {
        sampleRate_ = sampleRate;
        maxBlock_ = std::max(1, maxBlock);
        limiter_.prepare(sampleRate, maxBlock_, limiterConfig(settings));
        unlimitedDelay_.prepare(limiter_.latency());
        for (auto& match : matches_)
            match.prepare(sampleRate);
        for (auto* buffers : {&input_, &limited_})
            for (auto& channel : *buffers)
                channel.assign(static_cast<size_t>(maxBlock_), 0.0f);
        glideCoef_ = osl::msCoef(20, sampleRate);
        eq_ = {};
        character_.prepare(sampleRate);
        configure(settings);
        character_.reset();
        inputGain_ = inputGainTarget_;
        outputGain_ = outputGainTarget_;
        limitedShare_ = limitedShareTarget_;
        matchGain_ = 1;
        resetMeters();
    }

    // New settings while audio runs: gains glide, filters and compressors keep their state.
    void configure(const Settings& settings) noexcept OSL_NONBLOCKING {
        for (auto& eq : eq_)
            eq.configure(settings, sampleRate_);
        character_.configure(settings, sampleRate_);
        limiter_.setInputGainDb(settings.limiterDriveDb);
        limiter_.setCeilingDb(settings.ceilingDb);
        limiter_.setCharacter(settings.limiterCharacter / 100);
        inputGainTarget_ = osl::dbToGain(settings.inputDb);
        outputGainTarget_ = osl::dbToGain(std::min(0.0, settings.outputDb));
        limitedShareTarget_ = settings.limiterOn > 0.5 ? 1 : 0;
        matching_ = settings.matchLoudness > 0.5;
        match_ = settings.amountOn > 0.5 ? 1 : 0;
    }

    // Stereo, in place, any number of frames. `left` and `right` may be the same buffer (mono).
    void process(float* left, float* right, int frames) noexcept OSL_NONBLOCKING {
        for (int start = 0; start < frames; start += maxBlock_)
            processBlock(left + start, right + start, std::min(maxBlock_, frames - start));
    }

    // The band split's and the limiter's, whether they are on or off: no switch ever shifts the timing.
    int latency() const { return character_.latency() + limiter_.latency(); }

    // ---- readouts ----
    double bandReductionDb(int band) const { return bandReductionDb_[static_cast<size_t>(band)]; }  // largest
    double bandLevelDb(int band) const { return bandLevelDb_[static_cast<size_t>(band)]; }          // highest
    double limiterReductionDb() const { return limitedShareTarget_ > 0 ? limiter_.maxGr() : 0.0; }
    double truePeakReductionDb() const { return limitedShareTarget_ > 0 ? limiter_.maxTpGr() : 0.0; }
    double inputPeakDb() const { return osl::gainToDb(std::max(inputPeak_, 1e-10)); }  // after Input: see the target
    double loudnessDifferenceDb() const { return matches_[match_].differenceDb(); }    // output minus input
    void resetMeters() {
        bandReductionDb_ = {};
        bandLevelDb_.fill(-200);
        inputPeak_ = 0;
        limiter_.resetMeters();
    }

private:
    // os.limiter's plugin defaults.
    static osl::Config limiterConfig(const Settings& settings) {
        osl::Config config;
        config.detector = {"bass_aware", {}};
        config.linker = {"correlation", {{"min", 0.5}, {"max", 1.0}}};
        config.window = {"lf_tracked", {}};
        config.release = {"one_pole", {}};
        config.smoother = {"cascade", {{"order", 3}}};
        config.tp = {"lookahead_hann", {}};
        config.inputGainDb = settings.limiterDriveDb;
        config.ceilingDb = settings.ceilingDb;
        config.character = settings.limiterCharacter / 100;
        return config;
    }

    // Exactly `from` at 0 and exactly `to` at 1.
    static double blend(double from, double to, double share) { return from * (1 - share) + to * share; }

    // NaN and infinity would stay in the filters for good: they count as silence.
    static double finite(float x) { return static_cast<double>(std::isfinite(x) ? x : 0.0f); }

    void processBlock(float* left, float* right, int frames) {
        for (int i = 0; i < frames; ++i) {
            const auto n = static_cast<size_t>(i);
            const double inLeft = finite(left[i]);
            const double inRight = finite(right[i]);
            double l = inLeft;
            double r = inRight;
            shape(l, r);
            limited_[0][n] = static_cast<float>(l);
            limited_[1][n] = static_cast<float>(r);
            input_[0][n] = static_cast<float>(inLeft);
            input_[1][n] = static_cast<float>(inRight);
            unlimitedDelay_.process(l, r);
            left[i] = static_cast<float>(l);
            if (right != left)
                right[i] = static_cast<float>(r);
        }
        limiter_.process(limited_[0].data(), limited_[1].data(), frames);
        for (int i = 0; i < frames; ++i)
            finish(left, right, i);
    }

    // Input gain, EQ and the character stage.
    void shape(double& left, double& right) {
        inputGain_ = osl::glide(inputGain_, inputGainTarget_, glideCoef_);
        left *= inputGain_;
        right *= inputGain_;
        inputPeak_ = std::max({inputPeak_, std::abs(left), std::abs(right)});
        left = eq_[0].process(left);
        right = eq_[1].process(right);
        character_.process(left, right);
        for (int band = 0; band < kBands; ++band) {
            double& largest = bandReductionDb_[static_cast<size_t>(band)];
            largest = std::max(largest, character_.reductionDb(band));
            double& loudest = bandLevelDb_[static_cast<size_t>(band)];
            loudest = std::max(loudest, character_.levelDb(band));
        }
    }

    // Picks the limited or the unlimited signal (a 20 ms fade when switched), then only turns down.
    void finish(float* left, float* right, int i) {
        const auto n = static_cast<size_t>(i);
        limitedShare_ = osl::glide(limitedShare_, limitedShareTarget_, glideCoef_);
        if (std::abs(limitedShare_ - limitedShareTarget_) < 1e-6)
            limitedShare_ = limitedShareTarget_;
        const double l = blend(static_cast<double>(left[i]), static_cast<double>(limited_[0][n]), limitedShare_);
        const double r = blend(static_cast<double>(right[i]), static_cast<double>(limited_[1][n]), limitedShare_);
        outputGain_ = osl::glide(outputGain_, outputGainTarget_, glideCoef_);
        matches_[match_].pushInput(static_cast<double>(input_[0][n]), static_cast<double>(input_[1][n]));
        const double wantedMatchGain = matches_[match_].pushOutput(l, r);
        matchGain_ = osl::glide(matchGain_, matching_ ? wantedMatchGain : 1.0, glideCoef_);
        const double gain = outputGain_ * matchGain_;
        left[i] = static_cast<float>(l * gain);
        if (right != left)
            right[i] = static_cast<float>(r * gain);
    }

    double sampleRate_ = 48000;
    int maxBlock_ = 512;
    double glideCoef_ = 0;
    double inputGain_ = 1, inputGainTarget_ = 1;
    double outputGain_ = 1, outputGainTarget_ = 1;
    double limitedShare_ = 1, limitedShareTarget_ = 1;
    bool matching_ = false;

    std::array<ToneEq, 2> eq_;
    CharacterStage character_;
    osl::Limiter limiter_;
    osl::DelayLine unlimitedDelay_;  // keeps the signal without limiter in time with the one with it
    std::array<std::vector<float>, 2> input_, limited_;
    std::array<LoudnessMatch, 2> matches_;  // with Amount off and on: each remembers its loudness, so that
    size_t match_ = 1;                      // switching between them compares fairly at once
    double matchGain_ = 1;

    Bands bandReductionDb_{}, bandLevelDb_{};
    double inputPeak_ = 0;
};

}  // namespace pbus
