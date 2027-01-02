#!/usr/bin/env python3
"""Compares a mix with reference tracks: loudness, tone, width, mono loss and density per band.

mixcheck.py MIX [MIX ...] --refs FOLDER [--mid] [--instrumental FILE]

README.md explains every number. Needs ffmpeg, numpy and scipy.
"""
import argparse
import hashlib
import json
import multiprocessing
import os
import re
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy import ndimage, signal

VERSION = 3  # part of the cache key: raise it when a measurement changes
RATE = 44100
WINDOW_S = 3  # tone, width and density come from the louder half of these windows
FFT = 4096
HOP = 2048  # 46 ms
AUDIO = {".wav", ".flac", ".mp3", ".m4a", ".aif", ".aiff", ".ogg", ".opus"}
# Stops at 15 kHz: lossy files have nothing reliable above
BANDS = [(20, 60), (60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000),
         (8000, 15000)]
BAND_NAMES = ["20-60", "60-120", "120-250", "250-500", "500-1k", "1-2k", "2-4k", "4-8k", "8-15k"]
TONE_FROM = 2  # tone is relative to the bands from 120 Hz up, so that the sub doesn't move every other number
LOUDNESS = [("integrated", "LUFS"), ("loudest_3s", "max 3 s"), ("plr", "PLR"), ("range", "LRA"),
            ("true_peak", "dBTP")]
PER_BAND = [
    ("tone", "TONE: level in dB, relative to everything above 120 Hz"),
    ("width", "WIDTH: side against mid in dB (higher is wider)"),
    ("mono_loss", "MONO LOSS: dB lost when summed to mono"),
    ("spread", "DENSITY: how far the level moves in dB (lower is denser)"),
    ("peaks", "PEAKS: the part of DENSITY above the typical level (higher: loud moments stick out more)"),
    ("dips", "DIPS: the part of DENSITY below the typical level (lower: fewer or shallower gaps)"),
]
MID = slice(3, 7)  # the bands --mid looks into: 250 Hz to 4 kHz
SLOTS = [(250 * 2 ** (i / 6), 250 * 2 ** ((i + 1) / 6)) for i in range(24)]  # the same range in sixths of an octave
FILLED_DB = 15  # a slot counts as filled when it is at most this far below the loudest one in its band
SLOW_S = 2  # level changes slower than this are the arrangement, faster ones the notes
SECTION_S = 6
MID_TABLES = [
    ("fast", "FAST: movement within about 2 seconds in dB, from notes and hits"),
    ("slow", "SLOW: movement over more than 2 seconds in dB, from the arrangement"),
    ("fill", "FILL: % of the band that sounds at once (higher is fuller)"),
]
SMALLEST_FLAG = 0.3  # dB: smaller differences are never flagged
FLOOR = 1e-12


class MixError(Exception):
    """A problem with a file or an option, told to the user without a traceback."""


def db(power):
    return 10 * np.log10(np.maximum(power, FLOOR))


def local_path(text):
    r"""Accepts C:\... paths under WSL, as they are pasted from Windows."""
    drive = re.match(r"^([A-Za-z]):[\\/](.*)$", text)
    if drive and os.name != "nt":
        return Path(f"/mnt/{drive[1].lower()}") / drive[2].replace("\\", "/")
    return Path(text).expanduser()


def ffmpeg(arguments, path):
    try:
        done = subprocess.run(["ffmpeg", "-hide_banner", "-nostdin", *arguments], capture_output=True, check=False)
    except FileNotFoundError:
        raise MixError("ffmpeg is not installed") from None
    if done.returncode:
        lines = done.stderr.decode(errors="replace").strip().splitlines()
        raise MixError(f"can't read {path}: {lines[-1] if lines else 'ffmpeg failed'}")
    return done


def decode(path):
    done = ffmpeg(["-v", "error", "-i", f"file:{path}", "-map", "0:a:0", "-ar", str(RATE), "-ac", "2", "-f", "f32le",
                   "-"], path)
    audio = np.frombuffer(done.stdout, "<f4").reshape(-1, 2)
    if len(audio) < WINDOW_S * RATE:
        raise MixError(f"{path} is shorter than {WINDOW_S} seconds")
    return audio


def loudness(path):
    """EBU R128, measured by ffmpeg at the file's own sample rate."""
    done = ffmpeg(["-nostats", "-i", f"file:{path}", "-map", "0:a:0", "-af", "ebur128=peak=true", "-f", "null", "-"],
                  path)
    log = done.stderr.decode(errors="replace")
    split = log.rfind("Summary:")
    summary = log[split:]

    def read(label):
        found = re.search(rf"\b{label}:\s*(-?(?:[\d.]+|inf))", summary)
        if not found:
            raise MixError(f"ffmpeg gave no loudness for {path}")
        return float(found[1])

    integrated, peak = read("I"), read("Peak")
    if integrated <= -70 or not np.isfinite(peak):
        raise MixError(f"{path} is silent")
    short_term = [float(value) for value in re.findall(r"\bS:\s*(-?[\d.]+)", log[:split])]
    return {"integrated": integrated, "loudest_3s": max(short_term), "plr": peak - integrated, "range": read("LRA"),
            "true_peak": peak}


