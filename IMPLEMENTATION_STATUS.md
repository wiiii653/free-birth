# FreeBirth 0.16.0 · M16

## Implemented

- Press T for Song and stop playback. Open **Routing presets**. Export one saved setup or the whole library. Import a file, inspect each proposed addition and cancel or save the entire preview. Recall stays manual. The connected port, Clock switch, project and live controls survive import unchanged.
- [Presets.cpp](src/midi/Presets.cpp) validates files, skips matches, numbers conflicting names within 24 Unicode code points and checks the 32-slot limit. [RouteLibrary.cpp](src/ui/RouteLibrary.cpp) holds the staged rows and the library lock. Overwriting an exported file requires confirmation and checks the file against the snapshot read before the prompt. [ADR 018](docs/ADR/018-portable-routing.md) documents the format and trade-offs.
- Updated the build, notices, guide, screenshots, test plan and virtual MIDI workflow. The new pack contains Glass Harbor, Neon Circuit, kits, samples, WAV and MIDI exports, and [Stage.fbroutes](examples/Stage.fbroutes) with three setups. The audio callback, song schema, MIDI file map and dependencies are unchanged.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest --test-dir <dir> -V --output-on-failure`. Preliminary builds started during source edits needed a relink. Release and Debug both passed 127 cases, 91,747 assertions and the render probe. The six [exchange tests](tests/unit/Presets.cpp) cover numbered aliases, reserved names, capacity, repeated import, invalid files, legacy names, confirmation and stale replacements. An early sanitizer session ended before completion and I stopped a superseded test run to rebuild. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.16.0) for the final sanitizer, platform and offline rebuild results.
- Ryzen 7 5800X3D, offline Release under concurrent build and test load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 272 µs and p99 was 382 µs against a 2,667 µs budget. Zero blocks ran late there. Two of 4,608 ran late across the nine configurations, both at 96 kHz. No detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.15 demo WAVs matched byte for byte. Three runs produced identical Glass Harbor and Neon Circuit projects, kits, samples, routing files, WAVs and MIDI files. A separate MIDI parser verified the four channels and balanced note pairs.
- Ran [linux-smoke.sh](tests/integration/linux-smoke.sh) with `FB_MIDI_TEST=1`, Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Release passed the full workflow including forced shutdown, recovery, four stems, portable audio, MIDI exchange, chord editing and four-key recording. Release and a preliminary Debug build passed the routing transfer test. Both exported one setup, restarted with a conflicting library, cancelled the preview, added Stage B (2), exported both and recalled the numbered copy while connected. The ALSA receiver observed channels 16, 2 and 11 with +100 ms offset and Acid B disabled, then the reset map. All note releases balanced. At 120 BPM the Release run measured 277 pulses with individual intervals from 18.282 to 32.690 ms.
- opencode2 initially flagged missing lock and transport checks in a storage-only review. The combined review confirmed both in the caller. Added checks for directional marks, new local names, generated rows and stale replacement while preserving existing local data. The final review found no release blockers. The editor uses the pinned JUCE default of UTF-8. The reported 12-emoji limit did not reproduce. Pasting 24 piano emoji saved all 24 on Linux. A separate UI run imported Stage.fbroutes, skipped repeat entries, cancelled and confirmed file replacement and compared the backup byte for byte.

## Partial

One output with four distinct channels and a shared offset. Imports append all new entries at once. Names use byte-exact comparisons and suffixes can split a combining sequence. Older names with unsupported characters must be renamed before sharing. A noncooperating external editor could race the final replace. Backup recovery is manual. Slow filesystems can delay the dialog. Windows file access uses inherited permissions.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified. Scheduling, MIDI bandwidth and driver stalls affect delivery. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical MIDI loopback timing test across offsets, buffer sizes and device changes. Multi-port routing, selective import from large libraries and streaming long samples are future work.
