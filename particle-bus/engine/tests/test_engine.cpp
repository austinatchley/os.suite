// What the engine promises, whatever its tuning.
#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "pbus/ParticleBus.h"

extern std::atomic<long> allocationCount;

namespace {

constexpr double kSampleRates[] = {44100, 48000, 88200, 96000, 192000};

struct Audio {
    std::vector<float> left, right;
    int frames() const { return static_cast<int>(left.size()); }
};

Audio noise(size_t frames, float level = 0.3f) {
    std::mt19937 random(1);
    std::normal_distribution<float> gaussian(0, level);
    Audio audio{std::vector<float>(frames), std::vector<float>(frames)};
    for (size_t i = 0; i < frames; ++i) {
        audio.left[i] = gaussian(random);
        audio.right[i] = gaussian(random);
    }
    return audio;
}

Audio sine(double hz, double levelDb, double seconds, double sampleRate) {
    Audio audio;
    audio.left.resize(static_cast<size_t>(seconds * sampleRate));
    for (size_t i = 0; i < audio.left.size(); ++i)
        audio.left[i] = static_cast<float>(osl::dbToGain(levelDb) *
                                           std::sin(2 * osl::kPi * hz * static_cast<double>(i) / sampleRate));
    audio.right = audio.left;
    return audio;
}

Audio processed(Audio audio, const pbus::Settings& settings, double sampleRate = 48000, int blockSize = 512) {
    pbus::ParticleBus engine;
    engine.prepare(sampleRate, blockSize, settings);
    engine.process(audio.left.data(), audio.right.data(), audio.frames());
    return audio;
}

// Level of the last second, as the level of a sine
double levelDb(const std::vector<float>& x, double sampleRate) {
    double power = 0;
    const auto count = static_cast<size_t>(sampleRate);
    for (size_t i = x.size() - count; i < x.size(); ++i)
        power += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return 10 * std::log10(2 * power / static_cast<double>(count));
}

double toneGainDb(double hz, double level, const pbus::Settings& settings, double sampleRate = 48000) {
    const Audio out = processed(sine(hz, level, 6, sampleRate), settings, sampleRate);
    return levelDb(out.left, sampleRate) - level;
}

pbus::Settings withLimiter() {
    pbus::Settings settings;
    settings.limiterOn = 1;
    return settings;
}

pbus::Settings withoutLimiter() {
    pbus::Settings settings;
    settings.limiterOn = 0;
    return settings;
}

double largestDifference(const std::vector<float>& a, const std::vector<float>& b, size_t bOffset = 0) {
    double largest = 0;
    for (size_t i = 0; i + bOffset < b.size(); ++i)
        largest = std::max(largest, static_cast<double>(std::abs(a[i] - b[i + bOffset])));
    return largest;
}

}  // namespace

TEST_CASE("Amount 0 without the limiter is flat at every sample rate") {
    pbus::Settings settings = withoutLimiter();
    settings.amount = 0;
    for (double sampleRate : kSampleRates)
        for (double hz : {30.0, 161.0, 700.0, 2520.0, 9000.0, 18000.0}) {
            CAPTURE(sampleRate);
            CAPTURE(hz);
            CHECK(std::abs(toneGainDb(hz, -10, settings, sampleRate)) < 0.001);
        }
}

TEST_CASE("the compressor follows its threshold, ratio and makeup in each band") {
    struct Case {
        size_t band;
        double hz, lowCrossover, highCrossover;  // crossovers far from the tone
    };
    for (const Case& c : {Case{0, 60, 800, 2520}, Case{1, 700, 60, 9000}, Case{2, 9000, 161, 1000}}) {
        pbus::Settings settings = withoutLimiter();
        settings.lowCrossoverHz = c.lowCrossover;
        settings.highCrossoverHz = c.highCrossover;
        auto& band = settings.bands[c.band];
        band.saturation = 0;
        band.mix = 1;
        band.peakThresholdDb = 24;
        const double expected = band.makeupDb - 10 * (1 - 1 / band.ratio);
        CAPTURE(c.band);
        CHECK(std::abs(toneGainDb(c.hz, band.thresholdDb + 10, settings) - expected) < 0.2);
    }
}

