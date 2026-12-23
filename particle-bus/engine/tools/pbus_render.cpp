// pbus_render: runs a file through the engine.
//   pbus_render in.wav out.wav [--preset "Drum Bus"] [--block 512] [name=value ...]
//   pbus_render --settings [--preset "Drum Bus"]     lists every setting
// The output is in time with the input: the latency is removed.
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "osl/offline/AudioFile.h"
#include "pbus/ParticleBus.h"

namespace {

struct Options {
    std::vector<std::string> files;
    pbus::Settings settings;
    int blockSize = 512;
    bool list = false;
};

pbus::Settings presetNamed(const std::string& name) {
    for (const auto& preset : pbus::factoryPresets())
        if (name == preset.name)
            return preset.settings;
    throw std::runtime_error("unknown preset: " + name);
}

void set(pbus::Settings& settings, const std::string& assignment) {
    const size_t split = assignment.find('=');
    const std::string name = assignment.substr(0, split);
    bool found = false;
    pbus::visitSettings(settings, [&](const std::string& known, double& value, double lowest, double highest) {
        if (known != name)
            return;
        found = true;
        value = osl::parseNumber(name, assignment.substr(split + 1));
        if (value < lowest || value > highest)
            throw std::runtime_error(name + " must be between " + std::to_string(lowest) + " and " +
                                     std::to_string(highest));
    });
    if (!found)
        throw std::runtime_error("unknown setting: " + name + " (list them with --settings)");
}

Options parse(int argc, char** argv) {
    Options options;
    std::vector<std::string> assignments;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        const bool hasNext = i + 1 < argc;
        if (argument == "--settings")
            options.list = true;
        else if (argument == "--preset" && hasNext)
            options.settings = presetNamed(argv[++i]);
        else if (argument == "--block" && hasNext)
            options.blockSize = std::max(1, static_cast<int>(osl::parseNumber("--block", argv[++i])));
        else if (options.files.size() == 2)
            assignments.push_back(argument);
        else
            options.files.push_back(argument);
    }
    for (const auto& assignment : assignments)
        set(options.settings, assignment);
    return options;
}

void listSettings(pbus::Settings settings) {
    pbus::visitSettings(settings, [](const std::string& name, double value, double lowest, double highest) {
        std::printf("%-20s %10g   (%g to %g)\n", name.c_str(), value, lowest, highest);
    });
}

void render(const Options& options) {
    const osl::AudioFile input = osl::readAudio(options.files[0]);
    const auto channels = static_cast<size_t>(input.channels);
    const auto frames = static_cast<size_t>(input.frames());

    pbus::ParticleBus engine;
    engine.prepare(input.sampleRate, options.blockSize, options.settings);
    const auto latency = static_cast<size_t>(engine.latency());
    std::vector<float> left(frames + latency), right(frames + latency);
    for (size_t i = 0; i < frames; ++i) {
        left[i] = input.samples[i * channels];
        right[i] = input.samples[i * channels + (channels > 1 ? 1 : 0)];
    }
    engine.process(left.data(), right.data(), static_cast<int>(left.size()));

    osl::AudioFile output;
    output.sampleRate = input.sampleRate;
    output.channels = 2;
    output.samples.resize(2 * frames);
    for (size_t i = 0; i < frames; ++i) {
        output.samples[2 * i] = left[i + latency];
        output.samples[2 * i + 1] = right[i + latency];
    }
    osl::writeWav(options.files[1], output);

    const auto& settings = options.settings;
    std::fprintf(stderr, "input peak %.1f dBFS after Input (target %.0f to %.0f)\n", engine.inputPeakDb(),
                 settings.targetPeakLowDb, settings.targetPeakHighDb);
    std::fprintf(stderr, "most reduction: low %.1f, mid %.1f, high %.1f dB; limiter %.1f, true-peak stage %.1f dB\n",
                 engine.bandReductionDb(0), engine.bandReductionDb(1), engine.bandReductionDb(2),
                 engine.limiterReductionDb(), engine.truePeakReductionDb());
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse(argc, argv);
        if (options.list) {
            listSettings(options.settings);
            return 0;
        }
        if (options.files.size() != 2)
            throw std::runtime_error("usage: pbus_render in.wav out.wav [--preset NAME] [--block N] [name=value ...]");
        render(options);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        return 1;
    }
}
