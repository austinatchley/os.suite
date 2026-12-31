"""Measurement kit: one test file to run through a mix-bus plugin, and the analysis of what comes back.

  python kit/kit.py make kit.wav                             write the test file (48 kHz, 32-bit float)
  python kit/kit.py analyze kit.wav render.wav [more.wav]    one column of readings per render

It treats the plugin as a black box. kit/README.md says how to make the renders in a DAW. test_kit.py checks
the analysis on our own engine, whose settings are known.
"""
import sys

import numpy as np
import soundfile as sf
from scipy import signal

FS = 48000
BAND_TONES = {"low": 60, "mid": 1000, "high": 8000}   # Hz, one inside each band
STAIR_LEVELS = range(-50, 1, 5)                       # dB, 2 s each
STAIR_SECONDS = 2
HARMONIC_LEVELS = (-20, -10, 0)
NOISE_LEVELS = (-50, -36)                             # dB, below the thresholds: the plugin's plain tone curve
CURVE_FREQUENCIES = (40, 100, 200, 500, 1000, 2500, 5000, 10000, 15000)
PROBE_FREQUENCIES = sorted({4 * round(f / 4) + 2 for f in np.geomspace(30, 18000, 40)})
LOUD, QUIET = -6, -40                                 # dB, the level step for attack and release
FLOOR_DB = -140.0


def gain(db):
    return 10 ** (db / 20)


def db(amplitude):
    return 20 * np.log10(np.abs(amplitude) + 1e-12)


# ---- the test file ------------------------------------------------------------------------------

def tone(hz, level, seconds):
    return gain(level) * np.sin(2 * np.pi * hz * np.arange(int(seconds * FS)) / FS)


def noise(level, seconds, seed):
    return gain(level) * np.random.default_rng(seed).normal(size=int(seconds * FS))


def probes(seconds=4):
    """Many quiet tones that together show how much each frequency is turned down."""
    phases = np.random.default_rng(7).uniform(0, 2 * np.pi, len(PROBE_FREQUENCIES))
    t = np.arange(seconds * FS) / FS
    probes = zip(PROBE_FREQUENCIES, phases, strict=True)
    return sum(gain(-62) * np.sin(2 * np.pi * hz * t + phase) for hz, phase in probes)


