// osl_plugin_selftest: presets, A/B compare, state round-trips, the Output stage and bypass on the real processor.
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "tests/Drawing.h"

// After the plugin: on Windows, doctest brings in windows.h, whose Rectangle clashes with JUCE's
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

namespace {

float value(OsLimiterProcessor& processor, const char* id) {
    const auto* parameter = processor.apvts.getParameter(id);
    return parameter->convertFrom0to1(parameter->getValue());
}
void set(OsLimiterProcessor& processor, const char* id, float newValue) {
    auto* parameter = processor.apvts.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(newValue));
}

// Within one step of the parameter's range.
bool characterIs(OsLimiterProcessor& processor, float expected) {
    return std::abs(value(processor, "character") - expected) < 0.11f;
}
bool gainIs(OsLimiterProcessor& processor, const char* id, float expectedDb) {
    return std::abs(value(processor, id) - expectedDb) < 0.01f;
}

juce::MemoryBlock saveState(OsLimiterProcessor& processor) {
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    return state;
}
void loadState(OsLimiterProcessor& processor, const juce::MemoryBlock& state) {
    processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
}
// A session's saved state from a parameter tree.
juce::MemoryBlock stateFrom(const juce::ValueTree& tree) {
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), state);
    return state;
}

// A processor whose user presets live in a temporary folder.
struct PresetFixture {
    juce::File folder = juce::File::createTempFile("oslpresets");
    OsLimiterProcessor processor;

    PresetFixture() {
        folder.createDirectory();
        processor.presets.setUserDirForTests(folder);
        processor.prepareToPlay(48000, 512);
    }
    ~PresetFixture() { folder.deleteRecursively(); }
};

constexpr int kSecond = 48000;

// Renders 1 s of a loud two-tone signal with the processor's current settings. `halfway` runs after 0.5 s.
juce::AudioBuffer<float> renderLoud(OsLimiterProcessor& processor, int channels,
                                    const std::function<void()>& halfway = {}) {
    constexpr int kBlockSize = 480;
    constexpr double kTwoPi = juce::MathConstants<double>::twoPi;
    processor.enableAllBuses();
    processor.setPlayConfigDetails(channels, channels, kSecond, kBlockSize);
    processor.prepareToPlay(kSecond, kBlockSize);
    juce::AudioBuffer<float> audio(channels, kSecond);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < kSecond; ++i) {
            const double t = i / static_cast<double>(kSecond);
            const double sample = 0.5 * std::sin(kTwoPi * 60 * t) + (0.3 + 0.1 * ch) * std::sin(kTwoPi * 1900 * t);
            audio.setSample(ch, i, static_cast<float>(sample));
        }
    juce::MidiBuffer midi;
    for (int start = 0; start < kSecond; start += kBlockSize) {
        if (halfway && start == kSecond / 2)
            halfway();
        juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), channels, start, kBlockSize);
        processor.processBlock(block, midi);
    }
    return audio;
}

// Largest |reference * gain - audio|
double worstDifference(const juce::AudioBuffer<float>& reference, double gainDb,
                       const juce::AudioBuffer<float>& audio) {
    const double gain = gainDb == 0 ? 1.0 : osl::dbToGain(gainDb);
    double worst = 0;
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        for (int i = 0; i < audio.getNumSamples(); ++i)
            worst = std::max(worst, std::abs(reference.getSample(ch, i) * gain - audio.getSample(ch, i)));
    return worst;
}

}  // namespace

// ---- presets ----

TEST_CASE_FIXTURE(PresetFixture, "a factory preset loads through the host's program list and leaves Input alone") {
    set(processor, "input_gain", 5.f);
    int punchy = -1;
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        if (processor.getProgramName(i) == "Punchy")
            punchy = i;
    REQUIRE(punchy > 0);
    processor.setCurrentProgram(punchy);
    CHECK(processor.getCurrentProgram() == punchy);
    CHECK(characterIs(processor, 20));
    CHECK(gainIs(processor, "input_gain", 5));

    CHECK_FALSE(processor.presets.isModified());
    set(processor, "character", 33.f);
    CHECK(processor.presets.isModified());
}

