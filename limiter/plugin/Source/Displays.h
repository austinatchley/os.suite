// The limiter's own displays: loudness, gain reduction history and gain response.
#pragma once
#include <array>
#include <functional>
#include <tuple>

#include "ui/Widgets.h"

namespace ui {

// Everything the instrument panels show, sampled once per UI frame.
struct Readings {
    float lufsM = -100, lufsS = -100, lufsI = -100;
    float grNow = 0, grPeak = 0, tpGrNow = 0, outTpNow = -100, outTpMax = -100, inNow = -100;
    float windowMs = 0, lambda = 0, corr = 1;
    bool overCeiling = false;  // the limiter exceeded its ceiling since the last reset (checked before Output)
    double fs = 48000;
    int latency = 0;
};

// ------------------------------------------------------------------------------------- LCD
class Lcd : public juce::Component, public juce::SettableTooltipClient {
public:
    std::function<void()> onReset;
    Lcd() {
        setTooltip(
            "Loudness (ITU-R BS.1770-4, measured at the output) and engine telemetry.\n"
            "Click: cycle the main readout.  Double-click: reset Integrated and True-peak max.");
        KeptPicture::of(*this);
    }
    // Only the fields whose text changes are drawn again.
    void set(const Readings& r) {
        const auto before = fields();
        rd = r;
        const auto after = fields();
        for (size_t i = 0; i < after.size(); ++i)
            if (after[i].text != before[i].text || after[i].colour != before[i].colour)
                repaint(after[i].area.getSmallestIntegerContainer());
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (e.getNumberOfClicks() == 1) {
            mode = (mode + 1) % 3;
            repaint();
        }
    }
    void mouseDoubleClick(const juce::MouseEvent&) override {
        mode = (mode + 2) % 3;
        if (onReset)
            onReset();
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        const auto glass = this->glass();
        drawDisplay(g, glass);
        const auto shown = fields();
        // faint pixel grid of a backlit display
        g.setColour(col::accent.withAlpha(0.025f));
        for (float y = glass.getY() + 2; y < glass.getBottom(); y += 3)
            g.drawHorizontalLine((int)y, glass.getX() + 4, glass.getRight() - 4);

        static const char* names[] = {"SHORT-TERM", "MOMENTARY", "INTEGRATED"};
        auto in = shown[0].area;
        const auto right = shown[1].area.getUnion(shown[4].area), tele = shown[5].area.getUnion(shown[8].area);
        auto lab = in.removeFromTop(14.f);
        g.setColour(col::accent.withAlpha(0.65f));
        g.setFont(sans(10.f, true).withExtraKerningFactor(0.15f));
        g.drawText(names[mode], lab, Justification::left);
        for (int i = 0; i < 3; ++i) {  // page dots
            g.setColour(i == mode ? col::accent : col::accentDim);
            g.fillEllipse(lab.getRight() - 38 + i * 9.f, lab.getCentreY() - 2, 4, 4);
        }
        auto big = in.withTrimmedRight(4);
        glow(g, shown[0].text, big.withTrimmedBottom(10), mono(46.f, true), Justification::centredLeft);
        g.setColour(col::accent.withAlpha(0.6f));
        g.setFont(sans(12.f, true));
        g.drawText("LUFS", big.removeFromBottom(16), Justification::bottomLeft);

        // right column: secondary readouts
        g.setColour(col::accentDim);
        g.drawVerticalLine((int)right.getX() - 8, right.getY() + 2, right.getBottom() - 2);
        auto row = [&](const char* k, const Field& field, const char* u) {
            auto rr = field.area;
            const auto c = field.colour;
            g.setColour(col::accent.withAlpha(0.55f));
            g.setFont(sans(9.5f, true).withExtraKerningFactor(0.12f));
            g.drawText(k, rr.removeFromLeft(rr.getWidth() * 0.42f), Justification::centredLeft);
            auto ur = rr.removeFromRight(36);
            g.setColour(c);
            g.setFont(mono(17.f, true));
            g.drawText(field.text, rr, Justification::centredRight);
            g.setColour(c.withAlpha(0.55f));
            g.setFont(sans(9.5f));
            g.drawText(u, ur.withTrimmedLeft(4), Justification::centredLeft);
        };
        static const char* shortNames[] = {"SHORT", "MOMENT.", "INTEGR."};
        row(shortNames[others()[0]], shown[1], "LUFS");
        row(shortNames[others()[1]], shown[2], "LUFS");
        row("TP MAX", shown[3], "dBTP");
        row("GAIN RED.", shown[4], "dB");

        // telemetry strip: the engine's live internal state
        g.setColour(col::accentDim);
        g.drawHorizontalLine((int)tele.getY() - 4, tele.getX(), tele.getRight());
        auto chip = [&](const String& k, const Field& field) {
            auto c = field.area;
            g.setFont(sans(9.5f, true).withExtraKerningFactor(0.1f));
            g.setColour(col::accent.withAlpha(0.5f));
            float kw = GlyphArrangement::getStringWidth(g.getCurrentFont(), k) + 6;
            g.drawText(k, c.removeFromLeft(kw), Justification::centredLeft);
            g.setFont(mono(11.5f));
            g.setColour(col::accent.withAlpha(0.9f));
            g.drawText(field.text, c, Justification::centredLeft);
        };
        chip("HOLD", shown[5]);
        chip("LINK", shown[6]);
        chip("CORR", shown[7]);
        chip("TP", shown[8]);

        // glass reflection
        ColourGradient refl(Colours::white.withAlpha(0.045f), glass.getX(), glass.getY(), Colours::transparentWhite,
                            glass.getX(), glass.getY() + glass.getHeight() * 0.45f, false);
        g.setGradientFill(refl);
        g.fillRoundedRectangle(glass, 5.f);
    }

private:
    struct Field {
        juce::String text;
        juce::Rectangle<float> area;
        juce::Colour colour = col::accent;
    };
    juce::Rectangle<float> glass() const { return getLocalBounds().toFloat().reduced(3.f); }
    // The two loudness readings that aren't the main one
    std::array<int, 2> others() const { return {mode == 0 ? 1 : 0, mode == 2 ? 1 : 2}; }

