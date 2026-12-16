# FreeBirth 1.0.0-rc.1 · M20

## Implemented

- CI hardening adds `FREEBIRTH_SANITIZE` and `FREEBIRTH_WERROR` CMake options for first-party sources. `build.yml` now runs separate Linux jobs for Debug engine-only ASan + UBSan, Debug engine-only ThreadSanitizer with the new `engine_threads` stress test ([tests/audio/Threads.cpp](tests/audio/Threads.cpp)), warnings as errors with the Release app, and the Xvfb UI smoke test, with failure log/screenshot artifacts. `linux-smoke.sh` supports `FB_SMOKE_ARTIFACTS`; optional MIDI variants stay off in CI because virtual ALSA sequencer modules are not available. Shadowed local names in first-party code were renamed without behaviour changes. See [docs/TEST_PLAN.md](docs/TEST_PLAN.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

- `packaging/desktop.py` now ad-hoc signs the complete macOS app inside-out before it writes the archive and `MANIFEST.json`, verifies the seal with `codesign --verify --deep --strict --verbose=2` and aborts packaging on failure. It reuses the signer in `notarize_macos.py`, which still supports Developer ID and legacy `macOS-arm64` archives. `check.py` accepts universal2 and validates both slices.

- The macOS CI job configures `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, re-extracts the produced archive, checks the seal and `lipo -archs`, and launches the app for a few seconds. The community workflow prefers the `macOS-universal` asset and falls back to the published `macOS-arm64` name. See [macOS release signing](packaging/MACOS.md).

- Added a manually dispatched macOS community packaging workflow. It seals the existing release app with an ad-hoc signature, checks the re-extracted archive against the tagged source and tests startup on Apple Silicon. Release archives retain detached SSH signatures. See [community packaging](packaging/MACOS.md#community-build-without-an-apple-account).

- Prepared a maintainer tool to sign and notarize the existing macOS distribution on a trusted Mac. It verifies the original signed archive, records Apple's accepted submission in the rebuilt archive and checks the re-extracted app before returning it. See [macOS release signing](packaging/MACOS.md).

- The M20 release candidate uses `1.0.0-rc.1` in the app, diagnostic reports, project metadata and archive names. CMake and native numeric version fields use `1.0.0`. The archive validator checks the full release version in filenames, metadata, profiling output and executables.

- [Timing check](src/ui/TimingCheck.cpp) compares two MIDI clock returns through normal playback. Stop, press **T**, connect two outputs, select **Both** in **Split MIDI** and enable **Clk 1+2**. Choose two separate return inputs. **Play & measure** plays the current mix and enabled tracks. Turn off all four MIDI tracks and mute the local master for a silent clock-only run.
- [ClockReturn](src/midi/Loopback.h) captures 96 pulses per return after Start. The graph shows each gap relative to its median. The report includes the signed median, p95 absolute deviation, offsets, tempo, sample rate and buffer size. No identifiers or audio are copied. [ADR 022](docs/ADR/022-midi-loopback.md) documents ownership, pairing and rejection criteria. No changes to the engine, outbound scheduler, file formats or runtime dependencies.
- Updated the build, notices, documentation, screenshots and [Linux tests](tests/integration/midi-loopback.sh). The demo pack includes Glass Harbor, Velvet Circuit, kits, samples, WAV and MIDI exports and the eight [Stage setups](examples/Stage.fbroutes).

## Tested

- A2 local verification on Ubuntu x86-64, GCC 15.2 and CMake 4.2.3: Release `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build` and `ctest --test-dir build --output-on-failure` passed 3/3 (`engine_tests` 22.51 s, `engine_profile` 5.71 s, `engine_threads` 2.57 s). A separate Debug engine-only `build-a2-asan` with `FREEBIRTH_SANITIZE=address,undefined -DFREEBIRTH_WERROR=ON` passed `ctest` 3/3 (197.02 s, 38.66 s, 2.59 s). A separate Debug engine-only `build-a2-tsan` with `FREEBIRTH_SANITIZE=thread -DFREEBIRTH_WERROR=ON` ran `engine_threads` clean under `TSAN_OPTIONS=halt_on_error=1` in four runs (last two reported 117,608 frames in 344 blocks, 3,790 editor/mixer operations, 68 MIDI messages). A Release `build-a2-werror` with `BUILD_APP=ON -DFREEBIRTH_WERROR=ON` compiled warning-free. Python `yaml.safe_load` and `bash -n` accepted both workflows and all run blocks.
- `tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth` passed locally against the Release app, including the base arrangement, recovery, stems, keyboard, live, sound, keys/MIDI, sampler, piano-roll and chord passes. `evilwm` and `xdotool` were not installed system-wide, so matching Ubuntu packages were extracted into `/tmp` for the run; the failure-artifact path was also checked with a dummy executable and produced logs, `failure.txt` and a PNG screenshot.

- Linux x86-64 Release in the existing `build` tree: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build` and `ctest --test-dir build --output-on-failure` passed 2/2 (`engine_tests` 14.79 s, `engine_profile` 3.44 s). `python3 packaging/desktop.py` printed `Verified Linux-x64, 162 project files, 9 render profiles, licenses and SHA-256 manifest`, and `python3 packaging/check.py build/downloads/FreeBirth-1.0.0-rc.1-Linux-x64.tar.gz` repeated it.

- Simulated Darwin packaging in a throwaway clone with a stub `codesign`: `desktop.py` produced `FreeBirth-1.0.0-rc.1-macOS-universal.tar.gz`, the manifest included and hashed `FreeBirth.app/Contents/_CodeSignature/CodeResources`, and `check.py` verified the archive. A nested framework and dylib fixture confirmed inside-out signing (nested code, then the bundle, then verification). `notarize_macos.py --ad-hoc` and Developer ID mode with simulated Apple responses both produced archives that passed `check.py`. A simulated verification failure aborted packaging and left no archive. A thin arm64 fixture was accepted only under the legacy `macOS-arm64` name.

- `python3 -c` with `yaml.safe_load` parsed both workflows and `bash -n` accepted every `run` block. `actionlint` is not installed on this machine.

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

The new CI jobs (ASan + UBSan, ThreadSanitizer, warnings as errors and Xvfb smoke) and the macOS/Windows `FREEBIRTH_WERROR=ON` builds have not run on GitHub yet. Windows keeps GCC/Clang-only warning flags until MSVC `/W4` can be verified. The Xvfb smoke job still needs to confirm PulseAudio startup, timing and failure-artifact upload on the GitHub runner; optional `FB_MIDI_TEST`/`FB_LOOPBACK_TEST` variants stay off there because virtual ALSA sequencer modules are unavailable.

The macOS seal, universal2 build, `lipo` check and launch have not run on a macOS runner. They need an authorized push and a green `build.yml` macOS job. The published 1.0.0-rc.1 macOS asset remains Apple Silicon only and is unchanged.

The gap includes drivers and both return paths. Clock jitter can cause rejected runs, especially at high tempo. The check cannot measure synth audio latency. Only the current run is displayed. Output devices still share one worker. A stalled driver can delay the other device or shutdown. Loss of either output closes both. Reconnect manually and check held notes on disconnected equipment.

Physical listening, sustained hardware runs, two-cable hardware loopback, physical hot unplug, screen readers and interactive Windows and macOS checks remain unverified.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical loopback comparison across offsets and buffer sizes with the two cable paths swapped. Streaming long samples remains future work.
