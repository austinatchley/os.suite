#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>

#include "Theme.h"

namespace ui {

inline juce::String fmtLufs(float v) {
    return v <= -70 ? juce::String("--.-") : juce::String(v, 1);
}
inline juce::String fmtDb(float v, int dp = 1) {
    return v <= -99 ? juce::String("-inf") : juce::String(v, dp);
}

// ------------------------------------------------------------------------ segmented meter
class Meter : public juce::Component, public juce::SettableTooltipClient {
public:
    enum Kind { Level, Reduction };
    Meter(juce::String t, Kind k, float lo_, float hi_, juce::Colour c)
        : lo(lo_), hi(hi_), title(std::move(t)), kind(k), colour(c) {}
    void set(float v, float peak, float marker = 1e9f, bool isOver = false) {
        val = v;
        pk = peak;
        mark = marker;
        over = isOver;
        repaint();
    }
    float lo, hi;

    void paint(juce::Graphics& g) override {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        legend(g, title, r.removeFromBottom(14).withTrimmedLeft(6), col::dim, Justification::centred, 9.5f);
        auto num = r.removeFromTop(16);
        g.setColour(over ? col::over : (kind == Reduction ? colour : col::text));
        g.setFont(mono(11.f, true));
        g.drawText(kind == Reduction ? String(pk, 1) : fmtDb(pk, 1), num.withTrimmedLeft(6), Justification::centred);
        r.removeFromTop(3);
        auto well = r.removeFromRight(14.f).translated(-2.f, 0);
        drawDisplay(g, well);
        auto bar = well.reduced(3.f);
        int nseg = jmax(8, (int)(bar.getHeight() / 4.f));
        float sh = bar.getHeight() / nseg;
        auto frac = [&](float v) {
            return jlimit(0.f, 1.f, (v - lo) / (hi - lo));
        };
        float fv = frac(val), fp = frac(pk);
        for (int i = 0; i < nseg; ++i) {
            float t0 = (float)i / nseg, t1 = (float)(i + 1) / nseg;
            // Level fills bottom-up, Reduction fills top-down
            float y = kind == Level ? bar.getBottom() - (i + 1) * sh : bar.getY() + i * sh;
            auto seg = Rectangle<float>(bar.getX(), y + 0.6f, bar.getWidth(), sh - 1.2f);
            float dbAt = lo + (hi - lo) * (t0 + t1) * 0.5f;
            Colour c = colour;
            bool lit = t1 <= fv + 0.5f / nseg;
            bool peakSeg = fp > t0 && fp <= t1;
            // above the marker: lit red only for a real over, not while the bar falls after Output is lowered
            if (kind == Level && dbAt > mark)
                c = over || !(lit || peakSeg) ? col::over : col::gr;
            else if (kind == Level && dbAt > mark - 3)
                c = col::gr;
            // lit segments brighten along the scale, so the bar reads as one gradient
            float shade = 0.62f + 0.38f * (t0 + t1) * 0.5f;
            g.setColour(lit ? c.withMultipliedBrightness(shade) : (peakSeg ? c.brighter(0.15f) : c.withAlpha(0.06f)));
            g.fillRoundedRectangle(seg, 0.8f);
        }
        if (mark < hi && mark > lo) {  // ceiling marker
            float y = bar.getBottom() - frac(mark) * bar.getHeight();
            g.setColour(col::accent);
            g.fillRect(well.getX() - 4, y - 0.75f, well.getWidth() + 6, 1.5f);
        }
        // scale
        g.setFont(mono(8.5f));
        g.setColour(col::dim.withAlpha(0.75f));
        for (float d : ticks) {
            float f = frac(d),
                  y = kind == Level ? bar.getBottom() - f * bar.getHeight() : bar.getY() + f * bar.getHeight();
            g.drawText(String(std::abs((int)d)), Rectangle<float>(well.getX() - 18, y - 5, 15, 10),
                       Justification::centredRight);
        }
    }
    std::vector<float> ticks;

private:
    juce::String title;
    Kind kind;
    juce::Colour colour;
    float val = -100, pk = -100, mark = 1e9f;
    bool over = false;
};

// ------------------------------------------------------------------------ titled knob
class Knob : public juce::Component {
public:
    juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};
    Knob(juce::String t, juce::String lc = {}, juce::String rc = {})
        : title(std::move(t)), left(std::move(lc)), right(std::move(rc)) {
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f,
                                   true);
        slider.setMouseDragSensitivity(220);
        slider.setVelocityBasedMode(false);
        addAndMakeVisible(slider);
    }
    void attach(juce::AudioProcessorValueTreeState& st, const juce::String& id, double resetTo, juce::String tip) {
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, id, slider);
        slider.setDoubleClickReturnValue(true, resetTo);
        slider.setTitle(st.getParameter(id)->getName(64));  // for screen readers
        slider.setTooltip(tip + "\n\nDrag (shift for fine), double-click to reset, click the value to type.");
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedTop(title.isNotEmpty() ? 18 : 0)); }
    void paint(juce::Graphics& g) override {
        if (title.isNotEmpty())
            legend(g, title, getLocalBounds().removeFromTop(14).toFloat(), col::text, juce::Justification::centred,
                   11.f);
        drawDisplay(g, slider.getBounds().removeFromBottom(20).withSizeKeepingCentre(80, 18).toFloat());
        if (left.isNotEmpty()) {
            auto r = slider.getBounds().toFloat();
            auto row = juce::Rectangle<float>(r.getX(), r.getBottom() - 36, r.getWidth(), 12);
            g.setFont(sans(8.5f, true).withExtraKerningFactor(0.1f));
            g.setColour(col::faint);
            g.drawText(left, row, juce::Justification::left);
            g.drawText(right, row, juce::Justification::right);
        }
    }

private:
    juce::String title, left, right;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// ------------------------------------------------- choice parameter as illuminated keys
class KeySelector : public juce::Component {
public:
    KeySelector(juce::RangedAudioParameter& p, juce::StringArray labels, juce::StringArray tips) {
        for (int i = 0; i < labels.size(); ++i) {
            auto* b = keys.add(new juce::TextButton(labels[i]));
            b->setClickingTogglesState(false);
            b->setTooltip(tips[i]);
            b->onClick = [this, i] {
                att->setValueAsCompleteGesture((float)i);
            };
            addAndMakeVisible(b);
        }
        att = std::make_unique<juce::ParameterAttachment>(p, [this](float v) {
            for (int i = 0; i < keys.size(); ++i)
                keys[i]->setToggleState(juce::roundToInt(v) == i, juce::dontSendNotification);
        });
        att->sendInitialUpdate();
    }
    void resized() override {
        auto r = getLocalBounds();
        int w = r.getWidth() / juce::jmax(1, keys.size());
        for (auto* k : keys)
            k->setBounds(r.removeFromLeft(w).reduced(2, 0));
    }

private:
    juce::OwnedArray<juce::TextButton> keys;
    std::unique_ptr<juce::ParameterAttachment> att;
};

}  // namespace ui
