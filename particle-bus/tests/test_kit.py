"""The kit must recover settings we know: it measures our own engine, limiter off."""
import os
import sys

import engine
import pytest

sys.path.insert(0, os.path.join(engine.ROOT, "kit"))
import kit

CLEAN = ["low_mix=1", "mid_mix=1", "high_mix=1",
         "low_saturation=0", "mid_saturation=0", "high_saturation=0",
         "low_peak_threshold=24", "mid_peak_threshold=24", "high_peak_threshold=24"]

STRONG = ["low_threshold=-25", "low_ratio=4", "high_threshold=-25", "high_ratio=4"]   # so the kit sees the band edges


@pytest.fixture(scope="module")
def measure(tmp_path_factory):
    folder = tmp_path_factory.mktemp("kit")
    reference, render, done = str(folder / "kit.wav"), str(folder / "render.wav"), {}
    kit.make(reference)

    def run(*settings):
        if settings not in done:
            engine.render_file(reference, render, "limiter=0", *settings)
            done[settings] = kit.analyze(reference, render)
        return done[settings]
    return run


def test_amount_zero_reads_as_no_change(measure):
    readings = measure("amount=0")
    assert readings["late (samples)"] == 0
    changed = {k: v for k, v in readings.items() if ("tone" in k or "gain" in k) and abs(v) > 0.1}
    assert not changed


# At 161 Hz our band split is less steep than the kit assumes: its filters are only 6 ms long
@pytest.mark.parametrize("low, high, low_tolerance", [(161, 2520, 0.25), (300, 4000, 0.1)])
def test_recovers_the_crossovers(measure, low, high, low_tolerance):
    readings = measure(*STRONG, f"low_crossover={low}", f"high_crossover={high}")
    assert readings["crossover low/mid (Hz)"] == pytest.approx(low, rel=low_tolerance)
    assert readings["crossover mid/high (Hz)"] == pytest.approx(high, rel=0.1)


def test_recovers_makeup_ratio_and_width(measure):
    readings = measure(*CLEAN, "mid_threshold=-25", "mid_ratio=2", "mid_makeup=8.5",
                       "high_threshold=-18", "high_ratio=3.2")
    slope = {band: (readings[f"{band}: gain at 0 dB"] - readings[f"{band}: gain at -10 dB"]) / 10
             for band in kit.BAND_TONES}
    assert readings["mid: gain at -40 dB"] == pytest.approx(8.5, abs=0.15)
    assert slope["mid"] == pytest.approx(1 / 2.0 - 1, abs=0.04)   # the other bands leak a little
    assert slope["high"] == pytest.approx(1 / 3.2 - 1, abs=0.04)
    width = readings["tone, side, -50 dB, 10000 Hz"] - readings["tone, centre, -50 dB, 10000 Hz"]
    assert width == pytest.approx(3, abs=0.1)


def test_tells_time_constants_apart(measure):
    slow, fast = measure(), measure("mid_release=40", "mid_attack=200")
    assert fast["mid: release 63 % (ms)"] < 0.5 * slow["mid: release 63 % (ms)"]
    assert fast["mid: attack 63 % (ms)"] > 1.5 * slow["mid: attack 63 % (ms)"]


def test_tells_stereo_from_centre_detection(measure):
    side, centre = "1 kHz at -8 dB, side only: gain", "1 kHz at -8 dB, centre only: gain"
    linked, centre_only = measure("detect_centre=0"), measure()
    assert linked[side] == pytest.approx(linked[centre], abs=0.3)
    assert centre_only[side] > centre_only[centre] + 3
