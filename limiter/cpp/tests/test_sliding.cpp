// The sliding-window building blocks (Dsp.h) against the plain versions they speed up.
#include <random>

#include "Helpers.h"

#include "osl/Dsp.h"

namespace {

// Pushes noise, ramps and equal samples. windowAt(i) is the window for sample i. Returns how many results differ
// from a search through the whole window. A sample that has left the window stays out when the window grows again.
template <bool IsMax, class WindowAt>
int countWrong(osl::SlidingExtreme<IsMax>& sliding, int samples, WindowAt windowAt) {
    std::mt19937 random(1);
    std::uniform_real_distribution<double> uniform(-1, 1);
    std::vector<double> pushed;
    int oldest = 0, wrong = 0;
    for (int i = 0; i < samples; ++i) {
        const int kind = (i / 300) % 4;  // the ramps fill the deque for one direction and empty it for the other
        pushed.push_back(kind == 0 ? uniform(random) : kind == 1 ? i % 300 : kind == 2 ? -(i % 300) : i % 3);
        const int window = windowAt(i);
        oldest = std::max(oldest, i + 1 - std::max(window, 1));
        const auto first = pushed.begin() + oldest;
        const double expected = IsMax ? *std::max_element(first, pushed.end()) : *std::min_element(first, pushed.end());
        wrong += sliding.push(pushed.back(), window) != expected;
    }
    return wrong;
}

template <bool IsMax>
void checkSlidingExtreme() {
    osl::SlidingExtreme<IsMax> sliding;  // reused: prepare() and reset() must leave nothing behind
    for (const int maxWindow : {1, 2, 3, 6, 7, 22, 24, 48, 62, 63, 64, 200}) {
        CAPTURE(IsMax);
        CAPTURE(maxWindow);
        sliding.prepare(maxWindow);
        CHECK(countWrong(sliding, 3000, [&](int) { return maxWindow; }) == 0);
        sliding.reset();
        std::mt19937 random(2);
        std::uniform_int_distribution<int> anyWindow(0, maxWindow);  // 0 counts as 1
        CHECK(countWrong(sliding, 3000, [&](int) { return anyWindow(random); }) == 0);
        sliding.reset();
        // between the longest window and the shortest, at once and step by step
        CHECK(countWrong(sliding, 3000, [&](int i) { return i % 500 < 250 ? maxWindow : 1; }) == 0);
        sliding.reset();
        CHECK(countWrong(sliding, 3000,
                         [&](int i) { return 1 + std::abs(i % (2 * maxWindow) - maxWindow) % maxWindow; }) == 0);
    }
}

}  // namespace

TEST_CASE("the sliding maximum and minimum match a plain search, with fixed and changing windows") {
    checkSlidingExtreme<true>();
    checkSlidingExtreme<false>();
}

TEST_CASE("the sliding FIR gives the plain weighted sum") {
    std::mt19937 random(3);
    std::uniform_real_distribution<double> uniform(0, 1);
    osl::SlidingFir fir;  // reused: prepare() must leave nothing behind
    for (const int taps : {1, 2, 3, 4, 5, 22, 24, 44, 48, 96}) {
        CAPTURE(taps);
        std::vector<double> weights;
        for (int k = 0; k < taps; ++k)
            weights.push_back(uniform(random) / taps);
        fir.prepare(weights);
        fir.reset(0.5);
        std::vector<double> newestFirst(weights.size(), 0.5);
        double largestError = 0;
        for (int i = 0; i < 1000; ++i) {
            newestFirst.insert(newestFirst.begin(), uniform(random));
            newestFirst.pop_back();
            double sum = 0;
            for (size_t k = 0; k < weights.size(); ++k)
                sum += weights[k] * newestFirst[k];
            largestError = std::max(largestError, std::abs(fir.push(newestFirst.front()) - sum));
        }
        CHECK(largestError < 1e-14);
    }
}
