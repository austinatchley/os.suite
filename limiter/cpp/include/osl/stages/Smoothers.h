// Smoothers: envelopeDb -> reductionDb. They round the corners of the gain signal, which would otherwise be
// heard as distortion.
#pragma once
#include "Stage.h"

namespace osl {

struct NoSmoother : StatelessStage {
    static constexpr const char* kName = "none";
    static constexpr const char* kDoc = "No smoothing (C0).";

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            std::copy_n(b.envelopeDb[ch].data(), b.frames, b.reductionDb[ch].data());
    }
};

struct CascadeSmoother {
    static constexpr const char* kName = "cascade";
    static constexpr const char* kDoc = "Critically damped cascade of identical one-poles (order 3 = C2).";
    static constexpr int kMaxOrder = 8;

    double coef = 0, state[2][kMaxOrder]{};
    int order = 2;

    void prepare(double fs, int, double character, const SlotConfig& c) {
        configure(fs, character, c);
        reset();
    }
    void configure(double fs, double character, const SlotConfig& c) {
        coef = msCoef(tauMs(character, c), fs);
        order = std::clamp(static_cast<int>(c.get("order", 2)), 1, kMaxOrder);
    }
    // The time constant of each pole. The variants below share it, so that switched off they are this smoother.
    static double tauMs(double character, const SlotConfig& c) {
        return c.get("tau_ms", characterMap(0.25, 0.15 * std::sqrt(8.0), 1.2, Curve::Geometric, character));
    }
    void reset() {
        for (auto& poles : state)
            std::fill(std::begin(poles), std::end(poles), 0.0);
    }
    int latency() const { return 0; }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                double value = b.envelopeDb[ch][i];
                for (int k = 0; k < order; ++k) {
                    state[ch][k] = glide(state[ch][k], value, coef);
                    value = state[ch][k];
                }
                b.reductionDb[ch][i] = value;
            }
    }
};

// Issue #42: three ways for the zero-lookahead main stage to catch a transient's onset itself, so that the TP
// stage is left with inter-sample peaks. Each is the cascade above, and bit-identical to it when its own setting
// is off. "Lag" is how far the output trails what the release stage asks for: envelopeDb - reductionDb.

// The cascade's time constant shortens while the output lags by more than margin_db:
// tau' = tau / (1 + (lag - margin_db) / scale_db), no shorter than tau_min_ms. Releases are never sped up.
struct AdaptiveCascadeSmoother {
    static constexpr const char* kName = "cascade_adaptive";
    static constexpr const char* kDoc = "Cascade whose time constant shortens while it lags the GR it follows.";
    static constexpr int kMaxOrder = CascadeSmoother::kMaxOrder;

    double fs = 48000, tauMs = 1, tauMinMs = 0.02, marginDb = 0.5, scaleDb = 0.25, coef = 0;
    double state[2][kMaxOrder]{};
    int order = 2;

    void prepare(double sampleRate, int, double character, const SlotConfig& c) {
        configure(sampleRate, character, c);
        reset();
    }
    void configure(double sampleRate, double character, const SlotConfig& c) {
        fs = sampleRate;
        tauMs = CascadeSmoother::tauMs(character, c);
        tauMinMs = std::min(tauMs, c.get("tau_min_ms", 0.02));
        marginDb = c.get("margin_db", 0.5);
        scaleDb = std::max(1e-6, c.get("scale_db", 0.25));
        coef = msCoef(tauMs, fs);
        order = std::clamp(static_cast<int>(c.get("order", 2)), 1, kMaxOrder);
    }
    void reset() {
        for (auto& poles : state)
            std::fill(std::begin(poles), std::end(poles), 0.0);
    }
    int latency() const { return 0; }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                double value = b.envelopeDb[ch][i];
                const double lag = value - state[ch][order - 1];
                const double c =
                    lag > marginDb ? msCoef(std::max(tauMinMs, tauMs / (1 + (lag - marginDb) / scaleDb)), fs) : coef;
                for (int k = 0; k < order; ++k) {
                    state[ch][k] = glide(state[ch][k], value, c);
                    value = state[ch][k];
                }
                b.reductionDb[ch][i] = value;
            }
    }
};