    // The main reading, the four rows beside it, and the four of the strip below
    std::array<Field, 9> fields() const {
        using juce::String;
        auto in = glass().reduced(14.f, 10.f);
        auto strip = in.removeFromBottom(16.f);
        in.removeFromBottom(6.f);
        auto rows = in.removeFromRight(in.getWidth() * 0.47f);
        const float height = rows.getHeight() / 4.f, width = strip.getWidth() / 4.f;
        const auto row = [&](const String& text, juce::Colour colour = col::accent) {
            return Field{text, rows.removeFromTop(height), colour};
        };
        const auto chip = [&](const String& text) {
            return Field{text, strip.removeFromLeft(width)};
        };
        const float loudness[] = {rd.lufsS, rd.lufsM, rd.lufsI};
        return {Field{fmtLufs(loudness[mode]), in},
                row(fmtLufs(loudness[others()[0]])),
                row(fmtLufs(loudness[others()[1]])),
                row(fmtDb(rd.outTpMax, 2), rd.overCeiling ? col::over : col::accent),
                row(String(rd.grPeak, 1), col::gr),
                chip(rd.windowMs > 0 ? String(rd.windowMs, 1) + " ms" : String("off")),
                chip(String(juce::roundToInt(rd.lambda * 100)) + " %"),
                chip((rd.corr >= 0 ? "+" : "") + String(rd.corr, 2)),
                chip(rd.tpGrNow > 0.01f ? "-" + String(rd.tpGrNow, 2) : String("idle"))};
    }

