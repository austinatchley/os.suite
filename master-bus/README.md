# os.master-bus

A mix-bus processor, built to be the **last plugin on the mix bus**. It also works on a drum bus. It's a prototype: the
engine works, but nobody has tuned the sound by ear yet.

![The Master preset playing](docs/panel.png)

```
Input → 3-band EQ → character stage (Amount) → limiter → Output, loudness match
```

- **Character stage:** three bands of parallel compression and saturation, and a wider top. Amount goes from 0 to 200 %.
  The highs are saturated at four times the sample rate, so loud cymbals stay free of false tones.
  The bands are split without phase shift, so drum hits keep their punch.
- **Limiter:** [os.limiter](../limiter) with its true-peak stage. Off in Master,
  on in Drum Bus. Switching it on or off doesn't change the latency (3.9 ms at 48 kHz).
- **Loudness match:** turns the output down to the loudness of the input, so comparisons are fair. Off by default.
  Nothing after the limiter can turn the level up.
- **Presets:** *Master* (the default) and *Drum Bus*. They are two sets of values for the same engine.

## Where the values come from

Every setting can be changed, and [docs/RESEARCH.md](docs/RESEARCH.md) says which values were read from a source,
reported by someone, or guessed. In short: Master follows measurements of a commercial mix-bus plugin (its demo, from the
outside), from tone curves to attack and release times. This project isn't affiliated with its maker and uses none of its
code. Drum Bus was set by measuring a synthetic drum loop, for glue with medium punch.

## Input level matters

The compressor thresholds are fixed, so the result depends on how hot the input is. Set Input so that the mix
**peaks between −8 and −1 dBFS** (Master) or −6 and −3 dBFS (Drum Bus). The plugin and `mbus_render` show the peak and the target.

## The plugin (VST3, AU, standalone)

```bash
cmake -S plugin -B plugin/build
cmake --build plugin/build --config Release
```

JUCE 9.0.7 is fetched by the first command. The plugin ends up in `plugin/build/MasterBus_artefacts/Release`.
On macOS it runs on Apple Silicon and Intel, from macOS 11. Pass `-DCMAKE_OSX_ARCHITECTURES=arm64` for a quicker build on
your own Mac. Finished versions are under [Releases](https://github.com/austinatchley/os.suite/releases).

To listen:

1. Put it last on the mix bus and pick **MASTER**. Leave the limiter off if the mix goes to a separate master project
   with os.limiter at the end.
2. Play the loudest part. Turn the **input level** until the box on the input meter lights up. The line at the bottom
   says how far off you are.
3. Switch on **MATCH LOUDNESS** and let about 20 seconds play with Amount on, and again with it off. From then on,
   **AMOUNT ON/OFF** is a fair before and after. Without matching, the louder one nearly always seems better.
4. Set **Amount** by ear. The boxes on the compression meters are a guide: don't boost a band only to reach one.
   The highs rarely need any compression, so 0 dB is on target there ("0 is OK"). Under each meter,
   a chart shows the band's level against its threshold (the dashed line): where it is filled in, its compressor
   turns it down. Drum Bus also turns each band down with the others.
5. **TUNING** opens a table with every value the preset sets.
   **A** and **B** hold two complete settings to compare. Both are saved with the project.
6. Switch the matching **off** and export as **32-bit float**. Peaks above 0 dBFS then survive.

The window scales from 75 to 200 %, and its size is saved with the project.

The knobs, keys, metal, colours and fonts are shared with os.limiter: see [`shared`](../shared).

## The command-line renderer

You need CMake and a C++17 compiler. The limiter's engine comes from [`limiter/cpp`](../limiter/cpp).

```bash
cmake -S engine -B engine/build
cmake --build engine/build --config Release
```

```bash
engine/build/mbus_render mix.wav out.wav match_loudness=1
engine/build/mbus_render drums.wav out.wav --preset "Drum Bus" amount=80 limiter_drive=3
engine/build/mbus_render --settings
```

On Windows the programs are in `engine/build/Release`.

## Tests

```bash
engine/build/mbus_tests
engine/build/mbus_cpubench --check tests/cpu.json
cmake --build plugin/build --target mbus_plugin_tests
pip install numpy scipy soundfile pytest
python -m pytest tests
```

`mbus_cpubench` times the engine and its parts, as a percentage of one processor core. `--rate 96000` does it at another
sample rate. `--check` fails when a part takes a larger share of the time than is stored: after an intended change, store
the new shares with `--write tests/cpu.json`.

## Layout

| Folder | What it holds |
|---|---|
| `engine/include/mbus` | The DSP. Start with `MasterBus.h` (the chain) and `Settings.h` (every value) |
| `plugin` | The JUCE plugin around the engine, and its tests |
| `engine/tools`, `engine/tests` | The command-line renderer, the CPU benchmark and the C++ tests |
| `kit` | Measures any mix-bus plugin from the outside: a test file and its analysis |
| `tests` | Python checks of the sound: true-peak ceiling, drums, and the kit itself |
