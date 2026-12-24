"""The whole chain on real material: the true-peak ceiling when pushed, and what drum hits keep."""
import numpy as np
import pytest
from scipy import signal

import engine
from engine import FS

PRESETS = ("Master", "Drum Bus")
PUSHED = ("limiter=1", "amount=200", "limiter_drive=12")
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

    assert rms_change("limiter=1", "limiter_drive=6") > 4
    assert abs(rms_change("limiter=1", "limiter_drive=6", "match_loudness=1")) < 1.5


@pytest.mark.parametrize("peak_db", [-12, -6, 0])
def test_amount_keeps_the_punch_of_drums(peak_db):
    """Amount 100 keeps the crest factor of the input. (The reference plugin: 0 to +0.1 dB.) Crossovers that shift
    the phase would cost about 1 dB here."""
    def crest_db(x):
        return engine.db(np.abs(x).max() / np.sqrt((x ** 2).mean()))

    x = peaking_at(drum_loop(), peak_db)
    assert crest_db(engine.render(x)) > crest_db(x) - 0.3


def test_peaks_above_full_scale_survive_without_the_limiter():
    t = np.arange(2 * FS) / FS
    x = np.column_stack([4 * np.sin(2 * np.pi * 700 * t)] * 2)   # +12 dBFS
    assert np.abs(engine.render(x, "amount=0")[FS:]).max() == pytest.approx(4, rel=0.001)
    mix = peaking_at(engine.corpus("mix_edm"), 0)
    assert np.abs(engine.render(mix, "amount=0", "input=6")).max() > 1.5


@pytest.mark.parametrize("name", ["mix_edm", "mix_acoustic"])
def test_export_then_master_with_os_limiter(name):
    """The intended use: export without a limiter as 32-bit float, then os.limiter in the master project."""
    x = peaking_at(engine.corpus(name), -1)
    export_first = engine.render_os_limiter(engine.render(x), "input_gain_db=6")
    # The same 6 dB of drive, 5 of them into the companion's limiter, as the reference plugin does by default
    limited_twice = engine.render_os_limiter(engine.render(x, "limiter=1", "limiter_drive=5"), "input_gain_db=1")
    for y in (export_first, limited_twice):
        assert engine.true_peak_db(y) < CEILING_DB + REFERENCE_TOLERANCE_DB

    def crest_db(y):
        return engine.db(np.abs(y).max() / y.std())

    loudness_difference_db = engine.db(export_first.std() / limited_twice.std())
    print(name, "limited once / twice: crest", crest_db(export_first), crest_db(limited_twice),
          "RMS difference", loudness_difference_db)
    assert crest_db(export_first) > crest_db(limited_twice) - 0.1
    assert abs(loudness_difference_db) < 0.5


def played_drum_loop():
    """The drum loop with hits of uneven strength, over 8 dB, as a drummer plays them."""
    x = drum_loop()
    beat = FS // 4
    strength = 10 ** (np.random.default_rng(3).uniform(-7, 1, len(x) // beat + 1) / 20)
    envelope = np.repeat(strength, beat)[:len(x)]
    smooth = signal.butter(1, 30, fs=FS, output="sos")
    return x * signal.sosfiltfilt(smooth, envelope)[:, None]


def test_drum_bus_glues_with_medium_punch():
    x = peaking_at(played_drum_loop(), -4.5)
    y = engine.render(x, "limiter=0", preset="Drum Bus")

    def unevenness_db(audio):
        beat = FS // 4
        beats = audio[beat:len(audio) // beat * beat].reshape(-1, beat, 2)
        return engine.db(np.sqrt((beats ** 2).mean(axis=(1, 2)))).std()

    hits = hit_positions(x)
    punch_db = hit_over_body_db(y, hits) - hit_over_body_db(x, hits)
    print("unevenness", unevenness_db(x), unevenness_db(y), "punch", punch_db)
    assert unevenness_db(y) < 0.85 * unevenness_db(x)
    assert 0.5 < punch_db < 2