// The cascade, but its output never trails what is asked for by more than max_lag_db. A soft maximum knee_db
// wide joins the two, so the gain keeps a continuous slope. The poles then continue from the output.
struct CappedCascadeSmoother {
    static constexpr const char* kName = "cascade_capped";
    static constexpr const char* kDoc = "Cascade whose lag behind the GR it follows is capped at max_lag_db.";
    static constexpr int kMaxOrder = CascadeSmoother::kMaxOrder;

    double coef = 0, maxLagDb = 1, kneeDb = 0.5;
    double state[2][kMaxOrder]{};
    int order = 2;

    void prepare(double fs, int, double character, const SlotConfig& c) {
        configure(fs, character, c);
        reset();
    }
    void configure(double fs, double character, const SlotConfig& c) {
        coef = msCoef(CascadeSmoother::tauMs(character, c), fs);
        maxLagDb = std::max(0.0, c.get("max_lag_db", 1.0));
        kneeDb = std::clamp(c.get("knee_db", 0.5), 0.0, maxLagDb);  // any wider would turn quiet audio down
        order = std::clamp(static_cast<int>(c.get("order", 2)), 1, kMaxOrder);
    }
    void reset() {
        for (auto& poles : state)
            std::fill(std::begin(poles), std::end(poles), 0.0);
    }
    int latency() const { return 0; }

    // max(a, b), rounded off over `knee` so its slope is continuous (quadratic smooth maximum).
    static double softMax(double a, double b, double knee) {
        const double gap = std::abs(a - b);
        const double larger = std::max(a, b);
        return gap >= knee ? larger : larger + (knee - gap) * (knee - gap) / (4 * knee);
    }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                const double wanted = b.envelopeDb[ch][i];
                double value = wanted;
                for (int k = 0; k < order; ++k) {
                    state[ch][k] = glide(state[ch][k], value, coef);
                    value = state[ch][k];
                }
                const double floorDb = wanted - maxLagDb;
                if (floorDb + kneeDb > value) {
                    value = softMax(value, floorDb, kneeDb);
                    for (int k = 0; k < order; ++k)
                        state[ch][k] = std::max(state[ch][k], value);
                }
                b.reductionDb[ch][i] = value;
            }
    }
};

// The cascade with its own attack time: each pole follows a rise in GR with attack_ms, and everything else
// with the Character's time constant. attack_ms equal to that time constant is the cascade.
struct AsymmetricCascadeSmoother {
    static constexpr const char* kName = "cascade_asym";
    static constexpr const char* kDoc = "Cascade with a separate, faster attack time.";
    static constexpr int kMaxOrder = CascadeSmoother::kMaxOrder;

    double attackCoef = 0, releaseCoef = 0;
    double state[2][kMaxOrder]{};
    int order = 2;

    void prepare(double fs, int, double character, const SlotConfig& c) {
        configure(fs, character, c);
        reset();
    }
    void configure(double fs, double character, const SlotConfig& c) {
        const double tauMs = CascadeSmoother::tauMs(character, c);
        releaseCoef = msCoef(tauMs, fs);
        attackCoef = msCoef(std::min(tauMs, c.get("attack_ms", 0.1)), fs);
        order = std::clamp(static_cast<int>(c.get("order", 2)), 1, kMaxOrder);
    }
    void reset() {
        for (auto& poles : state)
            std::fill(std::begin(poles), std::end(poles), 0.0);
    }
    int latency() const { return 0; }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                double value = b.envelopeDb[ch][i];
                for (int k = 0; k < order; ++k) {
                    state[ch][k] = glide(state[ch][k], value, value > state[ch][k] ? attackCoef : releaseCoef);
                    value = state[ch][k];
                }
                b.reductionDb[ch][i] = value;
            }
    }
};

