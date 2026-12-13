# FreeBirth 0.17.0 · M17

## Implemented

- With playback stopped and internal tempo selected, press **T** and choose **Routing presets → Import**. Compare five proposed setups per page with the current routing. Choose any rows across pages. If the additions fit, all start checked. Otherwise, none do. **Add** saves only the selection in file order. **Cancel** leaves the library untouched. **Recall** remains a separate action.
- [Presets.cpp](src/midi/Presets.cpp) validates the whole file, skips matches, fixes conflict names before selection and checks the chosen subset again before saving. [RouteLibrary.cpp](src/ui/RouteLibrary.cpp) shows selection and capacity, disables empty and oversized additions and retains the library lock across review. [ADR 019](docs/ADR/019-selective-import.md) explains the choices. No changes to the audio callback, MIDI worker, project schema, export channels or dependencies.
- Updated the build, notices, guide, screenshots, test plan and virtual MIDI workflow. The demo pack includes Silver Current, Night Ferry, kits, samples, WAV and MIDI exports, and eight setups in [Stage.fbroutes](examples/Stage.fbroutes).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest -j2 --test-dir <dir> -V --output-on-failure`. Release and Debug each passed 130 cases, 91,778 assertions and the render probe. The full engine-only Debug suite passed under ASan and UBSan. The nine [exchange tests](tests/unit/Presets.cpp) cover conflict names, partial selection, capacity, ordering, duplicates, malformed input, legacy names, confirmation and stale replacements. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.17.0) for platform and offline rebuild results.
- Ryzen 7 5800X3D, offline Release under heavy concurrent load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames the median was 394 µs and p99 was 9,594 µs against a 2,667 µs budget. 71 of 512 blocks ran late there and 682 of 4,608 across nine settings. A second run of `build/engine_profile` after load subsided measured 372 µs median and 426 µs p99 at 48 kHz and 128 frames, with zero late blocks across all nine settings. Neither run detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.16 demo WAVs matched byte for byte. Three runs produced identical Silver Current and Night Ferry projects, kits, samples, routing files, WAVs and MIDI files. A separate MIDI parser verified all four channels and balanced note pairs.
- Ran `FB_MIDI_TEST=1 tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth` under Xvfb with ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Release passed forced shutdown, recovery, four stems, portable audio, MIDI exchange, chord editing and four-key recording. Early Debug automation missed menu and dialog events under load. Switched to direct channel selection and checked dialog dismissal before playing.
- The Release run exported a setup, restarted with a conflicting library, cancelled a 32-row preview with 31 slots free and selected rows 32 and 1 across seven pages. Verified the backup, file order, export of all three setups and explicit recall of Stage B (2). The ALSA receiver observed channels 16, 2 and 11 with +100 ms offset and Acid B disabled, then the reset map. All note releases balanced. At 120 BPM the run measured 277 pulses with individual intervals from 17.243 to 32.928 ms. The focused Debug rerun passed the same routing checks and captured 278 pulses at 20.012 to 21.756 ms.
- opencode2 found no release blockers. Its review flagged strict validation of legacy names and invalid duplicates, Unicode length handling and occasional low-level filesystem errors. The reported emoji limit did not reproduce. Pasting and saving 24 piano emoji preserved all 24 on Linux. Whole-file validation is intentional. Rename incompatible local names before sharing. The UI catches file errors, though some include technical diagnostics.

## Partial

One output with four distinct channels and a shared offset. Files and libraries each hold up to 32 entries. Unchecked rows can reserve a suffix. Names use byte-exact comparisons and suffixes can split a combining sequence. A noncooperating external editor could race the final replace. Backup recovery is manual. Slow filesystems can delay the dialog. Windows file access uses inherited permissions.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified. Scheduling, MIDI bandwidth and driver stalls affect delivery. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical MIDI loopback timing test across offsets, buffer sizes and device changes. Multi-port routing and streaming long samples are future work.