TEST_CASE_FIXTURE(PresetFixture, "a user preset can be saved, loaded and deleted") {
    const auto file = folder.getChildFile("My Master.oslpreset");
    set(processor, "character", 33.f);
    REQUIRE(processor.presets.saveUser("My Master"));
    CHECK(file.existsAsFile());
    CHECK(processor.presets.currentName() == juce::String("My Master"));
    CHECK_FALSE(processor.presets.isModified());

    const int mine = processor.presets.current();
    processor.presets.load(0);
    CHECK(characterIs(processor, 50));
    processor.presets.load(mine);
    CHECK(characterIs(processor, 33));

    CHECK(processor.presets.deleteUser(mine));
    CHECK_FALSE(file.exists());
}

TEST_CASE("presets leave Output and Gain Match alone") {
    OsLimiterProcessor processor;
    set(processor, "output_gain", -7.f);
    set(processor, "gain_match", 1.f);
    processor.presets.load(2);
    CHECK(gainIs(processor, "output_gain", -7));
    CHECK(value(processor, "gain_match") > 0.5f);
}

// ---- A/B ----

TEST_CASE("A/B keeps two complete settings") {
    OsLimiterProcessor processor;
    set(processor, "character", 33.f);
    set(processor, "input_gain", 5.f);
    CHECK(processor.ab.active() == 0);
    processor.ab.select(1);
    CHECK(characterIs(processor, 33));  // B starts as a copy of A

    set(processor, "character", 90.f);
    set(processor, "link", 2.f);
    set(processor, "input_gain", 1.f);
    processor.ab.select(0);
    CHECK(characterIs(processor, 33));
    CHECK(value(processor, "link") < 0.5f);
    CHECK(gainIs(processor, "input_gain", 5));
    processor.ab.select(1);
    CHECK(characterIs(processor, 90));
    CHECK(value(processor, "link") > 1.5f);
    CHECK(gainIs(processor, "input_gain", 1));

    processor.ab.copyToOther();
    processor.ab.select(0);
    CHECK(characterIs(processor, 90));
}

// ---- saved sessions ----

TEST_CASE("a session keeps the settings, both A/B slots, Output and Gain Match") {
    OsLimiterProcessor saved;
    set(saved, "character", 90.f);
    saved.ab.select(1);
    saved.ab.select(0);
    set(saved, "character", 10.f);
    set(saved, "output_gain", -7.f);
    set(saved, "gain_match", 1.f);

    OsLimiterProcessor loaded;
    loadState(loaded, saveState(saved));
    CHECK(characterIs(loaded, 10));
    CHECK(gainIs(loaded, "output_gain", -7));
    CHECK(value(loaded, "gain_match") > 0.5f);
    CHECK(loaded.ab.active() == 0);
    loaded.ab.select(1);
    CHECK(characterIs(loaded, 90));
}

TEST_CASE("a session from before A/B loads (the bare parameter tree)") {
    OsLimiterProcessor saved;
    auto tree = saved.apvts.copyState();
    tree.getChildWithProperty("id", "character").setProperty("value", 42.0, nullptr);
    OsLimiterProcessor loaded;
    loadState(loaded, stateFrom(tree));
    CHECK(characterIs(loaded, 42));
}

TEST_CASE("a session from before Output and Gain Match loads their defaults") {
    const auto withoutNewParameters = [](juce::ValueTree tree) {
        for (const auto* id : {"output_gain", "gain_match"})
            tree.removeChild(tree.getChildWithProperty("id", id), nullptr);
        return tree;
    };
    OsLimiterProcessor saved;
    set(saved, "output_gain", -7.f);
    set(saved, "gain_match", 1.f);
    saved.ab.select(1);
    auto tree = withoutNewParameters(saved.apvts.copyState());
    auto slots = saved.ab.toTree(tree);
    for (auto slot : slots)
        withoutNewParameters(slot);
    tree.appendChild(slots, nullptr);

    OsLimiterProcessor loaded;
    set(loaded, "output_gain", -7.f);
    set(loaded, "gain_match", 1.f);
    loadState(loaded, stateFrom(tree));
    CHECK(std::abs(value(loaded, "output_gain")) < 1e-4f);
    CHECK(value(loaded, "gain_match") < 0.5f);
    set(loaded, "output_gain", -5.f);
    loaded.ab.select(0);  // this slot was saved without the parameter
    CHECK(std::abs(value(loaded, "output_gain")) < 1e-4f);
}

