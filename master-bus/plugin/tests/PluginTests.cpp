// Checks the plugin's processor against the engine it wraps.
//   mbus_plugin_tests [folder for pictures of the editor [music.wav]]
#include <juce_audio_utils/juce_audio_utils.h>

#include <cstdio>
#include <numeric>
#include <random>

#include "../Source/PluginEditor.h"
#include "osl/offline/AudioFile.h"
#include "tests/Drawing.h"
#include "tests/Editor.h"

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
juce::AudioBuffer<float> run(MasterBusProcessor& processor, PerBlock&& beforeBlock, bool bypassed = false) {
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

juce::AudioBuffer<float> run(MasterBusProcessor& processor) {
    return run(processor, [](int) {});
}

float largestDifference(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int bOffset = 0) {
    float largest = 0;
    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i + bOffset < kFrames; ++i)
            largest = std::max(largest, std::abs(a.getSample(channel, i) - b.getSample(channel, i + bOffset)));
    return largest;
}

juce::AudioBuffer<float> engineOutput(const mbus::Settings& settings) {
    mbus::MasterBus engine;
    engine.prepare(kSampleRate, kBlock, settings);
    juce::AudioBuffer<float> audio = noise();
    engine.process(audio.getWritePointer(0), audio.getWritePointer(1), kFrames);
    return audio;
}

void set(MasterBusProcessor& processor, const char* id, float value) {
    auto* parameter = processor.parameters.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void testPresetsMatchTheEngine() {
    const auto presets = mbus::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        MasterBusProcessor processor;
        processor.setCurrentProgram(static_cast<int>(i));
        processor.prepareToPlay(kSampleRate, kBlock);
        check(largestDifference(run(processor), engineOutput(presets[i].settings)) < 1e-4f, presets[i].name);
    }
}

void testLiveChangesArrive() {
    MasterBusProcessor changed;
    changed.prepareToPlay(kSampleRate, kBlock);
    MasterBusProcessor steady;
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
    MasterBusProcessor processor;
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
    MasterBusProcessor saved;
    saved.setCurrentProgram(1);
    set(saved, "amount", 63);
    set(saved, "limiter", 0);
    juce::MemoryBlock state;
    saved.getStateInformation(state);
    MasterBusProcessor loaded;
    loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    const auto settings = loaded.settings();
    check(loaded.getCurrentProgram() == 1 && std::abs(settings.amount - 63) < 0.01 && settings.limiterOn < 0.5 &&
              std::abs(settings.bands[2].thresholdDb - saved.settings().bands[2].thresholdDb) < 0.001,
          "saved state loads back");

    MasterBusProcessor defaults;
    defaults.getStateInformation(state);
    auto* limiter = defaults.parameters.getParameter("limiter");
    limiter->setValueNotifyingHost(0.2f);
    defaults.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    check(limiter->getValue() <= 0.0f, "a switch loads back exactly");
}

void testStateKeepsBothSlots() {
    const auto amount = [](MasterBusProcessor& processor) {
        return processor.settings().amount;
    };
    const auto is = [](double value, double wanted) {
        return std::abs(value - wanted) < 0.01;
    };
    for (int active : {0, 1}) {
        MasterBusProcessor saved;
        set(saved, "amount", 63);
        saved.abCompare.select(1);
        set(saved, "amount", 20);
        saved.abCompare.select(active);
        juce::MemoryBlock state;
        saved.getStateInformation(state);

        MasterBusProcessor loaded;
        loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const double live = active == 0 ? 63 : 20;
        bool same = loaded.abCompare.active() == active && is(amount(loaded), live);
        loaded.abCompare.toggle();
        same = same && is(amount(loaded), 83 - live);
        loaded.abCompare.toggle();
        same = same && is(amount(loaded), live);
        check(same, active == 0 ? "both slots load back, A active" : "both slots load back, B active");
    }

    // What the plugin saved before it kept the slots
    MasterBusProcessor older;
    set(older, "amount", 41);
    auto tree = older.parameters.copyState();
    tree.setProperty("preset", 1, nullptr);
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), state);
    MasterBusProcessor loaded;
    set(loaded, "amount", 63);
    loaded.abCompare.select(1);
    loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    check(loaded.abCompare.active() == 0 && loaded.getCurrentProgram() == 1 && is(amount(loaded), 41),
          "an older project loads");
    loaded.abCompare.toggle();
    check(is(amount(loaded), 41), "a project without slots clears the old ones");
}

