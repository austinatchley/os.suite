# What we know about The God Particle, and what we use

Each value is marked:

- **measured**: from the plugin's demo (v1.2.4, 48 kHz), from the outside, with its limiter bypassed.
- **official**: Cradle's help pages.
- **screenshot**: read from the screenshots of an Ozone 4 preset. They show Ozone, not The God Particle.
- **reported**: someone else's measurement or account.
- **guess**: ours, with no source.

## The chain

| What | Source |
|---|---|
| Input → EQ (low, mid, high) → character section → limiter → Output | official ([GUI overview](https://support.cradle.app/hc/en-us/articles/4411750433044-GUI-Overview)) |
| Amount runs from 0 to 200 %; 100 % is the default | official |
| The character section contains a multiband dynamics processor with three gain-reduction meters | official |
| An external sidechain drives only the dynamics in the character section, not the limiter | official ([stem export guide](https://support.cradle.app/hc/en-us/articles/12637616897940)) |
| Oversampling 1x to 8x | official |
| Cradle doesn't say what else is inside | official ([FAQ](https://support.cradle.app/hc/en-us/articles/6424232645908)) |
| Tone at 100 %: lows +3 dB, mids +3.5 dB, highs +1 dB in the centre and +4 dB at the sides | reported (VI-Control thread 125673, one user) |
| The compressor listens to the centre only and is stereo-linked; the curve is very gradual, over about 30 dB | reported (same thread) |
| Saturation is odd harmonics, mostly the third, and split into bands | reported (same thread) |
| Limiter drive is 5 dB by default | reported ([Everything Recording](https://everythingrecording.com/god-complex-cradles-the-god-particle-review/), who asked Cradle) |
| Band edges near 500 Hz and 10 kHz | reported (same review, estimated from meters). Doesn't agree with 150 Hz from the VI-Control thread |
| Input peaks of −3 to −5 dBFS | reported (said to be from Jaycen Joshua, on a forum) |

We read the VI-Control posts and the input level only as search-engine summaries, because the forums refuse
automated access. Treat them as leads, not as quotes.

## The interface

From [the picture in Cradle's guide](https://support.cradle.app/hc/en-us/articles/4411750433044-GUI-Overview):

- You read it left to right: input meter with a target box, three EQ dials, one large Amount dial, three
  gain-reduction meters with a target box each, limiter, output. EQ, Amount and limiter each have an on/off button.
- **Input target:** about −1 to −8 dBFS, centred near −4. This is estimated from the picture: the limiter's −4.8 dB
  mark gives the scale, if both meters share it. It agrees with the reported −3 to −5 dBFS.
- **Reduction targets:** almost nothing in the highs, and about twice as much in the mids as in the lows. A second
  screenshot ([Everything Recording](https://everythingrecording.com/god-complex-cradles-the-god-particle-review/))
  has readings next to its meters, which gives a scale: about 3.5 to 4.5 dB in the mids, 1.5 to 3 dB in the lows and
  0 to 1 dB in the highs. A box fills with light when the reading is inside.
- **Around the Amount dial**, particles react to the audio.

## The Ozone 4 preset

Jaycen Joshua posted screenshots of his mix-bus preset for iZotope Ozone 4 in 2021
([copy of the post and images](https://bchillmusic.com/jaycen-joshua-izotope-ozone-4-mixing-presets-mix-bus-chain/)).
Forum users see it as the origin of The God Particle, but **one says the two don't sound the same**. It was our
first starting point; Master now follows the measurements below. The images aren't in this repo because they aren't ours.

All values in this section are **screenshot**, except where marked.

| Multiband dynamics | Low (to 161 Hz) | Mid (161 Hz to 2.52 kHz) | High (from 2.52 kHz) |
|---|---|---|---|
| Compressor threshold | −14 dB | −25 dB | −18 dB |
| Compressor ratio | 3.2 | 2.0 | 3.2 |
| Compressor attack | not shown | 20 ms | 14 ms |
| Compressor release | not shown | 1000 ms | 700 ms |
| Limiter threshold | −4.1 dB | −4.1 dB | −4.0 dB |
| Limiter ratio | 10 | 10 | 10 |
| Limiter attack and release | not shown | 0 and 140 ms | 0 and 140 ms |
| Expander threshold, ratio 8 | −57 dB | −58 dB | −60 dB |
| Band gain | +4.9 dB | +8.5 dB | +6.7 dB |

- RMS detection is on. The dynamics module's amount slider is at about 55 % (measured from the image).
- The exciter is on "Tape", with amounts of 4.5 (low), 2.3 (mid) and 0.3 (high).
- Stereo imaging is 0.0 for low and mid, and 0.1 for high.
- The EQ is nearly flat: +0.4 dB at 105 Hz and +0.5 dB at 2740 Hz.
- The loudness maximizer and the reverb are off.

One thing does fit: at 55 %, the low band's +4.9 dB becomes +3.0 dB, the figure reported for The God Particle's
lows. The mids don't fit: +8.5 dB becomes +5.6 dB, against a reported +3.5 dB.

## Measurements

All **measured**, on test tones. Repeated renders were identical.

Gain of a quiet signal, centre / side, in dB:

| Amount | Low | Mid | High |
|---|---|---|---|
| 0 % | flat within 0.1 | | |
| 50 % | 1.5 / 1.5 | 2.0 / 2.1 | 0.7 / 2.3 |
| 100 % | 2.8 / 2.8 | 3.6 / 3.6 | 1.0 / 4.05 |
| 150 % | 3.5 / 3.5 | 4.9 / 5.3 | 2.05 / 5.7 |
| 200 % | 4.1 / 4.1 | 6.1 / 7.3 | 3.0 / 6.8 |

Gain of a centred sine at Amount 100, in dB, by input peak:

| dBFS | −40 | −36 | −32 | −28 | −24 | −20 | −16 | −12 | −8 | −4 | 0 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 60 Hz | 2.8 | 2.8 | 2.8 | 2.8 | 2.8 | 2.6 | 2.4 | 2.0 | 1.3 | 0.0 | −2.5 |
| 700 Hz | 3.6 | 3.5 | 3.3 | 2.9 | 2.4 | 1.8 | 1.1 | 0.2 | −0.9 | −2.2 | −3.9 |
| 8 kHz | 1.0 | 1.0 | 1.0 | 1.0 | 1.0 | 1.0 | 0.9 | 0.4 | −1.4 | −3.2 | −5.0 |

- **Bands** change over near 150 Hz and 2.5 kHz, which agrees with the Ozone preset.
- **Detection** looks like centre only: a pure side signal is hardly turned down, and a left-only one starts
  compressing 6 to 8 dB later than a centred one.
- **Saturation** is odd harmonics. The third, at −20 / −12 / −4 / 0 dBFS: −55 / −39 / −24 / −16 dBc at 60 Hz and
  −56 / −43 / −30 / −23 dBc at 700 Hz. The second is below −140 dBc.
- **Timing** (time to 63 % of the change; the exact value depends on the level):

| | Attack | Release |
|---|---|---|
| Low | about 3 ms | 0.5 to 0.6 s, with a tail of 1 to 3.6 s |
| Mid | 50 to 120 ms | 110 to 250 ms |
| High | below 5 ms | 50 to 130 ms |

- **Limiter:** 5 dB of drive by default and a ceiling of −0.1 dBFS. It limits samples, not true peaks: +0.17 dBTP on
  a mix and +2.4 dBTP on noise. The channels are at least partly linked. It lets go almost at once after a short
  peak and takes 0.5 to 0.7 s after a long one. It reports 189 samples of latency.
- **Phase:** none of the bands is delayed more than the others: the group delay is the same within a few samples from
  40 Hz to 10 kHz. With the limiter off, audio arrives 151 samples late.
- **Drums:** on a kick, snare and hi-hat loop, Amount never lowers the crest factor (0 to +0.1 dB at 100 %, +0.7 to
  +0.9 dB at 200 %). The limiter does all the peak shaving.

### What fits

- Linear-phase crossovers with the same 151 samples of delay. Zero-latency ones delayed 100 Hz by 3.5 ms more than
  the highs, which lowered the crest factor of the drum loop by 1 dB. Filters this short separate the lowest bands
  less sharply, and longer ones (up to 360 samples) hardly improved the match.
  They also ring faintly just before a hit, as the original does. In the last millisecond before a kick, ours stays 33 dB
  below the hit and the original 35 dB; earlier than that, 43 dB and 50 dB.
- The third harmonic fits a sine curve with **one constant drive per band**, 1.6 to 1.8.
- The gain by Amount fits a compressed copy blended with the dry signal. The share grows evenly to Amount 100, then
  evenly to everything at 200, but each band needs its own share: 63, 50 and 30 %.
- One plain threshold and ratio per band is then enough. A soft knee or a second, fast peak stage isn't needed.

`tests/test_measured.py` holds Master to these numbers. Known differences:

- **Loud highs** are within 0.7 dB of the original. A saturation drive of 2.2 would fit even better (0.4 dB), but it takes
  0.4 dB of punch from drums that peak at 0 dBFS. We use 1.9.
- **Drums** lose 0.1 to 0.3 dB of crest factor at Amount 100, where the original loses none.

The saturation of the highs runs at four times the sample rate. Without that, a 9 kHz tone at −2 dBFS made false tones
32 dB below it at a drive of 1.2, and 23 dB below it at 2. Now they are more than 90 dB below. This adds no latency: the
high band doesn't need the long filters of the low crossover, so it has time to spare.

## The Master preset

| Setting | Value | Source |
|---|---|---|
| Thresholds, ratios, makeup, blend, saturation | see `Settings.h` | fitted to the measurements |
| Side lift in the highs | +3 dB at 100, +3.8 dB at 200 | measured |
| Side lift in the mids | none up to 100, +1.2 dB at 200 | measured |
| Detection | centre only | measured |
| Crossovers | 161 Hz, 2.52 kHz | screenshot, and agrees with the measurements |
| Attack and release | see `Settings.h` | set close to the measurements |
| RMS averaging | 10, 10, 3 ms | guess |
| Fast peak stage | off (threshold +24 dB) | the measurements don't need it |
| EQ frequencies | 200 Hz, 1.2 kHz, 10 kHz | 200 Hz and 10 kHz reported, the rest a guess |
| Limiter: ceiling −0.6 dBTP, Character 50 | | os.limiter's defaults |
| Limiter | off | our workflow: export as 32-bit float, then os.limiter in the master project |
| Limiter drive | 0 dB | our choice; the original uses 5 dB (measured) |
| Reduction targets | mid 2 to 4.5 dB, high 0 to 1 dB | the screenshot shows 3.4 to 4.5 in the mids; on four finished mixes ours reads 1.3 to 3.6 (median, loud parts, input at −4.5 dBFS) |
| Reduction target, low | 0.4 to 1.4 dB | guess: our low band compresses less and saturates more, so the original's box can't apply |
| Input target | −8 to −1 dBFS peak | estimated from the picture; −5 to −3 was reported |

## The Drum Bus preset

The goal: **glue with medium punch**. The values are ours, chosen by measuring a synthetic drum loop, not yet by ear. At
Amount 100, with the input peaking at −4.5 dBFS:

| | Before | Now |
|---|---|---|
| Unevenness between hits (an uneven loop, over 8 dB) | unchanged | 20 % less |
| Punch: the first 15 ms of a hit over its body | +0.4 dB | +1.3 dB |
| Level | +1.7 dB | +1.7 dB |

- **The compressor** (−24 dB, 4:1, 5 ms, 80 ms) evens out the hits and lets go before the next one.
- **The peak stage** (−20 dB, 5:1) keeps the hits from jumping out. Without it, punch rose by 2 to 4 dB.
- **Band link** (0.7) turns all bands down almost together. Otherwise a kick pushes down only the lows, and the tone moves
  with every hit: by 0.38 dB without the link, by 0.21 dB with it. Master doesn't use it, because the original has separate bands.
- There is no target box for the reduction until we have measured real drum buses.

## What we don't do

- We don't copy code from other recreations. One exists ([OrrerySuite](https://github.com/MaymiPR/OrrerySuite)),
  but we haven't been able to open it and don't know its licence.
- We don't take The God Particle apart. If we measure it, it will be from the outside, with the [kit](../kit).
