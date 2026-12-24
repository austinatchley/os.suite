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
when something in its folder or in `shared` changes, and os.particle-bus also when the limiter's engine does.

## Download

Finished versions are under [Releases](https://github.com/austinatchley/os.suite/releases): one zip for macOS 11 or
newer (Apple Silicon and Intel) and one for 64-bit Windows. They aren't signed with a paid certificate, so both systems
warn about them. [INSTALL.txt](INSTALL.txt) explains what to do. Builds of the latest changes are under **Actions**.

To make a release, push a tag with the plugin's name and its version from `CMakeLists.txt`, such as `limiter-v0.2.0`.
GitHub then runs that plugin's checks and drafts the release with both zips. It stays hidden until you publish it. Raise
the version afterwards, so that two builds can always be told apart.

The plugins used to live in [os.limiter](https://github.com/austinatchley/os.limiter) and
[os.particle-bus](https://github.com/austinatchley/os.particle-bus). Their commits came along, and older issues and pull
requests are still there.

## Licence

Copyright (C) 2026 Austin Atchley. Everything here, including the pictures and the audio, is under the
[GNU Affero General Public License, version 3](LICENSE), except the [work by others](THIRD_PARTY.md). You can use, change
and share it. If you share a build or a changed version, or let people use a changed version over a network, you must
offer its source under the same licence. There is no warranty.