int widthOfNewWindow(MasterBusProcessor& processor, bool withTuning = false) {
    const hosting::OpenEditor editor(processor);
    if (withTuning)
        dynamic_cast<MasterBusEditor&>(*editor).showTuning(true);
    return editor->getWidth();
}

void testWindowSize() {
    MasterBusProcessor saved;
    juce::MemoryBlock normal, small;
    saved.getStateInformation(normal);
    {
        const hosting::OpenEditor editor(saved);
        editor->setSize(879, 393);
        dynamic_cast<MasterBusEditor&>(*editor).showTuning(true);
        saved.getStateInformation(small);
        check(editor->getWidth() == 879, "opening the tuning table keeps the width");
        saved.setStateInformation(normal.getData(), static_cast<int>(normal.getSize()));
        saved.getStateInformation(small);
    }
    check(widthOfNewWindow(saved) == 879, "loading a state leaves the size of an open window alone");
    MasterBusProcessor loaded;
    loaded.setStateInformation(small.getData(), static_cast<int>(small.getSize()));
    check(widthOfNewWindow(loaded) == 879 && widthOfNewWindow(loaded, true) == 879,
          "the window size loads back, with the tuning table closed or open");

    loaded.windowScale.set(2);  // may not fit this screen
    {
        const hosting::OpenEditor editor(loaded);
        auto& panel = dynamic_cast<MasterBusEditor&>(*editor);
        const int width = editor->getWidth();
        editor->setSize(width - 1, editor->getHeight());  // as DAWs do, to keep the shape in whole pixels
        panel.showTuning(true);
        panel.showTuning(false);
        check(editor->getWidth() == width, "closing the tuning table gives the size back");
    }
    check(juce::exactlyEqual(loaded.windowScale.get(), 2.0f), "a size reduced to fit the screen isn't remembered");

    auto older = loaded.parameters.copyState();
    check(!older.hasProperty("window_scale"), "the size stays out of the parameters");
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary(*older.createXml(), state);
    loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    check(juce::exactlyEqual(loaded.windowScale.get(), 1.0f), "an older project gets the normal size");
}

void testLatencyAndBypass() {
    for (double sampleRate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        MasterBusProcessor processor;
        processor.prepareToPlay(sampleRate, kBlock);
        const int latency = processor.getLatencySamples();
        const juce::String at = " at " + juce::String(sampleRate, 0) + " Hz";
        for (const char* id : {"limiter", "amount_on"})
            for (float value : {0.0f, 1.0f}) {
                set(processor, id, value);
                processor.prepareToPlay(sampleRate, kBlock);
                const juce::String what = juce::String(id) + " " + juce::String(value, 0) + " keeps the latency" + at;
                check(latency > 0 && processor.getLatencySamples() == latency, what.toRawUTF8());
            }
        const auto bypassed = run(processor, [](int) {}, true);
        const juce::String what = "bypass is the input, delayed by the latency" + at;
        check(largestDifference(noise(), bypassed, latency) <= 0.0f, what.toRawUTF8());
    }
}

void testSecondPrepare() {
    MasterBusProcessor fresh;
    fresh.prepareToPlay(kSampleRate, kBlock);
    const auto expected = run(fresh);
    for (double sampleRateBefore : {kSampleRate, 96000.0}) {
        MasterBusProcessor processor;
        processor.prepareToPlay(sampleRateBefore, kBlock);
        run(processor);
        processor.releaseResources();
        processor.prepareToPlay(kSampleRate, kBlock);
        const juce::String what =
            "stopped at " + juce::String(sampleRateBefore, 0) + " Hz and started again, it sounds like new";
        check(largestDifference(expected, run(processor)) <= 0.0f, what.toRawUTF8());
    }
}

