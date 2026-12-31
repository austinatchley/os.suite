// Every setting of the chain in one structure, and the factory presets that fill it in.
// visitSettings() is the single list of names and ranges: the command line, the plugin and the presets use it.
// docs/RESEARCH.md says where each value comes from: measured, read from a screenshot, reported, or a guess.
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace pbus {

constexpr int kBands = 3;
constexpr const char* kBandNames[kBands] = {"low", "mid", "high"};

struct BandSettings {
    double thresholdDb;  // compressor, on the band's RMS level (a full-scale sine reads 0 dB)
    double ratio;
    double attackMs;
    double releaseMs;
    double rmsMs;  // averaging time of the RMS level
    double makeupDb;
    double peakThresholdDb;  // second, fast stage on what the compressor leaves
    double saturation;       // drive of the sine shaper at Amount 100; 0 is clean
    double mix;              // share of the compressed signal at Amount 100; all of it at 200
    double targetLowDb;      // where the band's reduction should land: shown, not processed. 0 to 0: no target
    double targetHighDb;
};

struct Settings {
    double inputDb = 0;
    double lowEqDb = 0;
    double midEqDb = 0;
    double highEqDb = 0;
    double amount = 100;  // 0 to 200 %
    double lowCrossoverHz = 161;
    double highCrossoverHz = 2520;
    double peakRatio = 10;
    double peakReleaseMs = 140;
    double sideLiftDb = 3;  // high-band side level at Amount 100
    double sideLiftAt200Db = 3.8;
    double midSideLiftAt200Db = 1.2;  // mid-band side level: none up to Amount 100, this much at 200
    double detectCentre = 1;          // 1: the compressor listens to the centre only
    double bandLink = 0;  // 0: each band is turned down on its own. 1: all by as much as the one turned down most
    std::array<BandSettings, kBands> bands{{
        {-21.3, 1.09, 3, 550, 10, 4.1, 24, 1.8, 0.63, 0.4, 1.4},
        {-30.2, 1.43, 90, 180, 10, 6.1, 24, 1.68, 0.50, 2.0, 4.5},
        {-14.6, 20, 1, 90, 3, 3.0, 24, 1.9, 0.296, 0, 1},
    }};
    double amountOn = 1;   // 0: the character stage is out, as at Amount 0
    double limiterOn = 0;  // off: the export goes to a master project where os.limiter comes last
    double limiterDriveDb = 0;
    double ceilingDb = -0.6;
    double limiterCharacter = 50;  // os.limiter's Character, 0 to 100 %
    double outputDb = 0;           // 0 or lower: nothing after the limiter may raise the level
    double matchLoudness = 0;      // 1: turn the output down to the loudness of the input, for comparing
    double targetPeakLowDb = -8;   // where the input peaks should land, after Input: shown, not processed
    double targetPeakHighDb = -1;
};

using BandNames = std::array<const char*, 11>;
constexpr std::array<BandNames, kBands> kBandSettingNames{{
    {"low_threshold", "low_ratio", "low_attack", "low_release", "low_rms", "low_makeup", "low_peak_threshold",
     "low_saturation", "low_mix", "low_target_from", "low_target_to"},
    {"mid_threshold", "mid_ratio", "mid_attack", "mid_release", "mid_rms", "mid_makeup", "mid_peak_threshold",
     "mid_saturation", "mid_mix", "mid_target_from", "mid_target_to"},
    {"high_threshold", "high_ratio", "high_attack", "high_release", "high_rms", "high_makeup", "high_peak_threshold",
     "high_saturation", "high_mix", "high_target_from", "high_target_to"},
}};

// Calls visit(name, value, lowest, highest) for every setting. Names are string literals: no allocation.
template <class SettingsType, class Visitor>
void visitSettings(SettingsType& s, Visitor&& visit) {
    visit("input", s.inputDb, -24.0, 24.0);
    visit("low_eq", s.lowEqDb, -12.0, 12.0);
    visit("mid_eq", s.midEqDb, -12.0, 12.0);
    visit("high_eq", s.highEqDb, -12.0, 12.0);
    visit("amount", s.amount, 0.0, 200.0);
    visit("amount_on", s.amountOn, 0.0, 1.0);
    visit("limiter", s.limiterOn, 0.0, 1.0);
    visit("limiter_drive", s.limiterDriveDb, 0.0, 24.0);
    visit("ceiling", s.ceilingDb, -12.0, 0.0);
    visit("limiter_character", s.limiterCharacter, 0.0, 100.0);
    visit("output", s.outputDb, -24.0, 0.0);
    visit("match_loudness", s.matchLoudness, 0.0, 1.0);
    visit("low_crossover", s.lowCrossoverHz, 40.0, 800.0);
    visit("high_crossover", s.highCrossoverHz, 1000.0, 12000.0);
    visit("side_lift", s.sideLiftDb, -6.0, 6.0);
    visit("side_lift_200", s.sideLiftAt200Db, -6.0, 6.0);
    visit("mid_side_lift_200", s.midSideLiftAt200Db, -6.0, 6.0);
    visit("detect_centre", s.detectCentre, 0.0, 1.0);
    visit("band_link", s.bandLink, 0.0, 1.0);
    visit("peak_ratio", s.peakRatio, 1.0, 20.0);
    visit("peak_release", s.peakReleaseMs, 5.0, 1000.0);
    const auto visitBand = [&visit](auto& b, const BandNames& names) {
        visit(names[0], b.thresholdDb, -60.0, 0.0);
        visit(names[1], b.ratio, 1.0, 20.0);
        visit(names[2], b.attackMs, 0.0, 200.0);
        visit(names[3], b.releaseMs, 5.0, 3000.0);
        visit(names[4], b.rmsMs, 0.0, 100.0);
        visit(names[5], b.makeupDb, -12.0, 18.0);
        visit(names[6], b.peakThresholdDb, -30.0, 24.0);
        visit(names[7], b.saturation, 0.0, 3.0);
        visit(names[8], b.mix, 0.0, 1.0);
        visit(names[9], b.targetLowDb, 0.0, 8.0);
        visit(names[10], b.targetHighDb, 0.0, 8.0);
    };
    for (size_t i = 0; i < kBands; ++i)
        visitBand(s.bands[i], kBandSettingNames[i]);
    visit("target_peak_low", s.targetPeakLowDb, -30.0, 0.0);
    visit("target_peak_high", s.targetPeakHighDb, -30.0, 0.0);
}

// Sets every setting from an array in the order of visitSettings.
inline void assignSettings(Settings& settings, const float* values) {
    visitSettings(settings, [&values](const char*, double& value, double, double) {
        value = static_cast<double>(*values);
        // cppcheck-suppress uselessAssignmentPtrArg  ; `values` is captured by reference: the walk moves it on
        ++values;
    });
}

// The default. Levels, curves, saturation and width follow measurements of the reference plugin at 48 kHz; the
// attack and release times follow less exact ones. docs/RESEARCH.md has the numbers. The final sound is tuned by ear.
inline Settings masterPreset() {
    return {};
}

// Glue with medium punch. The bands move almost together, so a kick doesn't change the tone of the cymbals. The
// compressor evens out the hits and lets go before the next one. The peak stage keeps them from jumping out.
// Chosen by measuring a synthetic drum loop (docs/RESEARCH.md), not yet by ear.
inline Settings drumBusPreset() {
    Settings s;
    s.lowCrossoverHz = 120;
    s.highCrossoverHz = 3500;
    s.detectCentre = 0;
    s.sideLiftDb = 1;
    s.sideLiftAt200Db = 2;
    s.midSideLiftAt200Db = 0;
    s.bandLink = 0.7;
    s.peakRatio = 5;
    s.peakReleaseMs = 60;
    s.bands = {{
        {-24, 4, 5, 80, 5, 7.0, -20, 1.6, 0.6, 0, 0},
        {-24, 4, 5, 80, 5, 5.5, -20, 1.6, 0.6, 0, 0},
        {-24, 4, 5, 80, 5, 6.0, -20, 1.0, 0.6, 0, 0},
    }};
    s.limiterOn = 1;
    s.limiterCharacter = 25;
    s.targetPeakLowDb = -6;
    s.targetPeakHighDb = -3;
    return s;
}

struct Preset {
    const char* name;
    Settings settings;
};

inline std::vector<Preset> factoryPresets() {
    return {{"Master", masterPreset()}, {"Drum Bus", drumBusPreset()}};
}

}  // namespace pbus
