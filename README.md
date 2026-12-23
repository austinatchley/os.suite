# os.suite

Audio plugins for mixing and mastering, by os.10.

| Folder | What it is |
|---|---|
| [`limiter`](limiter) | **os.limiter**: a mastering limiter that holds a true-peak ceiling |
| [`particle-bus`](particle-bus) | **os.particle-bus**: compression, saturation and width for the mix bus or the drum bus |
| [`site`](site) | The website |

![os.particle-bus](particle-bus/docs/panel.png)

![os.limiter](limiter/docs/plugin_ui.png)

Each plugin has its own README, version number and tests. Run its commands from inside its folder. CI checks a plugin
when something in its folder changes; open a run under **Actions** to download the Windows build.

The plugins used to live in [os.limiter](https://github.com/austinatchley/os.limiter) and
[os.particle-bus](https://github.com/austinatchley/os.particle-bus). Their commits came along, and older issues and pull
requests are still there.
