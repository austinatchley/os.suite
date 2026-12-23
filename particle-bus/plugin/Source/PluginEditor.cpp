#include "PluginEditor.h"

namespace col = ui::col;

namespace {

constexpr int kWidth = 1172, kPanelHeight = 524, kMargin = 18, kGap = 12;
constexpr int kTop = 60, kBottom = 452;
constexpr float kDeepestDb = 12;  // the end of the compression meters
constexpr float kQuietDb = -50;   // below this there is nothing to judge

void paintSection(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name) {
    view::SharedParts parts;
    parts->panel.drawFrame(g, bounds.toFloat().expanded(3), 16, 4);
    ui::legend(g, name, bounds.toFloat().reduced(12, 8).removeFromTop(14), col::dim.brighter(0.25f),
               juce::Justification::left, 10);
}

juce::Rectangle<int> inside(juce::Rectangle<int> section) {
    return section.reduced(10).withTrimmedTop(20);
}

// The mark: a nucleus and one particle on its orbit.
void paintMark(juce::Graphics& g, juce::Rectangle<float> area) {
    view::drawDisplay(g, area);
    const auto centre = area.getCentre();
    juce::Path orbit;
    orbit.addEllipse(juce::Rectangle<float>(20, 9).withCentre(centre));
    orbit.applyTransform(juce::AffineTransform::rotation(-0.6f, centre.x, centre.y));
    g.setColour(col::accent);
    g.strokePath(orbit, juce::PathStrokeType(1.5f));
    g.fillEllipse(juce::Rectangle<float>(5, 5).withCentre(centre));
    g.fillEllipse(juce::Rectangle<float>(4, 4).withCentre(centre.translated(8.2f, -5.6f)));
}

// How bright a band's particles are. Music falls off towards the highs, so they count for more.
float levelShare(int band, float levelDb) {
    constexpr float kTiltDb[] = {0, 4, 18};
    return juce::jlimit(0.0f, 1.0f, juce::jmap(levelDb + kTiltDb[band], -46.0f, -10.0f, 0.0f, 1.0f));
}

}  // namespace

// ---- the panel ----

