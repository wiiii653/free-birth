# FreeBirth 0.18.0 · M18

## Implemented

- With playback stopped and internal tempo selected, press **T**, choose a MIDI output and open **Split MIDI**. Pick a second device. The synths start on output 1 and both drum kits on output 2. Click a part to switch destinations. Choose output 1, output 2 or both for clock. The Song clock switch still arms transmission. Apply commits the split. Cancel discards it.
- [Split.h](src/midi/Split.h) computes a destination for each wire channel. [Port.h](src/midi/Port.h) owns both handles and joins the sender before changing the device or destination map. [OutputSplit.cpp](src/ui/OutputSplit.cpp) and [TimelineView.cpp](src/ui/TimelineView.cpp) keep the split local to the current connection. [ADR 020](docs/ADR/020-dual-output.md) explains clock, disconnection and note release. Presets, projects, MIDI files and the audio callback are unchanged.
- Updated the build, notices, documentation, screenshots and virtual receiver tests. The demo pack includes Copper Sky, After Hours, kits, samples, WAV and MIDI exports and the eight [Stage setups](examples/Stage.fbroutes).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest -j2 --test-dir <dir> -V --output-on-failure`. Release and Debug each passed 133 cases, 92,898 assertions and the render probe. The [output tests](tests/audio/Output.cpp) cover all 16 track masks and three clock choices, same-port and cross-port swaps, Panic, stale events and queue overflow. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.18.0) for final sanitizer, packaged application, offline rebuild and CI results.
- Ryzen 7 5800X3D, offline Release under concurrent build and test load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 409 µs and p99 was 2,740 µs against a 2,667 µs budget. Six of 512 blocks ran late there and 36 of 4,608 across nine settings. A second run of `build/engine_profile` measured 367 µs median and 765 µs p99 at the same setting, with no late blocks there and 43 across the nine settings. Neither run detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.17 demo WAVs matched byte for byte. Three runs produced identical Copper Sky and After Hours projects, kits, samples, routing files, WAVs and MIDI files. A separate MIDI parser verified all four channels and balanced note pairs.
- Ran the [split test](tests/integration/midi-split.sh) in the Linux smoke harness with Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Early runs missed the second port with keyboard automation. Switched to direct menu selection. The harness requires both [receivers](tests/integration/midi-receiver.c) to confirm the sender PID before playback. The focused Debug run applied a split, removed a proposed replacement before Apply and confirmed the previous pair still received 96 pulses each. After moving two parts and remapping Acid A to channel 16, only the second receiver got clock (93 pulses). Panic balanced all note pairs. Turning off output 2 sent all four parts to output 1 with no clock.
- The first opencode2 audit identified a failed replacement that could disconnect a working pair. Moved candidate validation before replacement. Kept Scan as the immediate disconnect and clarified its tooltip. A new regression checks releases after swaps within the same output. The follow-up audit found no release blockers. Applying unchanged settings still invalidates the stopped queue. The worker always installs its map before starting. Periodic checks handle removal after validation.

## Partial

Two outputs share one worker, four distinct channels and one offset. Each track sends to one destination. A stalled driver can delay the other device or shutdown. Loss of either device closes both. Reconnect manually and check held notes on disconnected equipment. Splits are session-only. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a two-device physical MIDI loopback timing test across offsets, buffer sizes and device changes. Independent output offsets and streaming long samples are future work.
