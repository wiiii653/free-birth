# FreeBirth 0.5.0 · M5

## Implemented

- A looping 16-scene song editor with four independent bank references or rests per scene, capture, one to eight bars per scene, playhead and a single-pass song export. Pattern mode remains the default.
- MIDI input, channel-specific CC learn for 16 mixer and effect controls, external Start, Stop, Continue, 24 PPQN clock and loss detection. Independent song, mapping and mix undo/redo. See [ADR 007](docs/ADR/007-song.md).
- Schema 3 with schema 1 and 2 import, automatic recovery and previous-copy fallback. Four aligned stereo float stems with channel processing before the master chain. [Project format](docs/PROJECT_SCHEMA.md) and [controls](README.md).
- The [foundation review](docs/reviews/foundation-review.md) records the original M5 planning questions. The earlier two synths, two kits, patterns, locks, seeded variations, effects and automation remain available.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer each passed 55 cases and 57,540 assertions.
- Two offline runs each completed 86,400,000 frames at 48 kHz, 128 frames per block and 137 BPM. Both internal transport and simulated MIDI clock delivered exactly 16,440 consecutive steps. See [test plan](docs/TEST_PLAN.md).
- Linux Release and Debug with Xvfb, ALSA Pulse and a virtual PipeWire sink at 48 kHz. The GUI reported 44.1 kHz and 512 frames. Verified playback, project restart, stereo WAV, forced shutdown, automatic song recovery and four aligned 480,000-frame stems. A virtual ALSA MIDI source drove the song and mapped channel 3 CC 71 to Acid A gain.
- The 0.4 demo rendered a byte-identical WAV on Linux. Two offline renders and a desktop export of the new 12-bar song matched. The opencode2 audit prompted a transport retry for a concurrent clock timeout and a short fade-in for stems.

## Partial

MIDI follows one input. No clock output, song position messages, MIDI files or note recording. The song loops at one project tempo and uses whole bars. Undo is scoped to the open editor. Instrument presets and length remain outside history. Recovery runs about every three seconds in the first instance. No power-loss test. No physical listening assessment, hardware underrun measurement, hot unplug or Windows/macOS interactive checks. JUCE may lock or grow buffers before dispatch. Its device test bypasses master mute.

## Blocked

No known M5 release blocker. Native publisher signing, Apple notarization and public name clearance remain open. Community downloads use [detached SSH signatures](packaging/README.md).

## Not started

M6 covers release hardening, accessibility, physical-device profiling, platform evidence, packaging and license review. Microtiming and alternative track resolutions remain future sequencing work.
