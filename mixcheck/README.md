# mixcheck

Compares a mix with reference tracks: loudness, tone, width, mono loss and density, in nine frequency bands.

```sh
python mixcheck/mixcheck.py "my mix.wav" --refs ~/References
```

It needs ffmpeg, and Python 3.10 or newer with numpy and scipy. Under WSL, Windows paths work too: put them in single
quotes, as in `'C:\Users\me\mix.wav'`.

- **References:** one folder per style, such as `References/techno` and `References/funk`. Each style gets its own row.
  Aim for 10 or more tracks each. To compare with one style only, give `--refs References/techno`.
- **Several mixes** in one command give one report each.
- **`MIXCHECK_REFS`** sets the default for `--refs`.
- **`--json`** prints the raw measurements.
- Measurements are kept in `~/.cache/os-mixcheck` until a file changes, so only the first run is slow.

## Reading the report

`refs` is the median of all references and `diff` is the mix minus that. **HIGH** and **LOW** mark values outside the middle
80 % of the references. They say that the mix is unusual among these tracks, not that it is wrong.

| Section | What it says |
|---|---|
| **LUFS** | Integrated loudness (EBU R128) |
| **max 3 s** | The loudest 3 seconds. Compare this first: long intros don't change it |
| **PLR** | True peak minus integrated loudness. Much lower than the references: probably limited harder |
| **LRA** | Loudness range: how far quiet and loud sections are apart |
| **dBTP** | True peak |
| **TONE** | Level of each band, relative to everything above 120 Hz. Gain doesn't change it |
| **WIDTH** | Side against mid |
| **MONO LOSS** | What each band loses on a mono speaker |
| **DENSITY** | Distance between the 10th and 90th percentile of the band's level, in 46 ms steps. Lower is steadier. Gaps between notes make it large, above all in the bass |
| **PEAKS** | The part of DENSITY above the median level. High: loud moments stick out |
| **DIPS** | The part of DENSITY below the median level. Low: the band rarely makes room |

Everything per band comes from the louder half of the song, so the chorus or drop counts and the intro doesn't. The bands
stop at 15 kHz because lossy files aren't reliable above.

## Midrange

`--mid` adds a closer look at 250 Hz to 4 kHz, where most parts compete:

| Section | What it says |
|---|---|
| **FAST** | Movement within about 2 seconds: notes and hits |
| **SLOW** | Movement over more than 2 seconds: the arrangement |
| **FILL** | How much of the band sounds at once: the share of its sixth-octaves within 15 dB of the loudest one |
| **SECTIONS** | Level and movement every 6 seconds, to find the places to listen to |

A band with small DIPS but ordinary FILL isn't crowded at any one moment. It just never pauses.

## Vocal level

`--instrumental FILE` subtracts an instrumental export from the mix and measures what is left against the instrumental.
Export both from the same version of the project, without the limiter: limiting reacts to the vocal, so the two would
differ by more than the vocal. The report says so when that happens.

## Tests

`pytest mixcheck` (needs ffmpeg and pytest)
