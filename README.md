# os.suite

[![limiter](https://github.com/austinatchley/os.suite/actions/workflows/limiter.yml/badge.svg?branch=main)](https://github.com/austinatchley/os.suite/actions/workflows/limiter.yml)
[![master-bus](https://github.com/austinatchley/os.suite/actions/workflows/master-bus.yml/badge.svg?branch=main)](https://github.com/austinatchley/os.suite/actions/workflows/master-bus.yml)
[![lint](https://github.com/austinatchley/os.suite/actions/workflows/lint.yml/badge.svg?branch=main)](https://github.com/austinatchley/os.suite/actions/workflows/lint.yml)
[![licence: AGPL v3](https://img.shields.io/badge/licence-AGPL_v3-6fe3c6)](LICENSE)

Two free audio plugins for mixing and mastering, by os.10. VST3, AU and standalone, for macOS and Windows.

**[Download](https://github.com/austinatchley/os.suite/releases)** · [How to install](INSTALL.txt) ·
[Website, with sound examples](https://austinatchley.github.io/os.suite/) · [Report a problem](https://github.com/austinatchley/os.suite/issues)

## os.master-bus

![os.master-bus](master-bus/docs/panel.png)

Compression, saturation and width for the mix bus or the drum bus, with one main knob: Amount. Meters show the level and
the compression to aim for, and MATCH LOUDNESS makes before and after a fair comparison.
[How to use it](master-bus/README.md)

## os.limiter

![os.limiter](limiter/docs/plugin_ui.png)

A mastering limiter that holds a true-peak ceiling. Character goes from loud, with shaved peaks, to clean lows.
[How to use it](limiter/README.md#plugin-controls) · [Why it works this way](limiter/docs/PHILOSOPHY.md)

## Install

You need macOS 11 or newer (Apple Silicon or Intel), or 64-bit Windows 10 or 11. Each plugin has one zip per system under
[Releases](https://github.com/austinatchley/os.suite/releases). The files aren't signed with a paid certificate, so both
systems warn about them: [INSTALL.txt](INSTALL.txt) explains what to do. It also covers updating from os.particle-bus,
which is os.master-bus's old name.

## Build from source

You need Git, CMake 3.22 or newer and a C++17 compiler. CMake downloads JUCE.

```bash
git clone https://github.com/austinatchley/os.suite.git
cd os.suite/limiter  # or os.suite/master-bus
cmake -S plugin -B plugin/build -DCMAKE_BUILD_TYPE=Release
cmake --build plugin/build --config Release --parallel
```

The plugins end up in `plugin/build/*_artefacts/Release`. On Linux, JUCE needs a few system packages first:
[CONTRIBUTING.md](CONTRIBUTING.md#set-up) lists them, along with the tests and what a change needs.

## What's in here

| Folder | What it is |
|---|---|
| [`limiter`](limiter) | os.limiter: its engine, plugin, tests and design notes |
| [`master-bus`](master-bus) | os.master-bus: the same |
| [`shared`](shared) | The look both plugins share: knobs, displays, metal and fonts |
| [`mixcheck`](mixcheck) | A command that compares a mix with reference tracks |
| [`site`](site) | The website |

```mermaid
flowchart LR
  limiterEngine["limiter/cpp<br>limiter engine"] --> limiterPlugin["limiter/plugin<br><b>os.limiter</b>"]
  limiterEngine --> busEngine["master-bus/engine<br>mix-bus engine"]
  busEngine --> busPlugin["master-bus/plugin<br><b>os.master-bus</b>"]
  shared["shared<br>look and fonts"] --> limiterPlugin
  shared --> busPlugin
```

So a change to the limiter's engine or to `shared` reaches both plugins, and CI checks both.

The plugins used to live in [os.limiter](https://github.com/austinatchley/os.limiter) and
[os.particle-bus](https://github.com/austinatchley/os.particle-bus). Their commits came along, and older issues and pull
requests are still there.

## Licence

Copyright (C) 2026 Austin Atchley. Everything here, including the pictures and the audio, is under the [GNU Affero
General Public License, version 3](LICENSE), except the [work by others](THIRD_PARTY.md) and the song clip on the
website (`site/audio/song-*.mp3`, all rights reserved). You can use, change and share the rest. If you share a build or
a changed version, or let people use a changed version over a network, you must offer its source under the same licence.
There is no warranty.