    static void glow(juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Font f,
                     juce::Justification j) {
        g.setFont(f);
        g.setColour(col::accent.withAlpha(0.10f));
        for (auto d : {juce::Point<float>(-1.5f, 0), {1.5f, 0}, {0, -1.5f}, {0, 1.5f}})
            g.drawText(s, r.translated(d.x, d.y), j, false);
        g.setColour(col::accent.brighter(0.25f));
        g.drawText(s, r, j, false);
    }
    Readings rd;
    int mode = 0;
};

// ------------------------------------------------------------------- scrolling GR history
class History : public juce::Component, public juce::SettableTooltipClient {
public:
    static constexpr int N = 480;  // 8 s at 60 Hz
    static constexpr float kLevelLo = -30.f, kGrRange = 12.f;
    History() {
        setTooltip(
            "Last 8 s. Grey: output true-peak level (input as outline).  Amber, from the top: gain reduction "
            "of the zero-lookahead stage.  Coral: extra reduction applied by the true-peak stage.");
        for (auto* part : std::initializer_list<juce::Component*>{&back, &curves, &front}) {
            part->setInterceptsMouseClicks(false, false);
            addAndMakeVisible(part);
        }
        KeptPicture::of(back);
        KeptPicture::of(front);
    }
    void resized() override {
        for (auto* part : getChildren())
            part->setBounds(getLocalBounds());
    }
    void push(float inDb, float outDb, float gr, float tpGr, float ceiling, bool trimmed) {
        const Col now{inDb, outDb, gr, tpGr};
        same = now == buf[(size_t)((pos + N - 1) % N)] ? same + 1 : 0;
        buf[(size_t)pos] = now;
        pos = (pos + 1) % N;
        filled = std::min(filled + 1, N);
        if (same <= N)  // a chart of one value looks the same as it scrolls
            curves.repaint();
        if (!juce::exactlyEqual(ceil, ceiling) || shifted != trimmed) {
            ceil = ceiling;
            shifted = trimmed;
            front.repaint();
        }
    }

private:
    struct Col {
        float in = -100, out = -100, gr = 0, tp = 0;
        bool operator==(const Col& other) const {
            return std::tie(in, out, gr, tp) == std::tie(other.in, other.out, other.gr, other.tp);
        }
    };
    // Three sheets, so that only the curves are drawn again as they scroll
    struct Sheet : juce::Component {
        using Draw = void (History::*)(juce::Graphics&) const;
        Sheet(const History& h, Draw d) : history(h), draw(d) {}
        void paint(juce::Graphics& g) override { (history.*draw)(g); }
        const History& history;
        Draw draw;
    };

    juce::Rectangle<float> plotArea() const {
        return getLocalBounds()
            .toFloat()
            .reduced(3.f)
            .withTrimmedRight(28.f)
            .withTrimmedLeft(6.f)
            .withTrimmedBottom(14.f)
            .withTrimmedTop(6.f);
    }
    float yLevel(float db) const {
        const auto plot = plotArea();
        return plot.getY() + plot.getHeight() * (1.f - juce::jlimit(0.f, 1.f, (db - kLevelLo) / -kLevelLo));
    }

