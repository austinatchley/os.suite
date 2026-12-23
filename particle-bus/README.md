# os.particle-bus

A mix-bus processor in the spirit of Cradle's The God Particle, built to be the **last plugin on the mix
bus**. It also works on a drum bus. It's a prototype: the engine works, but nobody has tuned the sound by ear yet.

```
Input → 3-band EQ → character stage (Amount) → limiter → Output, loudness match
```

- **Character stage:** three bands of parallel compression and saturation, and a wider top. Amount goes from 0 to 200 %.
- **Limiter:** [os.limiter](https://github.com/austinatchley/os.limiter) with its true-peak stage. Off in Master,
  on in Drum Bus. Switching it on or off doesn't change the latency (0.7 ms at 48 kHz).
- **Loudness match:** turns the output down to the loudness of the input, so comparisons are fair. Off by default.
  Nothing after the limiter can turn the level up.
- **Presets:** *Master* (the default) and *Drum Bus*. They are two sets of values for the same engine.

This is an independent project, not affiliated with Cradle or Jaycen Joshua. It isn't a copy of their plugin.

## Where the values come from

Every setting can be changed, and [docs/RESEARCH.md](docs/RESEARCH.md) says which values were read from a source,
reported by someone, or guessed. In short: Master follows measurements of The God Particle (the demo, from the outside), from
tone curves to attack and release times. **All the Drum Bus values are guesses.**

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

1. Put it last on the master bus and pick **Master**. Leave the limiter off if the mix goes to a separate master
   project with os.limiter at the end, and export it as **32-bit float**. Peaks above 0 dBFS then survive.
2. Turn **Input** until the input meter peaks inside its box in the loudest part.
3. Switch on **Match loudness to input**, then compare Amount 0 with 100. The
   matching is slow: wait about 20 seconds after each change before you judge.
   Without matching, the louder one nearly always seems better.
4. Everything a preset sets is in the list at the bottom. Turning those values is the tuning.
5. Switch the matching **off** before you export.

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
| `plugin` | The JUCE plugin around the engine, and its tests |
| `engine/tools`, `engine/tests` | The command-line renderer and the C++ tests |
| `kit` | Measures any mix-bus plugin from the outside: a test file and its analysis |
| `tests` | Python checks of the sound: true-peak ceiling, drums, and the kit itself |
