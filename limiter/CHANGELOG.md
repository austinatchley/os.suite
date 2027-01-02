# os.limiter: what changed

Newest first. The section of a version becomes its release notes. Changes that aren't released yet go under "Unreleased". Keep each entry on one line: GitHub shows line breaks in release notes.

## 0.3.0 - 2027-01-02

### Added
- **Capped lag (C2)**, a new choice in the Dev: Smoother menu. It lets the main limiter follow sudden hits more closely, so the true-peak stage has less to do. The default is still Cascade 3, and the default sound hasn't changed ([#43](https://github.com/austinatchley/os.suite/pull/43)).

### Changed
- Built with JUCE 9.0.7, which has recent security fixes ([#40](https://github.com/austinatchley/os.suite/pull/40)).

### Fixed
- Coloured specks could show along the edges of dimmed controls ([#50](https://github.com/austinatchley/os.suite/pull/50)).
- On Linux, opening the window changed the number format of the whole DAW ([#40](https://github.com/austinatchley/os.suite/pull/40)).

## 0.2.0 - 2026-12-26

The first release, for macOS 11 or newer and 64-bit Windows 10 or 11.