ParticleBusEditor::Body::Body(ParticleBusProcessor& owner)
    : processor(owner), abBar(owner.abCompare), amount(owner.parameters), tuning(owner.parameters) {
    auto& parameters = processor.parameters;
    for (int i = 0; i < static_cast<int>(presetKeys.size()); ++i) {
        auto& key = presetKeys[static_cast<size_t>(i)];
        key.setTooltip(i == 0
                           ? "For the whole mix. The limiter is off: export as 32-bit float and limit when mastering."
                           : "For the drum bus: glue with medium punch, and the limiter on.");
        key.onClick = [this, i] {
            processor.setCurrentProgram(i);
        };
        addAndMakeVisible(key);
    }
    addAndMakeVisible(abBar);

    input.attach(parameters, "input", 0, "Level into the plugin. Set it so the loudest part peaks inside the box.");
    high.attach(parameters, "high_eq", 0, "Air, above about 10 kHz. Comes before the character, so it also drives it.");
    mid.attach(parameters, "mid_eq", 0, "The body of the mix, around 1.2 kHz.");
    low.attach(parameters, "low_eq", 0, "Weight, below about 200 Hz.");
    drive.attach(parameters, "limiter_drive", 0, "Level into the limiter: louder, and more limiting.");
    ceiling.attach(parameters, "ceiling", -0.6, "Highest true peak the limiter lets through.");
    character.attach(parameters, "limiter_character", 50, "os.limiter's Character. Left: loud. Right: clean lows.");
    output.attach(parameters, "output", 0, "Level after everything. It only turns down, so the ceiling holds.");
    for (auto* knob : {&input, &high, &mid, &low})
        knob->slider.getProperties().set("bipolarFrom", 0.0);
    output.slider.getProperties().set("bipolarFrom", 0.0);
    for (auto* knob : {&input, &high, &mid, &low, &drive, &ceiling, &character, &output})
        addAndMakeVisible(knob);
    for (auto* knob : {&input, &high, &mid, &low, &drive, &ceiling, &output})
        knob->slider.setTextValueSuffix(" dB");
    character.slider.setTextValueSuffix(" %");
    addAndMakeVisible(amount);

    addKey(amountKey, "amount_on",
           "Switches the character stage in and out. With loudness matched it is a fair before and after.");
    addKey(matchKey, "match_loudness",
           "Turns the output down to the loudness of the input, so louder doesn't win by itself.\n"
           "Give it about 20 seconds of music. Switch it off before you export.");
    addKey(centreKey, "detect_centre",
           "The compressors listen to the centre of the mix only: wide sounds don't duck it.");
    addKey(limiterKey, "limiter", "os.limiter, as the last stage. Leave it off if you limit later, when mastering.");

    inputMeter.ticks = {0, -6, -12, -24, -36};
    inputMeter.setTooltip("Peak level after Input. The box is the target: it lights up when you are in it.");
    addAndMakeVisible(inputMeter);
    for (int band = 0; band < pbus::kBands; ++band) {
        auto meter = std::make_unique<view::TargetMeter>(view::TargetMeter::Shape::row, 0.0f, kDeepestDb, col::gr);
        meter->ticks = {0, 3, 6, 9, 12};
        meter->setTooltip("Compression in this band, in dB. If it misses its box, use the EQ or fix the mix.");
        addAndMakeVisible(*meter);
        reductionMeters.push_back(std::move(meter));
        reductionTraces.push_back(std::make_unique<view::ReductionTrace>(view::bandColour(band)));
        addAndMakeVisible(*reductionTraces.back());
    }
    limiterMeter.ticks = {0, 3, 6, 9, 12};
    limiterMeter.setTooltip("How much the limiter turns down, true-peak stage included.");
    outputMeter.ticks = {6, 0, -6, -12, -24, -36};
    outputMeter.setTooltip(
        "True peak of the output. Without the limiter, peaks above 0 are fine in a 32-bit float export.");
    addAndMakeVisible(limiterMeter);
    addAndMakeVisible(outputMeter);

    tuningKey.setTooltip("Shows every value the preset sets.");
    addAndMakeVisible(tuningKey);
    addChildComponent(tuning);
}

void ParticleBusEditor::Body::addKey(juce::TextButton& key, const char* id, const juce::String& tip) {
    key.setClickingTogglesState(true);
    key.setTooltip(tip);
    attachments.push_back(
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.parameters, id, key));
    addAndMakeVisible(key);
}

void ParticleBusEditor::Body::resized() {
    presetKeys[0].setBounds(kWidth / 2 - 134, 16, 130, 28);
    presetKeys[1].setBounds(kWidth / 2 + 4, 16, 130, 28);
    abBar.setBounds(kWidth - kMargin - 150, 16, 150, 28);

    juce::Rectangle<int> row(kMargin, kTop, kWidth - 2 * kMargin, kBottom - kTop);
    const auto section = [&row](int width) {
        const auto area = row.removeFromLeft(width);
        row.removeFromLeft(kGap);
        return area;
    };
    inputSection = section(132);
    toneSection = section(102);
    amountSection = section(370);
    reductionSection = section(166);
    limiterSection = section(150);
    outputSection = row;

    auto area = inside(inputSection);
    input.setBounds(area.removeFromBottom(122));
    area.removeFromBottom(34);  // the hint
    inputMeter.setBounds(area.withTrimmedTop(18).withSizeKeepingCentre(74, area.getHeight() - 18).translated(-9, 9));

    area = inside(toneSection);
    // Three knobs, the lowest on one line with those of the other sections
    const auto stack = [](juce::Rectangle<int> column, std::array<view::Knob*, 3> knobs) {
        constexpr int kHeight = 114;
        for (int i = 0; i < 3; ++i)
            knobs[static_cast<size_t>(i)]->setBounds(
                column.withHeight(kHeight).translated(0, i * (column.getHeight() - kHeight) / 2));
    };
    stack(area, {&high, &mid, &low});

    area = amountSection.reduced(10);
    auto keys = area.removeFromBottom(32);
    amountKey.setBounds(keys.removeFromLeft(keys.getWidth() / 2).withTrimmedRight(4));
    matchKey.setBounds(keys.withTrimmedLeft(4));
    amount.setBounds(area.withTrimmedBottom(10));

    area = inside(reductionSection);
    centreKey.setBounds(area.removeFromBottom(32));
    const int bandHeight = area.getHeight() / pbus::kBands;
    for (int band = pbus::kBands - 1; band >= 0; --band) {
        auto cell = area.removeFromTop(bandHeight).withTrimmedTop(20).expanded(2, 0);
        reductionMeters[static_cast<size_t>(band)]->setBounds(cell.removeFromTop(40));
        reductionTraces[static_cast<size_t>(band)]->setBounds(cell.removeFromTop(38).reduced(3, 0));
    }

    area = inside(limiterSection);
    limiterMeter.setBounds(area.removeFromRight(36).expanded(4, 0));
    area.removeFromRight(6);
    limiterKey.setBounds(limiterSection.withHeight(34).removeFromRight(58).reduced(7, 4));
    stack(area, {&drive, &ceiling, &character});

    area = inside(outputSection);
    outputMeter.setBounds(area.removeFromRight(36).expanded(4, 0));
    area.removeFromRight(8);
    output.setBounds(area.removeFromBottom(122));
    loudnessWell = area.withTrimmedBottom(14);

    footer = {kMargin, kBottom + 12, kWidth - 2 * kMargin, 44};
    tuningKey.setBounds(footer.withTrimmedRight(12).removeFromRight(100).withSizeKeepingCentre(100, 30));
    tuning.setBounds(kMargin, kPanelHeight, kWidth - 2 * kMargin, view::TuningTable::kHeight);
}

