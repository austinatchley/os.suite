#include "PluginProcessor.h"

#include <set>

#include "PluginEditor.h"

namespace {

const std::set<std::string> kSwitches{"amount_on", "limiter", "match_loudness", "detect_centre"};
const std::set<std::string> kKeptWhenLoadingPresets{"input", "output", "match_loudness"};

// "low_peak_threshold" -> "Low peak threshold"
juce::String displayName(const std::string& id) {
    const juce::String words = juce::String(id).replaceCharacter('_', ' ').replace("eq", "EQ").replace("rms", "RMS");
    return words.substring(0, 1).toUpperCase() + words.substring(1);
}

bool endsWith(const std::string& id, const char* ending) {
    return juce::String(id).endsWith(ending);
}

bool isTime(const std::string& id) {
    return endsWith(id, "_attack") || endsWith(id, "_release") || endsWith(id, "_rms");
}

juce::String unitOf(const std::string& id) {
    if (isTime(id))
        return "ms";
    if (endsWith(id, "_crossover"))
        return "Hz";
    if (id == "amount" || id == "limiter_character")
        return "%";
    if (endsWith(id, "ratio") || endsWith(id, "_mix") || endsWith(id, "_saturation") || endsWith(id, "_link"))
        return {};
    return "dB";
}

// As few decimals as the value needs, signed where it is a gain
juce::String valueText(float x, const juce::String& unit) {
    const float size = std::abs(x);
    if (unit == "%" || unit == "Hz" || (unit == "ms" && size >= 10))
        return juce::String(juce::roundToInt(x));
    return juce::String(x, unit.isEmpty() ? 2 : 1);
}

juce::NormalisableRange<float> rangeOf(const std::string& id, double lowest, double highest) {
    juce::NormalisableRange<float> range(static_cast<float>(lowest), static_cast<float>(highest));
    if (isTime(id) || unitOf(id) == "Hz")
        range.setSkewForCentre(static_cast<float>(std::sqrt(std::max(lowest, 1.0) * highest)));
    return range;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout MasterBusProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    mbus::Settings defaults = mbus::masterPreset();
    mbus::visitSettings(defaults, [&](const std::string& id, double value, double lowest, double highest) {
        const juce::ParameterID parameterId{id, 1};
        if (kSwitches.count(id) > 0) {
            layout.add(std::make_unique<juce::AudioParameterBool>(parameterId, displayName(id), value > 0.5));
            return;
        }
        const juce::String unit = unitOf(id);
        const auto attributes = juce::AudioParameterFloatAttributes().withLabel(unit).withStringFromValueFunction(
            [unit](float x, int) { return valueText(x, unit); });
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            parameterId, displayName(id), rangeOf(id, lowest, highest), static_cast<float>(value), attributes));
    });
    return layout;
}

MasterBusProcessor::MasterBusProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      // The saved-state tag, from before the rename: changing it would stop os.particle-bus sessions loading.
      parameters(*this, nullptr, "ParticleBus", createLayout()) {
    mbus::visitSettings(liveSettings_, [this](const std::string& id, double&, double, double) {
        parameterValues_.push_back(parameters.getRawParameterValue(id));
    });
    appliedValues_.resize(parameterValues_.size());
}

bool MasterBusProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    const auto out = layout.getMainOutputChannelSet();
    const bool supported = out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    return supported && out == layout.getMainInputChannelSet();
}

mbus::Settings MasterBusProcessor::settings() const {
    mbus::Settings result;
    mbus::visitSettings(result, [this](const std::string& id, double& value, double, double) {
        value = static_cast<double>(parameters.getRawParameterValue(id)->load());
    });
    return result;
}

void MasterBusProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    for (size_t i = 0; i < parameterValues_.size(); ++i)
        appliedValues_[i] = parameterValues_[i]->load();
    engine_.prepare(sampleRate, samplesPerBlock, settings());
    bypassDelay_.prepare(engine_.latency());
    unheard_.setSize(2, std::max(1, samplesPerBlock));
    bypassFade_.prepare(sampleRate);
    bypassedStart_.setSize(2, bypassFade_.length());
    setLatencySamples(engine_.latency());
    loudness_.prepare(sampleRate);
    truePeak_.prepare(sampleRate);
}

// ---- audio thread ----

void MasterBusProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0)
        return;
    applyChangedSettings();
    const int frames = buffer.getNumSamples();
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : left;
    bypassFade_.setBypassed(false);
    const int fading = std::min(frames, bypassFade_.remaining());
    for (int i = 0; i < frames; ++i) {
        double keptLeft = static_cast<double>(left[i]);
        double keptRight = static_cast<double>(right[i]);
        bypassDelay_.process(keptLeft, keptRight);  // bypass starts from this audio
        if (i < fading) {
            bypassedStart_.setSample(0, i, static_cast<float>(keptLeft));
            bypassedStart_.setSample(1, i, static_cast<float>(keptRight));
        }
    }
    engine_.process(left, right, frames);
    for (int i = 0; i < fading; ++i) {
        const double share = bypassFade_.next();
        const float processedLeft = left[i], processedRight = right[i];
        left[i] = BypassFade::blend(processedLeft, bypassedStart_.getSample(0, i), share);
        right[i] = BypassFade::blend(processedRight, bypassedStart_.getSample(1, i), share);
    }

    meters.inputDb.raise(engine_.inputPeakDb());
    for (int band = 0; band < mbus::kBands; ++band)
        meters.bandReductionDb[band].raise(engine_.bandReductionDb(band));
    for (int band = 0; band < mbus::kBands; ++band)
        meters.bandLevelDb[band].raise(engine_.bandLevelDb(band));
    meters.limiterDb.raise(engine_.limiterReductionDb());
    meters.truePeakStageDb.raise(engine_.truePeakReductionDb());
    meters.loudnessDifferenceDb.store(static_cast<float>(engine_.loudnessDifferenceDb()));
    engine_.resetMeters();
    meterOutput(left, right, frames);
}

