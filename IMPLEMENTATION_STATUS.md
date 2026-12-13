# FreeBirth 0.9.0 · M9

## Implemented

- Keys (R) plays the selected synth or kit from the computer keyboard, on-screen keys and velocity-sensitive pads, or an external MIDI input. Includes stopped audition, channel selection, live feedback and panic.
- Record into one Pattern bank with an optional four-beat count-in, metronome, overdub or replace, three quantization settings, gate length and tied notes. Undo and redo cover a whole pass or import. See [ADR 011](docs/ADR/011-recording.md).
- Read a section of a format 0 or 1 MIDI file. Export four parts plus tempo for patterns or a song. Native projects remain on [schema 5](docs/PROJECT_SCHEMA.md).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer and UndefinedBehaviorSanitizer builds passed 78 cases with 78,418 assertions and the render probe. New tests include timestamps, input overload, channel filtering, swing, all four grids, held notes, count-in, bank history, malformed files, song MIDI exchange and WAV replay.
- The Ryzen 7 5800X3D Release probe measured 252 µs p99 at 48 kHz and 128 frames. No late blocks or detected heap or mutex calls across 4,608 blocks. These offline measurements exclude the driver. See [measurement limits](docs/RELEASE.md).
- Two simulated half hours at 48 kHz, 128 frames, 137 BPM and 64% swing produced 16,440 steps each with internal and simulated MIDI clock. The 0.8 demo rendered byte-identically. The new ten-scene demo uses the recorder for both synths. Its project, MIDI and 24-bit stereo WAV reproduced exactly on a second run.
- Linux Release and Debug with Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink passed the [desktop workflow](tests/integration/linux-smoke.sh). The first Debug run missed the silence window after Stop. A full rerun passed unchanged. The virtual ALSA MIDI source test captured pitches 63 and 67 at velocities 94 and 118, then ended the held note on port removal.
- opencode2 reviewed the audio, UI and MIDI paths. Follow-up work included explicit lock-free checks, individual key names, status notifications and preserving active takes when cancelling a discard prompt. The [desktop workflow](https://github.com/wiiii653/free-birth/actions/workflows/build.yml) records individual target results. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.9.0) for the corresponding run and profiles.

## Partial

Recording uses internal tempo and one selected bank. Timing shifts stop at ±12% of the local step. Incoming events are timestamped on receipt and normally play in the next buffer. Physical latency and jitter are unmeasured. MIDI import takes one section into a bank. It ignores tempo maps, unsupported notes and controllers. Instrument settings and effects require the native project. Recorded notes and MIDI files do not create automation.

Small windows reduce target size. Physical listening, hardware MIDI, hot unplug of physical devices, long hardware runs, screen readers and interactive Windows and macOS testing remain unverified. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces. Live MIDI output, user sample import and a sample browser are future work.
