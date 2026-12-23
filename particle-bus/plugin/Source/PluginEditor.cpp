#include "PluginEditor.h"

#include <algorithm>

namespace {

const juce::Colour kPlate(0xff1c1f23), kWell(0xff0a0b0c), kLine(0xff343a41);
const juce::Colour kText(0xffd3d7dc), kDim(0xffa3acb5), kAccent(0xff6fe3c6);

const std::vector<std::string> kMain{
    "input", "low_eq", "mid_eq", "high_eq", "amount", "limiter_drive", "ceiling", "limiter_character", "output"};
const std::vector<std::string> kSwitchIds{"limiter", "match_loudness", "detect_centre"};

constexpr int kWidth = 900, kHeight = 640, kMargin = 16;
constexpr int kTuningRow = 28, kTuningColumns = 2;

bool isListed(const std::vector<std::string>& list, const std::string& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

juce::String oneDecimal(float value) {
    return value <= -99 ? juce::String("-") : juce::String(value, 1);
}

}  // namespace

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
    presets_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
    presets_.onChange = [this] {
        processor_.setCurrentProgram(presets_.getSelectedId() - 1);
    };
    addAndMakeVisible(presets_);

    addSwitch("limiter", "Limiter");
    addSwitch("match_loudness", "Match loudness to input");
    addSwitch("detect_centre", "Compress from centre only");
    restartLoudness_.onClick = [this] {
        processor_.meters.restartIntegrated = true;
        heldTruePeakDb_ = -100;
    };
    addAndMakeVisible(restartLoudness_);

    for (const auto& id : kMain)
        addControl(id, juce::Slider::RotaryHorizontalVerticalDrag, *this, mainControls_);
    pbus::Settings names;
    pbus::visitSettings(names, [this](const std::string& id, double&, double, double) {
        if (!isListed(kMain, id) && !isListed(kSwitchIds, id))
            addControl(id, juce::Slider::LinearHorizontal, tuningList_, tuningControls_);
    });

    readouts_.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));
    readouts_.setColour(juce::Label::backgroundColourId, kWell);
    readouts_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(readouts_);

    tuningTitle_.setText("Tuning: every value a preset sets", juce::dontSendNotification);
    tuningTitle_.setColour(juce::Label::textColourId, kDim);
    addAndMakeVisible(tuningTitle_);
    tuningView_.setViewedComponent(&tuningList_, false);
    tuningView_.setScrollBarsShown(true, false);
    addAndMakeVisible(tuningView_);

    timerCallback();
    startTimerHz(12);
    setSize(kWidth, kHeight);
}

ParticleBusEditor::~ParticleBusEditor() {
    setLookAndFeel(nullptr);
}

void ParticleBusEditor::addControl(const std::string& id, juce::Slider::SliderStyle style, juce::Component& parent,
                                   std::vector<std::unique_ptr<Control>>& list) {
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
    list.push_back(std::move(control));
}

void ParticleBusEditor::addSwitch(const std::string& id, const juce::String& text) {
    auto item = std::make_unique<Switch>();
    item->button.setButtonText(text);
    item->attachment = std::make_unique<Parameters::ButtonAttachment>(processor_.parameters, id, item->button);
    addAndMakeVisible(item->button);
    switches_.push_back(std::move(item));
}

juce::String ParticleBusEditor::readoutText() {
    auto& meters = processor_.meters;
    const auto settings = processor_.settings();
    const float input = meters.inputDb.take();
    const juce::String verdict = input <= -60                        ? ""
                                 : input < settings.targetPeakLowDb  ? "  below target"
                                 : input > settings.targetPeakHighDb ? "  above target"
                                                                     : "  on target";
    heldTruePeakDb_ = std::max(heldTruePeakDb_, meters.outputTruePeakDb.take());
    juce::String text;
    text << "Input peak " << oneDecimal(input) << " dBFS   target " << juce::String(settings.targetPeakLowDb, 0)
         << " to " << juce::String(settings.targetPeakHighDb, 0) << verdict << "\n";
    text << "Reduction   low " << oneDecimal(meters.bandReductionDb[0].take()) << "   mid "
         << oneDecimal(meters.bandReductionDb[1].take()) << "   high " << oneDecimal(meters.bandReductionDb[2].take())
         << "   limiter " << oneDecimal(meters.limiterDb.take()) << "   true-peak stage "
         << oneDecimal(meters.truePeakStageDb.take()) << " dB\n";
    text << "Output   short " << oneDecimal(meters.shortTermLufs) << "   integrated "
         << oneDecimal(meters.integratedLufs) << " LUFS   highest true peak " << oneDecimal(heldTruePeakDb_)
         << " dBTP\n";
    const float difference = meters.loudnessDifferenceDb;
    text << "Without matching, the output is " << juce::String(std::abs(difference), 1) << " dB "
         << (difference < 0 ? "quieter" : "louder") << " than the input";
    return text;
}

void ParticleBusEditor::timerCallback() {
    readouts_.setText(readoutText(), juce::dontSendNotification);
    presets_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
}

void ParticleBusEditor::paint(juce::Graphics& g) {
    g.fillAll(kPlate);
    g.setColour(kText);
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("os.particle-bus", kMargin, kMargin, 200, 28, juce::Justification::centredLeft);
}

void ParticleBusEditor::resized() {
    auto area = getLocalBounds().reduced(kMargin);

    auto header = area.removeFromTop(28);
    header.removeFromLeft(190);
    presets_.setBounds(header.removeFromLeft(130));
    header.removeFromLeft(12);
    switches_[0]->button.setBounds(header.removeFromLeft(80));
    switches_[1]->button.setBounds(header.removeFromLeft(185));
    switches_[2]->button.setBounds(header.removeFromLeft(200));

    area.removeFromTop(14);
    auto knobs = area.removeFromTop(130);
    const int knobWidth = knobs.getWidth() / static_cast<int>(mainControls_.size());
    for (auto& control : mainControls_) {
        auto cell = knobs.removeFromLeft(knobWidth);
        control->name.setBounds(cell.removeFromTop(22));
        control->slider.setBounds(cell);
    }

    area.removeFromTop(10);
    auto readoutArea = area.removeFromTop(92);
    restartLoudness_.setBounds(readoutArea.removeFromRight(110).withSizeKeepingCentre(100, 30));
    readouts_.setBounds(readoutArea);

    area.removeFromTop(10);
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
