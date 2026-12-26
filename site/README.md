# The website

The landing page for [os.particle-bus](../particle-bus) and [os.limiter](../limiter). Plain HTML, CSS and JavaScript, with no build step.

```bash
python3 -m http.server 8000 --directory site
```

Then open http://localhost:8000. It is not online yet. To publish it, choose **Settings > Pages > Source: GitHub Actions**,
then run the `site` workflow under **Actions**. The workflow never runs by itself. It
stops if a link to this repository doesn't work, so publish the releases first.

## What to update when the plugins change

| What | Where |
|---|---|
| Versions, download links, latency and formats | `index.html`, under `id="get"`. The limiter's latency is also in its introduction, and os.particle-bus's shows in the pictures |
| Ceiling results, limiter figure and picture of the peaks | `data/suite.json`, rendered from `limiter` at `2acf83a` |
| Sand plate | `sand.js`, a copy of `particle-bus/plugin/Source/view/SandPlate.h` in JavaScript. `bands` in `data/suite.json` holds each track's band levels and reductions, 30 times a second, from the same engine. `img/knob.webp` is `shared/panel/knob-large.png`, smaller |
| Audio | `audio/`, with each file's loudness and peak in `data/suite.json`. Rendered from `particle-bus` at `2acf83a` |
| Pictures | `img/`: the plugins' own panels, drawn as hardware with three.js |

The audio is synthetic test material from os.limiter's corpus. Inter and JetBrains Mono are under the SIL Open Font
License (`fonts/`).
