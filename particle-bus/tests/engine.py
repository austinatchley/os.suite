"""Runs the built engine, and an independent true-peak reference."""
import glob
import os
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy import signal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FS = 48000


def tool():
    names = [os.path.join(ROOT, "engine", "build", folder, "pbus_render" + ending)
             for folder in ("", "Release") for ending in ("", ".exe")]
    for name in names:
        if os.path.exists(name):
            return name
    raise FileNotFoundError("build the engine first: cmake -S engine -B engine/build && cmake --build engine/build")


def render_file(source, output, *settings, preset="Master"):
    subprocess.run([tool(), source, output, "--preset", preset, *settings], check=True, capture_output=True)


def render(x, *settings, preset="Master", fs=FS):
    with tempfile.TemporaryDirectory() as folder:
        source, output = os.path.join(folder, "in.wav"), os.path.join(folder, "out.wav")
        sf.write(source, x.astype(np.float32), fs, subtype="FLOAT")
        render_file(source, output, *settings, preset=preset)
        return sf.read(output)[0]


def corpus(name):
    """A stereo clip from os.limiter's test corpus (48 kHz), which comes with the pinned dependency."""
    folders = [os.environ.get("OSLIMITER_DIR", "")] + glob.glob(os.path.join(ROOT, "*", "build", "_deps", "oslimiter-src"))
    for folder in folders:
        path = os.path.join(folder, "fixtures", "corpus", name + ".wav")
        if folder and os.path.exists(path):
            return sf.read(path, always_2d=True)[0]
    raise FileNotFoundError(name + ": build the engine first, or set OSLIMITER_DIR to an os.limiter checkout")


def db(x):
    return 20 * np.log10(np.abs(x) + 1e-12)


def true_peak_db(x, factor=16):
    """True peak from 16x oversampling with a long filter: independent of the limiter's own detector."""
    taps = signal.firwin(factor * 64 + 1, 1 / factor, window=("kaiser", 12)) * factor
    return max(float(db(signal.upfirdn(taps, channel, factor)).max()) for channel in x.T)