// The largest step between two samples of a 55 Hz note. Bypass is switched every 41 blocks, which is another place in
// the wave each time.
void testBypassClick() {
    for (int channels : {1, 2}) {
        MasterBusProcessor processor;
        set(processor, "limiter", 1);
        processor.prepareToPlay(kSampleRate, kBlock);
        juce::AudioBuffer<float> audio(channels, 41 * 20 * kBlock);
        for (int channel = 0; channel < channels; ++channel)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample(
                    channel, i,
                    static_cast<float>(0.5 * std::sin(i * 55 * juce::MathConstants<double>::twoPi / kSampleRate)));
        juce::MidiBuffer midi;
        for (int start = 0; start < audio.getNumSamples(); start += kBlock) {
            juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), channels, start, kBlock);
            if (start / kBlock / 41 % 2 == 1)
                processor.processBlockBypassed(block, midi);
            else
                processor.processBlock(block, midi);
        }
        float largest = 0;
        for (int channel = 0; channel < channels; ++channel)
            for (int i = 4800; i < audio.getNumSamples(); ++i)
                largest = std::max(largest, std::abs(audio.getSample(channel, i) - audio.getSample(channel, i - 1)));
        std::printf("      largest step between two samples: %.4f\n", static_cast<double>(largest));
        // The note itself moves by up to about 0.005
        check(largest < 0.008f, channels == 1 ? "switching bypass on a low note doesn't click (mono)"
                                              : "switching bypass on a low note doesn't click (stereo)");
    }
}

constexpr int kFade = 480;  // samples at 48 kHz

// Bypassed from block kOn to kOff, the input arrives late by the latency. Outside that, nothing gives the switch away.
// Each switch starts with a short fade between the two.
void testSwitchingBypass() {
    constexpr int kOn = 60 * kBlock, kOff = 120 * kBlock;
    for (int channels : {1, 2}) {
        MasterBusProcessor switched, never;
        for (auto* processor : {&switched, &never}) {
            set(*processor, "limiter", 1);
            processor->prepareToPlay(kSampleRate, kBlock);
        }
        const int latency = switched.getLatencySamples();
        const juce::AudioBuffer<float> input = noise();
        juce::AudioBuffer<float> output = noise(), expected = noise();
        juce::MidiBuffer midi;
        for (int start = 0; start < kFrames; start += kBlock) {
            juce::AudioBuffer<float> block(output.getArrayOfWritePointers(), channels, start, kBlock);
            juce::AudioBuffer<float> expectedBlock(expected.getArrayOfWritePointers(), channels, start, kBlock);
            never.processBlock(expectedBlock, midi);
            if (start >= kOn && start < kOff)
                switched.processBlockBypassed(block, midi);
            else
                switched.processBlock(block, midi);
        }
        int wrongBypassed = 0, wrongAfter = 0, lastWrongBypassed = 0, wrongFading = 0;
        for (int channel = 0; channel < channels; ++channel)
            for (int i = 0; i < kFrames; ++i) {
                const bool bypassed = i >= kOn && i < kOff;
                const float wanted = bypassed ? input.getSample(channel, i - latency) : expected.getSample(channel, i);
                if ((i >= kOn && i < kOn + kFade) || (i >= kOff && i < kOff + kFade)) {
                    const float one = input.getSample(channel, i - latency), other = expected.getSample(channel, i);
                    const float heard = output.getSample(channel, i);
                    wrongFading += heard < std::min(one, other) - 1e-6f || heard > std::max(one, other) + 1e-6f;
                    continue;
                }
                if (juce::exactlyEqual(output.getSample(channel, i), wanted))
                    continue;
                ++(bypassed ? wrongBypassed : wrongAfter);
                if (bypassed)
                    lastWrongBypassed = i - kOn + 1;
            }
        const juce::String in = channels == 1 ? " (mono)" : " (stereo)";
        check(wrongBypassed == 0, ("switching bypass on plays no old audio" + in).toRawUTF8());
        check(wrongAfter == 0, ("switching bypass off plays no old audio" + in).toRawUTF8());
        check(wrongFading == 0, ("a switch fades between the two sounds" + in).toRawUTF8());
        std::printf("      wrong samples: %d while bypassed (the last is number %d; latency %d), %d after\n",
                    wrongBypassed, lastWrongBypassed, latency, wrongAfter);
    }
}

