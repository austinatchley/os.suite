#include "PluginEditor.h"

#include <algorithm>

namespace {

const juce::Colour kPlate(0xff1c1f23), kWell(0xff0a0b0c), kLine(0xff343a41);
const juce::Colour kText(0xffd3d7dc), kDim(0xffa3acb5), kAccent(0xff6fe3c6), kWarning(0xffff7a66);

// The controls in the panel; every other setting goes to the tuning list.
const std::vector<std::string> kMain{
    "input", "low_eq", "mid_eq", "high_eq", "amount", "limiter_drive", "ceiling", "limiter_character", "output"};
const std::vector<std::string> kSwitchIds{"limiter", "match_loudness", "detect_centre"};
constexpr const char* kBandTitles[pbus::kBands] = {"Low", "Mid", "High"};
enum SwitchIndex { kLimiterSwitch, kMatchSwitch, kCentreSwitch };

constexpr int kWidth = 960, kHeight = 700, kMargin = 16;
constexpr int kPanelHeight = 340, kTuningRow = 28, kTuningColumns = 2;
constexpr int kTimerHz = 24;
constexpr float kFallPerFrameDb = 20.0f / kTimerHz;

bool isListed(const std::vector<std::string>& list, const std::string& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

juce::String oneDecimal(float value) {
    return value <= -99 ? juce::String("-") : juce::String(value, 1);
}

}  // namespace

// ---- MeterBar ----

void MeterBar::push(float db) {
    shownDb_ = std::max(db, shownDb_ - kFallPerFrameDb);
    heldDb_ = std::max(heldDb_, db);
    repaint();
}

void MeterBar::setTarget(float lowDb, float highDb) {
    targetLowDb_ = std::min(lowDb, highDb);
    targetHighDb_ = std::max(lowDb, highDb);
}

juce::Rectangle<float> MeterBar::between(float fromDb, float toDb) const {
    const auto area = getLocalBounds().toFloat();
    const auto position = [this](float db) {
        return juce::jlimit(0.0f, 1.0f, (db - lowestDb_) / (highestDb_ - lowestDb_));
    };
    const float from = position(fromDb);
    const float to = position(toDb);
    if (direction_ == Direction::left)
        return {area.getRight() - to * area.getWidth(), area.getY(), (to - from) * area.getWidth(), area.getHeight()};
    const float top = direction_ == Direction::up ? 1 - to : from;
    return {area.getX(), area.getY() + top * area.getHeight(), area.getWidth(), (to - from) * area.getHeight()};
}

void MeterBar::paint(juce::Graphics& g) {
    g.fillAll(kWell);
    const bool level = direction_ == Direction::up;
    g.setColour(level && overIsFault_ && shownDb_ > 0 ? kWarning : kAccent.withAlpha(0.75f));
    g.fillRect(between(lowestDb_, shownDb_).reduced(level ? 4.0f : 2.0f, level ? 0.0f : 2.0f));
    if (targetHighDb_ > targetLowDb_) {
        g.setColour(kText);
        g.drawRoundedRectangle(between(targetLowDb_, targetHighDb_).reduced(0.75f), 3.0f, 1.5f);
    }
    g.setColour(kLine);
    g.drawRect(getLocalBounds());
}

// ---- the editor ----

ParticleBusEditor::Look::Look() {
    setColour(juce::Slider::rotarySliderFillColourId, kAccent);
    setColour(juce::Slider::rotarySliderOutlineColourId, kLine);
    setColour(juce::Slider::trackColourId, kAccent);
    setColour(juce::Slider::backgroundColourId, kLine);
    setColour(juce::Slider::thumbColourId, kText);
    setColour(juce::Slider::textBoxTextColourId, kText);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, kText);
    setColour(juce::ToggleButton::textColourId, kText);
    setColour(juce::ToggleButton::tickColourId, kAccent);
    setColour(juce::ComboBox::backgroundColourId, kWell);
    setColour(juce::ComboBox::outlineColourId, kLine);
    setColour(juce::TextButton::buttonColourId, kWell);
    setColour(juce::ScrollBar::thumbColourId, kLine.brighter(0.3f));
    setColour(juce::PopupMenu::backgroundColourId, kPlate);
}

