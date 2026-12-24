// The music as sand on a vibrating metal plate around the Amount knob. The sand gathers where the plate stands still,
// and Amount bends those lines. Hits throw grains into the air, in the colour of their band. Turning the knob shakes the
// plate too.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "ui/Theme.h"
#include "pbus/Settings.h"

namespace view {

inline juce::Colour bandColour(int band) {
    const juce::Colour colours[] = {ui::col::gr, ui::col::accent, ui::col::level.brighter(0.5f)};
    return colours[band];
}

class SandPlate : public juce::Component {
public:
    struct Band {
        float level = 0;        // 0 silent to 1 loud
        float reductionDb = 0;  // now
    };

    SandPlate() { setInterceptsMouseClicks(false, false); }

    void resized() override { prepare(); }

    // One frame. `amount` is 0 to 2.
    void advance(const std::array<Band, pbus::kBands>& bands, float amount) {
        if (!canvas_.isValid())
            return;
        listen(bands);
        if (!settled_) {  // open with the sand already in its lines
            settled_ = true;
            amount_ = amount;
            turning_ = 1;
            for (int i = 0; i < 50; ++i)
                move(1);
            render(0);
            repaint();
        }
        turning_ = 0.86f * turning_ + 0.35f * juce::jmin(1.0f, 11 * std::abs(amount - amount_));
        amount_ += 0.3f * (amount - amount_);
        const float drive = juce::jmin(2.2f, music() + 1.5f * turning_);
        if (drive < kStill && !flying_)
            return;  // nothing to redraw
        move(drive < kStill ? 0 : drive);
        render(drive);
        repaint();
    }

    void paint(juce::Graphics& g) override {
        juce::Path shape;
        shape.addRoundedRectangle(getLocalBounds().toFloat(), 7);
        g.reduceClipRegion(shape);
        if (canvas_.isValid())
            g.drawImage(canvas_, getLocalBounds().toFloat());
    }

private:
    static constexpr int kGrains = 7500;
    static constexpr int kPixels = 2;        // of the canvas per point: sharp on a high-resolution screen
    static constexpr float kKnob = 62;       // points from the middle that the sand keeps clear
    static constexpr float kRaised = -7;     // the knob's middle, from the plate's
    static constexpr float kStill = 0.012f;  // the least drive that moves a grain

    struct Grain {
        float x = 0, y = 0;            // pixels
        float height = 0, rising = 0;  // above the plate
        int size = 2;                  // pixels
        size_t colour = pbus::kBands;  // while it flies: a band's, or plain sand
    };

    // The plate's shape along one axis, for the two waves it swings in
    struct Axis {
        std::vector<float> slow, fast, slowSlope, fastSlope;
        void set(int length, float middle, float perPixel, float slowRate, float fastRate) {
            const auto fill = [&](std::vector<float>& wave, std::vector<float>& slope, float rate) {
                wave.resize(static_cast<size_t>(length));
                slope.resize(static_cast<size_t>(length));
                for (size_t i = 0; i < wave.size(); ++i) {
                    const float phase = rate * perPixel * (static_cast<float>(i) - middle);
                    wave[i] = std::cos(phase);
                    slope[i] = -rate * perPixel * std::sin(phase);
                }
            };
            fill(slow, slowSlope, slowRate);
            fill(fast, fastSlope, fastRate);
        }
    };

    float random() {  // 0 to 1
        seed_ ^= seed_ << 13;
        seed_ ^= seed_ >> 17;
        seed_ ^= seed_ << 5;
        return static_cast<float>(seed_ >> 8) * (1.0f / 16777216.0f);
    }