void savePicture(MasterBusEditor& editor, const juce::File& file, float pixelsPerPoint = 2) {
    const auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, pixelsPerPoint);
    file.deleteFile();
    juce::FileOutputStream stream(file);
    check(juce::PNGImageFormat().writeImageToStream(image, stream), file.getFileName().toRawUTF8());
}

// Plays music (or noise) through a preset with the editor open, and draws the panel and the tuning table.
void drawEditor(const juce::File& folder, int preset, const char* musicPath) {
    MasterBusProcessor processor;
    processor.setCurrentProgram(preset);
    processor.prepareToPlay(kSampleRate, kBlock);
    juce::AudioBuffer<float> audio = noise();
    if (musicPath != nullptr) {
        const auto music = osl::readAudio(musicPath);
        audio.setSize(2, static_cast<int>(music.frames()));
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample(channel, i, music.samples[static_cast<size_t>(i * music.channels + channel)]);
    }
    audio.applyGain(0.6f / audio.getMagnitude(0, audio.getNumSamples()));
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    auto& panel = dynamic_cast<MasterBusEditor&>(*editor);
    juce::MidiBuffer midi;
    for (int start = 0, blocks = 0; start + kBlock <= audio.getNumSamples() * 6 / 10; start += kBlock) {
        juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), 2, start, kBlock);
        processor.processBlock(block, midi);
        if (++blocks % 6 == 0)
            panel.refresh();
    }
    const juce::String name = processor.getProgramName(preset).replaceCharacter(' ', '-').toLowerCase();
    savePicture(panel, folder.getChildFile("panel-" + name + ".png"));
    savePicture(panel, folder.getChildFile("panel-" + name + "-1x.png"), 1);
    panel.showTuning(true);
    savePicture(panel, folder.getChildFile("tuning-" + name + ".png"));

    const auto before = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 30; ++i) {
        panel.refresh();
        panel.createComponentSnapshot(panel.getLocalBounds(), true, 2.0f);
    }
    std::printf("      %.1f ms to draw everything at 2x\n", (juce::Time::getMillisecondCounterHiRes() - before) / 30);

    view::SandPlate plate;
    plate.setSize(350, 330);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 60; ++i) {
        plate.advance({{{0.8f, 1}, {0.8f, 2}, {0.8f, 0}}}, 1);
        plate.createComponentSnapshot(plate.getLocalBounds(), true, 2.0f);
    }
    std::printf("      %.1f ms per frame of the sand at 2x\n", (juce::Time::getMillisecondCounterHiRes() - start) / 60);
}

// How much sand lies in each square of 12 points
std::vector<double> sandMap(view::SandPlate& plate) {
    const auto picture = plate.createComponentSnapshot(plate.getLocalBounds(), true, 2.0f);
    const int across = picture.getWidth() / 24, down = picture.getHeight() / 24;
    std::vector<double> map(static_cast<size_t>(across * down));
    for (int y = 0; y < down * 24; ++y)
        for (int x = 0; x < across * 24; ++x)
            map[static_cast<size_t>(y / 24 * across + x / 24)] += picture.getPixelAt(x, y).getBrightness() > 0.5f;
    return map;
}
double likeness(const std::vector<double>& a,
                const std::vector<double>& b) {  // 1 for the same pattern, 0 for no relation
    const auto mean = [](const std::vector<double>& v) {
        return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
    };
    const double meanA = mean(a), meanB = mean(b);
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        ab += (a[i] - meanA) * (b[i] - meanB);
        aa += (a[i] - meanA) * (a[i] - meanA);
        bb += (b[i] - meanB) * (b[i] - meanB);
    }
    return ab / std::sqrt(aa * bb);
}

