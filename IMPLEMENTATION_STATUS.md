# FreeBirth 0.1.0 · M1

## Implemented

- M0 standalone JUCE desktop shell, output selector, device diagnostics, play, rewind, mute, reference tone, gain, peak hold and sample-frame transport.
- M1 Acid A with PolyBLEP saw and square, tuning, drive, TPT resonant low-pass, modulation and amplitude envelopes, accent, slide and level. The editable 16-step pattern latches notes, gate, velocity and articulation at step edges.
- Undo and redo for 128 pattern edits, keyboard controls, numeric entry, tooltips and a factory bassline. See the [README](README.md) and [DSP behavior](docs/DSP_SPEC.md).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Debug, Release and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer builds each passed 23 tests with 18,624 assertions.
- [OpenCode 2 review follow-up](docs/ADR/003-acid.md) covers accent release, silent phase continuity, step edits and shortcuts.
- [Virtual-device checks](docs/TEST_PLAN.md) passed on Linux with Xvfb, the ALSA Pulse plugin and a PipeWire virtual sink. Captured two 440 Hz spans, bassline playback, silence after Clear and resumed playback after Ctrl+Z. Both runs closed normally.

## Partial

The desktop UI uses a fixed 960 × 692 layout with OS scaling. Linux virtual playback is the local integration target. Physical listening, hot unplug, long-run performance, hardware latency, Windows and macOS desktop builds remain unverified. JUCE may lock or grow buffers before dispatch. The selector's own test bypasses master mute.

## Blocked

No blocker for source development. Packaged binaries require a separate distribution and third-party notice review. Public name clearance is pending.

## Not started

M2 adds a second independent acid voice and original drum kits with choke, retrigger and timing tests. M3 adds project persistence, presets, pattern banks, mixer and WAV export. Advanced sequencing, effects, arrangement, MIDI and packaging follow later.
