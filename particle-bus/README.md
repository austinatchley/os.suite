# os.particle-bus

A mix-bus processor in the spirit of Cradle's The God Particle, built to be the **last plugin on the mix
bus**. It also works on a drum bus. It's a prototype: the engine works, but nobody has tuned the sound by ear yet.

![The Master preset playing](docs/panel.png)

```
Input → 3-band EQ → character stage (Amount) → limiter → Output, loudness match
```

- **Character stage:** three bands of parallel compression and saturation, and a wider top. Amount goes from 0 to 200 %.
  The highs are saturated at four times the sample rate, so loud cymbals stay free of false tones.
  The bands are split without phase shift, so drum hits keep their punch.
- **Limiter:** [os.limiter](https://github.com/austinatchley/os.limiter) with its true-peak stage. Off in Master,
  on in Drum Bus. Switching it on or off doesn't change the latency (3.9 ms at 48 kHz).
- **Loudness match:** turns the output down to the loudness of the input, so comparisons are fair. Off by default.
  Nothing after the limiter can turn the level up.
- **Presets:** *Master* (the default) and *Drum Bus*. They are two sets of values for the same engine.

This is an independent project, not affiliated with Cradle or Jaycen Joshua. It isn't a copy of their plugin.

## Where the values come from

Every setting can be changed, and [docs/RESEARCH.md](docs/RESEARCH.md) says which values were read from a source,
reported by someone, or guessed. In short: Master follows measurements of The God Particle (the demo, from the outside), from
tone curves to attack and release times. Drum Bus was set by measuring a synthetic drum loop, for glue with medium punch.

## Input level matters

The compressor thresholds are fixed, so the result depends on how hot the input is. Set Input so that the mix
**peaks between −8 and −1 dBFS** (Master) or −6 and −3 dBFS (Drum Bus). The plugin and `pbus_render` show the peak and the target.

## The plugin (VST3, AU, standalone)

```bash
cmake -S plugin -B plugin/build
cmake --build plugin/build --config Release
```

JUCE 8.0.4 is fetched by the first command. The plugin ends up in `plugin/build/ParticleBus_artefacts/Release`.
CI also builds the Windows version: open a run under **Actions** and download `os-particle-bus-windows`.

To listen:

1. Put it last on the mix bus and pick **MASTER**. Leave the limiter off if the mix goes to a separate master project
   with os.limiter at the end.
2. Play the loudest part. Turn the **input level** until the box on the input meter lights up. The line at the bottom
   says how far off you are.
3. Switch on **MATCH LOUDNESS** and let about 20 seconds play with Amount on, and again with it off. From then on,
   **AMOUNT ON/OFF** is a fair before and after. Without matching, the louder one nearly always seems better.
4. Set **Amount** by ear. If a compression meter misses its box, use the tone knobs or fix the mix.
5. **TUNING** opens a table with every value the preset sets.
6. Switch the matching **off** and export as **32-bit float**. Peaks above 0 dBFS then survive.

The colours, fonts and output meters come from os.limiter, at the pinned commit. The knobs, keys and metal are our own 3D
renders. To change them, edit `art/parts.html` or `art/finish.py`, then run `npm install && npm run render` in `art`.

## The command-line renderer

You need CMake and a C++17 compiler. os.limiter's headers are fetched at a pinned commit
([cmake/OsLimiter.cmake](cmake/OsLimiter.cmake)).

```bash
cmake -S engine -B engine/build
cmake --build engine/build --config Release
```

```bash
engine/build/pbus_render mix.wav out.wav match_loudness=1
engine/build/pbus_render drums.wav out.wav --preset "Drum Bus" amount=80 limiter_drive=3
engine/build/pbus_render --settings
```

On Windows the programs are in `engine/build/Release`.

## Tests

```bash
engine/build/pbus_tests
cmake --build plugin/build --target pbus_plugin_tests
pip install numpy scipy soundfile pytest
python -m pytest tests
```

## Layout

| Folder | What it holds |
|---|---|
| `engine/include/pbus` | The DSP. Start with `ParticleBus.h` (the chain) and `Settings.h` (every value) |
| `art` | The 3D models of the knobs and keys, and the script that turns them into `plugin/Resources` |
| `plugin` | The JUCE plugin around the engine, and its tests |
| `engine/tools`, `engine/tests` | The command-line renderer and the C++ tests |
| `kit` | Measures any mix-bus plugin from the outside: a test file and its analysis |
| `tests` | Python checks of the sound: true-peak ceiling, drums, and the kit itself |