// ---- Output stage ----

TEST_CASE("Output and Gain Match scale the limited signal and change nothing else") {
    constexpr double kRounding = 1e-6;
    for (const int channels : {2, 1}) {
        CAPTURE(channels);
        OsLimiterProcessor processor;
        set(processor, "input_gain", 8.f);
        const auto reference = renderLoud(processor, channels);

        set(processor, "output_gain", -10.f);
        CHECK(worstDifference(reference, -10, renderLoud(processor, channels)) < kRounding);
        set(processor, "output_gain", 0.f);
        set(processor, "gain_match", 1.f);
        CHECK(worstDifference(reference, -8, renderLoud(processor, channels)) < kRounding);
        set(processor, "output_gain", -3.f);
        CHECK(worstDifference(reference, -11, renderLoud(processor, channels)) < kRounding);

        set(processor, "output_gain", 0.f);
        set(processor, "gain_match", 0.f);
        CHECK(worstDifference(reference, 0, renderLoud(processor, channels)) == 0.0);
    }
}

TEST_CASE("the ceiling is metered before Output, the output level after it") {
    OsLimiterProcessor processor;
    set(processor, "input_gain", 8.f);
    set(processor, "output_gain", -10.f);
    renderLoud(processor, 2);
    const float limiterPeakDb = processor.limTpDb.take();
    CHECK(limiterPeakDb > -1.5f);
    CHECK(limiterPeakDb < -0.55f);
    CHECK(std::abs(limiterPeakDb - 10.f - processor.outTpDb.take()) < 0.01f);
    CHECK(std::abs(processor.outGainDb.load() + 10.f) < 0.01f);
}

TEST_CASE("Gain Match never boosts: with Input turned down it does nothing") {
    for (const int channels : {2, 1}) {
        CAPTURE(channels);
        OsLimiterProcessor processor;
        set(processor, "input_gain", -6.f);
        const auto unmatched = renderLoud(processor, channels);
        set(processor, "gain_match", 1.f);
        CHECK(worstDifference(unmatched, 0, renderLoud(processor, channels)) == 0.0);
    }
}

TEST_CASE("a big Input jump with Gain Match on makes no level bump") {
    OsLimiterProcessor processor;
    set(processor, "input_gain", 0.f);
    set(processor, "gain_match", 1.f);
    const auto audio = renderLoud(processor, 2, [&] { set(processor, "input_gain", 18.f); });
    const float before = audio.getMagnitude(0, kSecond / 2), after = audio.getMagnitude(kSecond / 2, kSecond / 2);
    CHECK(before > 0.5f);
    CHECK(after <= before * 1.06f);
}

TEST_CASE("Dither rounds the output to its bit depth, and only when it is on") {
    OsLimiterProcessor processor;
    set(processor, "input_gain", 8.f);
    set(processor, "output_gain", -3.f);
    const auto undithered = renderLoud(processor, 2);
    for (const auto& [choice, bits] : {std::pair(1.f, 24), std::pair(2.f, 16)}) {
        CAPTURE(bits);
        set(processor, "dither", choice);
        const auto dithered = renderLoud(processor, 2);
        const double steps = std::pow(2.0, bits - 1);
        const double difference = worstDifference(undithered, 0, dithered);
        CHECK(difference > 0);
        CHECK(difference <= 1.5 / steps);
        bool exact = true;
        for (int i = 0; i < kSecond; ++i) {
            const double inSteps = dithered.getSample(0, i) * steps;
            exact = exact && inSteps == std::round(inSteps);
        }
        CHECK(exact);
    }
    set(processor, "dither", 0.f);
    CHECK(worstDifference(undithered, 0, renderLoud(processor, 2)) == 0.0);
}