TEST_CASE("band link turns every band down with the busiest one") {
    pbus::Settings settings = withoutLimiter();
    settings.bandLink = 1;
    const Audio kick = sine(50, -3, 2, 48000);  // only the lows compress
    pbus::ParticleBus linked, separate;
    for (auto* bus : {&linked, &separate}) {
        bus->prepare(48000, 512, settings);
        Audio audio = kick;
        bus->process(audio.left.data(), audio.right.data(), static_cast<int>(audio.left.size()));
        settings.bandLink = 0;
    }
    CHECK(separate.bandReductionDb(2) < 0.01);
    CHECK(linked.bandReductionDb(0) > 1);
    CHECK(linked.bandReductionDb(2) == doctest::Approx(linked.bandReductionDb(0)));
}

TEST_CASE("the block size does not change the output") {
    const Audio input = noise(96000);
    pbus::Settings settings = withLimiter();
    settings.amount = 140;
    settings.matchLoudness = 1;
    const Audio large = processed(input, settings, 48000, 4096);
    const Audio small = processed(input, settings, 48000, 37);
    // The limiter takes a new ceiling once per block, and nothing else depends on blocks
    CHECK(largestDifference(large.left, small.left) == 0);
    CHECK(largestDifference(large.right, small.right) == 0);
}

TEST_CASE("neither process nor configure allocates") {
    Audio audio = noise(48000);
    pbus::ParticleBus engine;
    pbus::Settings settings;
    engine.prepare(48000, 256, settings);
    settings = pbus::drumBusPreset();
    settings.matchLoudness = 1;
    const long before = allocationCount;
    engine.configure(settings);
    engine.process(audio.left.data(), audio.right.data(), audio.frames());
    CHECK(allocationCount == before);
}

TEST_CASE("moving the crossovers while audio runs never allocates") {
    for (double sampleRate : kSampleRates) {
        Audio audio = noise(48000);
        pbus::ParticleBus engine;
        pbus::Settings settings;
        engine.prepare(sampleRate, 256, settings);
        const long before = allocationCount;
        for (int start = 0; start + 256 <= audio.frames(); start += 256) {
            settings.lowCrossoverHz = 40 + start % 760;  // the whole range of both settings
            settings.highCrossoverHz = 1000 + start % 11000;
            engine.configure(settings);
            engine.process(&audio.left[static_cast<size_t>(start)], &audio.right[static_cast<size_t>(start)], 256);
        }
        CAPTURE(sampleRate);
        CHECK(allocationCount == before);
    }
}

TEST_CASE("the latency is no higher than the reference plugin's") {
    pbus::ParticleBus engine;
    engine.prepare(48000, 512, {});
    CHECK(engine.latency() <= 189);
}

TEST_CASE("the delay is the reported latency with the limiter and Amount on or off, at every sample rate") {
    constexpr size_t kClick = 1000;
    for (double sampleRate : kSampleRates)
        for (double limiterOn : {0.0, 1.0})
            for (double amountOn : {0.0, 1.0}) {
                pbus::Settings settings;
                settings.limiterOn = limiterOn;
                settings.amountOn = amountOn;
                pbus::ParticleBus engine;
                engine.prepare(sampleRate, 512, settings);
                Audio audio{std::vector<float>(8000), std::vector<float>(8000)};
                audio.left[kClick] = audio.right[kClick] = 0.01f;
                const auto out = processed(audio, settings, sampleRate).left;
                const auto loudest = std::max_element(out.begin(), out.end(),
                                                      [](float a, float b) { return std::abs(a) < std::abs(b); });
                CAPTURE(sampleRate);
                CAPTURE(limiterOn);
                CAPTURE(amountOn);
                CHECK(loudest - out.begin() == static_cast<int>(kClick) + engine.latency());
            }
}

