# FreeBirth 0.15.0 · M15

## Implemented

- Press T for Song and stop playback. Open **Routing presets** to save up to 32 local setups, compare the selected and current routing, rename, update, delete or recall. Each includes all four channels, the four track switches and offset. Recall leaves the current output device and Clock switch alone. FreeBirth still starts disconnected.
- [RouteLibrary.cpp](src/ui/RouteLibrary.cpp) manages the dialog and interprocess lock. [Presets.cpp](src/midi/Presets.cpp) validates a versioned settings file, checks for stale edits and commits with a backup. [ADR 017](docs/ADR/017-routing-presets.md) covers the trade-offs. No changes to the audio callback, song format, MIDI file map or dependencies.
- Updated the build, guide, screenshots, release notices, test plan and virtual MIDI workflow. The downloadable pack includes Signal Garden and Late Train with editable projects, kits, samples and WAV and MIDI exports.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest --test-dir <dir> -V --output-on-failure`. Release and Debug passed 121 cases, 91,680 assertions and the render probe. The six [new cases](tests/unit/Presets.cpp) include UTF-8 round trips, capacity, malformed libraries, stale writes, backup failures and invalid recall. A preliminary engine-only sanitizer session ended early. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.15.0) for the final sanitizer, platform and offline rebuild results.
- Ryzen 7 5800X3D, offline Release under concurrent build and test load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 400 µs and p99 was 3,298 µs against a 2,667 µs budget. Eight blocks ran late there, 31 of 4,608 across nine settings. No detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.14 demo WAVs matched byte for byte. Signal Garden and Late Train, their kits, samples, MIDI and WAV matched across three runs. A separate parser checked the four export channels and balanced note pairs.
- Ran [linux-smoke.sh](tests/integration/linux-smoke.sh) with `FB_MIDI_TEST=1`, Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Release passed the full workflow including crash recovery and four stems. Release and Debug both passed the save, rename, restart and recall test. The ALSA receiver saw default channels, then 16, 2 and 11 with Acid B off and +100 ms, then the reset map with Acid B still off. Note pairs balanced. At 120 BPM the Release run measured 278 pulses with mean intervals of 20.810, 20.816 and 20.810 ms. Individual intervals ranged from 14.975 to 26.249 ms. The Debug MIDI test ranged from 10.201 to 31.625 ms. Separate UI checks cancelled and confirmed Update and Delete and checked the file after each.
- opencode2 reviewed the storage and UI separately and together. Tightened numeric and UTF-8 validation, aligned the file and editor name limits, improved file errors and guarded the Recall callback. Verified that the dialog holds the writer lock and rechecks transport state before applying. The final audit reported no release blockers. Its concern about a 12-emoji limit did not reproduce. Pasting 24 piano emoji in the Linux editor saved all 24. JUCE defaults to UTF-8. Hand-edited names may still contain non-ASCII whitespace or C1 controls.

## Partial

Presets belong to the current account and use one output with four distinct channels and a shared offset. A noncooperating external editor could race the final replace. Backup recovery is manual. Windows file access uses inherited permissions. The nominal timing lead depends on the device buffer. Scheduling, MIDI bandwidth and driver stalls affect delivery. Advancing events reduces jitter tolerance. Delaying them also delays mute and solo.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified. Small windows reduce target size. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical MIDI loopback timing test across offsets, buffer sizes and device changes. Portable preset exchange, multi-port routing and streaming long samples are future work.
