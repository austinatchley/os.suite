# os.suite

Audio plugins for mixing and mastering, by os.10.

| Folder | What it is |
|---|---|
| [`limiter`](limiter) | **os.limiter**: a mastering limiter that holds a true-peak ceiling |
| [`master-bus`](master-bus) | **os.master-bus**: compression, saturation and width for the mix bus or the drum bus |
| [`shared`](shared) | The look both plugins share: knobs, displays, metal and fonts |
| [`mixcheck`](mixcheck) | A command that compares a mix with reference tracks |
| [`site`](site) | The website |

![os.master-bus](master-bus/docs/panel.png)

![os.limiter](limiter/docs/plugin_ui.png)

Each plugin has its own README, version number and tests. Run its commands from inside its folder. CI checks a plugin
when something in its folder or in `shared` changes, and os.master-bus also when the limiter's engine does.

## Download

Finished versions are under [Releases](https://github.com/austinatchley/os.suite/releases): one zip for macOS 11 or
newer (Apple Silicon and Intel) and one for 64-bit Windows. They aren't signed with a paid certificate, so both systems
warn about them. [INSTALL.txt](INSTALL.txt) explains what to do. Builds of the latest changes are under **Actions**.

To make a release, open the plugin's draft under Releases, try its zips and press **Publish release**. GitHub keeps that
draft up to date: it builds a new one when a merge to `main` changes the plugin. After publishing, raise the version in the
plugin's `CMakeLists.txt` to start the next one. Nobody without write access to this repository sees a draft.

The plugins used to live in [os.limiter](https://github.com/austinatchley/os.limiter) and
[os.particle-bus](https://github.com/austinatchley/os.particle-bus), os.master-bus's old name. Their commits came along,
and older issues and pull requests are still there.

## Licence

Copyright (C) 2026 Austin Atchley. Everything here, including the pictures and the audio, is under the
[GNU Affero General Public License, version 3](LICENSE), except the [work by others](THIRD_PARTY.md). You can use, change
and share it. If you share a build or a changed version, or let people use a changed version over a network, you must
offer its source under the same licence. There is no warranty.
