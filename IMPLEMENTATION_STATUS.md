# FreeBirth 0.12.0 · M12

## Implemented

- Each synth supports one or four independent voices. Press R for Keys and click Mono to play and record chords. The oldest held note yields to a fifth key. The step editor still edits voice 1. Returning to Mono keeps the other rows in the project.
- Press P for a colour-coded piano roll. Choose a voice, build a chord from a selection using 12 shapes, preview the result and edit individual notes. J and K cycle through voices with the grid focused. See [ADR 014](docs/ADR/014-polyphony.md).
- MIDI files carry chords on the existing track channels. [Schema 7](docs/PROJECT_SCHEMA.md) stores expanded synths. Mono projects keep schemas 5 and 6 until expanded. The demo pack includes Glass Arcade and Violet Hour with editable projects, kits, samples, WAV and MIDI.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Ran `cmake --build <dir> -j3` and `ctest --test-dir <dir> -V --output-on-failure` for Release, Debug and engine-only Debug with AddressSanitizer and UndefinedBehaviorSanitizer. All passed 98 cases, 89,875 assertions and the render probe. New tests cover four-voice sums at three rates, independent gates, stealing, stale releases, history, chord collisions, invalid schemas, overlapping unisons and full MIDI columns.
- Ryzen 7 5800X3D, offline Release, both synths playing four layered voices. With concurrent build and test work, 31 of 4,608 blocks exceeded budget, including six at 48 kHz and 128 frames. Repeating `build/engine_profile` alone gave 314 µs p99 at that setting and zero late blocks across all nine settings. Neither run detected heap or mutex calls. The probe uses no audio device or driver. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. The two 0.11 demos reproduced their previous WAV files byte for byte. Both new demo projects, kits, samples and exports matched across two runs. The Linux app reproduced the Glass Arcade WAV and MIDI from the pack.
- Ran [linux-smoke.sh](tests/integration/linux-smoke.sh) with both Release and Debug, Xvfb and ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink. Built a chord, checked undo and redo, transposed one inner note, saved, reopened, then recorded four keys in another bank. The workflow also covers recovery, stems, sample projects, kit exchange and MIDI.
- opencode2 reviewed the engine, file handling, history and UI. Fixed mode-change releases, clock counter rollback, take undo across modes, MIDI import reporting, accessibility names and keyboard focus. Opening the roll already finishes a Keys take through the view transition, now covered by the desktop test. A follow-up review found no remaining blocker in the reviewed paths. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.12.0) for platform results and signed assets.

## Partial

Four voices share a patch, bank and mixer channel. MIDI unisons share a final release. Mode changes sit outside undo. A running pattern can play steps already scheduled before an edit. Preview, project load and recovery run on the message thread. Move FreeBirth Samples with each sample project.

Physical listening, sustained hardware runs, hardware MIDI, screen readers and interactive Windows and macOS testing remain unverified. Small windows reduce target size. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing of polyphony with physical interfaces and assistive technology. Live MIDI output and streaming long samples are future work.