ParticleBusEditor::ParticleBusEditor(ParticleBusProcessor& owner) : AudioProcessorEditor(owner), processor_(owner) {
    setLookAndFeel(&look_);

    for (int i = 0; i < processor_.getNumPrograms(); ++i)
        presets_.addItem(processor_.getProgramName(i), i + 1);
    presets_.onChange = [this] {
        processor_.setCurrentProgram(presets_.getSelectedId() - 1);
    };
    addAndMakeVisible(presets_);
    addSwitch("limiter", "On");
    addSwitch("match_loudness", "Match loudness to input");
    addSwitch("detect_centre", "Compress from centre only");
    restartLoudness_.onClick = [this] {
        processor_.meters.restartIntegrated = true;
        for (auto* meter : {&inputMeter_, &limiterMeter_, &outputMeter_})
            meter->restartHold();
        for (auto& meter : bandMeters_)
            meter.restartHold();
    };
    addAndMakeVisible(restartLoudness_);

    for (const auto& id : kMain)
        mainControls_[id] = makeControl(id, juce::Slider::RotaryHorizontalVerticalDrag, *this);
    main("low_eq").name.setText("Low", juce::dontSendNotification);
    main("mid_eq").name.setText("Mid", juce::dontSendNotification);
    main("high_eq").name.setText("High", juce::dontSendNotification);
    main("limiter_drive").name.setText("Drive", juce::dontSendNotification);
    main("limiter_character").name.setText("Character", juce::dontSendNotification);
    main("amount").name.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    main("amount").slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 100, 28);
    pbus::Settings names;
    pbus::visitSettings(names, [this](const std::string& id, double&, double, double) {
        if (!isListed(kMain, id) && !isListed(kSwitchIds, id))
            tuningControls_.push_back(makeControl(id, juce::Slider::LinearHorizontal, tuningList_));
    });

    for (auto* meter : {&inputMeter_, &limiterMeter_, &outputMeter_})
        addAndMakeVisible(meter);
    for (int band = 0; band < pbus::kBands; ++band) {
        addAndMakeVisible(bandMeters_[band]);
        addText(bandTexts_[band], 14, juce::Justification::centredLeft, kText);
    }
    for (auto* label : {&inputText_, &limiterText_, &outputText_})
        addText(*label, 14, juce::Justification::centred, kText);
    addText(statusText_, 14, juce::Justification::centredLeft, kText);
    addText(tuningTitle_, 14, juce::Justification::centredLeft, kDim);
    tuningTitle_.setText("Tuning: the values a preset sets", juce::dontSendNotification);
    tuningView_.setViewedComponent(&tuningList_, false);
    tuningView_.setScrollBarsShown(true, false);
    addAndMakeVisible(tuningView_);

    timerCallback();
    startTimerHz(kTimerHz);
    setSize(kWidth, kHeight);
}

ParticleBusEditor::~ParticleBusEditor() {
    setLookAndFeel(nullptr);
}

ParticleBusEditor::Control& ParticleBusEditor::main(const std::string& id) {
    return *mainControls_.at(id);
}

std::unique_ptr<ParticleBusEditor::Control> ParticleBusEditor::makeControl(const std::string& id,
                                                                           juce::Slider::SliderStyle style,
                                                                           juce::Component& parent) {
    auto control = std::make_unique<Control>();
    const auto* parameter = processor_.parameters.getParameter(id);
    const bool rotary = style != juce::Slider::LinearHorizontal;
    control->name.setText(parameter->getName(64), juce::dontSendNotification);
    control->name.setJustificationType(rotary ? juce::Justification::centred : juce::Justification::centredLeft);
    control->slider.setSliderStyle(style);
    control->slider.setTextBoxStyle(rotary ? juce::Slider::TextBoxBelow : juce::Slider::TextBoxRight, false, 78, 20);
    control->attachment = std::make_unique<Parameters::SliderAttachment>(processor_.parameters, id, control->slider);
    const auto unit = parameter->getLabel();
    control->slider.setTextValueSuffix(unit.isEmpty() ? unit : " " + unit);
    control->slider.setTitle(parameter->getName(64));
    parent.addAndMakeVisible(control->name);
    parent.addAndMakeVisible(control->slider);
    return control;
}