    void listen(const std::array<Band, pbus::kBands>& bands) {
        for (size_t i = 0; i < bands.size(); ++i) {
            const float level = bands[i].level < 0.01f ? 0 : bands[i].level;
            const float jump = juce::jmax(0.0f, level - average_[i]);
            average_[i] += 0.2f * (level - average_[i]);
            // A band that is being compressed shakes harder
            const float strength = 1 + 0.12f * juce::jlimit(0.0f, 8.0f, bands[i].reductionDb);
            hits_[i] = juce::jmax(0.84f * hits_[i], 2.2f * jump * strength);
            hum_[i] = 0.16f * level * strength;
            if (hits_[i] < 0.01f)
                hits_[i] = 0;
        }
    }
    float music() const {
        float sum = 0;
        for (size_t i = 0; i < hits_.size(); ++i)
            sum += hits_[i] + hum_[i];
        return sum * std::sqrt(0.5f * amount_);
    }

    Grain& place(Grain& grain) {
        do {
            grain.x = random() * static_cast<float>(width_ - 1);
            grain.y = random() * static_cast<float>(height_ - 1);
        } while (std::hypot(grain.x - middleX_, grain.y - middleY_) < kPixels * kKnob);
        return grain;
    }

    // One frame of the plate's shape and of every grain
    void move(float drive) {
        const float amount = juce::jlimit(0.0f, 1.0f, 0.5f * amount_);
        // How many waves lie across the plate. All of it changes smoothly with Amount, so the lines slide. Hits make
        // them breathe.
        const float slow = 0.55f + 3.1f * amount + 0.07f * hits_[0] * amount;
        const float fast = 1.5f + (5.2f + 1.3f * amount) * amount + (0.12f * hits_[0] + 0.05f * hits_[1]) * amount;
        mix_ = 0.58f + 0.38f * std::cos(amount * (9 + 7 * amount));
        const float perPixel = juce::MathConstants<float>::pi / middleX_;
        across_.set(width_, middleX_, perPixel, slow, fast);
        down_.set(height_, middleY_, perPixel, slow, fast);

        const auto strongest = static_cast<size_t>(std::max_element(hits_.begin(), hits_.end()) - hits_.begin());
        const size_t colour = hits_[strongest] > 0.12f ? strongest : pbus::kBands;
        const float pull = 0.085f * juce::jmin(1.0f, 3.2f * amount) * juce::jmin(1.3f, drive + 0.1f);
        const float clear = kPixels * kKnob;
        flying_ = false;
        for (auto& p : grains_) {
            if (drive > 0) {
                const auto x = static_cast<size_t>(p.x), y = static_cast<size_t>(p.y);
                const float swing = across_.slow[x] * down_.fast[y] + mix_ * across_.fast[x] * down_.slow[y];
                const float slopeX = across_.slowSlope[x] * down_.fast[y] + mix_ * across_.fastSlope[x] * down_.slow[y];
                const float slopeY = across_.slow[x] * down_.fastSlope[y] + mix_ * across_.fast[x] * down_.slowSlope[y];
                // Towards the nearest line that stands still...
                const float step = -swing * pull / (slopeX * slopeX + slopeY * slopeY + 0.00006f);
                float dx = step * slopeX, dy = step * slopeY;
                const float length = std::sqrt(dx * dx + dy * dy);
                if (length > 5.5f) {
                    dx *= 5.5f / length;
                    dy *= 5.5f / length;
                }
                // ...while it trembles: a little on the lines, a lot between them
                const float force = juce::jmin(1.4f, std::abs(swing));
                const float tremble = (3.4f + 7 * force) * juce::jmin(1.6f, drive + 0.12f);
                p.x += dx + (random() - 0.5f) * tremble;
                p.y += dy + (random() - 0.5f) * tremble;
                if (p.height <= 0 && random() < (0.07f + 0.5f * force) * drive) {
                    p.rising = (0.7f + 2.6f * force + 1.6f * random()) * juce::jmin(1.5f, drive);
                    p.colour = random() < 0.75f ? colour : pbus::kBands;
                }
                // A few land elsewhere, which keeps every line filled. At zero they all do, and the lines are gone.
                if (random() < 0.0035f * drive + (amount < 0.03f ? 0.3f * turning_ : 0))
                    place(p).height = 14 * random();
                if (p.x < 0 || p.y < 0 || p.x > static_cast<float>(width_ - 1) || p.y > static_cast<float>(height_ - 1))
                    place(p);
                const float ox = p.x - middleX_, oy = p.y - middleY_, distance = std::sqrt(ox * ox + oy * oy);
                if (distance < clear) {
                    p.x = middleX_ + (distance > 0 ? ox / distance : 1.0f) * (clear + 1);
                    p.y = middleY_ + (distance > 0 ? oy / distance : 0.0f) * (clear + 1);
                }
            }
            if (p.height > 0 || p.rising > 0) {
                p.height += p.rising;
                p.rising -= 0.62f;
                if (p.height <= 0)
                    p.height = p.rising = 0;
                else
                    flying_ = true;
            }
        }
    }