void testSand() {
    view::SandPlate plate;
    plate.setSize(344, 324);
    const auto after = [&](int frames, float amount, float level) {
        for (int i = 0; i < frames; ++i)
            plate.advance({{{level, 1}, {level, 2}, {level, 0}}}, amount);
        return sandMap(plate);
    };
    double same = 1, next = 0;
    std::vector<double> before;
    for (int percent = 20; percent <= 200; percent += 20) {
        const auto pattern = after(60, static_cast<float>(percent) / 100, 0.7f);
        same = std::min(same, likeness(pattern, after(60, static_cast<float>(percent) / 100, 0.7f)));
        if (!before.empty())
            next = std::max(next, likeness(before, pattern));
        before = pattern;
    }
    std::printf("      likeness of the sand: at least %.2f at one amount, at most %.2f 20 %% further\n", same, next);
    check(same > 0.6, "the sand keeps its lines while Amount stays");
    check(next < 0.55, "every 20 % of Amount gives the sand other lines");

    after(200, 2, 0);
    const auto still = after(1, 2, 0);
    check(still == after(30, 2, 0), "the sand lies still in silence");
    const double turned = likeness(still, after(60, 1, 0));
    std::printf("      likeness %.2f after turning the knob in silence\n", turned);
    check(turned < 0.5, "the sand follows the knob in silence too");
}

// The window with a 90 Hz tone that swells and fades twice a second
struct Window {
    MasterBusProcessor processor;
    std::unique_ptr<MasterBusEditor> editor;
    float level = 0.5f;
    int time = 0;

    Window() {
        processor.prepareToPlay(kSampleRate, kFrame);
        editor = std::make_unique<MasterBusEditor>(processor);
    }
    void nextFrame() {
        juce::AudioBuffer<float> block(2, kFrame);
        juce::MidiBuffer midi;
        for (int i = 0; i < kFrame; ++i, ++time) {
            const double turn = juce::MathConstants<double>::twoPi * time / kSampleRate;
            const auto sample = static_cast<float>(level * std::abs(std::sin(turn)) * std::sin(90 * turn));
            block.setSample(0, i, sample);
            block.setSample(1, i, 0.7f * sample);
        }
        processor.processBlock(block, midi);
        editor->refresh();
    }
    static constexpr int kFrame = 1600;
};

// A box that starts at 0 is reached without any compression, once there is a signal.
void testZeroOnTarget() {
    view::TargetMeter meter(view::TargetMeter::Shape::row, 0, 12, juce::Colours::white);
    const auto fine = [&](float low, float high, float reading, bool signal) {
        meter.setTarget(low, high);
        meter.setSignal(signal);
        meter.set(reading, reading);
        return meter.zeroIsFine();
    };
    check(fine(0, 1, 0, true), "0 dB is on target in a box from 0 to 1");
    check(!fine(0, 1, 0, false), "not without a signal");
    check(!fine(0, 1, 0.6f, true), "a band that is compressed shows its reading only");
    check(!fine(0.4f, 1.4f, 0, true), "0 dB misses a box that starts above 0");
    check(!fine(0, 0, 0, true), "without a box there is nothing to reach");
}

void testStillWindow() {
    Window window;
    const auto next = [&] {
        window.nextFrame();
    };
    const auto music = drawing::measure(*window.editor, 90, next);
    window.level = 0;
    for (int i = 0; i < 700; ++i)  // until the meters have fallen and the charts are empty
        window.nextFrame();
    const auto silence = drawing::measure(*window.editor, 90, next);
    std::printf("      %.2f ms per frame with a tone, %.2f in silence\n", music.msPerFrame, silence.msPerFrame);
    check(music.redrawnFrames == 90, "the window moves with the music");
    check(silence.redrawnFrames == 0, "the window redraws nothing while nothing moves");
}