// The knobs and meters repaint themselves. Of the panel, only text that changed is drawn again.
void ParticleBusEditor::Body::repaintChangedText() {
    const auto check = [this](size_t item, const juce::String& text, juce::Rectangle<int> area) {
        if (shownText[item] == text)
            return;
        shownText[item] = text;
        repaint(area);
    };
    const auto one = [](float number) {
        return juce::String(number, 1) + " ";
    };
    check(0, one(inputPeakDb) + inputHint, inputSection);
    juce::String reductions;
    for (size_t band = 0; band < reductionPeakDb.size(); ++band)
        reductions << one(reductionPeakDb[band]) << (reductionMeters[band]->onTarget() ? "on " : "");
    check(1, reductions, reductionSection);
    check(2, one(shortTermLufs) + one(integratedLufs) + one(truePeakMaxDb) + one(loudnessDifferenceDb),
          loudnessWell.expanded(4));
    check(3, guide + juce::String(processor.getLatencySamples()), footer);
}

void ParticleBusEditor::Body::mouseDown(const juce::MouseEvent& event) {
    if (loudnessWell.contains(event.getPosition()) && onRestartReadings)
        onRestartReadings();
}

// The metal, the screws and the engraving: drawn once per window size.
void ParticleBusEditor::Body::paintSurfaces(juce::Graphics& g) const {
    view::SharedParts parts;
    parts->faceplate.draw(g, parts->faceplate.bounds().withHeight(2 * getHeight()), getLocalBounds().toFloat());
    g.setColour(juce::Colours::white.withAlpha(0.13f));  // the light on the plate's upper edge
    g.fillRect(0.0f, 0.0f, static_cast<float>(getWidth()), 1.0f);
    for (const int x : {10, getWidth() - 10})
        for (const int y : {10, getHeight() - 10})
            parts->screw.draw(g, parts->screw.bounds(), juce::Rectangle<int>(17, 17).withCentre({x, y}).toFloat());
    paintHeader(g);
    paintSection(g, inputSection, "Input");
    paintSection(g, toneSection, "Tone");
    paintSection(g, amountSection, "");
    paintSection(g, reductionSection, "Compression");
    paintSection(g, limiterSection, "Limiter");
    paintSection(g, outputSection, "Output");
    view::drawDisplay(g, footer.toFloat());
    view::drawDisplay(g, loudnessWell.toFloat());
    if (tuning.isVisible())
        paintSection(g, tuning.getBounds().withTrimmedBottom(kMargin), "");
}