    // What doesn't change from frame to frame: the brushed metal, and the sand's first places
    void prepare() {
        width_ = getWidth() * kPixels;
        height_ = getHeight() * kPixels;
        canvas_ = {};
        if (width_ <= 0 || height_ <= 0)
            return;
        middleX_ = 0.5f * static_cast<float>(width_);
        middleY_ = 0.5f * static_cast<float>(height_) + kPixels * kRaised;
        metal_ = juce::Image(juce::Image::RGB, width_, height_, true, juce::SoftwareImageType());
        {
            juce::Graphics g(metal_);
            const auto area = metal_.getBounds().toFloat();
            juce::ColourGradient sheen(juce::Colour(0xff2d343a), area.getTopLeft(), juce::Colour(0xff262c31),
                                       area.getBottomRight(), false);
            sheen.addColour(0.5, juce::Colour(0xff171b1f));
            g.setGradientFill(sheen);
            g.fillRect(area);
            for (int i = 0; i < 1500; ++i) {  // brush marks
                g.setColour(random() < 0.5f ? juce::Colours::white.withAlpha(0.027f)
                                            : juce::Colours::black.withAlpha(0.11f));
                const float left = random() * area.getWidth() - 200;
                g.fillRect(left, std::floor(random() * area.getHeight()), 100 + 400 * random(), 1.0f);
            }
            const juce::Point<float> middle(middleX_, middleY_);
            g.setGradientFill({juce::Colours::transparentBlack, middle, juce::Colours::black.withAlpha(0.65f),
                               middle.translated(0, 480), true});
            g.fillRect(area);
        }
        // Darker behind the title and the value, to keep them readable
        const auto count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
        light_.resize(count);
        for (int y = 0; y < height_; ++y)
            for (int x = 0; x < width_; ++x) {
                const float dx = (static_cast<float>(x) - middleX_) / kPixels;
                const float dy = (static_cast<float>(y) - middleY_) / kPixels;
                light_[static_cast<size_t>(y * width_ + x)] =
                    static_cast<juce::uint16>(256 * shade(dx, dy + 136, 58, 17) * shade(dx, dy - 128, 66, 22));
            }
        canvas_ = metal_.createCopy();
        grains_.assign(kGrains, {});
        for (auto& grain : grains_) {
            place(grain);
            const float size = random();
            grain.size = size < 0.35f ? 1 : size < 0.92f ? 2 : 3;
        }
        settled_ = false;
    }
    // 1 far away, about 0.1 in the middle of a soft ellipse
    static float shade(float dx, float dy, float halfWidth, float halfHeight) {
        const float x = dx / halfWidth, y = dy / halfHeight;
        return 1 - 0.9f * std::exp(-1.5f * (x * x + y * y) * (x * x + y * y));
    }

