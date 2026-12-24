#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "audio/BypassFade.h"
#include "osl/Meters.h"
#include "pbus/ParticleBus.h"
#include "ui/ABCompare.h"
#include "ui/WindowScale.h"

// The engine as a plugin. Every setting is a host parameter with the name it has in pbus::visitSettings, and all
// of them can change while audio runs.
class ParticleBusProcessor : public juce::AudioProcessor {
public:
    ParticleBusProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;  // delayed by the latency
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "os.particle-bus"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }

    // The host's programs are the factory presets. Loading one leaves Input, Output and loudness match alone.
    int getNumPrograms() override { return static_cast<int>(presets_.size()); }
    int getCurrentProgram() override { return currentPreset_; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    pbus::Settings settings() const;

    // For the editor. The audio thread raises a peak, the editor takes it and starts again from the floor.
    class Peak {
    public:
        explicit Peak(float floor) : value_(floor), floor_(floor) {}
        void raise(double x) {
            const auto wanted = static_cast<float>(x);
            float current = value_.load(std::memory_order_relaxed);
            while (wanted > current && !value_.compare_exchange_weak(current, wanted)) {
            }
        }
        float take() { return value_.exchange(floor_); }

    private:
        std::atomic<float> value_;
        float floor_;
    };
    struct Meters {
        Peak inputDb{-100};  // after Input: compare with the target
        Peak bandReductionDb[pbus::kBands]{Peak(0), Peak(0), Peak(0)};
        Peak bandLevelDb[pbus::kBands]{Peak(-100), Peak(-100), Peak(-100)};
        Peak limiterDb{0}, truePeakStageDb{0};
        Peak outputTruePeakDb{-100};
        std::atomic<float> shortTermLufs{-100}, integratedLufs{-100}, loudnessDifferenceDb{0};
        std::atomic<bool> restartIntegrated{false};
    };
    Meters meters;

    juce::AudioProcessorValueTreeState parameters;
    ABCompare abCompare{parameters};
    ui::WindowScale windowScale;

    bool isPresetModified() const;  // the values differ from the current preset's
    double sampleRate() const { return getSampleRate() > 0 ? getSampleRate() : 48000; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void applyChangedSettings();
    void meterOutput(const float* left, const float* right, int frames);

    const std::vector<pbus::Preset> presets_ = pbus::factoryPresets();
    int currentPreset_ = 0;
    std::vector<std::atomic<float>*> parameterValues_;  // in the order of visitSettings
    std::vector<float> appliedValues_;                  // what the engine has
    pbus::Settings liveSettings_;
    pbus::ParticleBus engine_;
    osl::DelayLine bypassDelay_;        // the input, as late as the engine's output
    juce::AudioBuffer<float> unheard_;  // what the engine makes while bypassed
    BypassFade bypassFade_;
    juce::AudioBuffer<float> bypassedStart_;  // the input, delayed, while it fades out
    osl::LoudnessMeter loudness_;
    osl::TruePeakMeter truePeak_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParticleBusProcessor)
};