void ParticleBusEditor::Body::paint(juce::Graphics& g) {
    const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int width = juce::roundToInt(pixels * static_cast<float>(getWidth()));
    const int height = juce::roundToInt(pixels * static_cast<float>(getHeight()));
    if (surfaces.getWidth() != width || surfaces.getHeight() != height) {
        surfaces = juce::Image(juce::Image::RGB, width, height, false);
        juce::Graphics plate(surfaces);
        plate.addTransform(juce::AffineTransform::scale(pixels));
        paintSurfaces(plate);
    }
    g.drawImage(surfaces, getLocalBounds().toFloat());

    auto hint = inside(inputSection).withTrimmedBottom(122).removeFromBottom(30).toFloat();
    ui::legend(g, inputHint, hint, inputOnTarget ? col::accent : col::gr, juce::Justification::centred, 10.5f);
    g.setFont(ui::mono(12, true));
    g.setColour(col::text);
    g.drawText(ui::fmtDb(inputPeakDb) + " dB", inside(inputSection).removeFromTop(16), juce::Justification::centred);

    paintReductionTexts(g);
    paintLoudness(g);
    paintFooter(g);
}

void ParticleBusEditor::Body::paintHeader(juce::Graphics& g) const {
    paintMark(g, juce::Rectangle<float>(20, 14, 30, 30));
    juce::Rectangle<float> line(64, 12, 400, 34);
    g.setFont(ui::sans(22, true).withExtraKerningFactor(0.04f));
    const float osWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "os.");
    g.setColour(col::accent);
    g.drawText("os.", line.removeFromLeft(osWidth + 1), juce::Justification::centredLeft);
    g.setColour(col::text);
    g.setFont(ui::sans(22).withExtraKerningFactor(0.04f));
    const float nameWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "particle-bus");
    g.drawText("particle-bus", line.removeFromLeft(nameWidth + 14), juce::Justification::centredLeft);
    g.setColour(col::dim);
    g.setFont(ui::sans(10.5f));
    g.drawText("by os.10  /  v" JucePlugin_VersionString, line.translated(2, 3), juce::Justification::centredLeft);
}

void ParticleBusEditor::Body::paintReductionTexts(juce::Graphics& g) const {
    for (int band = 0; band < pbus::kBands; ++band) {
        const auto& meter = *reductionMeters[static_cast<size_t>(band)];
        auto line = meter.getBounds().withY(meter.getY() - 17).withHeight(18).reduced(6, 0).toFloat();
        const auto dot = line.removeFromLeft(12).withSizeKeepingCentre(6, 6).translated(-3, 0);
        g.setColour(view::bandColour(band));
        g.fillEllipse(dot);
        ui::legend(g, pbus::kBandNames[band], line, col::text, juce::Justification::centredLeft, 11);
        g.setFont(ui::mono(12, true));
        g.setColour(meter.onTarget() ? col::accent : col::gr);
        g.drawText(juce::String(reductionPeakDb[static_cast<size_t>(band)], 1) + " dB", line,
                   juce::Justification::centredRight);
    }
}

void ParticleBusEditor::Body::paintLoudness(juce::Graphics& g) const {
    auto area = loudnessWell.reduced(9, 8).toFloat();
    const float step = (area.getHeight() - 52) / 3;
    const auto row = [&](const char* name, const juce::String& text, const char* unit, juce::Colour colour, bool main) {
        auto cell = area.removeFromTop(main ? 52 : step);
        if (!main) {
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.fillRect(cell.removeFromTop(0.8f));
            cell.removeFromTop(6);
        }
        auto line = cell.removeFromTop(12);
        ui::legend(g, name, line, colour.withAlpha(0.65f), juce::Justification::centredLeft, 9);
        g.setFont(ui::sans(9));
        g.drawText(unit, line, juce::Justification::centredRight);
        g.setFont(ui::mono(main ? 27.0f : 18.0f, true));
        g.setColour(colour);
        g.drawText(text, cell.removeFromTop(main ? 32 : 24), juce::Justification::centredLeft);
    };
    const bool over = processor.settings().limiterOn > 0.5 && truePeakMaxDb > processor.settings().ceilingDb + 0.05;
    row("SHORT", ui::fmtLufs(shortTermLufs), "LUFS", col::accent, true);
    row("INTEGR.", ui::fmtLufs(integratedLufs), "LUFS", col::accent, false);
    row("PEAK", ui::fmtDb(truePeakMaxDb), "dBTP", over ? col::over : col::accent, false);
    row("VS INPUT", (loudnessDifferenceDb > 0 ? "+" : "") + juce::String(loudnessDifferenceDb, 1), "dB",
        loudnessDifferenceDb > 0.5f ? col::gr : col::accent, false);
}