// Returns the input as late as the host was told. The engine keeps running unheard: when bypass ends, it carries on from
// this audio, not from what it held when bypass began. Switching fades between the two.
void MasterBusProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0)
        return;
    applyChangedSettings();
    bypassFade_.setBypassed(true);
    const bool stereo = buffer.getNumChannels() > 1;
    for (int start = 0; start < buffer.getNumSamples(); start += unheard_.getNumSamples()) {
        const int frames = std::min(unheard_.getNumSamples(), buffer.getNumSamples() - start);
        float* left = buffer.getWritePointer(0, start);
        float* right = stereo ? buffer.getWritePointer(1, start) : left;
        unheard_.copyFrom(0, 0, left, frames);
        unheard_.copyFrom(1, 0, right, frames);
        engine_.process(unheard_.getWritePointer(0), unheard_.getWritePointer(1), frames);
        const int fading = std::min(frames, bypassFade_.remaining());
        for (int i = 0; i < frames; ++i) {
            double delayedLeft = static_cast<double>(left[i]);
            double delayedRight = static_cast<double>(right[i]);
            bypassDelay_.process(delayedLeft, delayedRight);
            left[i] = static_cast<float>(delayedLeft);
            right[i] = static_cast<float>(delayedRight);
            if (i < fading) {
                const double share = bypassFade_.next();
                left[i] = BypassFade::blend(unheard_.getSample(0, i), static_cast<float>(delayedLeft), share);
                right[i] = BypassFade::blend(unheard_.getSample(1, i), static_cast<float>(delayedRight), share);
            }
        }
    }
    engine_.resetMeters();
}

void MasterBusProcessor::applyChangedSettings() {
    bool changed = false;
    for (size_t i = 0; i < parameterValues_.size(); ++i) {
        const float value = parameterValues_[i]->load(std::memory_order_relaxed);
        changed = changed || !juce::exactlyEqual(value, appliedValues_[i]);
        appliedValues_[i] = value;
    }
    if (!changed)
        return;
    mbus::assignSettings(liveSettings_, appliedValues_.data());
    engine_.configure(liveSettings_);
}

void MasterBusProcessor::meterOutput(const float* left, const float* right, int frames) {
    if (meters.restartIntegrated.exchange(false))
        loudness_.resetIntegrated();
    truePeak_.resetHold();
    for (int i = 0; i < frames; ++i) {
        loudness_.push(static_cast<double>(left[i]), static_cast<double>(right[i]));
        truePeak_.push(static_cast<double>(left[i]), static_cast<double>(right[i]));
    }
    meters.outputTruePeakDb.raise(truePeak_.heldDb());
    meters.shortTermLufs.store(static_cast<float>(loudness_.shortTerm()));
    meters.integratedLufs.store(static_cast<float>(loudness_.integrated()));
}

// ---- presets and state ----

const juce::String MasterBusProcessor::getProgramName(int index) {
    return juce::isPositiveAndBelow(index, getNumPrograms()) ? presets_[static_cast<size_t>(index)].name : "";
}

void MasterBusProcessor::setCurrentProgram(int index) {
    if (!juce::isPositiveAndBelow(index, getNumPrograms()))
        return;
    currentPreset_ = index;
    mbus::Settings wanted = presets_[static_cast<size_t>(index)].settings;
    mbus::visitSettings(wanted, [this](const std::string& id, double value, double, double) {
        if (kKeptWhenLoadingPresets.count(id) > 0)
            return;
        auto* parameter = parameters.getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(value)));
    });
}

bool MasterBusProcessor::isPresetModified() const {
    bool modified = false;
    mbus::Settings wanted = presets_[static_cast<size_t>(currentPreset_)].settings;
    mbus::visitSettings(wanted, [&](const std::string& id, double value, double lowest, double highest) {
        const double current = static_cast<double>(parameters.getRawParameterValue(id)->load());
        if (kKeptWhenLoadingPresets.count(id) == 0 && std::abs(current - value) > 1e-4 * (highest - lowest))
            modified = true;
    });
    return modified;
}

void MasterBusProcessor::getStateInformation(juce::MemoryBlock& destination) {
    const auto live = parameters.copyState();
    auto state = live.createCopy();
    state.setProperty("preset", currentPreset_, nullptr);
    state.appendChild(abCompare.toTree(live), nullptr);
    windowScale.save(state);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void MasterBusProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(parameters.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml(*xml);
    const auto slots = state.getChildWithName("AB");  // missing in older projects: clears both slots
    abCompare.fromTree(slots);
    state.removeChild(slots, nullptr);
    currentPreset_ = juce::jlimit(0, getNumPrograms() - 1, static_cast<int>(state.getProperty("preset", 0)));
    if (getActiveEditor() == nullptr)  // an open window keeps its size
        windowScale.load(state);
    parameters.replaceState(state);
    // JUCE keeps whatever a host sent for a switch (0.8 is "on") and sees no change when "on" is loaded over it
    for (const auto& id : kSwitches) {
        const bool on = parameters.getRawParameterValue(id)->load() > 0.5f;
        parameters.getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f);
    }
}

juce::AudioProcessorEditor* MasterBusProcessor::createEditor() {
    return new MasterBusEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new MasterBusProcessor();
}
