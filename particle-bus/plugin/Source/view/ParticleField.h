// The music as particles in orbit around the Amount knob. Lows circle close and slow, highs far and fast.
// A band's level lights its particles and throws them outward; its compression pulls them back in.
#pragma once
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

class ParticleField : public juce::Component {
public:
    struct Band {
        float level = 0;        // 0 silent to 1 loud
        float reductionDb = 0;  // now
    };

    ParticleField() {
        setInterceptsMouseClicks(false, false);
        juce::Random random(10);
        for (int i = 0; i < kParticles; ++i) {
            Particle p;
            p.band = i % pbus::kBands;
            p.angle = random.nextFloat() * juce::MathConstants<float>::twoPi;
            p.place = random.nextFloat();
            p.size = 0.7f + 1.5f * std::pow(random.nextFloat(), 3.0f);
            p.phase = random.nextFloat() * juce::MathConstants<float>::twoPi;
            p.rank = random.nextFloat();
            particles_.push_back(p);
        }
        makeStamp();
    }

    void resized() override { prepareCanvas(); }

    // One frame. `amount` is 0 to 2.
    void advance(const std::array<Band, pbus::kBands>& bands, float amount) {
        float energy = 0;
        for (size_t i = 0; i < bands.size(); ++i) {
            auto& shown = shown_[i];
            shown.level += (bands[i].level > shown.level ? 0.6f : 0.12f) * (bands[i].level - shown.level);
            shown.reductionDb += 0.35f * (bands[i].reductionDb - shown.reductionDb);
            energy += shown.level;
        }
        const float before = amount_;
        amount_ += 0.25f * (amount - amount_);
        if (energy < 0.01f && std::abs(amount_ - before) < 0.001f && painted_)
            return;  // silent and still: nothing to redraw
        for (auto& p : particles_) {
            const float level = shown_[static_cast<size_t>(p.band)].level;
            const float speed = 0.0022f + 0.0022f * static_cast<float>(p.band);
            p.angle += speed * (1 + 0.6f * p.rank) * (0.3f + level * (0.8f + amount_));
            p.phase += 0.05f + 0.12f * p.rank;
        }
        painted_ = true;
        render();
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
    static constexpr int kParticles = 720;
    static constexpr int kPixels = 2;         // of the canvas per point: sharp on a high-resolution screen
    static constexpr int kStamp = 129;        // samples across the stored glow
    static constexpr float kStretch = 1.22f;  // the orbits are a little wider than high

    struct Particle {
        int band = 0;
        float angle = 0;
        float place = 0;  // where in the band's ring
        float size = 1;
        float phase = 0;  // twinkle
        float rank = 0;   // the order in which particles appear as Amount rises
    };

    struct Light {
        float r = 0, g = 0, b = 0;
    };
    static Light lightOf(juce::Colour colour) {
        return {colour.getFloatRed() * 255, colour.getFloatGreen() * 255, colour.getFloatBlue() * 255};
    }

    // One round glow: a bright core with a wide, faint halo.
    void makeStamp() {
        for (int y = 0; y < kStamp; ++y)
            for (int x = 0; x < kStamp; ++x) {
                const float dx = 2.0f * static_cast<float>(x) / (kStamp - 1) - 1;
                const float dy = 2.0f * static_cast<float>(y) / (kStamp - 1) - 1;
                const float r = juce::jmin(1.0f, std::sqrt(dx * dx + dy * dy));
                const float edge = (1 - r) * (1 - r);
                stamp_[static_cast<size_t>(y * kStamp + x)] = edge * (0.30f + 1.0f * std::exp(-11 * r * r));
            }
    }

    // What doesn't change from frame to frame: how much light each pixel lets through, and the haze's shape.
    void prepareCanvas() {
        width_ = getWidth() * kPixels;
        height_ = getHeight() * kPixels;
        if (width_ <= 0 || height_ <= 0)
            return;
        canvas_ = juce::Image(juce::Image::RGB, width_, height_, true, juce::SoftwareImageType());
        const auto count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
        light_.assign(count, {});
        mask_.resize(count);
        haze_.resize(count);
        const float middleX = 0.5f * static_cast<float>(getWidth());
        const float middleY = 0.5f * static_cast<float>(getHeight());
        for (int y = 0; y < height_; ++y)
            for (int x = 0; x < width_; ++x) {
                const float dx = static_cast<float>(x) / kPixels - middleX;
                const float dy = static_cast<float>(y) / kPixels - middleY;
                const float radius = std::sqrt(dx * dx / (kStretch * kStretch) + dy * dy);
                const auto i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                // Dark towards the edges, like a lens, and behind the title and the value to keep them readable
                const float lens = juce::jlimit(0.0f, 1.0f, (1.25f * middleX - std::sqrt(dx * dx + dy * dy)) / 50);
                const float title = shade(dx, dy + middleY - 22, 80, 20);
                const float reading = shade(dx, dy - 113, 100, 30);
                mask_[i] = lens * title * reading;
                haze_[i] = std::exp(-radius * radius / (2 * 72.0f * 72.0f));
            }
        render();
    }
    // 1 far away, about 0.15 in the middle of a soft ellipse
    static float shade(float dx, float dy, float halfWidth, float halfHeight) {
        const float x = dx / halfWidth, y = dy / halfHeight;
        return 1 - 0.85f * std::exp(-1.5f * (x * x + y * y) * (x * x + y * y));
    }

    // Light adds up, as it does in the dark. Straight into pixels: drawing 700 images a frame cost ten times more.
    void render() {
        if (!canvas_.isValid())
            return;
        // A lamp behind the knob, which breathes with the music
        float energy = 0;
        for (const auto& band : shown_)
            energy += band.level / pbus::kBands;
        const auto lamp = lightOf(juce::Colour(0xff2f8f86));
        const float strength = 0.62f * energy * juce::jmin(1.0f, 0.3f + amount_);
        const Light glow{strength * lamp.r, strength * lamp.g, strength * lamp.b};
        for (size_t i = 0; i < light_.size(); ++i)
            light_[i] = {haze_[i] * glow.r, haze_[i] * glow.g, haze_[i] * glow.b};
        for (const auto& p : particles_)
            addParticle(p);

        const auto base = lightOf(ui::col::well);
        juce::Image::BitmapData pixels(canvas_, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < height_; ++y) {
            auto* line = pixels.getLinePointer(y);
            for (int x = 0; x < width_; ++x, line += pixels.pixelStride) {
                const auto i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
                const auto level = [this, i](float background, float light) {
                    return static_cast<juce::uint8>(juce::jmin(255.0f, background + mask_[i] * light));
                };
                reinterpret_cast<juce::PixelRGB*>(line)->setARGB(
                    255, level(base.r, light_[i].r), level(base.g, light_[i].g), level(base.b, light_[i].b));
            }
        }
    }

    void addParticle(const Particle& p) {
        const auto& band = shown_[static_cast<size_t>(p.band)];
        // More particles come out as Amount rises
        const float visible = juce::jlimit(0.12f, 1.0f, 1.0f + 5.0f * (0.30f + 0.45f * amount_ - p.rank));
        const float ring = 96.0f + 20.0f * static_cast<float>(p.band) + 62.0f * p.place;
        const float push = band.level * (8.0f + 30.0f * p.rank) * (0.6f + 0.4f * amount_);
        const float pull = 3.5f * band.reductionDb;
        const float radius = juce::jmax(84.0f, ring + push - pull);
        const float x = kPixels * (0.5f * static_cast<float>(getWidth()) + kStretch * radius * std::cos(p.angle));
        const float y = kPixels * (0.5f * static_cast<float>(getHeight()) + radius * std::sin(p.angle));

        const float twinkle = 0.65f + 0.35f * std::sin(p.phase);
        const float strength = visible * twinkle * (0.30f + 1.3f * band.level);
        const float reach = kPixels * p.size * (3.0f + 4.6f * band.level);
        addStamp(x, y, reach, strength, lightOf(bandColour(p.band)));
    }

    void addStamp(float x, float y, float reach, float strength, Light colour) {
        const int left = juce::jmax(0, static_cast<int>(std::ceil(x - reach)));
        const int right = juce::jmin(width_ - 1, static_cast<int>(std::floor(x + reach)));
        const int top = juce::jmax(0, static_cast<int>(std::ceil(y - reach)));
        const int bottom = juce::jmin(height_ - 1, static_cast<int>(std::floor(y + reach)));
        const float scale = 0.5f * (kStamp - 1) / reach;
        for (int row = top; row <= bottom; ++row) {
            const int v = juce::roundToInt((static_cast<float>(row) - y + reach) * scale);
            for (int column = left; column <= right; ++column) {
                const int u = juce::roundToInt((static_cast<float>(column) - x + reach) * scale);
                const float add = strength * stamp_[static_cast<size_t>(v * kStamp + u)];
                auto& light =
                    light_[static_cast<size_t>(row) * static_cast<size_t>(width_) + static_cast<size_t>(column)];
                light.r += add * colour.r;
                light.g += add * colour.g;
                light.b += add * colour.b;
            }
        }
    }

    juce::Image canvas_;
    int width_ = 0, height_ = 0;
    std::vector<Light> light_;
    std::vector<float> mask_, haze_;
    std::array<float, static_cast<size_t>(kStamp) * kStamp> stamp_{};
    std::vector<Particle> particles_;
    std::array<Band, pbus::kBands> shown_{};
    float amount_ = 1;
    bool painted_ = false;
};

}  // namespace view
