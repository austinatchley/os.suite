# os.master-bus: what changed

Newest first. The section of a version becomes its release notes. Changes that aren't released yet go under "Unreleased". Keep each entry on one line: GitHub shows line breaks in release notes.

## Unreleased

### Changed
- The compression meters say "0 is OK" when a band is on target without any compression, as the highs usually are. Their tooltip no longer suggests using the EQ to reach a box ([#52](https://github.com/austinatchley/os.suite/pull/52)).

## 0.2.0 - 2027-01-02

**os.particle-bus is now called os.master-bus.** Your projects open as before, settings included. Delete the old os-particle-bus plugin before you install this one: to your DAW they are the same plugin. `INSTALL.txt` in the download has the steps ([#47](https://github.com/austinatchley/os.suite/pull/47)).

### Added
- Under each compression meter, a chart shows the band's level against the threshold of its compressor ([#41](https://github.com/austinatchley/os.suite/pull/41)).

### Changed
- The compression meters give the first few dB more room, where the Master preset works ([#41](https://github.com/austinatchley/os.suite/pull/41)).
- Built with JUCE 9.0.7, which has recent security fixes ([#40](https://github.com/austinatchley/os.suite/pull/40)).

### Fixed
- Coloured specks could show along the edges of dimmed controls ([#50](https://github.com/austinatchley/os.suite/pull/50)).
- On Linux, opening the window changed the number format of the whole DAW ([#40](https://github.com/austinatchley/os.suite/pull/40)).

## 0.1.0 - 2026-12-26

The first release, as os.particle-bus, for macOS 11 or newer and 64-bit Windows 10 or 11.
