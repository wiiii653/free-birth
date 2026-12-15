# FreeBirth 1.0.0-rc.1 · M20

## Implemented

- Added a manually dispatched macOS community packaging workflow. It seals the existing release app with an ad-hoc signature, checks the re-extracted archive against the tagged source and tests startup on Apple Silicon. Release archives retain detached SSH signatures. See [community packaging](packaging/MACOS.md#community-build-without-an-apple-account).

- Prepared a maintainer tool to sign and notarize the existing macOS distribution on a trusted Mac. It verifies the original signed archive, records Apple's accepted submission in the rebuilt archive and checks the re-extracted app before returning it. See [macOS release signing](packaging/MACOS.md).

- The M20 release candidate uses `1.0.0-rc.1` in the app, diagnostic reports, project metadata and archive names. CMake and native numeric version fields use `1.0.0`. The archive validator checks the full release version in filenames, metadata, profiling output and executables.

- [Timing check](src/ui/TimingCheck.cpp) compares two MIDI clock returns through normal playback. Stop, press **T**, connect two outputs, select **Both** in **Split MIDI** and enable **Clk 1+2**. Choose two separate return inputs. **Play & measure** plays the current mix and enabled tracks. Turn off all four MIDI tracks and mute the local master for a silent clock-only run.
- [ClockReturn](src/midi/Loopback.h) captures 96 pulses per return after Start. The graph shows each gap relative to its median. The report includes the signed median, p95 absolute deviation, offsets, tempo, sample rate and buffer size. No identifiers or audio are copied. [ADR 022](docs/ADR/022-midi-loopback.md) documents ownership, pairing and rejection criteria. No changes to the engine, outbound scheduler, file formats or runtime dependencies.
- Updated the build, notices, documentation, screenshots and [Linux tests](tests/integration/midi-loopback.sh). The demo pack includes Glass Harbor, Velvet Circuit, kits, samples, WAV and MIDI exports and the eight [Stage setups](examples/Stage.fbroutes).

## Tested

- Ran `gh workflow run macos-community.yml --ref main -f release=1.0.0-rc.1`. The [Apple Silicon job](https://github.com/wiiii653/free-birth/actions/runs/49463158931) verified the re-extracted ad-hoc signature with `codesign --verify --deep --strict` and launched FreeBirth with `open -n`. The replacement macOS archive and checksum list were SSH-signed, published to the original prerelease and downloaded again to verify both signatures. First launch after a browser download still needs hands-on testing.

- Ran `python3 packaging/notarize_macos.py --help` and exercised the notarization helper from Linux using the real signed macOS release archive and simulated Apple tool responses. Archive checks passed. Simulated notarization rejection and post-extraction Gatekeeper failure both withheld the output archive. The native Apple tools and Finder launch still need verification on a Mac.

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, built the engine and test targets with `cmake --build <dir> -j4 --target engine_tests engine_profile`, built both apps with `cmake --build <dir> -j4` and ran `ctest -j2 --test-dir <dir> -V --output-on-failure`. Release, Debug and the engine-only Debug ASan/UBSan build each passed 140 cases, 97,380 assertions and the render probe. [Loopback tests](tests/unit/Loopback.cpp) cover 40–300 BPM, both directions, outliers, missed and duplicated ticks, interrupted transport and incomplete captures.
- Ryzen 7 5800X3D, offline Linux Release under concurrent build and test load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 286 µs and p99 was 435 µs against a 2,667 µs budget. No late blocks across 4,608 blocks in nine settings. No detected heap or mutex calls. The probe excludes the device, MIDI worker and input callbacks. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.19 demo WAVs matched byte for byte. Three runs produced identical Glass Harbor and Velvet Circuit projects, kits, samples, routing files, WAVs and MIDI files. A separate MIDI parser verified all four channels and balanced note pairs.
- Used Xvfb with ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Both virtual MIDI receivers confirmed the source PID before playback. The initial Debug check exposed non-ASCII labels passed as ASCII to JUCE. Corrected the labels and repeated the check without assertions. A focused Release run at 120 BPM with offsets of 0 and +65 ms measured +64.96 ms median and 4.16 ms p95 deviation. Cancel, retry, automatic Stop and report copying passed.
- Ran `opencode2 run` against the callback, tests and UI. The audit identified delayed detection of return loss and reliance on settings captured at dialog launch. Added return availability checks, revalidated clock, offsets and audio configuration, and included the required standard headers directly. Retained normal playback with an explicit Play button and a warning about enabled tracks. The strict half-period test intentionally rejects ambiguous runs. The follow-up audit found no release blockers. Verified that JUCE 8.0.6 enters modal state in `launchAsync()` and that Close dismisses the window in the interactive test.
- Ran `FB_MIDI_TEST=1 FB_LOOPBACK_TEST=1 tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth`. The app measured +64.92 ms with 0.92 ms p95 deviation for a 65 ms delay. Separate receiver logs measured +64.97 ms, +64.96 ms after Cancel, −65.64 ms after reversing the order and −0.02 ms after Reset. Recording, recovery, WAV and MIDI, stem, kit, piano roll and routing checks passed.

The [M20 release](https://github.com/wiiii653/free-birth/releases/tag/0.20.0) records the original packaged application, offline rebuild and CI results. See the [release candidate notes](https://github.com/wiiii653/free-birth/releases/tag/1.0.0-rc.1) for the rebuilt archives and version checks.

## Partial

The gap includes drivers and both return paths. Clock jitter can cause rejected runs, especially at high tempo. The check cannot measure synth audio latency. Only the current run is displayed. Output devices still share one worker. A stalled driver can delay the other device or shutdown. Loss of either output closes both. Reconnect manually and check held notes on disconnected equipment.

Physical listening, sustained hardware runs, two-cable hardware loopback, physical hot unplug, screen readers and interactive Windows and macOS checks remain unverified.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical loopback comparison across offsets and buffer sizes with the two cable paths swapped. Streaming long samples remains future work.
