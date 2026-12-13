# FreeBirth 0.2.0 · M2

## Implemented

- Two independent acid synths with patch controls, accent, slide and independent 16-step editors.
- Original 808-inspired kit with 13 voices and 909-inspired kit with 11. The latter uses four generated metallic samples. Per-hit velocity and accent, per-drum pitch, decay and level, sample trim and reverse.
- Shared sample-frame transport, 1–16 steps per track, mute ramps, master level and meter, reference tone, output selection and separate edit histories.
- CI desktop builds and source-inclusive packaging for Windows x64, Linux x64 and macOS arm64. See [release verification](packaging/README.md).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer runs each passed 31 cases and 31,518 assertions.
- Linux GUI smoke tests with Xvfb, ALSA Pulse plugin and PipeWire virtual sink captured the monitor, isolated Acid A and four-track audio. One Debug run missed a stop timing window during parallel testing and passed on rerun. [Details](docs/TEST_PLAN.md).
- OpenCode 2 review prompted checks for PCM boundaries, inactive rows, actual kit onset times and source packaging. Timing tests exposed a stale retrigger tail, now fixed.

## Partial

The app uses a 960 × 726 interface with OS scaling. External sample import, project persistence and full mixer routing are absent. No physical listening assessment, hardware latency figures, hot-unplug exercise or Windows/macOS interactive checks. JUCE may lock or grow buffers before dispatch. Its device test bypasses master mute.

## Blocked

No blocker for development. Native publisher signing, Apple notarization and name clearance remain open.

## Not started

M3 covers pattern banks, presets, mixer, versioned projects, recoverable saves and WAV export. Later milestones include effects, arrangement, MIDI and release hardening.
