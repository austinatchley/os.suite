// Checks the plugin's processor against the engine it wraps.
//   pbus_plugin_tests [editor.png]
#include <juce_audio_utils/juce_audio_utils.h>

#include <cstdio>
#include <random>

#include "../Source/PluginProcessor.h"

namespace {

int failures = 0;

void check(bool passed, const char* what) {
    std::printf("%s  %s\n", passed ? "ok  " : "FAIL", what);
    failures += passed ? 0 : 1;
}

constexpr double kSampleRate = 48000;
constexpr int kBlock = 256;
constexpr int kFrames = 200 * kBlock;

juce::AudioBuffer<float> noise() {
    std::mt19937 random(1);
    std::normal_distribution<float> gaussian(0, 0.25f);
    juce::AudioBuffer<float> audio(2, kFrames);
    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < kFrames; ++i)
            audio.setSample(channel, i, gaussian(random));
    return audio;
}

template <class PerBlock>
juce::AudioBuffer<float> run(ParticleBusProcessor& processor, PerBlock&& beforeBlock, bool bypassed = false) {
    juce::AudioBuffer<float> audio = noise();
    juce::MidiBuffer midi;
    for (int start = 0; start < kFrames; start += kBlock) {
        beforeBlock(start / kBlock);
        juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), 2, start, kBlock);
        if (bypassed)
            processor.processBlockBypassed(block, midi);
        else
            processor.processBlock(block, midi);
    }
    return audio;
}

juce::AudioBuffer<float> run(ParticleBusProcessor& processor) {
    return run(processor, [](int) {});
}

float largestDifference(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int bOffset = 0) {
    float largest = 0;
    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i + bOffset < kFrames; ++i)
            largest = std::max(largest, std::abs(a.getSample(channel, i) - b.getSample(channel, i + bOffset)));
    return largest;
}

juce::AudioBuffer<float> engineOutput(const pbus::Settings& settings) {
    pbus::ParticleBus engine;
    engine.prepare(kSampleRate, kBlock, settings);
    juce::AudioBuffer<float> audio = noise();
    engine.process(audio.getWritePointer(0), audio.getWritePointer(1), kFrames);
    return audio;
}

void set(ParticleBusProcessor& processor, const char* id, float value) {
    auto* parameter = processor.parameters.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void testPresetsMatchTheEngine() {
    const auto presets = pbus::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        ParticleBusProcessor processor;
        processor.setCurrentProgram(static_cast<int>(i));
        processor.prepareToPlay(kSampleRate, kBlock);
        check(largestDifference(run(processor), engineOutput(presets[i].settings)) < 1e-4f, presets[i].name);
    }
}

void testLiveChangesArrive() {
    ParticleBusProcessor changed;
    changed.prepareToPlay(kSampleRate, kBlock);
    ParticleBusProcessor steady;
    steady.prepareToPlay(kSampleRate, kBlock);
    const auto before = run(steady);
    const auto after = run(changed, [&](int block) {
        if (block == 100)
            set(changed, "mid_threshold", -50);
    });
    float early = 0;
    float late = 0;
    for (int i = 0; i < kFrames; ++i) {
        float& half = i < 100 * kBlock ? early : late;
        half = std::max(half, std::abs(before.getSample(0, i) - after.getSample(0, i)));
    }
    check(early <= 0.0f && late > 0.01f, "a tuning value changed while playing takes effect");
}

void testPresetsKeepLevels() {
    ParticleBusProcessor processor;
    set(processor, "input", 3);
    set(processor, "output", -2);
    set(processor, "match_loudness", 1);
    processor.setCurrentProgram(1);
    const auto settings = processor.settings();
    check(std::abs(settings.inputDb - 3) < 0.01 && std::abs(settings.outputDb + 2) < 0.01 &&
              settings.matchLoudness > 0.5 && std::abs(settings.lowCrossoverHz - 120) < 0.01,
          "loading a preset keeps Input, Output and loudness match");
}

void testStateRoundTrip() {
    ParticleBusProcessor saved;
    saved.setCurrentProgram(1);
    set(saved, "amount", 63);
    set(saved, "limiter", 0);
    juce::MemoryBlock state;
    saved.getStateInformation(state);
    ParticleBusProcessor loaded;
    loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    const auto settings = loaded.settings();
    check(loaded.getCurrentProgram() == 1 && std::abs(settings.amount - 63) < 0.01 && settings.limiterOn < 0.5 &&
              std::abs(settings.bands[2].thresholdDb - saved.settings().bands[2].thresholdDb) < 0.001,
          "saved state loads back");

    ParticleBusProcessor defaults;
    defaults.getStateInformation(state);
    auto* limiter = defaults.parameters.getParameter("limiter");
    limiter->setValueNotifyingHost(0.2f);
    defaults.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    check(limiter->getValue() <= 0.0f, "a switch loads back exactly");
}

void testLatencyAndBypass() {
    ParticleBusProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlock);
    const int latency = processor.getLatencySamples();
    set(processor, "limiter", 1);
    processor.prepareToPlay(kSampleRate, kBlock);
    check(latency > 0 && processor.getLatencySamples() == latency, "the limiter switch does not change the latency");
    const auto bypassed = run(processor, [](int) {}, true);
    check(largestDifference(noise(), bypassed, latency) <= 0.0f, "bypass is the input, delayed by the latency");
}

void drawEditor(const juce::File& file) {
    ParticleBusProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlock);
    run(processor);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream(file);
    check(juce::PNGImageFormat().writeImageToStream(image, stream), "the editor draws");
}

}  // namespace

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI juce;
    testPresetsMatchTheEngine();
    testLiveChangesArrive();
    testPresetsKeepLevels();
    testStateRoundTrip();
    testLatencyAndBypass();
    if (argc > 1)
        drawEditor(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    std::printf(failures > 0 ? "%d FAILED\n" : "all passed\n", failures);
    return failures > 0 ? 1 : 0;
}