TEST_CASE("a state without A/B slots clears the old ones") {
    for (const int active : {0, 1}) {
        CAPTURE(active);
        OsLimiterProcessor processor;
        set(processor, "input_gain", -4.8f);
        processor.ab.select(1);
        set(processor, "input_gain", 20.4f);
        processor.ab.select(active);

        OsLimiterProcessor older;
        set(older, "input_gain", 7.8f);
        loadState(processor, stateFrom(older.apvts.copyState()));
        CHECK(processor.ab.active() == 0);
        CHECK(gainIs(processor, "input_gain", 7.8f));
        processor.ab.toggle();
        CHECK(gainIs(processor, "input_gain", 7.8f));
    }
}

TEST_CASE("Dither is saved with the session, and A/B and presets leave it alone") {
    OsLimiterProcessor saved;
    saved.ab.select(1);  // A is stored with Dither off
    set(saved, "dither", 1.f);
    saved.ab.select(0);
    saved.presets.load(2);
    CHECK(value(saved, "dither") == 1.f);
    OsLimiterProcessor loaded;
    loadState(loaded, saveState(saved));
    CHECK(value(loaded, "dither") == 1.f);
}

// ---- bypass ----

namespace {

constexpr int kBypassBlock = 256;
constexpr int kFade = 480;  // samples at 48 kHz

// Noise through the processor. `bypassed` says for each block whether the host bypasses it.
juce::AudioBuffer<float> renderNoise(OsLimiterProcessor& processor, juce::AudioBuffer<float>& input,
                                     const std::function<bool(int)>& bypassed) {
    juce::Random random(1);
    for (int ch = 0; ch < input.getNumChannels(); ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i)
            input.setSample(ch, i, random.nextFloat() * 1.6f - 0.8f);
    juce::AudioBuffer<float> audio(input);
    juce::MidiBuffer midi;
    for (int start = 0; start < audio.getNumSamples(); start += kBypassBlock) {
        juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), audio.getNumChannels(), start, kBypassBlock);
        if (bypassed(start / kBypassBlock))
            processor.processBlockBypassed(block, midi);
        else
            processor.processBlock(block, midi);
    }
    return audio;
}

// Whether output[from, to) is exactly the input, `delay` samples later.
bool isDelayedInput(const juce::AudioBuffer<float>& input, const juce::AudioBuffer<float>& output, int delay, int from,
                    int to) {
    for (int ch = 0; ch < input.getNumChannels(); ++ch)
        for (int i = from; i < to; ++i)
            if (output.getSample(ch, i) != (i < delay ? 0.0f : input.getSample(ch, i - delay)))
                return false;
    return true;
}

}  // namespace

TEST_CASE("bypass returns the input, delayed by the reported latency") {
    for (const double sampleRate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0})
        for (const float detector : {0.f, 1.f})
            for (const float tpStage : {0.f, 1.f})
                for (const int channels : {1, 2}) {
                    CAPTURE(sampleRate);
                    CAPTURE(detector);
                    CAPTURE(tpStage);
                    CAPTURE(channels);
                    OsLimiterProcessor processor;
                    set(processor, "input_gain", 6.f);
                    set(processor, "dev_detector", detector);
                    set(processor, "dev_tp", tpStage);
                    processor.prepareToPlay(sampleRate, kBypassBlock);
                    CHECK(processor.getLatencySamples() > 0);
                    juce::AudioBuffer<float> input(channels, 20 * kBypassBlock);
                    const auto output = renderNoise(processor, input, [](int) { return true; });
                    CHECK(isDelayedInput(input, output, processor.getLatencySamples(), 0, input.getNumSamples()));
                }
}

