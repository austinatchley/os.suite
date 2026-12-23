# What we know about The God Particle, and what we use

Everything here comes from public pages. We haven't measured the plugin yet. Each value is marked:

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

## The Ozone 4 preset

Jaycen Joshua posted screenshots of his mix-bus preset for iZotope Ozone 4 in 2021
([copy of the post and images](https://bchillmusic.com/jaycen-joshua-izotope-ozone-4-mixing-presets-mix-bus-chain/)).
Forum users see it as the origin of The God Particle, but **one says the two don't sound the same**. It is our
starting point, not a measurement. The images aren't in this repo because they aren't ours.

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

## The Master preset

| Setting | Value | Source |
|---|---|---|
| Crossovers, thresholds, ratios, makeup, mid and high timing | as in the table above | screenshot |
| Low attack and release | 30 ms, 300 ms | guess |
| Low peak stage release | 140 ms | guess: the same as the other bands |
| RMS averaging | 30, 10, 5 ms | guess |
| Share of the compressed signal at Amount 100 | 55 % | screenshot (slider). That it works as a dry/wet blend is a guess |
| Saturation | 0.98, 0.50, 0.065 | guess, in the exciter's proportions |
| Side lift in the highs | +3 dB | reported (+4 against +1 dB) |
| Detection | stereo | screenshot. The God Particle: reported to be centre only (`detect_centre=1`) |
| EQ frequencies | 200 Hz, 1.2 kHz, 10 kHz | 200 Hz and 10 kHz reported, the rest a guess |
| Limiter: ceiling −0.6 dBTP, Character 50 | | os.limiter's defaults |
| Limiter drive | 0 dB | our choice; The God Particle is reported to use 5 dB |
| Input target | −5 to −3 dBFS peak | reported |

Left out: the expander (it would pull down quiet tails) and the tiny EQ moves.

## The Drum Bus preset

**Every value is a guess.** The idea: slower attacks and no fast peak stage, so hits get through; quicker
releases, so the level is back before the next hit; more saturation; less width. It needs listening.

## What we don't do

- We don't copy code from other recreations. One exists ([OrrerySuite](https://github.com/MaymiPR/OrrerySuite)),
  but we haven't been able to open it and don't know its licence.
- We don't take The God Particle apart. If we measure it, it will be from the outside, with the [kit](../kit).
