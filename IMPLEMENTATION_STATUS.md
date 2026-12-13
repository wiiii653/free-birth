# FreeBirth 0.13.0 · M13

## Implemented

- Press T for Song and choose a MIDI output while stopped. Send any combination of Acid A, Acid B, 808 and 909 on channels 1, 2, 10 and 11. Optional Clock sends Start, 24 pulses per quarter and Stop. Clock alone works with all four tracks deselected.
- The sequencer sends actual hits, including polyphonic gates, ties, shifts, chance, ratchets, track rates, scene launches and live fills. Mute and solo affect outgoing notes. Panic cancels future messages and releases held notes. A dedicated worker handles device calls and disconnect. See [ADR 015](docs/ADR/015-midi-output.md).
- Ports stay outside the project. Opening or creating a project disconnects output. The demo pack includes Pulse Courier and Blue Relay with editable projects, kits, WAV and MIDI. The schema and offline mix are unchanged.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Ran `cmake --build <dir> -j3` and `ctest --test-dir <dir> -V --output-on-failure` for Release, Debug and engine-only Debug with AddressSanitizer and UndefinedBehaviorSanitizer. All passed 108 cases, 90,758 assertions and the render probe. The ten [output tests](tests/audio/Output.cpp) cover uneven blocks at 44.1, 48 and 96 kHz, swing, ties, unisons, hat choke, count-in, mute, solo, overflow, transport changes and cancellation during delivery.
- Ryzen 7 5800X3D, offline Release with eight synth voices, the full rack and MIDI event publication. Under concurrent test and build load, 83 of 4,608 blocks exceeded budget. At 48 kHz and 128 frames, 36 were late. Three more runs after the project tests finished still showed 153, 255 and 363 late blocks. The host remained busy, with a one-minute system load above 30 on 16 logical CPUs during the last two runs. At 48 kHz and 128 frames those two runs measured median times of 420 and 398 µs and p99 times of 623 and 15,437 µs against a 2,667 µs budget. No run detected heap or mutex calls. The probe excludes the driver, device and output worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.12 demo WAVs matched byte for byte. Both new songs, kits, samples and exports matched across two runs. The Linux desktop re-exported both WAV and MIDI pairs byte for byte before the scheduling revision. After it, all demo sessions and renders matched again in the engine.
- Ran [linux-smoke.sh](tests/integration/linux-smoke.sh) with `FB_MIDI_TEST=1`, Xvfb and ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. The virtual ALSA sequencer receiver confirmed both channel sets, balanced note pairs, Panic and a mid-playback disconnect. At 120 BPM the Release receiver measured two runs of 115 and 85 pulses, mean intervals of 20.89 and 20.83 ms and individual intervals from 13.83 to 35.46 ms under concurrent load. Debug intervals ranged from 6.20 to 36.04 ms. These measurements include the OS and receiver. Both builds completed the workflow. The workflow also covers chords, recording, sample projects, recovery and stems. Earlier Debug attempts exited without a diagnostic, missed the Open shortcut after saving, captured only the first of four keys or received no test tone. The script now normalizes the test window dimensions, retries X11 window discovery, waits for file dialogs to close, refocuses the app and spaces simulated presses 35 ms apart.
- opencode2 reviewed the engine and desktop port separately and rechecked the scheduler. Added guards for invalid notes and zero velocity, direct sync changes and cancellation during sends. A first clock capture showed uneven delivery. Added a 4–40 ms lead time and frame-based scheduling. Fixed a profiler overflow by advancing its simulated timestamps with the audio buffer. Verified the worker flushes its ledger on exit and the UI reports queue overflow. The combined follow-up audit found no release blocker. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.13.0) for platform results and signed assets.

## Partial

One output with fixed channels. The worker polls about once per millisecond. Device and OS scheduling affect delivery. Closing a port waits for any in-flight send. A disconnected receiver may need a local panic. External clock following and output are mutually exclusive. Keys and incoming notes do not echo. Step pitches and gates travel over MIDI, continuous glide and effect settings stay local.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS testing remain unverified. Small windows reduce target size. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical MIDI loopback timing test and hot unplug checks. Configurable per-track output channels, MIDI latency compensation and streaming long samples are future work.
