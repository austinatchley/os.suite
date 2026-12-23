"""Master against measurements of The God Particle (docs/RESEARCH.md): 48 kHz, its limiter off."""
import numpy as np
import pytest

import engine
from engine import FS

AMOUNTS = (50, 100, 150, 200)
TONES = {"low": 50, "mid": 700, "high": 10000}   # Hz, on the plateau of each band
# Gain in dB of a quiet signal at AMOUNTS
CENTRE_GAIN = {"low": (1.5, 2.8, 3.5, 4.1), "mid": (2.0, 3.6, 4.9, 6.1), "high": (0.7, 1.0, 2.05, 3.0)}
SIDE_GAIN = {"low": (1.5, 2.8, 3.5, 4.1), "high": (2.3, 4.05, 5.7, 6.8)}
# Gain in dB of a centred sine at Amount 100, peaking at -40, -36 ... 0 dBFS
LEVELS = range(-40, 1, 4)
CURVES = {60: (2.8, 2.8, 2.8, 2.8, 2.8, 2.6, 2.4, 2.0, 1.3, 0.0, -2.5),
          700: (3.6, 3.5, 3.3, 2.9, 2.4, 1.8, 1.1, 0.2, -0.9, -2.2, -3.9),
          8000: (1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.9, 0.4, -1.4, -3.2, -5.0)}
# How far we may be off: the highs keep less saturation than the original, to limit aliasing
CURVE_TOLERANCE = {60: 0.2, 700: 0.5, 8000: 0.7}
HIGHEST_LEVEL = {60: 0, 700: 0, 8000: -8}   # dBFS; above it the highs differ by 1 to 2 dB
THIRD_HARMONIC = {60: {-20: -55, -12: -39, -4: -24, 0: -16}, 700: {-20: -56, -12: -43, -4: -30, 0: -23}}


def sine(hz, level_db, side=False, seconds=4):
    x = 10 ** (level_db / 20) * np.sin(2 * np.pi * hz * np.arange(seconds * FS) / FS)
    return np.column_stack([x, -x if side else x])


def level(y, hz):
    last = y[-FS:, 0]
    window = np.hanning(FS)
    carrier = np.exp(-2j * np.pi * hz * np.arange(FS) / FS)
    return engine.db((last * window * carrier).sum() / (window.sum() / 2))


def gain(hz, level_db, side=False, amount=100):
    return level(engine.render(sine(hz, level_db, side), "limiter=0", f"amount={amount}"), hz) - level_db


@pytest.mark.parametrize("band", TONES)
def test_quiet_gain_follows_amount(band):
    ours = [gain(TONES[band], -50, amount=amount) for amount in AMOUNTS]
    assert ours == pytest.approx(CENTRE_GAIN[band], abs=0.3)


@pytest.mark.parametrize("band", SIDE_GAIN)
def test_quiet_side_gain_follows_amount(band):
    ours = [gain(TONES[band], -50, side=True, amount=amount) for amount in AMOUNTS]
    assert ours == pytest.approx(SIDE_GAIN[band], abs=0.3)


@pytest.mark.parametrize("hz", CURVES)
def test_gain_follows_level(hz):
    measured = {db: value for db, value in zip(LEVELS, CURVES[hz]) if db <= HIGHEST_LEVEL[hz]}
    ours = {db: gain(hz, db) for db in measured}
    print(hz, {db: round(float(value), 2) for db, value in ours.items()})
    assert ours == pytest.approx(measured, abs=CURVE_TOLERANCE[hz])


@pytest.mark.parametrize("hz", THIRD_HARMONIC)
def test_third_harmonic_follows_level(hz):
    for level_db, expected in THIRD_HARMONIC[hz].items():
        y = engine.render(sine(hz, level_db), "limiter=0")
        assert level(y, 3 * hz) - level(y, hz) == pytest.approx(expected, abs=3)
        assert level(y, 2 * hz) - level(y, hz) < -100
