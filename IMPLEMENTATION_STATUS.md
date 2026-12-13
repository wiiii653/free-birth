# FreeBirth 0.19.0 · M19

## Implemented

- Stop playback, use internal tempo and press **T**. Connect output 1 and choose another device in **Split MIDI**. Click **Linked** to set separate offsets from −40 to +100 ms for notes and clock. The preview shows each estimated lead with a 1 ms minimum. **Apply** commits both values. **Cancel** discards them. **Reset** restores default channels and links both offsets at zero.
- [Output.cpp](src/midi/Output.cpp) records the first block's base lead. [Split.h](src/midi/Split.h) schedules unequal offsets with two cursors in the existing ring. [Port.h](src/midi/Port.h) keeps one worker. [OutputSplit.cpp](src/ui/OutputSplit.cpp) and [TimelineView.cpp](src/ui/TimelineView.cpp) keep the second offset local to the connection. [ADR 021](docs/ADR/021-independent-midi-timing.md) documents cancellation, queue ownership and timing. Project, preset and export formats are unchanged.
- Updated the build, notices, documentation, screenshots and [virtual receiver tests](tests/integration/midi-split.sh). The demo pack includes Signal Lake, Orbit Lines, kits, samples, WAV and MIDI exports and the eight [Stage setups](examples/Stage.fbroutes).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest -j2 --test-dir <dir> -V --output-on-failure`. Release and Debug each passed 137 cases, 97,217 assertions and the render probe. The [output tests](tests/audio/Output.cpp) cover independent deadlines, minimum lead, variable blocks, queue wrap, overflow and Panic before a delayed Start.
- The full sanitizer run was interrupted after the render probe passed. Ran `build-engine/engine_tests --first=N --last=M --duration` in four ranges (1–37, 38–92, 93–123, 124–137). All 137 distinct cases and 97,217 assertions passed with ASan and UBSan.
- Ryzen 7 5800X3D, offline Release under concurrent load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 407 µs and p99 was 4,380 µs against a 2,667 µs budget. Seventeen of 512 blocks ran late there and 133 of 4,608 across nine settings. A repeat with `build/engine_profile` measured 412 µs median and 620 µs p99 at that setting, with no late blocks there and 39 across all settings. Neither run detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.18 demo WAVs matched byte for byte. Three runs produced identical Signal Lake and Orbit Lines projects, kits, samples, routing files, WAVs and MIDI files. A separate MIDI parser verified all four channels and balanced note pairs.
- Used the Linux smoke harness with Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Both virtual MIDI receivers confirmed the source PID before playback. Recalling a +25 ms preset with output 2 at +65 ms gave a median 40.16 ms clock difference. Removing the active second receiver made the first release its notes and stop clock.
- The initial opencode2 audit raised questions about reset, preset recall and producer invalidation. The follow-up review checked the call sites and [routing contract](docs/ADR/016-live-routing.md) and found no release blockers. Opening a project preserves the primary rig settings. Presets cannot change the split or clock destinations. The engine reads the updated generation each block.

The first Debug automation run missed interactions under load and did not verify the split sequence. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.19.0) for the full Linux smoke test, dual receiver measurements, packaged application, offline rebuild and CI results.

## Partial

Two outputs share one worker and four distinct channels. Each track sends to one destination. A stalled driver can delay the other device or shutdown. Loss of either device closes both. Reconnect manually and check held notes on disconnected equipment. Splits and independent second offsets are session-only. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a two-device physical MIDI loopback timing test across offsets, buffer sizes and device changes. Streaming long samples remains future work.