void testKeptPictures() {
    struct Look {
        int width, height;  // of the window, in points
        float scale;        // pixels per point
        int reach;
    };
    // At 125 % the parts sit between two pixels (the reduction meters start at 666 points, 832.5 pixels), as they
    // do at the last size, and macOS may round their soft edges to the other one: 26 of 255 there after #41.
#if JUCE_MAC
    constexpr int kBetweenPixels = 1;
#else
    constexpr int kBetweenPixels = drawing::kReach;
#endif
    for (const auto& look : {Look{1172, 524, 1, drawing::kReach}, Look{1172, 524, 1.25f, kBetweenPixels},
                             Look{1172, 524, 2, drawing::kReach}, Look{1500, 671, 1.25f, 1}}) {
        Window window;
        auto& editor = *window.editor;
        editor.setSize(look.width, look.height);  // whatever the screen has room for
        const auto picture = [&] {
            return drawing::picture(editor, look.scale);
        };
        for (int i = 0; i < 60; ++i) {
            window.nextFrame();
            if (i == 30)
                set(window.processor, "limiter", 1);
            picture();
        }
        const auto kept = picture();
        drawing::repaintAll(editor);
        const auto whole = picture();
        const auto old = drawing::compare(kept, whole, drawing::kSoftEdge);
        drawing::forgetPictures(editor);
        const auto fresh = drawing::compare(whole, picture(), drawing::kLook, look.reach);
        std::printf("      %d wide, %.2fx: old content %s\n", look.width, static_cast<double>(look.scale),
                    old.text().toRawUTF8());
        std::printf("      %d wide, %.2fx: look %s\n", look.width, static_cast<double>(look.scale),
                    fresh.text().toRawUTF8());
        check(old.pixels == 0, "kept pictures are up to date");
        check(fresh.pixels == 0, "kept pictures of the window's parts look the same as new ones");
    }
}

// A kept picture is a pixel larger than its part. That edge must be empty, not hold what was in memory before.
void testKeptPictureEdges() {
    struct Empty : juce::Component {
        Empty() { ui::KeptPicture::of(*this); }
    };
    int wrong = 0;
    for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f})
        for (int width = 30; width < 50; ++width) {
            juce::Component window;
            window.setSize(80, 60);
            Empty part;
            window.addAndMakeVisible(part);
            part.setBounds(11, 7, width, 30);
            part.setAlpha(0.4f);
            juce::Image screen(juce::Image::RGB, 160, 120, true);
            {
                // Leaves white pixels in the memory that the kept picture is likely to get
                std::vector<juce::Image> used;
                for (int i = 0; i < 20; ++i) {
                    used.emplace_back(juce::Image::ARGB,
                                      static_cast<int>(std::ceil(scale * static_cast<float>(width))) + 1,
                                      static_cast<int>(std::ceil(scale * 30)) + 1, false);
                    used.back().clear(used.back().getBounds(), juce::Colours::white);
                }
            }
            juce::Graphics g(screen);
            g.addTransform(juce::AffineTransform::scale(scale));
            window.paintEntireComponent(g, true);
            for (int y = 0; y < screen.getHeight(); ++y)
                for (int x = 0; x < screen.getWidth(); ++x)
                    wrong += screen.getPixelAt(x, y).getBrightness() > 0;
        }
    std::printf("      %d wrong pixels\n", wrong);
    check(wrong == 0, "nothing shows around a kept picture");
}

}  // namespace

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI juce;
    testPresetsMatchTheEngine();
    testSand();
    testLiveChangesArrive();
    testPresetsKeepLevels();
    testStateRoundTrip();
    testStateKeepsBothSlots();
    testWindowSize();
    testLatencyAndBypass();
    testSecondPrepare();
    testBypassClick();
    testSwitchingBypass();
    testZeroOnTarget();
    testStillWindow();
    testKeptPictures();
    testKeptPictureEdges();
    if (argc > 1)
        for (int preset = 0; preset < 2; ++preset)
            drawEditor(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), preset,
                       argc > 2 ? argv[2] : nullptr);
    std::printf(failures > 0 ? "%d FAILED\n" : "all passed\n", failures);
    return failures > 0 ? 1 : 0;
}