void ParticleBusEditor::addSwitch(const std::string& id, const juce::String& text) {
    auto item = std::make_unique<Switch>();
    item->button.setButtonText(text);
    item->attachment = std::make_unique<Parameters::ButtonAttachment>(processor_.parameters, id, item->button);
    addAndMakeVisible(item->button);
    switches_.push_back(std::move(item));
}

void ParticleBusEditor::addText(juce::Label& label, float height, juce::Justification justification,
                                juce::Colour colour) {
    label.setFont(juce::FontOptions(height));
    label.setJustificationType(justification);
    label.setColour(juce::Label::textColourId, colour);
    addAndMakeVisible(label);
}

void ParticleBusEditor::timerCallback() {
    presets_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
    updateMeters();
}

void ParticleBusEditor::updateMeters() {
    auto& meters = processor_.meters;
    const auto show = [](juce::Label& label, const juce::String& text) {
        label.setText(text, juce::dontSendNotification);
    };
    const auto settings = processor_.settings();
    inputMeter_.setTarget(static_cast<float>(settings.targetPeakLowDb), static_cast<float>(settings.targetPeakHighDb));
    inputMeter_.push(meters.inputDb.take());
    show(inputText_, "peak " + oneDecimal(inputMeter_.heldDb()));

    for (int band = 0; band < pbus::kBands; ++band) {
        bandMeters_[band].push(meters.bandReductionDb[band].take());
        show(bandTexts_[band],
             juce::String(kBandTitles[band]) + "   most " + oneDecimal(bandMeters_[band].heldDb()) + " dB");
    }
    limiterMeter_.push(meters.limiterDb.take() + meters.truePeakStageDb.take());
    show(limiterText_, "most " + oneDecimal(limiterMeter_.heldDb()));
    outputMeter_.setOverIsFault(settings.limiterOn > 0.5);  // without the limiter, a float export keeps peaks above 0
    outputMeter_.push(meters.outputTruePeakDb.take());
    show(outputText_, juce::String("true peak ") + oneDecimal(outputMeter_.heldDb()));

    const float difference = meters.loudnessDifferenceDb;
    show(statusText_, "Loudness   short " + oneDecimal(meters.shortTermLufs) + "   integrated " +
                          oneDecimal(meters.integratedLufs) + " LUFS.   Unmatched, the output is " +
                          juce::String(std::abs(difference), 1) + " dB " + (difference < 0 ? "quieter" : "louder") +
                          " than the input.");
}

void ParticleBusEditor::paint(juce::Graphics& g) {
    g.fillAll(kPlate);
    g.setColour(kText);
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("os.particle-bus", kMargin, kMargin, 200, 28, juce::Justification::centredLeft);

    const char* const titles[] = {"Input", "EQ", "", "Gain reduction", "Limiter", "Output"};
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    for (size_t i = 0; i < sections_.size(); ++i) {
        g.setColour(kLine);
        g.drawRoundedRectangle(sections_[i].toFloat().reduced(0.5f), 6.0f, 1.0f);
        g.setColour(kDim);
        g.drawText(titles[i], sections_[i].withHeight(28).reduced(10, 0), juce::Justification::centredLeft);
    }
}