    // Straight into pixels: thousands of calls to fillRect() take far longer.
    void render(float drive) {
        {
            const juce::Image::BitmapData from(metal_, juce::Image::BitmapData::readOnly);
            const juce::Image::BitmapData to(canvas_, juce::Image::BitmapData::writeOnly);
            const float shine = 24 * drive;  // the metal catches the light where it swings
            for (int y = 0; y < height_; ++y) {
                const auto row = static_cast<size_t>(y);
                const float fast = down_.fast[row], slow = mix_ * down_.slow[row];
                const auto* source = from.getLinePointer(y);
                auto* line = to.getLinePointer(y);
                const auto* light = &light_[row * static_cast<size_t>(width_)];
                for (int x = 0; x < width_; ++x, source += from.pixelStride, line += to.pixelStride) {
                    const auto column = static_cast<size_t>(x);
                    const float swing = across_.slow[column] * fast + across_.fast[column] * slow;
                    const int add = static_cast<int>(juce::jmin(46.0f, shine * swing * swing));
                    for (int part = 0; part < 3; ++part)
                        line[part] = static_cast<juce::uint8>(((source[part] + add) * light[x]) >> 8);
                }
            }
        }
        juce::Image::BitmapData pixels(canvas_, juce::Image::BitmapData::readWrite);
        // Shadows stay on the plate while the grains fly
        for (const auto& p : grains_)
            put(pixels, p.x + 1 + 0.5f * p.height, p.y + 1 + 0.35f * p.height, p.size, p.size, 0, {});
        const juce::PixelRGB sand = pixel(juce::Colour(0xffb9c4c9));
        std::array<juce::PixelRGB, pbus::kBands + 1> colours;
        for (size_t i = 0; i < pbus::kBands; ++i)
            colours[i] = pixel(bandColour(static_cast<int>(i)));
        colours[pbus::kBands] = pixel(juce::Colour(0xffdfe7ea));
        for (const auto& p : grains_)
            if (p.height <= 1.2f)
                put(pixels, p.x, p.y, p.size, p.size, 230, sand);
        for (const auto& p : grains_)
            if (p.height > 1.2f)
                put(pixels, p.x, p.y - p.height, p.size, p.size + static_cast<int>(0.7f * std::abs(p.rising)), 256,
                    colours[p.colour]);
    }
    static juce::PixelRGB pixel(juce::Colour colour) {
        juce::PixelRGB result;
        result.setARGB(255, colour.getRed(), colour.getGreen(), colour.getBlue());
        return result;
    }
    // A grain, or its shadow with a strength of 0
    void put(juce::Image::BitmapData& pixels, float left, float top, int width, int height, int strength,
             juce::PixelRGB colour) const {
        const int x0 = static_cast<int>(left), y0 = static_cast<int>(top);
        for (int y = juce::jmax(0, y0); y < juce::jmin(height_, y0 + height); ++y)
            for (int x = juce::jmax(0, x0); x < juce::jmin(width_, x0 + width); ++x) {
                auto& target = *reinterpret_cast<juce::PixelRGB*>(pixels.getPixelPointer(x, y));
                const int light = (light_[static_cast<size_t>(y * width_ + x)] * strength) >> 8;
                const auto blend = [light, strength](int below, int own) {
                    const int kept = strength == 0 ? below * 2 / 5 : (below * (256 - strength)) >> 8;
                    return static_cast<juce::uint8>(juce::jmin(255, kept + ((own * light) >> 8)));
                };
                target.setARGB(255, blend(target.getRed(), colour.getRed()),
                               blend(target.getGreen(), colour.getGreen()), blend(target.getBlue(), colour.getBlue()));
            }
    }

    juce::Image canvas_, metal_;
    int width_ = 0, height_ = 0;
    float middleX_ = 0, middleY_ = 0;
    std::vector<juce::uint16> light_;  // 256 is all of it
    std::vector<Grain> grains_;
    Axis across_, down_;
    float mix_ = 0;
    std::array<float, pbus::kBands> average_{}, hits_{}, hum_{};
    float amount_ = 1;
    float turning_ = 0;  // how much the knob shakes the plate
    juce::uint32 seed_ = 0x2545f491;
    bool settled_ = false, flying_ = false;
};

}  // namespace view
