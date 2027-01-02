# Contributing

How to build, test and send a change. The commands are the ones CI runs, so if they pass here, CI should pass too.

- [Rules that protect people's projects](#rules-that-protect-peoples-projects)
- [Set up](#set-up)
- [Build and test os.limiter](#build-and-test-oslimiter)
- [Build and test os.master-bus](#build-and-test-osmaster-bus)
- [Formatting and linters](#formatting-and-linters)
- [Sanitizers](#sanitizers)
- [Test a plugin in a host](#test-a-plugin-in-a-host)
- [Changing the sound](#changing-the-sound)
- [Changing the window](#changing-the-window)
- [Pull requests](#pull-requests)
- [Releases](#releases)

## Rules that protect people's projects

- **Saved projects must keep loading.** Never rename, reuse or reorder a parameter ID or a menu's choices: add new ones at
  the end. Never change the plugin codes or the tags of the saved state (`ZL` and `ParticleBus`, from before the plugins got
  their present names).
- **The default sound doesn't change** unless that is the decision. See [Changing the sound](#changing-the-sound).
- **Nothing on the audio thread allocates memory, takes a lock or waits.** CI checks the limiter's engine for this.
- **No private material.** The repository is public: no recordings, song names or local file paths.

## Set up

| System | What you need |
|---|---|
| All | Git, CMake 3.22 or newer, Python 3.10 or newer |
| macOS | Xcode's command-line tools |
| Windows | Visual Studio 2022 with the C++ desktop workload |
| Linux, or WSL on Windows | GCC or clang, and the packages below |

```bash
sudo apt-get install ninja-build ccache xvfb libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev \
  libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libgl1-mesa-dev
```

What you build in WSL is for Linux: a DAW on Windows can't load it. Build the plugin with Visual Studio for that.

The Python packages are for the tests and linters only. The plugins don't use Python.

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install numpy scipy soundfile pandas pytest pytest-xdist pyebur128==0.1.1 -r shared/lint-requirements.txt clang-format==20.1.8
```

CMake downloads JUCE 9.0.7 into each build folder. To use one copy for both plugins, pass `-DJUCE_DIR=/path/to/JUCE`.
To compile faster the second time, pass `-DCMAKE_CXX_COMPILER_LAUNCHER=ccache`.

## Build and test os.limiter

Run these in `limiter`.

The engine and its tests:

```bash
cmake -S cpp -B cpp/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build
cpp/build/osl_tests
```

The plugin and its tests (on macOS, leave out `xvfb-run -a`):

```bash
cmake -S plugin -B plugin/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build plugin/build --target OsLimiter_VST3 osl_host_render osl_shootout osl_plugin_selftest osl_ui_snapshot
xvfb-run -a plugin/build/osl_plugin_selftest_artefacts/Release/osl_plugin_selftest
```

The tests of the sound. They run the programs built above, so build both first:

```bash
OPENBLAS_NUM_THREADS=1 python -m pytest -q -n auto --dist worksteal
```

Without the plugin, add `--skip-unbuilt`. CI doesn't allow that: there, a missing program is a failure.

## Build and test os.master-bus

Run these in `master-bus`.

```bash
cmake -S engine -B engine/build -G Ninja -DMBUS_WERROR=ON
cmake --build engine/build
engine/build/mbus_tests
python -m pytest -q tests
```

```bash
cmake -S plugin -B plugin/build -G Ninja
cmake --build plugin/build --target MasterBus_VST3 mbus_plugin_tests
xvfb-run -a plugin/build/mbus_plugin_tests_artefacts/Release/mbus_plugin_tests
```

## Formatting and linters

Run these in the top folder. The version of clang-format matters: another one formats differently.

```bash
git ls-files '*.h' '*.cpp' ':!limiter/cpp/third_party' | xargs clang-format --dry-run --Werror
shared/lint.sh
```

`shared/lint.sh --tidy` runs clang-tidy and cppcheck on both engines. It takes minutes, and needs cppcheck from your
system's packages. `pre-commit install` runs the quick checks before each commit.

## Sanitizers

They find memory errors and undefined behaviour. In `limiter`:

```bash
cmake -S cpp -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOSL_SANITIZE=ON
cmake --build build-asan --target osl_tests
build-asan/osl_tests
```

In `master-bus`, use `-S engine`, `-DMBUS_SANITIZE=ON` and `mbus_tests`. If a program stops at once with a message about
shadow memory, run it with `setarch -R` in front: some Linux kernels place memory where the sanitizer doesn't expect it.

[`limiter-quality.yml`](.github/workflows/limiter-quality.yml) has the rest: the whole plugin under sanitizers, and the
check for allocations and locks on the audio thread, which needs clang 20.

## Test a plugin in a host

CI runs [pluginval](https://github.com/Tracktion/pluginval/releases) at its strictest level, and Apple's `auval` on a Mac:

```bash
pluginval --strictness-level 10 --validate-in-process --validate plugin/build/OsLimiter_artefacts/Release/VST3/os-limiter.vst3
```

Neither replaces a DAW. If your change touches saving, bypass or the window, try it in one and say which.

## Changing the sound

1. Measure first: `osl_bench` for the limiter ([TESTING.md](limiter/TESTING.md)), `mbus_render` and the kit for
   os.master-bus. Compare at equal loudness, or the louder one seems better.
2. Listen blind. `limiter/listening/listen.py` runs the test.
3. Stored renders in `limiter/fixtures` fail the tests when the sound changes. If that is unexpected, it's a bug: don't
   regenerate them. If it is the decision, run `python tools/regen_fixtures.py references` in `limiter` and say why in the
   pull request.
4. Write down the result, also when the idea lost: [EXPERIMENTS.md](limiter/docs/EXPERIMENTS.md) for the limiter,
   [RESEARCH.md](master-bus/docs/RESEARCH.md) for os.master-bus.

## Changing the window

Show a picture from before and after in the pull request. These draw the real windows while a file plays:

```bash
xvfb-run -a limiter/plugin/build/osl_ui_snapshot_artefacts/Release/osl_ui_snapshot mix.wav limiter.png 8 2
mkdir -p pictures && xvfb-run -a master-bus/plugin/build/mbus_plugin_tests_artefacts/Release/mbus_plugin_tests pictures mix.wav
```

The knobs, keys and metal are pictures of 3D models: [`shared`](shared/README.md) explains how to change them.

## Pull requests

- One change per pull request, from a branch off `main`.
- A fix comes with a test that fails without it. Say so if that isn't possible.
- Say what you measured, what you assume and what you couldn't check.
- Update the READMEs when something changes for users. [`site/README.md`](site/README.md) lists what to update on the site.
- By contributing, you agree that your work is under the [AGPL, version 3](LICENSE).

CI runs on Linux, Windows and macOS. GitHub sometimes has no free Mac: such a job waits, or is cancelled without having
started. Run it again later.

## Releases

GitHub keeps a draft release up to date for each plugin: every merge to `main` that changes the plugin builds it again.

1. Wait until the `release` run for the last merge is finished. Until then, the draft holds the build before it.
2. Open the draft under [Releases](https://github.com/austinatchley/os.suite/releases), try its zips and press
   **Publish release**. Only people with write access see drafts.
3. Raise the version in the plugin's `CMakeLists.txt` to start the next draft. A published version is never changed.
4. Update the download links on the site, then run the `site` workflow under **Actions**.
