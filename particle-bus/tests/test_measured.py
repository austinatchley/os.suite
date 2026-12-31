"""Master against measurements of the reference plugin (docs/RESEARCH.md): 48 kHz, its limiter off."""
import engine
import numpy as np
import pytest
from engine import FS

AMOUNTS = (50, 100, 150, 200)
TONES = {"low": 50, "mid": 700, "high": 10000}   # Hz, on the plateau of each band
# Gain in dB of a quiet signal at AMOUNTS
CENTRE_GAIN = {"low": (1.5, 2.8, 3.5, 4.1), "mid": (2.0, 3.6, 4.9, 6.1), "high": (0.7, 1.0, 2.05, 3.0)}
SIDE_GAIN = {"low": (1.5, 2.8, 3.5, 4.1), "mid": (2.1, 3.6, 5.3, 7.3), "high": (2.3, 4.05, 5.7, 6.8)}
# Gain in dB of a centred sine at Amount 100, peaking at -40, -36 ... 0 dBFS
LEVELS = range(-40, 1, 4)
CURVES = {60: (2.8, 2.8, 2.8, 2.8, 2.8, 2.6, 2.4, 2.0, 1.3, 0.0, -2.5),
          700: (3.6, 3.5, 3.3, 2.9, 2.4, 1.8, 1.1, 0.2, -0.9, -2.2, -3.9),
          8000: (1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.9, 0.4, -1.4, -3.2, -5.0)}
CURVE_TOLERANCE = {60: 0.2, 700: 0.5, 8000: 0.7}   # how far we may be off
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
    measured = dict(zip(LEVELS, CURVES[hz], strict=True))
    ours = {db: gain(hz, db) for db in measured}
    print(hz, {db: round(float(value), 2) for db, value in ours.items()})
    assert ours == pytest.approx(measured, abs=CURVE_TOLERANCE[hz])


@pytest.mark.parametrize("hz", THIRD_HARMONIC)
def test_third_harmonic_follows_level(hz):
    for level_db, expected in THIRD_HARMONIC[hz].items():
        y = engine.render(sine(hz, level_db), "limiter=0")
        assert level(y, 3 * hz) - level(y, hz) == pytest.approx(expected, abs=3)
        assert level(y, 2 * hz) - level(y, hz) < -100


@pytest.mark.parametrize("fs", [44100, 48000, 96000])
@pytest.mark.parametrize("hz", [7100, 9100, 11100])
def test_loud_highs_make_no_false_tones(hz, fs):
    """Harmonics above half the sample rate would fold back as tones that don't belong to the note."""
    x = 0.8 * np.sin(2 * np.pi * hz * np.arange(3 * fs) / fs)
    y = engine.render(np.column_stack([x, x]), "limiter=0", fs=fs)[-fs:, 0]
    power = np.abs(np.fft.rfft(y * np.blackman(fs))) ** 2   # 1 Hz apart
    tone = power[hz - 3:hz + 4].sum()
    for harmonic in range(0, fs // 2 + 1, hz):
        power[max(0, harmonic - 20):harmonic + 21] = 0
    assert 10 * np.log10(power.sum() / tone) < -70