void ParticleBusEditor::Body::paintFooter(juce::Graphics& g) const {
    const auto ribbon = footer.toFloat();
    auto line = ribbon.reduced(16, 0);
    const auto lamp = line.removeFromLeft(16).withSizeKeepingCentre(7, 7).translated(-4, 0);
    const auto colour = inputPeakDb <= kQuietDb ? col::dim : inputOnTarget ? col::accent : col::gr;
    g.setColour(colour.withAlpha(0.22f));
    g.fillEllipse(lamp.expanded(3));
    g.setColour(colour);
    g.fillEllipse(lamp);
    g.setFont(ui::sans(13));
    g.setColour(col::text);
    g.drawText(guide, line.withTrimmedRight(240), juce::Justification::centredLeft);
    const double latencyMs = processor.getLatencySamples() * 1000.0 / processor.sampleRate();
    ui::legend(g, "Latency " + juce::String(latencyMs, 2) + " ms", line.withTrimmedRight(110), col::dim,
               juce::Justification::centredRight, 9.5f);
}

// ---- the window ----

ParticleBusEditor::ParticleBusEditor(ParticleBusProcessor& owner)
    : AudioProcessorEditor(owner), processor_(owner), body_(owner) {
    addAndMakeVisible(body_);
    setLookAndFeel(&look_);
    tooltips_.setLookAndFeel(&look_);
    body_.tuningKey.onClick = [this] {
        showTuning(!tuningShown_);
    };
    body_.onRestartReadings = [this] {
        processor_.meters.restartIntegrated = true;
        output_.highest = -100;
    };
    setResizable(true, true);
    setSize(kWidth, kPanelHeight);
    showTuning(false);
    refresh();
    startTimerHz(view::kFramesPerSecond);
}

ParticleBusEditor::~ParticleBusEditor() {
    tooltips_.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void ParticleBusEditor::showTuning(bool shown) {
    const float scale = static_cast<float>(getWidth()) / kWidth;
    tuningShown_ = shown;
    body_.tuning.setVisible(shown);
    body_.tuningKey.setToggleState(shown, juce::dontSendNotification);
    const int height = kPanelHeight + (shown ? view::TuningTable::kHeight : 0);
    body_.setBounds(0, 0, kWidth, height);
    // Free the old limits first: they would bend the new size
    getConstrainer()->setFixedAspectRatio(0);
    setResizeLimits(100, 100, 10000, 10000);
    setSize(getWidth(), juce::roundToInt(scale * static_cast<float>(height)));
    setResizeLimits(kWidth * 3 / 4, height * 3 / 4, kWidth * 2, height * 2);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(kWidth) / height);
    resized();
}

void ParticleBusEditor::resized() {
    body_.setTransform(juce::AffineTransform::scale(static_cast<float>(getWidth()) / kWidth));
}

void ParticleBusEditor::refresh() {
    updateInput();
    updateAmountAndReduction();
    updateLimiterAndOutput();
    const int preset = processor_.getCurrentProgram();
    const bool modified = processor_.isPresetModified();
    for (int i = 0; i < static_cast<int>(body_.presetKeys.size()); ++i) {
        auto& key = body_.presetKeys[static_cast<size_t>(i)];
        key.setToggleState(i == preset, juce::dontSendNotification);
        key.setButtonText(processor_.getProgramName(i).toUpperCase() + (i == preset && modified ? " *" : ""));
    }
    body_.abBar.refresh();
    body_.guide = guideText();
    body_.repaintChangedText();
}

