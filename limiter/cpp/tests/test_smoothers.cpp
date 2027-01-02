// The smoothers of issue #42: switched off they are the cascade, switched on they leave the TP stage less to do.
#include "Helpers.h"

namespace {

struct Run {
    test::Audio audio;
    double tpGrMax = 0;
};

Run render(const std::vector<std::string>& settings, const test::Audio& input) {
    osl::Limiter limiter;
    limiter.prepare(48000, 512, test::configWith(settings));
    test::Audio audio = input;
    test::process(limiter, audio, 512);
    return {audio, limiter.maxTpGr()};
}

// The same input as the other tests, driven hard: peaks about 7 dB over the ceiling.
test::Audio hotInput() {
    test::Audio audio = test::bassAndNoise(2 * 48000, 5);
    for (auto* channel : {&audio.left, &audio.right})
        for (float& sample : channel->items)
            sample *= 2.0f;
    return audio;
}

// Each smoother with the setting that switches its own behaviour off.
const std::vector<std::vector<std::string>> kSwitchedOff = {
    {"smoother.type=cascade_adaptive", "smoother.margin_db=1e9"},
    {"smoother.type=cascade_capped", "smoother.max_lag_db=1e9"},
    {"smoother.type=cascade_asym", "smoother.attack_ms=1e9"},
};

const std::vector<std::string> kSwitchedOn[] = {
    {"smoother.type=cascade_adaptive"},
    {"smoother.type=cascade_capped"},
    {"smoother.type=cascade_asym"},
};

}  // namespace

TEST_CASE("switched off, the issue #42 smoothers are the cascade, sample for sample") {
    const test::Audio input = hotInput();
    for (const char* character : {"character=0", "character=0.3", "character=1"})
        for (const char* order : {"smoother.order=2", "smoother.order=3"}) {
            const Run reference = render({"smoother.type=cascade", order, character}, input);
            for (auto settings : kSwitchedOff) {
                settings.push_back(order);
                settings.push_back(character);
                CAPTURE(settings.front());
                CAPTURE(character);
                CAPTURE(order);
                const Run run = render(settings, input);
                CHECK(run.audio.left.items == reference.audio.left.items);
                CHECK(run.audio.right.items == reference.audio.right.items);
            }
        }
}

TEST_CASE("switched on, the issue #42 smoothers leave the TP stage less to do") {
    const test::Audio input = hotInput();
    const Run reference = render({"smoother.type=cascade", "smoother.order=3", "character=0.3"}, input);
    for (const auto& switchedOn : kSwitchedOn) {
        auto settings = switchedOn;  // a copy, to add to
        settings.push_back("smoother.order=3");
        settings.push_back("character=0.3");
        CAPTURE(settings.front());
        const Run run = render(settings, input);
        CHECK(run.tpGrMax < reference.tpGrMax);
        CHECK(test::truePeakDb(run.audio) <= test::kCeilingDb + test::kTruePeakToleranceDb);
    }
}

TEST_CASE("the capped cascade's soft maximum is continuous and never below either input") {
    for (const double knee : {0.0, 0.5, 2.0})
        for (int step = -12; step <= 12; ++step) {
            const double a = 0.25 * step;
            const double value = osl::CappedCascadeSmoother::softMax(a, 0, knee);
            CHECK(value >= std::max(a, 0.0));
            CHECK(value <= std::max(a, 0.0) + knee / 4 + 1e-12);
        }
}

TEST_CASE("the capped cascade leaves audio under the ceiling alone, whatever its knee") {
    test::Audio quiet = test::bassAndNoise(48000, 5);
    for (auto* channel : {&quiet.left, &quiet.right})
        for (float& sample : channel->items)
            sample *= 0.05f;
    const Run reference = render({"smoother.type=cascade"}, quiet);
    for (const char* lag : {"smoother.max_lag_db=0", "smoother.max_lag_db=0.25", "smoother.max_lag_db=1"})
        for (const char* knee : {"smoother.knee_db=0", "smoother.knee_db=0.5", "smoother.knee_db=2"}) {
            CAPTURE(lag);
            CAPTURE(knee);
            const Run run = render({"smoother.type=cascade_capped", lag, knee}, quiet);
            CHECK(run.audio.left.items == reference.audio.left.items);
            CHECK(run.audio.right.items == reference.audio.right.items);
        }
}
