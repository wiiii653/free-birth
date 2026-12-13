# FreeBirth 0.8.0 · M8

## Implemented

- Sound view (V) for both acid tracks with sub, detuned saw, pulse width, filter LFO and four new voice presets. The two synths share one history with Song and mix changes.
- Three distortion curves, stereo chorus and linked parallel compression with gain reduction display. Five master presets and whole-rack bypass. The existing eight effect lanes and MIDI assignments keep their meaning. See [ADR 010](docs/ADR/010-sound.md).
- [Schema 5](docs/PROJECT_SCHEMA.md) stores both voices and the master bus, reads schemas 1–4 with neutral additions and rejects invalid settings before applying a project. Stems retain layers and exclude master processing.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and the engine-only AddressSanitizer and UndefinedBehaviorSanitizer build passed 71 cases with 78,109 assertions and the render probe. New coverage includes pulse DC, the sub octave, distortion curves, chorus impulse timing, compressor stereo balance and time constants, bypass, undo, migration and stems.
- On a Ryzen 7 5800X3D the Release render probe measured 277 µs p99 at 48 kHz and 128 frames. Across 4,608 blocks it detected no late blocks, heap calls or mutex calls. Offline wall times exclude the driver. See the [measurement limits](docs/RELEASE.md).
- Two simulated half hours at 48 kHz, 128 frames, 137 BPM and 64% swing produced 16,440 steps each with internal and simulated MIDI clock. The 0.7 demo rendered byte-identically. The new 12-bar project and 24-bit stereo WAV reproduced exactly on a second run.
- Linux Release and Debug with Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink. The [workflow](tests/integration/linux-smoke.sh) checked voice switching, decimal LFO entry, undo and redo, Sound persistence, three recorded scenes, crash recovery and four aligned stems.
- Two opencode2 reviews covered DSP, UI and persistence. Changes include explicit dependencies, bounds checks, a shared editor visibility helper and clearer wet-path gain and rate labels. The [desktop workflow](https://github.com/wiiii653/free-birth/actions/workflows/build.yml) records individual target results. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.8.0) for the corresponding run and profiles.

## Partial

New controls are manual and stored per project. Sound changes and live gestures do not write automation. Compression uses peak detection without lookahead. Strong clipping and folding can alias. Recording still captures bank launches on internal tempo with up to 16 scenes. Unfinished takes have no recovery copy.

Small windows reduce target size. Physical listening, hardware clock jitter, hot unplug, long hardware runs, screen reader behavior and interactive Windows and macOS testing remain unverified. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces. MIDI output, note recording and sample import are future work.
