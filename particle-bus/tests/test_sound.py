"""The whole chain on real material: the true-peak ceiling when pushed, and what drum hits keep."""
import numpy as np
import pytest

import engine
from engine import FS

PRESETS = ("Master", "Drum Bus")
PUSHED = ("amount=200", "limiter_drive=12")
CEILING_DB = -0.6
REFERENCE_TOLERANCE_DB = 0.05


def peaking_at(x, level_db):
    return x * 10 ** (level_db / 20) / np.abs(x).max()


def drum_loop():
    kick, snare, hats = (engine.corpus("src_" + name) for name in ("kick", "snare", "hats"))
    frames = min(len(kick), len(snare), len(hats))
    return kick[:frames] + 0.8 * snare[:frames] + 0.5 * hats[:frames]


def noise(fs):
    return np.random.default_rng(1).normal(size=(2 * fs, 2))


@pytest.mark.parametrize("preset", PRESETS)
@pytest.mark.parametrize("name", ["mix_edm", "mix_acoustic", "src_kick", "src_hats", "drum loop", "noise"])
def test_the_ceiling_holds_when_pushed(preset, name):
    x = {"drum loop": drum_loop, "noise": lambda: noise(FS)}.get(name, lambda: engine.corpus(name))()
    y = engine.render(peaking_at(x, -3), *PUSHED, preset=preset)
    assert engine.true_peak_db(y) < CEILING_DB + REFERENCE_TOLERANCE_DB


@pytest.mark.parametrize("fs", [44100, 88200, 96000, 192000])
def test_the_ceiling_holds_at_every_sample_rate(fs):
    y = engine.render(peaking_at(noise(fs), -3), *PUSHED, fs=fs)
    assert engine.true_peak_db(y) < CEILING_DB + REFERENCE_TOLERANCE_DB


def hit_over_body_db(x, hits):
    """Median over the hits: the peak of the first 15 ms over the RMS level of the next 80 ms."""
    ms = FS // 1000
    peaks = [np.abs(x[i:i + 15 * ms]).max() for i in hits]
    bodies = [np.sqrt((x[i + 20 * ms:i + 100 * ms] ** 2).mean()) for i in hits]
    return float(np.median(engine.db(np.array(peaks) / np.array(bodies))))


def hit_positions(x):
    """Where the level jumps by 6 dB or more, at least 120 ms apart."""
    step = FS // 1000
    level = np.abs(x).max(axis=1)[:len(x) // step * step].reshape(-1, step).max(axis=1)
    recent = np.array([level[max(0, i - 20):i].max(initial=0) for i in range(len(level))])
    hits = []
    for i in np.flatnonzero((level > 0.3 * level.max()) & (level > 2 * recent)):
        if i + 100 < len(level) and (not hits or i - hits[-1] >= 120):
            hits.append(i)
    return [i * step for i in hits]


@pytest.mark.parametrize("preset", PRESETS)
@pytest.mark.parametrize("name", ["kick", "drum loop"])
def test_drum_hits_survive_at_amount_100(preset, name):
    x = peaking_at(drum_loop() if name == "drum loop" else engine.corpus("src_kick"), -4)
    hits = hit_positions(x)
    assert len(hits) > 5
    lost = hit_over_body_db(x, hits) - hit_over_body_db(engine.render(x, preset=preset), hits)
    assert lost < 1.5


@pytest.mark.parametrize("name", ["mix_edm", "mix_acoustic"])
def test_loudness_matching_removes_the_level_advantage(name):
    x = peaking_at(engine.corpus(name), -4)

    def rms_change(*settings):
        y = engine.render(x, *settings)
        late = slice(len(x) // 2, None)
        return engine.db(y[late].std() / x[late].std())

    assert rms_change("limiter_drive=6") > 4
    assert abs(rms_change("limiter_drive=6", "match_loudness=1")) < 1.5