struct SlewJerkSmoother {
    static constexpr const char* kName = "slew_jerk";
    static constexpr const char* kDoc = "Slew/jerk-limited gain control (AL-1 Mode 1 style).";

    double maxRise = 0, maxFall = 0, maxJerk = 0, leadSamples = 1;  // per sample
    double value[2]{}, velocity[2]{};

    void prepare(double fs, int, double character, const SlotConfig& c) {
        configure(fs, character, c);
        reset();
    }
    void configure(double fs, double character, const SlotConfig& c) {
        const double samplesPerMs = fs / 1000.0;
        maxRise = c.get("att_db_per_ms", characterMap(8.0, 1.5, Curve::Geometric, character)) / samplesPerMs;
        maxFall = c.get("rel_db_per_ms", characterMap(0.4, 0.05, Curve::Geometric, character)) / samplesPerMs;
        maxJerk = c.get("jerk_db_per_ms2", characterMap(40.0, 3.0, Curve::Geometric, character)) /
                  (samplesPerMs * samplesPerMs);
        leadSamples = std::max(1.0, c.get("lead_ms", 0.1) * samplesPerMs);
    }
    void reset() { value[0] = value[1] = velocity[0] = velocity[1] = 0; }
    int latency() const { return 0; }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                const double wanted = std::clamp((b.envelopeDb[ch][i] - value[ch]) / leadSamples, -maxFall, maxRise);
                velocity[ch] += std::clamp(wanted - velocity[ch], -maxJerk, maxJerk);
                value[ch] += velocity[ch];
                if (value[ch] < 0)
                    value[ch] = velocity[ch] = 0;
                b.reductionDb[ch][i] = value[ch];
            }
    }
};

// Follows a fixed S-curve up to each new peak, then the envelope back down. Shape::at maps 0..1 to 0..1.
template <class Shape>
struct ShapedSmoother : Shape {
    double phaseStep = 1, postCoef = 0;
    double current[2]{}, start[2]{}, goal[2]{}, phase[2]{1, 1}, output[2]{};

    void prepare(double fs, int, double character, const SlotConfig& c) {
        configure(fs, character, c);
        reset();
    }
    void configure(double fs, double character, const SlotConfig& c) {
        const double lengthMs = c.get("len_ms", characterMap(0.3, 3.0, Curve::Geometric, character));
        phaseStep = 1.0 / std::max(1.0, lengthMs * 1e-3 * fs);
        postCoef = msCoef(c.get("post_ms", 0.2), fs);
    }
    void reset() {
        for (int ch = 0; ch < 2; ++ch) {
            current[ch] = start[ch] = goal[ch] = output[ch] = 0;
            phase[ch] = 1;
        }
    }
    int latency() const { return 0; }

    void process(Block& b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.frames; ++i) {
                const double target = b.envelopeDb[ch][i];
                if (target > goal[ch] + 1e-9) {
                    start[ch] = current[ch];
                    goal[ch] = target;
                    phase[ch] = 0;
                }
                if (phase[ch] < 1) {
                    phase[ch] = std::min(1.0, phase[ch] + phaseStep);
                    current[ch] = start[ch] + (goal[ch] - start[ch]) * Shape::at(phase[ch]);
                } else {
                    current[ch] = goal[ch] = target;
                }
                output[ch] = glide(output[ch], current[ch], postCoef);
                b.reductionDb[ch][i] = output[ch];
            }
    }
};

struct RaisedCosine {
    static constexpr const char* kName = "raised_cosine";
    static constexpr const char* kDoc = "Causal raised-cosine shaped transitions.";
    static double at(double p) { return 0.5 - 0.5 * std::cos(kPi * p); }
};

struct Smoothstep {
    static constexpr const char* kName = "smoothstep";
    static constexpr const char* kDoc = "Causal smoothstep shaped transitions.";
    static double at(double p) { return p * p * (3 - 2 * p); }
};

using RaisedCosineSmoother = ShapedSmoother<RaisedCosine>;
using SmoothstepSmoother = ShapedSmoother<Smoothstep>;

}  // namespace osl
