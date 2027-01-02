// The true-peak interpolator (Interpolator.h) against the formula it speeds up.
#include "Helpers.h"

#include "osl/Interpolator.h"

TEST_CASE("the interpolator gives every design's plain convolution") {
    const test::Audio input = test::bassAndNoise(500, 1);
    std::vector<osl::tpfir::Design> designs(std::begin(osl::tpfir::kRateDesigns), std::end(osl::tpfir::kRateDesigns));
    designs.push_back(osl::tpfir::kShipped);
    designs.push_back(osl::tpfir::kMeter44100);
    osl::Interpolator interpolator;  // reused: prepare() must leave nothing behind
    for (const auto& design : designs) {
        CAPTURE(design.rate);
        CAPTURE(design.taps);
        interpolator.prepare(design);
        double largestError = 0;
        for (int i = 0; i < input.frames(); ++i) {
            interpolator.push(static_cast<double>(input.left[i]), static_cast<double>(input.right[i]));
            for (int phase = 0; phase < design.os; ++phase) {
                double left = 0, right = 0;
                for (int tap = phase, age = 0; tap < design.taps && age <= i; tap += design.os, ++age) {
                    left += design.h[tap] * static_cast<double>(input.left[i - age]);
                    right += design.h[tap] * static_cast<double>(input.right[i - age]);
                }
                largestError = std::max({largestError, std::abs(interpolator.point(0, phase) - left),
                                         std::abs(interpolator.point(1, phase) - right)});
            }
        }
        CHECK(largestError < 1e-13);
    }
}