TEST_CASE("switching the limiter off leaves the chain before it, with the same delay") {
    const Audio input = noise(96000, 0.02f);  // quiet: the limiter has nothing to do
    pbus::Settings on = withLimiter();
    pbus::Settings off = withoutLimiter();
    pbus::ParticleBus a, b;
    a.prepare(48000, 512, on);
    b.prepare(48000, 512, off);
    CHECK(a.latency() == b.latency());
    // Without the limiter: identical to the stages before it, delayed
    pbus::CharacterStage character;
    character.prepare(48000);
    character.configure(off, 48000);
    character.reset();
    Audio expected = input;
    for (size_t i = 0; i < expected.left.size(); ++i) {
        double left = static_cast<double>(input.left[i]);
        double right = static_cast<double>(input.right[i]);
        character.process(left, right);
        expected.left[i] = static_cast<float>(left);
        expected.right[i] = static_cast<float>(right);
    }
    const Audio unlimited = processed(input, off);
    const auto latency = static_cast<size_t>(b.latency() - character.latency());
    CHECK(largestDifference(expected.left, unlimited.left, latency) < 1e-7);
    CHECK(largestDifference(expected.right, unlimited.right, latency) < 1e-7);
    // and with it, a signal far below the ceiling passes unchanged too
    CHECK(largestDifference(processed(input, on).left, unlimited.left) < 1e-6);
}

TEST_CASE("Amount 0 returns the input itself, only later: the band split adds no phase shift") {
    pbus::Settings settings = withoutLimiter();
    settings.amount = 0;
    const Audio input = noise(96000);
    for (double sampleRate : kSampleRates) {
        pbus::ParticleBus engine;
        engine.prepare(sampleRate, 512, settings);
        CAPTURE(sampleRate);
        const auto latency = static_cast<size_t>(engine.latency());
        CHECK(largestDifference(input.left, processed(input, settings, sampleRate).left, latency) < 1e-6);
    }
}

TEST_CASE("a second prepare gives the same as a new engine, at the same and at another sample rate") {
    // Hosts prepare a plugin again whenever audio stops or its settings change
    const Audio input = noise(48000);
    for (double sampleRateBefore : kSampleRates)
        for (double sampleRate : kSampleRates) {
            pbus::ParticleBus engine;
            engine.prepare(sampleRateBefore, 512, {});
            Audio earlier = noise(4800);
            engine.process(earlier.left.data(), earlier.right.data(), earlier.frames());
            engine.prepare(sampleRate, 512, {});
            Audio output = input;
            engine.process(output.left.data(), output.right.data(), output.frames());
            const Audio expected = processed(input, {}, sampleRate);
            CAPTURE(sampleRateBefore);
            CAPTURE(sampleRate);
            CHECK(largestDifference(expected.left, output.left) == 0);
            CHECK(largestDifference(expected.right, output.right) == 0);
        }
}

TEST_CASE("oversampled saturation keeps the curve, and only delays what it doesn't change") {
    for (double sampleRate : kSampleRates)
        for (double drive : {0.0, 2.0}) {
            pbus::OversampledSaturator saturator;
            saturator.prepare(sampleRate);
            double largest = 0;
            const auto input = [sampleRate](int i) {
                return 0.7 * std::sin(2 * osl::kPi * 300 * i / sampleRate);
            };
            for (int i = 0; i < 4000; ++i) {
                const double out = saturator.process(input(i), drive);
                if (i > 200)
                    largest = std::max(largest, std::abs(out - pbus::saturate(input(i - saturator.kDelay), drive)));
            }
            CAPTURE(sampleRate);
            CHECK(largest <= (drive > 0 ? 0.0005 : 0.0));
        }
}

