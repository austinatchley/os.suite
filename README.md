# os.suite

Audio plugins for mixing and mastering, by os.10.

| Folder | What it is |
|---|---|
| [`limiter`](limiter) | **os.limiter**: a mastering limiter that holds a true-peak ceiling |
| [`particle-bus`](particle-bus) | **os.particle-bus**: compression, saturation and width for the mix bus or the drum bus |
| [`shared`](shared) | The look both plugins share: knobs, displays, metal and fonts |
| [`site`](site) | The website |

![os.particle-bus](particle-bus/docs/panel.png)

![os.limiter](limiter/docs/plugin_ui.png)

Each plugin has its own README, version number and tests. Run its commands from inside its folder. CI checks a plugin
when something in its folder or in `shared` changes, and os.particle-bus also when the limiter's engine does; open a run under **Actions** to download the Windows build.

The plugins used to live in [os.limiter](https://github.com/austinatchley/os.limiter) and
[os.particle-bus](https://github.com/austinatchley/os.particle-bus). Their commits came along, and older issues and pull
requests are still there.

## Licence

Copyright (C) 2026 Austin Atchley. Everything here, including the pictures and the audio, is under the
[GNU Affero General Public License, version 3](LICENSE), except the [work by others](THIRD_PARTY.md). You can use, change
and share it. If you share a build or a changed version, or let people use a changed version over a network, you must
offer its source under the same licence. There is no warranty.
