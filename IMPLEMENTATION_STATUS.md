# FreeBirth 0.7.0 · M7

## Implemented

- Live view with 16 playable startup banks, queued and sounding states, step, beat, bar and four-bar launch boundaries. Hold tom fills, snare rolls, echo or reverb. New projects still open empty.
- Record actual bank switches into 16 editable scenes. Carry unchanged clips through transitions and render partial bars precisely in stereo and stems. Internal tempo only. See [ADR 009](docs/ADR/009-live.md).
- Four independent track speeds, signed per-step timing, protected mutation and row undo. [Schema 4](docs/PROJECT_SCHEMA.md) imports versions 1–3. Earlier project versions retain whole-bar scene resets and original timing.

## Tested

- Local Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and the engine-only AddressSanitizer and UndefinedBehaviorSanitizer build passed 65 cases and 76,853 assertions plus the render probe. Tests include exact replay across buffer sizes, step offsets, slide boundaries, take capacity, migration, malformed fields, mutation and partial-bar exports.
- Two offline half-hour passes at 48 kHz, 128 frames, 137 BPM and 64% swing produced 16,440 steps each with internal and simulated MIDI clock. The previous demo rendered a byte-identical WAV. The new nine-scene performance and its 24-bit stereo WAV reproduced exactly on a second run.
- A Ryzen 7 5800X3D Release run during concurrent builds had 26 late blocks out of 4,608. A repeat after compilation had zero and measured 193 µs p99 at 48 kHz and 128 frames. Neither detected heap or mutex calls. Offline wall time excludes the driver.
- On Linux Release and Debug with Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink, the extended workflow recorded keyboard and mouse launches, reopened the three-scene take and exported 234,000 frames. Also tested numeric editing, protected mutation and undo, a snare roll, crash recovery and four aligned stems. See [test plan](docs/TEST_PLAN.md).
- The opencode2 audio and UI reviews prompted a conditional transport start, explicit take atomic checks, clearer hit markers and an accessible status label. The [desktop workflow](https://github.com/wiiii653/free-birth/actions/workflows/build.yml) records individual target results. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.7.0) for the corresponding run and profiles.

## Partial

Recording captures bank launches and whole sixteenths. It references the current patterns and settings. Hold pads and controller motion are transient. An unfinished take has no recovery copy. The first step after a launch cannot start early. Resolution and length edits stay outside pattern undo. Song and mix history remain separate.

Small windows reduce target size. Physical listening, hardware clock jitter, hot unplug, long hardware runs, screen reader behavior and interactive Windows and macOS testing remain unverified. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces. Further sound design, dynamics, MIDI output, note recording and sample import are future work.
