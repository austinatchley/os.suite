// mbus_cpubench: what the engine and its parts cost, with a regression check.
//   mbus_cpubench [--audio FILE] [--rate HZ] [--reps 7] [--write cpu.json]
//                 [--check cpu.json] [--tolerance 1.5] [--slack 0.02] [--min-rt 5]
// Runs the Master preset with the limiter on, in 512-sample blocks; best of --reps. --rate plays the file as if it had
// that sample rate. Stored and checked is each part's share of the engine's time, which varies far less between
// machines than the time itself. --check also fails when the engine runs slower than --min-rt x realtime.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "osl/Meters.h"
#include "osl/offline/AudioFile.h"
#include "osl/offline/CommandLine.h"
#include "osl/offline/Json.h"
#include "mbus/MasterBus.h"

namespace {

constexpr int kBlockSize = 512;

struct Options {
    std::string audioPath = "../limiter/fixtures/corpus/mix_edm.wav";
    std::string writePath, checkPath;
    int repetitions = 7;
    double rate = 0;  // 0: the file's
    double tolerance = 1.5, slack = 0.02, minRealtime = 5;
};

Options parse(int argc, char** argv) {
    Options options;
    osl::Arguments args(argc, argv, 1);
    while (!args.done()) {
        const std::string option = args.next();
        if (option == "--audio")
            options.audioPath = args.value();
        else if (option == "--rate")
            options.rate = args.number();
        else if (option == "--reps")
            options.repetitions = args.integer();
        else if (option == "--write")
            options.writePath = args.value();
        else if (option == "--check")
            options.checkPath = args.value();
        else if (option == "--tolerance")
            options.tolerance = args.number();
        else if (option == "--slack")
            options.slack = args.number();
        else if (option == "--min-rt")
            options.minRealtime = args.number();
        else
            args.unknown();
    }
    if (options.repetitions < 1)
        throw std::runtime_error("--reps must be at least 1");
    if (options.rate != 0 && options.rate < 8000)
        throw std::runtime_error("--rate must be at least 8000");
    return options;
}

struct Audio {
    std::vector<float> left, right;
    double rate = 0;
};

Audio load(const Options& options) {
    const osl::AudioFile file = osl::readAudio(options.audioPath);
    const auto channels = static_cast<size_t>(file.channels);
    Audio audio;
    audio.rate = options.rate > 0 ? options.rate : static_cast<double>(file.sampleRate);
    for (size_t i = 0; i < static_cast<size_t>(file.frames()); ++i) {
        audio.left.push_back(file.samples[i * channels]);
        audio.right.push_back(file.samples[i * channels + (channels > 1 ? 1 : 0)]);
    }
    return audio;
}

volatile double result;  // where the outcome of all work goes, so that the compiler can't leave the work out

// Seconds `work` takes, without what `prepare` does; best of all repetitions.
template <class Prepare, class Work>
double secondsFor(int repetitions, Prepare prepare, Work work) {
    double best = 1e30;
    for (int i = 0; i < repetitions; ++i) {
        auto state = prepare();
        const auto start = std::chrono::steady_clock::now();
        result = work(state);
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    return best;
}

// The same for something that takes one stereo sample at a time.
template <class Prepare, class Step>
double secondsPerSample(const Audio& audio, int repetitions, Prepare prepare, Step step) {
    return secondsFor(repetitions, prepare, [&](auto& state) {
        double sum = 0;
        for (size_t i = 0; i < audio.left.size(); ++i)
            sum += step(state, static_cast<double>(audio.left[i]), static_cast<double>(audio.right[i]));
        return sum;
    });
}

struct Cost {
    std::string part;
    double seconds;
};

// The whole engine first, then its parts, then the meters that the plugin adds.
std::vector<Cost> measure(const Audio& audio, int repetitions) {
    mbus::Settings settings = mbus::masterPreset();
    settings.limiterOn = 1;
    const double rate = audio.rate;
    const auto engineTime = [&](const mbus::Settings& chosen) {
        struct State {
            mbus::MasterBus engine;
            std::vector<float> left, right;
        };
        return secondsFor(
            repetitions,
            [&] {
                State state{{}, audio.left, audio.right};
                state.engine.prepare(rate, kBlockSize, chosen);
                return state;
            },
            [](State& state) {
                state.engine.process(state.left.data(), state.right.data(), static_cast<int>(state.left.size()));
                return static_cast<double>(state.left.back());
            });
    };
    mbus::Settings limiterOff = settings;
    limiterOff.limiterOn = 0;

    std::vector<Cost> costs;
    costs.push_back({"engine", engineTime(settings)});
    costs.push_back({"engine, limiter off", engineTime(limiterOff)});
    costs.push_back({"band split", secondsPerSample(
                                       audio, repetitions,
                                       [&] {
                                           std::array<mbus::ThreeBandSplit, 2> splits;
                                           for (auto& split : splits) {
                                               split.prepare(rate, mbus::OversampledSaturator::kDelay);
                                               split.configure(settings, rate);
                                           }
                                           return splits;
                                       },
                                       [](auto& splits, double left, double right) {
                                           return splits[0].process(left)[1] + splits[1].process(right)[1];
                                       })});
    costs.push_back({"high-band saturation", secondsPerSample(
                                                 audio, repetitions,
                                                 [&] {
                                                     std::array<mbus::OversampledSaturator, 2> saturators;
                                                     for (auto& saturator : saturators)
                                                         saturator.prepare(rate);
                                                     return saturators;
                                                 },
                                                 [](auto& saturators, double left, double right) {
                                                     return saturators[0].process(left, 0.5) +
                                                            saturators[1].process(right, 0.5);
                                                 })});
    costs.push_back({"character stage", secondsPerSample(
                                            audio, repetitions,
                                            [&] {
                                                mbus::CharacterStage stage;
                                                stage.prepare(rate);
                                                stage.configure(settings, rate);
                                                stage.reset();
                                                return stage;
                                            },
                                            [](auto& stage, double left, double right) {
                                                stage.process(left, right);
                                                return left + right;
                                            })});
    costs.push_back({"loudness match", secondsPerSample(
                                           audio, repetitions,
                                           [&] {
                                               mbus::LoudnessMatch match;
                                               match.prepare(rate);
                                               return match;
                                           },
                                           [](auto& match, double left, double right) {
                                               match.pushInput(left, right);
                                               return match.pushOutput(left, right);
                                           })});
    // Each is read once at the end: work whose outcome nobody reads is left out by the compiler.
    const auto meterTime = [&](auto meter, auto read) {
        meter.prepare(rate);
        return secondsFor(
            repetitions, [&] { return meter; },
            [&](auto& running) {
                for (size_t i = 0; i < audio.left.size(); ++i)
                    running.push(static_cast<double>(audio.left[i]), static_cast<double>(audio.right[i]));
                return read(running);
            });
    };
    costs.push_back({"plugin: loudness meter",
                     meterTime(osl::LoudnessMeter(), [](const auto& meter) { return meter.integrated(); })});
    costs.push_back(
        {"plugin: true-peak meter", meterTime(osl::TruePeakMeter(), [](const auto& meter) { return meter.heldDb(); })});
    return costs;
}

void write(const std::string& path, const std::vector<Cost>& costs) {
    std::ofstream file(path);
    if (!file)
        throw std::runtime_error("cannot write " + path);
    file << "{\n \"_doc\": \"mbus_cpubench: each part's time as a share of the whole engine's (Master preset, limiter "
            "on, mix_edm). Regenerate with mbus_cpubench --write.\",\n \"share\": {";
    const char* separator = "\n";
    for (const Cost& cost : costs) {
        char share[32];
        std::snprintf(share, sizeof share, "%.4f", cost.seconds / costs[0].seconds);
        file << separator << "  \"" << cost.part << "\": " << share;
        separator = ",\n";
    }
    file << "\n }\n}\n";
}

int check(const Options& options, const std::vector<Cost>& costs, double audioSeconds) {
    const osl::Json stored = osl::Json::load(options.checkPath);
    int failures = 0;
    const double realtime = audioSeconds / costs[0].seconds;
    if (realtime < options.minRealtime) {
        std::printf("FAIL the engine runs at x%.1f realtime, below x%.0f\n", realtime, options.minRealtime);
        ++failures;
    }
    for (const Cost& cost : costs) {
        const double share = cost.seconds / costs[0].seconds;
        const double limit = stored["share"][cost.part].num * options.tolerance + options.slack;
        if (share > limit) {
            std::printf("FAIL %s: %.1f %% of the engine's time, limit %.1f %%\n", cost.part.c_str(), 100 * share,
                        100 * limit);
            ++failures;
        }
    }
    std::printf("\n%s: %d check(s) failed\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}

int run(const Options& options) {
    const Audio audio = load(options);
    const double audioSeconds = static_cast<double>(audio.left.size()) / audio.rate;
    const std::vector<Cost> costs = measure(audio, options.repetitions);
    std::printf("%.0f Hz, %% of one core\n\n| part | %% | share of the engine |\n|---|---|---|\n", audio.rate);
    for (const Cost& cost : costs)
        std::printf("| %s | %.2f | %.1f %% |\n", cost.part.c_str(), 100 * cost.seconds / audioSeconds,
                    100 * cost.seconds / costs[0].seconds);
    if (!options.writePath.empty())
        write(options.writePath, costs);
    return options.checkPath.empty() ? 0 : check(options, costs, audioSeconds);
}

}  // namespace

int main(int argc, char** argv) {
    return osl::runTool([&] { return run(parse(argc, argv)); });
}
