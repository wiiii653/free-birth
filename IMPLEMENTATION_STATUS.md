# FreeBirth 0.6.0 · M6

## Implemented

- A resizable desktop panel with keyboard zoom, a high-contrast focus outline, section shortcuts, keyboard drum editing, contextual control names and visible state markers. F1 opens a shortcut reference and a copyable device report.
- An independent render profiler, checked desktop archives, per-file SHA-256 manifests, upstream notices and bundled sources. See [ADR 008](docs/ADR/008-release.md), the [dependency review](docs/DEPENDENCIES.md) and the [release checklist](docs/RELEASE.md).
- The two synths, two kits, seeded sequencing, effects, song editor, MIDI clock and CC input, periodic recovery and four aligned stems remain available. No change to the audio engine or [schema 3](docs/PROJECT_SCHEMA.md).

## Tested

- Local Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer passed 55 engine cases with 57,540 assertions and the render probe.
- On a Ryzen 7 5800X3D a local Release run covered 4,608 dense blocks across nine configurations. No intercepted heap or mutex calls, no late blocks. At 48 kHz and 128 frames p99 took 206 µs against a 2,667 µs block budget. This is an offline sample with no device. Timings vary with host load.
- Linux Release and Debug with Xvfb, ALSA Pulse and a virtual 48 kHz PipeWire sink. The app reported 44.1 kHz and 512 frames. Verified playback, project restart, stereo WAV, forced shutdown, automatic song recovery, four aligned 480,000-frame stems, keyboard edits, zoom and repeated device reports. Five readings over one minute of demo playback showed 1.0–2.2% audio CPU and zero reported xruns. The demo render matched 0.5 byte for byte.
- Reviewed the panel at 1024×768 and 1920×1080. The opencode2 reviews prompted clearer drum and step labels, checking Help during numeric input and a stronger Linux heap probe self-test. See [test plan](docs/TEST_PLAN.md).
- The [desktop workflow](https://github.com/wiiii653/free-birth/actions/workflows/build.yml) records each Windows x64, Linux x64 and macOS arm64 build, test and package check. The [release](https://github.com/wiiii653/free-birth/releases/tag/0.6.0) provides the matching run and per-platform measurements in each archive.

## Partial

Small windows reduce target size. Screen reader behavior and interactive Windows and macOS testing remain unverified. Profiling covers selected calls on the engine render thread. JUCE may lock or grow buffers before dispatch. Device test tones bypass master mute. Physical audio and MIDI devices, hot unplug, long hardware runs and latency still need testing.

MIDI follows one input. Songs loop at one project tempo in whole bars. Undo is scoped to the open editor. Instrument presets and length remain outside history. Recovery runs about every three seconds in the first instance. No power-loss test.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Community downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces across the three platforms. MIDI clock output, song position messages, MIDI files, note recording, microtiming and alternative track resolutions remain future work.