void ParticleBusEditor::resized() {
    auto area = getLocalBounds().reduced(kMargin);
    auto header = area.removeFromTop(28);
    header.removeFromLeft(190);
    presets_.setBounds(header.removeFromLeft(140));
    header.removeFromLeft(16);
    switches_[kMatchSwitch]->button.setBounds(header.removeFromLeft(190));
    switches_[kCentreSwitch]->button.setBounds(header.removeFromLeft(210));
    area.removeFromTop(12);
    layOutPanel(area.removeFromTop(kPanelHeight));
    area.removeFromTop(8);
    auto status = area.removeFromTop(30);
    restartLoudness_.setButtonText("Restart readings");
    restartLoudness_.setBounds(status.removeFromRight(130));
    statusText_.setBounds(status);
    area.removeFromTop(4);
    layOutTuning(area);
}

void ParticleBusEditor::layOutPanel(juce::Rectangle<int> area) {
    sections_.clear();
    const auto section = [&](int width) {
        sections_.push_back(area.removeFromLeft(width));
        area.removeFromLeft(8);
        return sections_.back().withTrimmedTop(30).reduced(8, 6);
    };
    const auto place = [](Control& control, juce::Rectangle<int> cell) {
        control.name.setBounds(cell.removeFromTop(20));
        control.slider.setBounds(cell);
    };
    const auto meterAndKnob = [&](juce::Rectangle<int> cell, juce::Label& text, MeterBar& meter, Control& knob) {
        place(knob, cell.removeFromBottom(100));
        text.setBounds(cell.removeFromTop(20));
        cell.removeFromBottom(6);
        meter.setBounds(cell.withSizeKeepingCentre(34, cell.getHeight()));
    };

    meterAndKnob(section(124), inputText_, inputMeter_, main("input"));

    auto eq = section(100);
    const int eqHeight = eq.getHeight() / 3;
    for (const char* id : {"high_eq", "mid_eq", "low_eq"})
        place(main(id), eq.removeFromTop(eqHeight));

    auto amount = section(218);
    place(main("amount"), amount.withSizeKeepingCentre(amount.getWidth(), 240));
    main("amount").name.setBounds(main("amount").name.getBounds().withHeight(24));

    auto reduction = section(158);
    const int bandHeight = reduction.getHeight() / pbus::kBands;
    for (int band : {2, 1, 0}) {
        auto cell = reduction.removeFromTop(bandHeight).withSizeKeepingCentre(reduction.getWidth(), 50);
        bandTexts_[band].setBounds(cell.removeFromTop(24));
        bandMeters_[band].setBounds(cell);
    }

    auto limiter = section(156);
    switches_[kLimiterSwitch]->button.setBounds(sections_.back().withHeight(28).removeFromRight(56));
    auto lower = limiter.removeFromBottom(100);
    place(main("ceiling"), lower.removeFromLeft(lower.getWidth() / 2));
    place(main("limiter_character"), lower);
    auto meterSide = limiter.removeFromLeft(limiter.getWidth() / 2);
    limiterText_.setBounds(meterSide.removeFromTop(20));
    limiterMeter_.setBounds(meterSide.withTrimmedBottom(6).withSizeKeepingCentre(34, meterSide.getHeight() - 6));
    place(main("limiter_drive"), limiter.withSizeKeepingCentre(limiter.getWidth(), 100));

    meterAndKnob(section(area.getWidth()), outputText_, outputMeter_, main("output"));
}

void ParticleBusEditor::layOutTuning(juce::Rectangle<int> area) {
    tuningTitle_.setBounds(area.removeFromTop(24));
    tuningView_.setBounds(area);
    const int rows = (static_cast<int>(tuningControls_.size()) + kTuningColumns - 1) / kTuningColumns;
    tuningList_.setSize(area.getWidth() - tuningView_.getScrollBarThickness(), rows * kTuningRow);
    const int columnWidth = tuningList_.getWidth() / kTuningColumns;
    for (size_t i = 0; i < tuningControls_.size(); ++i) {
        const int index = static_cast<int>(i);
        juce::Rectangle<int> cell(index / rows * columnWidth, index % rows * kTuningRow, columnWidth - 16, kTuningRow);
        tuningControls_[i]->name.setBounds(cell.removeFromLeft(150));
        tuningControls_[i]->slider.setBounds(cell);
    }
}
