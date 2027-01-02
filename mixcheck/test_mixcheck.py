"""Checks mixcheck on signals whose answers are known. Run: pytest mixcheck"""
import json

import numpy as np
import pytest
from scipy.io import wavfile

import mixcheck

RATE = mixcheck.RATE


def noise(seconds=12, seed=0):
    return np.random.default_rng(seed).normal(0, 0.05, (seconds * RATE, 2))


def write(path, audio):
    wavfile.write(path, RATE, audio.astype(np.float32))
    return path


@pytest.fixture(autouse=True)
def own_cache(tmp_path, monkeypatch):
    monkeypatch.setenv("XDG_CACHE_HOME", str(tmp_path / "cache"))
    monkeypatch.delenv("MIXCHECK_REFS", raising=False)


def sine(hz, peak, seconds=12):
    return peak * np.sin(2 * np.pi * hz * np.arange(seconds * RATE) / RATE)


def test_loudness_of_a_known_sine(tmp_path):
    # BS.1770: a 997 Hz sine at -20 dBFS in both channels reads -20 LUFS
    tone = sine(997, 0.1)
    result = mixcheck.measure(write(tmp_path / "a.wav", np.stack([tone, tone], 1)))
    assert result["integrated"] == pytest.approx(-20, abs=0.15)
    assert result["loudest_3s"] == pytest.approx(-20, abs=0.15)
    assert result["true_peak"] == pytest.approx(-20, abs=0.15)
    assert result["plr"] == pytest.approx(0, abs=0.2)


def test_tone_ignores_gain_and_finds_a_boost():
    low, high = sine(700, 0.1), sine(3000, 0.1)
    flat = np.stack([low + high] * 2, 1)
    boosted = np.stack([low + 2 * high] * 2, 1)
    a, quiet, b = (mixcheck.spectrum_metrics(x)["tone"] for x in (flat, flat / 4, boosted))
    assert [a[4], a[6]] == pytest.approx([quiet[4], quiet[6]], abs=0.01)
    assert (b[6] - b[4]) - (a[6] - a[4]) == pytest.approx(6.02, abs=0.05)


def test_width_and_mono_loss():
    mono = noise()[:, :1].repeat(2, 1)
    result = mixcheck.spectrum_metrics(mono)
    assert max(result["width"]) < -50
    assert max(result["mono_loss"]) < 0.01
    # Unrelated channels: as much side as mid, so mono loses half the power
    result = mixcheck.spectrum_metrics(noise(30))
    assert result["width"][4:] == pytest.approx([0] * 5, abs=0.3)
    assert result["mono_loss"][4:] == pytest.approx([3.01] * 5, abs=0.2)