TEST_CASE("bypass follows the latency when a dev switch changes it while audio runs") {
    OsLimiterProcessor processor;
    processor.prepareToPlay(48000, kBypassBlock);
    const int before = processor.getLatencySamples();
    juce::AudioBuffer<float> input(2, 40 * kBypassBlock);
    const auto output = renderNoise(processor, input, [&](int block) {
        if (block == 20) {
            set(processor, "dev_tp", 1.f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(200);  // the engine is rebuilt there
        }
        return true;
    });
    const int after = processor.getLatencySamples();
    CHECK(after > before);
    CHECK(isDelayedInput(input, output, before, 0, 20 * kBypassBlock));
    CHECK(isDelayedInput(input, output, after, 20 * kBypassBlock, input.getNumSamples()));
}

TEST_CASE("switching bypass on and off plays no old audio") {
    OsLimiterProcessor switched, never;
    for (auto* processor : {&switched, &never}) {
        set(*processor, "input_gain", 6.f);
        processor->prepareToPlay(48000, kBypassBlock);
    }
    constexpr int kOn = 10, kOff = 25, kBlocks = 40;
    juce::AudioBuffer<float> input(2, kBlocks * kBypassBlock);
    const auto limited = renderNoise(never, input, [](int) { return false; });
    const auto output = renderNoise(switched, input, [&](int block) { return block >= kOn && block < kOff; });
    const int on = kOn * kBypassBlock, off = kOff * kBypassBlock, latency = switched.getLatencySamples();
    CHECK(isDelayedInput(input, output, latency, on + kFade, off));
    bool same = true, between = true;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i) {
            const float heard = output.getSample(ch, i), wet = limited.getSample(ch, i);
            if (i < on || i >= off + kFade)
                same = same && heard == wet;
            else if (i < on + kFade || i >= off) {
                const float dry = input.getSample(ch, i - latency);
                between = between && heard >= std::min(wet, dry) - 1e-6f && heard <= std::max(wet, dry) + 1e-6f;
            }
        }
    CHECK(same);
    CHECK(between);
}

TEST_CASE("switching bypass on a low note doesn't click") {
    for (const int channels : {1, 2})
        for (const bool turnedDown : {false, true}) {
            CAPTURE(channels);
            CAPTURE(turnedDown);
            OsLimiterProcessor processor;
            set(processor, "input_gain", 6.f);
            set(processor, "output_gain", turnedDown ? -6.f : 0.f);
            processor.prepareToPlay(48000, kBypassBlock);
            // 55 Hz, switched every 41 blocks, which is another place in the wave each time
            juce::AudioBuffer<float> audio(channels, 41 * 20 * kBypassBlock);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < audio.getNumSamples(); ++i)
                    audio.setSample(ch, i, 0.5f * std::sin(static_cast<float>(i) * 55 * 6.2831853f / 48000));
            juce::MidiBuffer midi;
            for (int start = 0; start < audio.getNumSamples(); start += kBypassBlock) {
                juce::AudioBuffer<float> block(audio.getArrayOfWritePointers(), channels, start, kBypassBlock);
                if (start / kBypassBlock / 41 % 2 == 1)
                    processor.processBlockBypassed(block, midi);
                else
                    processor.processBlock(block, midi);
            }
            float largestStep = 0;
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 4800; i < audio.getNumSamples(); ++i)
                    largestStep = std::max(largestStep, std::abs(audio.getSample(ch, i) - audio.getSample(ch, i - 1)));
            MESSAGE("largest step between two samples: " << largestStep);
            CHECK(largestStep < 0.012f);  // the limited note itself moves by up to about 0.007
        }
}

// ---- window size ----

namespace {
int widthOfNewWindow(OsLimiterProcessor& processor) {
    return std::unique_ptr<juce::AudioProcessorEditor>(processor.createEditorIfNeeded())->getWidth();
}
}  // namespace

TEST_CASE("the window size is saved with the session") {
    OsLimiterProcessor saved;
    const auto normal = saveState(saved);
    {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(saved.createEditorIfNeeded());
        editor->setSize(784, 416);
        loadState(saved, normal);  // an open window keeps its size
    }
    OsLimiterProcessor loaded;
    loadState(loaded, saveState(saved));
    CHECK(widthOfNewWindow(loaded) == 784);
    CHECK_FALSE(loaded.apvts.copyState().hasProperty("window_scale"));

    loadState(loaded, stateFrom(loaded.apvts.copyState()));  // an older session has no size
    CHECK(loaded.windowScale.get() == 1.f);

    auto damaged = loaded.apvts.copyState();
    for (const char* scale : {"nan", "inf", "-3", "1e9", "big"}) {
        damaged.setProperty("window_scale", scale, nullptr);
        loadState(loaded, stateFrom(damaged));
        CAPTURE(scale);
        CHECK(loaded.windowScale.get() >= ui::WindowScale::kSmallest);
        CHECK(loaded.windowScale.get() <= ui::WindowScale::kLargest);
    }
}