    void paintBack(juce::Graphics& g) const {
        using namespace juce;
        drawDisplay(g, getLocalBounds().toFloat().reduced(3));
        const auto plot = plotArea();
        const float W = plot.getWidth(), H = plot.getHeight(), x0 = plot.getX(), y0 = plot.getY();

        // grid: GR scale on the right, time every 2 s along the bottom
        g.setFont(mono(9.f));
        for (int d = 3; d <= 12; d += 3) {
            const float y = y0 + H * (float)d / kGrRange;
            g.setColour(Colours::white.withAlpha(0.04f));
            g.drawHorizontalLine((int)y, x0, plot.getRight());
            g.setColour(col::dim.withAlpha(0.8f));
            g.drawText(String(d), Rectangle<float>(plot.getRight() + 5, y - 6, 22, 12), Justification::centredLeft);
        }
        g.setColour(col::gr.withAlpha(0.7f));
        g.setFont(sans(8.5f, true).withExtraKerningFactor(0.08f));
        g.drawText("GR", Rectangle<float>(plot.getRight() + 5, y0 - 1, 22, 10), Justification::centredLeft);
        g.setFont(mono(8.5f));
        for (int s = 2; s <= 6; s += 2) {  // N columns span 8 s
            float x = x0 + W * (1.f - s / 8.f);
            g.setColour(Colours::white.withAlpha(0.035f));
            g.drawVerticalLine((int)x, y0, y0 + H);
            g.setColour(col::faint.brighter(0.2f));
            g.drawText("-" + String(s) + " s", Rectangle<float>(x - 20, y0 + H + 2, 40, 11), Justification::centred);
        }
    }