def band_bins(bands):
    """Which bins of the spectrum belong to each band."""
    edges = np.fft.rfftfreq(FFT, 1 / RATE)
    return [(edges >= low) & (edges < high) for low, high in bands]


def band_powers(channel, bands=BANDS):
    """Power per frame and band."""
    _, _, spectrum = signal.stft(channel, RATE, nperseg=FFT, noverlap=FFT - HOP, boundary=None, padded=False)
    power = np.abs(spectrum) ** 2
    return np.stack([power[bins].sum(0) for bins in band_bins(bands)], axis=1)


def louder_half(audio):
    """The frames of band_powers() that start in the louder half of the 3-second windows."""
    length = WINDOW_S * RATE
    count = len(audio) // length
    level = (audio[: count * length].astype(float) ** 2).reshape(count, -1).mean(1)
    loud = level >= np.median(level)
    window = np.arange(1 + (len(audio) - FFT) // HOP) * HOP // length
    return loud[np.minimum(window, count - 1)] & (window < count)


def spread(levels):
    low, high = np.percentile(levels, [10, 90], axis=0)
    return high - low


def midrange_metrics(powers, slots, frames):
    """Per band from 250 Hz to 4 kHz. `powers` and `slots` cover the whole song, `frames` picks the louder half."""
    levels = db(powers)
    slow = ndimage.uniform_filter1d(levels, round(SLOW_S * RATE / HOP), axis=0)
    density = db(slots / [bins.sum() for bins in band_bins(SLOTS)]).reshape(len(slots), powers.shape[1], -1)
    filled = density > density.max(2, keepdims=True) - FILLED_DB
    length = round(SECTION_S * RATE / HOP)
    sections = [slice(start, start + length) for start in range(0, len(powers) - length + 1, length)]
    usual = db(powers[frames].mean(0))
    return {
        "fast": spread((levels - slow)[frames]).tolist(),
        "slow": spread(slow[frames]).tolist(),
        "fill": (100 * filled[frames].mean((0, 2))).tolist(),
        "sections": [{"start": part.start * HOP / RATE, "level": (db(powers[part].mean(0)) - usual).tolist(),
                      "spread": spread(levels[part]).tolist()} for part in sections],
    }


def spectrum_metrics(audio):
    frames = louder_half(audio)
    mid = band_powers(audio.mean(1), BANDS + SLOTS)
    side = band_powers((audio[:, 0] - audio[:, 1]) / 2, BANDS + SLOTS)
    whole = mid + side
    midrange = midrange_metrics(whole[:, :len(BANDS)][:, MID], whole[:, len(BANDS):], frames)
    mid, side = (powers[frames][:, :len(BANDS)] for powers in (mid, side))
    both = mid + side
    total = both.mean(0)
    ratio = np.maximum(side.mean(0), FLOOR) / np.maximum(mid.mean(0), FLOOR)
    low, typical, high = np.percentile(db(both), [10, 50, 90], axis=0)
    return {
        "tone": (db(total) - db(total[TONE_FROM:].sum())).tolist(),
        "width": np.clip(db(ratio), -60, 60).tolist(),
        "mono_loss": np.minimum(db(1 + ratio), 60).tolist(),
        "spread": (high - low).tolist(),
        "peaks": (high - typical).tolist(),
        "dips": (typical - low).tolist(),
        "midrange": midrange,
    }


def measure(path):
    return {**loudness(path), **spectrum_metrics(decode(path))}


def cache_file(path):
    stat = path.stat()
    key = hashlib.sha256(f"{VERSION}|{path.resolve()}|{stat.st_size}|{stat.st_mtime_ns}".encode()).hexdigest()[:24]
    root = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache")
    return root / "os-mixcheck" / f"{key}.json"


def measure_cached(path):
    """Returns (measurements, None) or (None, what went wrong)."""
    try:
        cached = cache_file(path)
        try:
            return json.loads(cached.read_text()), None
        except (OSError, ValueError):
            pass
        result = measure(path)
    except (MixError, OSError) as error:
        return None, str(error)
    try:
        cached.parent.mkdir(parents=True, exist_ok=True)
        part = cached.with_suffix(f".{os.getpid()}")
        part.write_text(json.dumps(result))
        part.replace(cached)
    except OSError:
        pass  # only slower next time
    return result, None


def measure_all(paths):
    with ProcessPoolExecutor(max_workers=min(6, os.cpu_count() or 1),
                             mp_context=multiprocessing.get_context("spawn")) as pool:
        return list(pool.map(measure_cached, paths))


def find_references(places, mixes):
    """Reference files with the name of their group: the folder they are in, just below (or at) the given one."""
    own = {mix.resolve() for mix in mixes}
    found = {}
    for place in places:
        if place.is_dir():
            files = [p for p in place.rglob("*") if p.suffix.lower() in AUDIO and p.is_file()]
        elif place.is_file():
            files = [place]
        else:
            raise MixError(f"no such file or folder: {place}")
        for path in files:
            inside = path.relative_to(place).parts if place.is_dir() else ()
            group = inside[0] if len(inside) > 1 else place.resolve().name if inside else "files"
            if path.resolve() not in own:
                found.setdefault(path.resolve(), (path, group))
    return sorted(found.values())


def vocal_balance(mix, instrumental):
    """Level of (mix - instrumental) against the instrumental per band, while the vocal sounds.

    Also returns how far below the mix the difference falls where there is no vocal. Near 0 dB, the two files differ
    by more than the vocal and the result means nothing.
    """
    full, backing = decode(mix), decode(instrumental)
    lag = find_lag(full.mean(1), backing.mean(1))
    full, backing = full[max(lag, 0):], backing[max(-lag, 0):]
    length = min(len(full), len(backing))
    if length < WINDOW_S * RATE:
        raise MixError("the mix and the instrumental don't overlap")
    full, backing = full[:length], backing[:length]

    def powers(audio):
        return band_powers(audio.mean(1)) + band_powers((audio[:, 0] - audio[:, 1]) / 2)

    vocal, rest, whole = powers(full - backing), powers(backing), powers(full)
    speech = slice(3, 7)  # 250 Hz to 4 kHz
    level = db(vocal[:, speech].sum(1))
    sounding = level > np.percentile(level, 99) - 20
    audible = db(whole.sum(1)) > db(whole.sum(1).max()) - 40
    leftover = (level - db(whole[:, speech].sum(1)))[audible]
    return {
        "balance": (db(vocal[sounding].mean(0)) - db(rest[sounding].mean(0))).tolist(),
        "speech_balance": float(db(vocal[sounding][:, speech].sum()) - db(rest[sounding][:, speech].sum())),
        "leftover": float(np.percentile(leftover, 5)),
        "lag": int(lag),
    }


def find_lag(a, b):
    """How many samples later the same sound comes in `a` than in `b`."""
    correlation = signal.correlate(a, b, method="fft")
    return int(np.argmax(correlation)) - (len(b) - 1)


def compare(value, references):
    """Median of the references, the difference from it, and a flag outside their middle 80 %."""
    low, middle, high = np.percentile(references, [10, 50, 90])
    flag = "HIGH" if value > high else "LOW" if value < low else ""
    return middle, value - middle, flag if abs(value - middle) >= SMALLEST_FLAG else ""


def table(title, columns, mix, references):
    """One line each for the mix, the references' median, the difference and, with several groups, each group."""

    def line(label, cells):
        return f"{label[:16]:<17}" + "".join(f"{cell:>9}" for cell in cells)

    results = [compare(value, values) for value, values in zip(mix, zip(*(v for _, v in references), strict=True),
                                                               strict=True)]
    lines = [title, line("", columns), line("mix", [f"{value:.1f}" for value in mix]),
             line("refs", [f"{middle:.1f}" for middle, _, _ in results]),
             line("diff", [f"{difference:+.1f}" for _, difference, _ in results])]
    if any(flag for _, _, flag in results):
        lines.append(line("", [flag for _, _, flag in results]).rstrip())
    groups = sorted({group for group, _ in references})
    if len(groups) > 1:
        for group in groups:
            values = [v for g, v in references if g == group]
            lines.append(line(f"{group[:10].strip()} ({len(values)})", [f"{m:.1f}" for m in np.median(values, axis=0)]))
    return "\n".join(lines)


def report(name, mix, references):
    """`references`: (group, measurements) pairs."""
    keys = [key for key, _ in LOUDNESS]
    parts = [f"== {name} ==",
             table("LOUDNESS: max 3 s is the loudest moment, PLR is peak minus loudness, LRA the loudness range",
                   [label for _, label in LOUDNESS], [mix[key] for key in keys],
                   [(group, [r[key] for key in keys]) for group, r in references])]
    parts += [table(title, BAND_NAMES, mix[key], [(group, r[key]) for group, r in references])
              for key, title in PER_BAND]
    return "\n\n".join(parts)


def mid_report(mix, references):
    """What --mid adds to report()."""
    names, mine = BAND_NAMES[MID], mix["midrange"]
    parts = [table(title, names, mine[key], [(group, r["midrange"][key]) for group, r in references])
             for key, title in MID_TABLES]
    marks = {}
    for band in range(len(names)):
        # Quiet sections are left out: there is little to hear in them
        ranked = sorted((part["spread"][band], i) for i, part in enumerate(mine["sections"])
                        if part["level"][band] > -6)
        if len(ranked) >= 6:
            marks |= {(i, band): "-" for _, i in ranked[:3]} | {(i, band): "+" for _, i in ranked[-3:]}
    lines = [f"SECTIONS: level against the band's usual one / movement, in dB, every {SECTION_S} seconds",
             "- marks the 3 steadiest sections of a band, + the 3 that move most", f"{'':<6}"
             + "".join(f"{name:>15}" for name in names)]
    for i, part in enumerate(mine["sections"]):
        minutes, seconds = divmod(round(part["start"]), 60)
        cells = [f"{level:+.1f} /{moves:5.1f}{marks.get((i, band), ' ')}"
                 for band, (level, moves) in enumerate(zip(part["level"], part["spread"], strict=True))]
        lines.append((f"{minutes}:{seconds:02d}".ljust(6) + "".join(f"{cell:>15}" for cell in cells)).rstrip())
    return "\n\n".join([*parts, "\n".join(lines)])


def vocal_report(result):
    lines = ["VOCAL: level against the instrumental in dB, while the vocal sounds",
             f"{'Hz':<6}" + "".join(f"{band:>9}" for band in BAND_NAMES),
             f"{'vocal':<6}" + "".join(f"{value:9.1f}" for value in result["balance"]),
             f"250 Hz to 4 kHz together: {result['speech_balance']:+.1f} dB"]
    if result["leftover"] > -25:
        lines.append("NOT RELIABLE: the files differ by more than the vocal "
                     f"({result['leftover']:.0f} dB against the mix; it should be -25 or lower),\n"
                     "or the vocal never pauses. Export both from the same project version, with the limiter off.")
    return "\n".join(lines)


def parse(arguments):
    parser = argparse.ArgumentParser(description="Compare a mix with reference tracks.")
    parser.add_argument("mixes", nargs="+", metavar="MIX", type=local_path)
    default = os.environ.get("MIXCHECK_REFS")
    parser.add_argument("--refs", nargs="+", type=local_path, metavar="PATH", required=not default,
                        default=[local_path(default)] if default else None,
                        help="reference tracks: files, or folders with everything below them (default: $MIXCHECK_REFS)")
    parser.add_argument("--instrumental", type=local_path, metavar="FILE",
                        help="the mix without vocals, to measure the vocal level (one MIX only)")
    parser.add_argument("--mid", action="store_true",
                        help="look closer at 250 Hz to 4 kHz: kinds of movement, fill, and the song in sections")
    parser.add_argument("--json", action="store_true", help="print the raw measurements")
    options = parser.parse_args(arguments)
    if options.instrumental and len(options.mixes) > 1:
        parser.error("--instrumental works with one MIX")
    return options


def run(options):
    found = find_references(options.refs, options.mixes)
    paths = [path for path, _ in found]
    results = measure_all(options.mixes + paths)
    mixes, references = results[: len(options.mixes)], results[len(options.mixes):]
    for _, problem in mixes:
        if problem:
            raise MixError(problem)
    for _, problem in references:
        if problem:
            print(f"skipped: {problem}", file=sys.stderr)
    used = [(path, group, r) for (path, group), (r, _) in zip(found, references, strict=True) if r]
    if len(used) < 3:
        raise MixError(f"found {len(used)} usable reference tracks; at least 3 are needed")
    vocal = vocal_balance(options.mixes[0], options.instrumental) if options.instrumental else None
    if options.json:
        print(json.dumps({"mixes": {str(p): r for p, (r, _) in zip(options.mixes, mixes, strict=True)},
                          "references": {str(p): {"group": group, **r} for p, group, r in used},
                          "vocal": vocal, "bands": BANDS}, indent=1))
        return
    print(f"{len(used)} reference tracks. HIGH and LOW: outside the middle 80 % of them.")
    if len(used) < 10:
        print("With fewer than 10 references, read HIGH and LOW as hints.")
    for path, (result, _) in zip(options.mixes, mixes, strict=True):
        grouped = [(group, r) for _, group, r in used]
        print("\n" + report(path.name, result, grouped))
        if options.mid:
            print("\n" + mid_report(result, grouped))
    if vocal:
        print("\n" + vocal_report(vocal))


def main(arguments=None):
    try:
        run(parse(arguments))
    except MixError as error:
        sys.exit(f"error: {error}")


if __name__ == "__main__":
    main()