def segments():
    """[(name, left, right)]. The gaps let slow releases settle."""
    out = []

    def add(name, left, right, gap_seconds=3.0):
        silence = np.zeros(int(gap_seconds * FS))
        out.extend([(name, left, right), ("gap", silence, silence)])

    silence = np.zeros(FS // 2)
    out.append(("gap", silence, silence))
    burst = noise(-30, 0.1, seed=1)
    add("sync", burst, burst, 1)
    for level in NOISE_LEVELS:
        hiss = noise(level, 5, seed=2)
        add(f"noise_centre{level}", hiss, hiss, 1)
        add(f"noise_side{level}", hiss, -hiss, 1)
    for band, hz in BAND_TONES.items():
        stairs = np.concatenate([tone(hz, level, STAIR_SECONDS) for level in STAIR_LEVELS])
        add(f"stairs_{band}", stairs, stairs)
    for band, hz in BAND_TONES.items():
        step = np.concatenate([tone(hz, QUIET, 2), tone(hz, LOUD, 3), tone(hz, QUIET, 6)])
        add(f"step_{band}", step, step)
    add("probes_alone", probes(), probes())
    for band in ("low", "high"):
        both = probes() + tone(BAND_TONES[band], LOUD, 4)
        add(f"probes_with_{band}", both, both)
    loud, quiet = tone(1000, -8, 3), tone(1500, -44, 3)
    add("only_centre", loud, loud)
    add("only_side", loud, -loud)
    add("only_left", loud, quiet)
    return out


def make(path):
    parts = segments()
    left, right = (np.concatenate([part[side] for part in parts]) for side in (1, 2))
    sf.write(path, np.column_stack([left, right]).astype(np.float32), FS, subtype="FLOAT")
    print(f"wrote {path}: {len(left) / FS:.0f} s")


# ---- measurements -------------------------------------------------------------------------------

def tone_level(x, hz):
    """Level of one tone in dB; a full-scale sine reads 0."""
    window = np.hanning(len(x))
    carrier = np.exp(-2j * np.pi * hz * np.arange(len(x)) / FS)
    return db((x * window * carrier).sum() / (window.sum() / 2))


def tone_curve(x, y):
    """Gain in dB at CURVE_FREQUENCIES (averaged over a third of an octave), from noise."""
    options = {"fs": FS, "nperseg": 8192}
    f, cross = signal.csd(x[FS:], y[FS:], **options)
    _, power = signal.welch(x[FS:], **options)
    response = np.abs(cross / power)
    return [db(response[(f > hz / 1.12) & (f < hz * 1.12)].mean()) for hz in CURVE_FREQUENCIES]


def tone_envelope(x, hz):
    """Level of a tone over time in dB, and the length in samples of the average it took."""
    cycles = max(1, round(0.002 * hz))
    window = round(cycles * FS / hz)
    mixed = x * np.exp(-2j * np.pi * hz * np.arange(len(x)) / FS)
    total = np.concatenate([np.zeros(window), np.cumsum(mixed)])
    return db(2 * (total[window:] - total[:-window]) / window), window


def settling_time(trace, start, end, before, after):
    """ms until the trace has covered 63 % of the way from `before` to `after`, for good."""
    if abs(after - before) < 0.5:
        return np.nan
    far = np.abs(trace[start:end] - after) > 0.368 * abs(after - before)
    return 1000 * (np.flatnonzero(far)[-1] + 1) / FS if far.any() else 0.0


def band_edge(change):
    """The frequency where a gain change confined to one band has half its effect. change: {Hz: change in gain}."""
    hz = np.array(sorted(change))
    amount = np.array([change[f] for f in hz])
    inside = max(amount[1], amount[-2], key=abs)
    if abs(inside) < 0.05:
        return np.nan
    share = amount / inside
    crossing = np.flatnonzero(np.diff(np.sign(share - 0.5)))
    if len(crossing) == 0:
        return np.nan
    i = crossing[0]
    position = (0.5 - share[i]) / (share[i + 1] - share[i])
    return hz[i] * (hz[i + 1] / hz[i]) ** position


def find_offset(reference, render):
    """Samples the render is late, from the sync burst."""
    start = FS // 2
    burst = reference[start:start + FS // 10, 0]
    match = np.abs(signal.correlate(render[:2 * FS].mean(axis=1), burst, "valid"))
    if match.max() < 5 * np.median(match):
        raise SystemExit("could not find the sync burst: is this a render of the kit?")
    return int(match.argmax()) - start


def split(reference, render):
    """{segment: (input, output)}, with the render moved back in time with the reference."""
    late = find_offset(reference, render)
    render = np.pad(render, ((max(0, -late), len(reference)), (0, 0)))[max(0, late):][:len(reference)]
    parts, start = {}, 0
    for name, left, _ in segments():
        parts[name] = (reference[start:start + len(left)], render[start:start + len(left)])
        start += len(left)
    return parts, late


def measure_tone(parts, out):
    for level in NOISE_LEVELS:
        for place, sign in (("centre", 1), ("side", -1)):
            x, y = parts[f"noise_{place}{level}"]
            curve = tone_curve(x[:, 0], 0.5 * (y[:, 0] + sign * y[:, 1]))
            for hz, value in zip(CURVE_FREQUENCIES, curve, strict=True):
                out[f"tone, {place}, {level} dB, {hz} Hz"] = value


def measure_band(parts, band, out):
    hz = BAND_TONES[band]
    stairs = parts[f"stairs_{band}"][1][:, 0]
    for i, level in enumerate(STAIR_LEVELS):
        last_second = stairs[((i + 1) * STAIR_SECONDS - 1) * FS:(i + 1) * STAIR_SECONDS * FS]
        measured = tone_level(last_second, hz)
        out[f"{band}: gain at {level} dB"] = measured - level
        if level in HARMONIC_LEVELS:
            for order in (2, 3, 5):
                if order * hz < 20000:
                    harmonic = tone_level(last_second, order * hz) - measured
                    out[f"{band}: harmonic {order} at {level} dB"] = max(FLOOR_DB, harmonic)

    x, y = (part[:, 0] for part in parts[f"step_{band}"])
    (level_in, window), (level_out, _) = tone_envelope(x, hz), tone_envelope(y, hz)
    trace = level_out - level_in
    up, down, end = 2 * FS, 5 * FS, 11 * FS
    quiet_gain, loud_gain = np.median(trace[FS:up]), np.median(trace[down - FS:down])
    settled_gain = np.median(trace[end - FS:end])
    blind = window + round(0.012 * FS)   # until the average and the filters have passed the step
    out[f"{band}: attack 63 % (ms)"] = settling_time(trace, up + blind, down, quiet_gain, loud_gain) + 1000 * blind / FS
    settled_ms = settling_time(trace, down + blind, end, loud_gain, settled_gain)
    out[f"{band}: release 63 % (ms)"] = settled_ms + 1000 * blind / FS


def measure_crossovers(parts, out):
    def levels(name):
        return {hz: tone_level(parts[name][1][FS:, 0], hz) for hz in PROBE_FREQUENCIES}

    # The band's share of each frequency is proportional to the change of the plain gain, not of the gain in dB
    alone = levels("probes_alone")
    for band, name in (("low", "low/mid"), ("high", "mid/high")):
        together = levels(f"probes_with_{band}")
        change = {hz: gain(together[hz] + 62) - gain(alone[hz] + 62)
                  for hz in PROBE_FREQUENCIES if abs(hz - BAND_TONES[band]) > 8}
        out[f"crossover {name} (Hz)"] = band_edge(change)


def measure_stereo(parts, out):
    for place in ("centre", "side", "left"):
        out[f"1 kHz at -8 dB, {place} only: gain"] = tone_level(parts[f"only_{place}"][1][FS:, 0], 1000) + 8
    out["quiet right while left is loud: gain"] = tone_level(parts["only_left"][1][FS:, 1], 1500) + 44


def analyze(reference_path, render_path):
    reference, reference_rate = sf.read(reference_path, always_2d=True)
    render, render_rate = sf.read(render_path, always_2d=True)
    if (reference_rate, render_rate) != (FS, FS):
        raise SystemExit(f"both files must be at {FS} Hz (got {reference_rate} and {render_rate})")
    if render.shape[1] != 2:
        raise SystemExit("the render must be stereo")
    parts, late = split(reference, render)
    out = {"late (samples)": late}
    measure_tone(parts, out)
    for band in BAND_TONES:
        measure_band(parts, band, out)
    measure_crossovers(parts, out)
    measure_stereo(parts, out)
    return out


def main(arguments):
    if len(arguments) == 2 and arguments[0] == "make":
        make(arguments[1])
    elif len(arguments) >= 3 and arguments[0] == "analyze":
        columns = [analyze(arguments[1], path) for path in arguments[2:]]
        print("gains in dB unless marked\n")
        for name in columns[0]:
            print(f"{name:42s}" + "".join(f"{column[name]:11.2f}" for column in columns))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