TEST_CASE("a window that doesn't fit the screen is reduced, but the size it had is kept") {
    using ui::WindowScale;
    const juce::Rectangle<int> laptop(0, 25, 1440, 875), large(0, 25, 2560, 1415);
    CHECK(WindowScale::fitted(1.f, 980, 520, laptop) == 1.f);
    CHECK(WindowScale::fitted(2.f, 980, 520, laptop) * 980 <= 1440);
    CHECK(WindowScale::fitted(2.f, 980, 520, large) == 2.f);
    CHECK(WindowScale::fitted(2.f, 520, 980, laptop) * 980 <= 875);
    CHECK(WindowScale::fitted(1.f, 980, 520, {0, 0, 640, 480}) == WindowScale::kSmallest);

    OsLimiterProcessor processor;
    processor.windowScale.set(2.f);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorIfNeeded());
    CHECK(processor.windowScale.get() == 2.f);
    editor->setSize(editor->getWidth() - 1, editor->getHeight());  // as DAWs do, to keep the shape in whole pixels
    CHECK(processor.windowScale.get() == 2.f);
    editor->setSize(1225, 650);  // a real change
    CHECK(processor.windowScale.get() == doctest::Approx(1.25f));
}

// ---- the window ----

// One frame of the window, with a 90 Hz tone that swells and fades twice a second.
struct WindowFixture {
    OsLimiterProcessor processor;
    std::unique_ptr<OsLimiterEditor> editor;
    float level = 1;
    int time = 0;

    WindowFixture() {
        processor.prepareToPlay(48000, kFrame);
        editor = std::make_unique<OsLimiterEditor>(processor);
    }
    void operator()() {
        juce::AudioBuffer<float> block(2, kFrame);
        juce::MidiBuffer midi;
        for (int i = 0; i < kFrame; ++i, ++time) {
            const double seconds = time / 48000.0, turn = juce::MathConstants<double>::twoPi * seconds;
            const auto sample = static_cast<float>(1.2 * level * std::abs(std::sin(turn)) * std::sin(90 * turn));
            block.setSample(0, i, sample);
            block.setSample(1, i, 0.7f * sample);
        }
        processor.processBlock(block, midi);
        editor->tick();
    }
    static constexpr int kFrame = 800;
};

TEST_CASE("the window redraws nothing while nothing moves") {
    WindowFixture window;
    const auto music = drawing::measure(*window.editor, 120, [&] { window(); });
    MESSAGE(music.msPerFrame << " ms per frame with a tone");
    CHECK(music.redrawnFrames == 120);
    window.level = 0;
    for (int i = 0; i < 1200; ++i)  // until the meters have fallen and the history is empty
        window();
    const auto silence = drawing::measure(*window.editor, 120, [&] { window(); });
    MESSAGE(silence.msPerFrame << " ms per frame in silence");
    CHECK(silence.redrawnFrames == 0);
}

TEST_CASE("kept pictures of the window's parts look the same as new ones") {
    for (const float scale : {1.f, 1.25f, 2.f}) {
        CAPTURE(scale);
        WindowFixture window;
        auto& editor = *window.editor;
        editor.setSize(OsLimiterEditor::kW, OsLimiterEditor::kH);  // whatever the screen has room for
        const auto picture = [&] {
            return drawing::picture(editor, scale);
        };
        for (int i = 0; i < 90; ++i) {
            window();
            if (i == 40)
                set(window.processor, "character", 80);
            picture();
        }
        const auto kept = picture();
        drawing::repaintAll(editor);
        const auto whole = picture();
        const auto old = drawing::compare(kept, whole, drawing::kSoftEdge);
        drawing::forgetPictures(editor);
        const auto look = drawing::compare(whole, picture(), drawing::kLook, drawing::kReach);
        MESSAGE(scale << "x: old content " << old.text().toStdString() << "; look " << look.text().toStdString());
        CHECK(old.pixels == 0);
        CHECK(look.pixels == 0);
    }
}

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    return doctest::Context(argc, argv).run();
}