void ParticleBusEditor::updateInput() {
    const float low = value("target_peak_low"), high = value("target_peak_high");
    input_.update(processor_.meters.inputDb.take());
    body_.inputPeakDb = input_.peak;
    body_.inputMeter.setTarget(low, high);
    body_.inputMeter.setSignal(input_.peak > kQuietDb);
    body_.inputMeter.set(input_.shown, input_.peak);
    body_.inputOnTarget = body_.inputMeter.onTarget();
    if (input_.peak <= kQuietDb)
        body_.inputHint = "";
    else if (body_.inputOnTarget)
        body_.inputHint = "ON TARGET";
    else
        body_.inputHint = input_.peak < low ? "TOO QUIET" : "TOO LOUD";
}

void ParticleBusEditor::updateAmountAndReduction() {
    std::array<view::ParticleField::Band, pbus::kBands> bands;
    const bool on = value("amount_on") > 0.5f;
    for (int band = 0; band < pbus::kBands; ++band) {
        const auto i = static_cast<size_t>(band);
        const float levelDb = processor_.meters.bandLevelDb[band].take();
        const float reductionDb = processor_.meters.bandReductionDb[band].take();
        auto& motion = reduction_[i];
        motion.update(on ? reductionDb : 0);
        const juce::String prefix = juce::String(pbus::kBandNames[band]) + "_target_";
        auto& meter = *body_.reductionMeters[i];
        meter.setTarget(value((prefix + "from").toRawUTF8()), value((prefix + "to").toRawUTF8()));
        meter.setSignal(on && input_.peak > kQuietDb);
        meter.set(motion.shown, motion.peak);
        body_.reductionTraces[i]->push(on ? reductionDb : 0);
        body_.reductionPeakDb[i] = motion.peak;
        bands[i] = {levelShare(band, levelDb), motion.shown};
    }
    body_.amount.setActive(on);
    body_.amountKey.setButtonText(on ? "AMOUNT ON" : "AMOUNT OFF");
    body_.amount.field.advance(bands, on ? value("amount") / 100 : 0);
}

void ParticleBusEditor::updateLimiterAndOutput() {
    auto& meters = processor_.meters;
    const bool limiting = value("limiter") > 0.5f;
    body_.limiterKey.setButtonText(limiting ? "ON" : "OFF");
    for (auto* knob : {&body_.drive, &body_.ceiling, &body_.character})
        knob->setAlpha(limiting ? 1.0f : 0.4f);
    body_.limiterMeter.setAlpha(limiting ? 1.0f : 0.4f);
    limiter_.update(meters.limiterDb.take() + meters.truePeakStageDb.take());
    output_.update(meters.outputTruePeakDb.take());
    body_.limiterMeter.set(limiter_.shown, limiter_.peak);
    // Only with the limiter on is there a ceiling to mark, and only then is going over it a fault
    const float ceiling = value("ceiling");
    if (limiting)
        body_.outputMeter.set(output_.shown, output_.peak, ceiling, output_.peak > ceiling + 0.05f);
    else
        body_.outputMeter.set(output_.shown, output_.peak);
    body_.shortTermLufs = meters.shortTermLufs;
    body_.integratedLufs = meters.integratedLufs;
    body_.truePeakMaxDb = output_.highest;
    body_.loudnessDifferenceDb = meters.loudnessDifferenceDb;
}

// The next useful step, in one sentence.
juce::String ParticleBusEditor::guideText() const {
    if (input_.peak <= kQuietDb)
        return "Play the loudest part of the song.";
    const float middle = 0.5f * (value("target_peak_low") + value("target_peak_high"));
    if (!body_.inputOnTarget) {
        const float change = middle - input_.peak;
        return juce::String(change > 0 ? "Turn Input up by about " : "Turn Input down by about ") +
               juce::String(juce::jmax(1, juce::roundToInt(std::abs(change)))) +
               " dB, until the level peaks in the box.";
    }
    if (value("amount_on") < 0.5f)
        return "Amount is off: this is your mix without it.";
    if (value("match_loudness") > 0.5f)
        return "Loudness is matched: switch AMOUNT off and on to compare. Turn MATCH off before you export.";
    const float louderDb = processor_.meters.loudnessDifferenceDb;
    if (louderDb > 0.5f)
        return "Input is on target. The output is " + juce::String(louderDb, 1) +
               " dB louder than the input: use MATCH to judge the sound, not the level.";
    return "Input is on target. Set Amount by ear.";
}
