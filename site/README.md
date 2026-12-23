# The website

The landing page for [os.particle-bus](https://github.com/austinatchley/os.particle-bus) and
[os.limiter](https://github.com/austinatchley/os.limiter). Plain HTML, CSS and JavaScript, with no build step.

```bash
python3 -m http.server 8000 --directory site
```

Then open http://localhost:8000. It is not online yet. GitHub Pages can only publish from the top folder or `docs`, so hosting
it from here takes a small workflow that uploads `site`.

## What to update when the plugins change

| What | Where |
|---|---|
| Versions, latency and formats | `index.html`, under `id="get"`. The limiter's latency is also in its introduction, and os.particle-bus's shows in the pictures |
| Ceiling results, limiter figure and opening picture | `data/suite.json`, rendered from os.limiter `dae5016` |
| Audio | `audio/`, with each file's loudness and peak in `data/suite.json`. Rendered from os.particle-bus `a727118` |
| Pictures | `img/`: the plugins' own panels, drawn as hardware with three.js |

The audio is synthetic test material from os.limiter's corpus. Inter and JetBrains Mono are under the SIL Open Font
License (`fonts/`).