TEST_CASE("NaN and infinity count as silence") {
    Audio audio = noise(48000);
    audio.left[5] = std::numeric_limits<float>::quiet_NaN();
    audio.right[9] = std::numeric_limits<float>::infinity();
    const Audio out = processed(audio, withLimiter());
    bool finite = true;
    double sum = 0;
    for (float x : out.left) {
        finite = finite && std::isfinite(x);
        sum += static_cast<double>(std::abs(x));
    }
    CHECK(finite);
    CHECK(sum > 1000);
}

TEST_CASE("mono: one shared buffer gives the same as two equal channels") {
    Audio stereo = sine(200, -6, 1, 48000);
    std::vector<float> mono = stereo.left;
    stereo = processed(stereo, {});
    pbus::ParticleBus engine;
    engine.prepare(48000, 512, {});
    engine.process(mono.data(), mono.data(), static_cast<int>(mono.size()));
    CHECK(largestDifference(stereo.left, mono) == 0);
    CHECK(largestDifference(stereo.left, stereo.right) < 1e-6);
}

TEST_CASE("Output and loudness matching never raise the level") {
    pbus::Settings settings;
    settings.outputDb = 6;
    CHECK(largestDifference(processed(noise(48000), settings).left, processed(noise(48000), {}).left) == 0);
    settings = withoutLimiter();
    settings.amount = 0;
    settings.lowEqDb = settings.midEqDb = settings.highEqDb = -12;  // quieter than the input
    pbus::Settings matched = settings;
    matched.matchLoudness = 1;
    const Audio quiet = noise(96000, 0.05f);
    CHECK(largestDifference(processed(quiet, matched).left, processed(quiet, settings).left) < 1e-7);
}

TEST_CASE("loudness matching holds the output at the input's loudness") {
    for (double drive : {0.0, 8.0}) {
        pbus::Settings settings = withLimiter();
        settings.limiterDriveDb = drive;
        settings.matchLoudness = 1;
        const Audio input = noise(size_t{48000} * 8, 0.1f);
        const Audio out = processed(input, settings);
        CAPTURE(drive);
        // Flat noise and its processed version weigh nearly the same: 1 dB is enough to catch a wrong gain
        CHECK(std::abs(levelDb(out.left, 48000) - levelDb(input.left, 48000)) < 1.0);
    }
}

TEST_CASE("Amount off sounds like Amount 0, and each state remembers its matched loudness") {
    pbus::Settings on;
    pbus::Settings off = on;
    off.amountOn = 0;
    pbus::Settings zero = on;
    zero.amount = 0;
    const Audio input = sine(700, -30, 6, 48000);
    CHECK(largestDifference(processed(input, off).left, processed(input, zero).left) == 0);

    on.matchLoudness = 1;
    off.matchLoudness = 1;
    pbus::ParticleBus engine;
    engine.prepare(48000, 512, on);
    const auto lastTenthDb = [&](const pbus::Settings& settings, double seconds) {
        engine.configure(settings);
        Audio audio = sine(700, -30, seconds, 48000);
        engine.process(audio.left.data(), audio.right.data(), audio.frames());
        double power = 0;
        for (size_t i = audio.left.size() - 4800; i < audio.left.size(); ++i)
            power += static_cast<double>(audio.left[i]) * static_cast<double>(audio.left[i]);
        return 10 * std::log10(2 * power / 4800 + 1e-30);
    };
    CHECK(std::abs(lastTenthDb(on, 30) + 30) < 0.2);
    CHECK(std::abs(lastTenthDb(off, 0.5) + 30) < 0.2);
    CHECK(std::abs(lastTenthDb(on, 0.5) + 30) < 0.2);  // half a second after switching back
}

TEST_CASE("the presets stay inside the ranges of the settings") {
    for (auto preset : pbus::factoryPresets())
        pbus::visitSettings(preset.settings, [&](const std::string& name, double value, double lowest, double highest) {
            CAPTURE(preset.name);
            CAPTURE(name);
            CHECK(value >= lowest);
            CHECK(value <= highest);
        });
}