    void paintCurves(juce::Graphics& g) const {
        using namespace juce;
        const auto plot = plotArea();
        const float W = plot.getWidth(), H = plot.getHeight(), x0 = plot.getX(), y0 = plot.getY();
        auto yGr = [&](float db) {
            return y0 + H * jlimit(0.f, 1.f, db / kGrRange);
        };
        auto colX = [&](int i) {
            return x0 + W * (float)i / (N - 1);
        };
        auto at = [&](int i) -> const Col& {
            return buf[(size_t)((pos + i) % N)];
        };
        const int first = N - filled;  // oldest column that holds data
        if (filled >= 2) {
            Path out, inl, gr, tp, grLine;
            out.startNewSubPath(colX(first), y0 + H);
            gr.startNewSubPath(colX(first), y0);
            for (int i = first; i < N; ++i) {
                auto& c = at(i);
                float x = colX(i);
                out.lineTo(x, yLevel(c.out));
                if (i == first) {
                    inl.startNewSubPath(x, yLevel(c.in));
                    grLine.startNewSubPath(x, yGr(c.gr));
                } else {
                    inl.lineTo(x, yLevel(c.in));
                    grLine.lineTo(x, yGr(c.gr));
                }
                gr.lineTo(x, yGr(c.gr));
                if (i == first)
                    tp.startNewSubPath(x, yGr(c.gr + c.tp));
                else
                    tp.lineTo(x, yGr(c.gr + c.tp));
            }
            for (int i = N - 1; i >= first; --i)
                tp.lineTo(colX(i), yGr(at(i).gr));  // band between the two
            tp.closeSubPath();
            out.lineTo(colX(N - 1), y0 + H);
            out.closeSubPath();
            gr.lineTo(colX(N - 1), y0);
            gr.closeSubPath();

            // output level: quiet slate area with a lit top edge; input as a faint outline
            g.setGradientFill(ColourGradient(Colour(0xff4a535c).withAlpha(0.42f), x0, y0,
                                             Colour(0xff252a2f).withAlpha(0.18f), x0, y0 + H, false));
            g.fillPath(out);
            g.setColour(Colours::white.withAlpha(0.14f));
            g.strokePath(inl, PathStrokeType(0.8f));

            // true-peak stage: the extra reduction as a soft band under the amber line
            g.setColour(col::tp.withAlpha(0.38f));
            g.fillPath(tp);
            // stage-1 gain reduction from the top: soft fill, glowing line
            g.setGradientFill(
                ColourGradient(col::gr.withAlpha(0.34f), x0, y0, col::gr.withAlpha(0.02f), x0, y0 + H * 0.6f, false));
            g.fillPath(gr);
            g.setColour(col::gr.withAlpha(0.18f));
            g.strokePath(grLine, PathStrokeType(4.f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour(col::gr);
            g.strokePath(grLine, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    // The ceiling, with its label in a pill at the right end
    void paintFront(juce::Graphics& g) const {
        using namespace juce;
        const auto plot = plotArea();
        const float x0 = plot.getX();
        float yc = yLevel(ceil);
        Path dash, line;
        float dl[] = {3.f, 3.f};
        line.startNewSubPath(x0, yc);
        line.lineTo(plot.getRight(), yc);
        PathStrokeType(1.f).createDashedStroke(dash, line, dl, 2);
        g.setColour(col::accent.withAlpha(0.5f));
        g.fillPath(dash);
        g.setFont(mono(9.f, true));
        auto txt = (shifted ? "OUT CEIL " : "CEIL ") + String(ceil, 1);
        float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), txt) + 10;
        auto pill = Rectangle<float>(plot.getRight() - tw - 4, yc + 3, tw, 13);
        g.setColour(col::well.withAlpha(0.85f));
        g.fillRoundedRectangle(pill, 6.5f);
        g.setColour(col::accent.withAlpha(0.8f));
        g.drawText(txt, pill, Justification::centred);
    }

    Sheet back{*this, &History::paintBack}, curves{*this, &History::paintCurves}, front{*this, &History::paintFront};
    std::array<Col, N> buf{};
    int pos = 0, filled = 0, same = 0;
    float ceil = -0.6f;
    bool shifted = false;
};

// ------------------------------------------- gain response of the actual engine to a bass burst
class ResponseScope : public juce::Component, public juce::SettableTooltipClient {
public:
    ResponseScope() {
        setTooltip(
            "Gain response, computed by running the current engine on a 55 Hz burst 3 dB over the ceiling. "
            "Short hold: gain ripples inside each bass cycle (distortion). Long hold: one smooth movement.");
        KeptPicture::of(*this);
    }
    void setData(std::vector<float> wave, std::vector<float> grDb, float msTotal) {
        x = std::move(wave);
        gr = std::move(grDb);
        ms = msTotal;
        repaint();
    }
    void paint(juce::Graphics& g) override {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        drawDisplay(g, r.reduced(3));
        auto p = r.reduced(6.f, 5.f);
        if (gr.empty())
            return;
        const float range = 6.f;
        size_t n = gr.size();
        auto X = [&](size_t i) {
            return p.getX() + p.getWidth() * (float)i / (float)(n - 1);
        };
        g.setColour(Colours::white.withAlpha(0.04f));
        for (float d = 2; d < range; d += 2)
            g.drawHorizontalLine((int)(p.getY() + p.getHeight() * d / range), p.getX(), p.getRight());
        auto foot = p.removeFromBottom(10.f);
        Path w;
        float mid = p.getCentreY() + p.getHeight() * 0.12f, amp = p.getHeight() * 0.3f;
        for (size_t i = 0; i < n; ++i) {
            float y = mid - amp * x[i];
            if (i == 0)
                w.startNewSubPath(X(i), y);
            else
                w.lineTo(X(i), y);
        }
        g.setColour(Colours::white.withAlpha(0.16f));
        g.strokePath(w, PathStrokeType(1.f));
        Path c, a;
        a.startNewSubPath(p.getX(), p.getY());
        for (size_t i = 0; i < n; ++i) {
            float y = p.getY() + p.getHeight() * jlimit(0.f, 1.f, gr[i] / range);
            if (i == 0)
                c.startNewSubPath(X(i), y);
            else
                c.lineTo(X(i), y);
            a.lineTo(X(i), y);
        }
        a.lineTo(p.getRight(), p.getY());
        a.closeSubPath();
        g.setColour(col::gr.withAlpha(0.22f));
        g.fillPath(a);
        g.setColour(col::gr);
        g.strokePath(c, PathStrokeType(1.4f));
        g.setFont(sans(8.f, true));
        g.setColour(col::faint);
        g.drawText("GAIN RESPONSE", foot, Justification::bottomLeft);
        g.drawText("55 Hz  /  " + String(roundToInt(ms)) + " ms", foot, Justification::bottomRight);
    }

private:
    std::vector<float> x, gr;
    float ms = 0;
};

}  // namespace ui