def test_a_steady_band_is_denser_than_a_pulsing_one():
    steady = noise()
    pulse = np.where(np.arange(len(steady)) // (RATE // 4) % 2, 1.0, 0.1)[:, None]
    a, b = (mixcheck.spectrum_metrics(x)["spread"] for x in (steady, steady * pulse))
    assert b[5] - a[5] > 10


def test_peaks_and_dips_split_the_density():
    steady = noise()
    fifth = (np.arange(len(steady)) % RATE < RATE // 5)[:, None]  # 0.2 s of every second
    bursts, gaps = (mixcheck.spectrum_metrics(steady * np.where(fifth, gain, 1.0)) for gain in (10, 0.1))
    assert bursts["peaks"][5] > 15 and bursts["dips"][5] < 5
    assert gaps["dips"][5] > 15 and gaps["peaks"][5] < 5
    for result in (bursts, gaps):
        assert np.add(result["peaks"], result["dips"]) == pytest.approx(result["spread"])


def test_fast_and_slow_movement():
    steady = noise(48)
    seconds = np.arange(len(steady)) / RATE
    fast, slow = (mixcheck.spectrum_metrics(steady * np.where(seconds % period < period / 2, 1.0, 0.3)[:, None])
                  ["midrange"] for period in (0.5, 16))
    assert fast["fast"][2] > 8 and fast["slow"][2] < 2
    # Half of the song is quiet and doesn't count, so the slow movement shows in the sections
    assert slow["fast"][2] < 5
    levels = [part["level"][2] for part in slow["sections"]]
    assert max(levels) - min(levels) == pytest.approx(10.5, abs=0.5)


def test_fill_tells_one_note_from_noise():
    note = np.stack([sine(1400, 0.1)] * 2, 1)
    one, all_of_it = (mixcheck.spectrum_metrics(x)["midrange"]["fill"][2] for x in (note, noise()))
    assert one == pytest.approx(100 / 6, abs=1)
    assert all_of_it > 95


def test_sections_find_the_moving_part(tmp_path, capsys):
    audio = noise(48)
    seconds = np.arange(len(audio)) / RATE
    audio[(seconds >= 24) & (seconds < 30) & (seconds % 0.5 < 0.25)] *= 0.1
    path = write(tmp_path / "mix.wav", audio)
    sections = mixcheck.measure(path)["midrange"]["sections"]
    assert len(sections) == 8
    assert max(sections, key=lambda part: part["spread"][2])["start"] == pytest.approx(24, abs=0.2)
    (tmp_path / "refs").mkdir()
    for seed in range(3):
        write(tmp_path / "refs" / f"{seed}.wav", noise(seed=seed))
    mixcheck.main([str(path), "--refs", str(tmp_path / "refs"), "--mid"])
    line = next(line for line in capsys.readouterr().out.splitlines() if line.startswith("0:24"))
    assert line.split()[3].endswith("+")


def test_quiet_sections_do_not_count():
    low, high = np.stack([sine(700, 0.3)] * 2, 1), np.stack([sine(3000, 0.01)] * 2, 1)
    assert mixcheck.spectrum_metrics(np.concatenate([low, high]))["tone"][6] < -50


@pytest.mark.parametrize("offset", [0, 284, -284])
def test_vocal_balance(tmp_path, offset):
    backing = noise(20)
    vocal = np.stack([sine(1500, 0.05, 20)] * 2, 1)
    vocal[: 10 * RATE] = 0
    mix = backing + vocal
    a, b = (mix[offset:], backing) if offset >= 0 else (mix, backing[-offset:])
    result = mixcheck.vocal_balance(write(tmp_path / "mix.wav", a), write(tmp_path / "inst.wav", b))
    assert result["lag"] == -offset
    assert result["leftover"] < -60
    active = backing[10 * RATE:]
    expected = mixcheck.db(np.mean(vocal[10 * RATE:] ** 2)) - mixcheck.db(np.mean(active ** 2) * 1000 / (RATE / 2))
    assert result["balance"][5] == pytest.approx(expected, abs=0.3)


def test_vocal_balance_warns_about_different_exports(tmp_path):
    a, b = noise(seed=1), noise(seed=1) + 0.5 * noise(seed=2)
    result = mixcheck.vocal_balance(write(tmp_path / "a.wav", a), write(tmp_path / "b.wav", b))
    assert "NOT RELIABLE" in mixcheck.vocal_report(result)


def test_command(tmp_path, capsys):
    refs = tmp_path / "refs" / "album"
    refs.mkdir(parents=True)
    for seed in range(4):
        write(refs / f"{seed}.wav", noise(seed=seed))
    (refs / "broken.wav").write_text("not audio")
    mix = write(refs / "mix.wav", 4 * noise(seed=9))  # inside the folder: must not be its own reference
    mixcheck.main([str(mix), "--refs", str(tmp_path / "refs")])
    printed = capsys.readouterr()
    assert printed.out.startswith("4 reference tracks")
    lines = printed.out.splitlines()
    difference = next(i for i, line in enumerate(lines) if line.startswith("diff"))
    assert float(lines[difference].split()[1]) == pytest.approx(12, abs=0.2)
    assert lines[difference + 1].split()[0] == "HIGH"
    assert "broken.wav" in printed.err
    mixcheck.main([str(mix), "--refs", str(tmp_path / "refs"), "--json"])  # from the cache
    assert len(json.loads(capsys.readouterr().out)["references"]) == 4


def test_cache_notices_a_new_export(tmp_path):
    path = write(tmp_path / "a.wav", noise())
    first = mixcheck.measure_cached(path)[0]["integrated"]
    write(path, noise(13) / 2)
    assert mixcheck.measure_cached(path)[0]["integrated"] == pytest.approx(first - 6, abs=0.2)


def test_errors(tmp_path):
    silent = write(tmp_path / "silent.wav", np.zeros((5 * RATE, 2)))
    short = write(tmp_path / "short.wav", noise(1))
    for path, message in [(silent, "silent"), (short, "shorter"), (tmp_path / "none.wav", "none.wav")]:
        assert message in mixcheck.measure_cached(path)[1]
    with pytest.raises(SystemExit, match="no such file"):
        mixcheck.main([str(short), "--refs", str(tmp_path / "missing")])


def test_windows_paths(monkeypatch):
    monkeypatch.setattr(mixcheck.os, "name", "posix")
    assert str(mixcheck.local_path(r"C:\Users\me\a b.wav")) == "/mnt/c/Users/me/a b.wav"


def test_groups_follow_the_folders(tmp_path):
    for name in ["techno/a.wav", "techno/album/b.wav", "funk/c.wav", "d.wav"]:
        path = tmp_path / "refs" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    found = mixcheck.find_references([tmp_path / "refs", tmp_path / "refs" / "funk"], [])
    assert {path.name: group for path, group in found} == {
        "a.wav": "techno", "b.wav": "techno", "c.wav": "funk", "d.wav": "refs"}
    metrics = mixcheck.spectrum_metrics(noise()) | {key: 1.0 for key, _ in mixcheck.LOUDNESS}
    text = mixcheck.report("mix", metrics, [("techno", metrics), ("techno", metrics), ("funk", metrics)])
    assert "techno (2)" in text and "funk (1)" in text
