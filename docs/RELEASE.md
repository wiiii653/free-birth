# FreeBirth 1.0.0-rc.1 • Desktop release checks

The three supported download targets are Windows x64 (Windows Server 2022 runner), Ubuntu 24.04 x64 and macOS 15 universal2 (Apple Silicon and Intel). The published 1.0.0-rc.1 macOS archive was Apple Silicon only; archives built from this revision contain both slices. Extract the entire archive before launching. The Windows application is FreeBirth.exe, the macOS bundle is FreeBirth.app and the Linux executable is FreeBirth. These portable community builds have detached SSH signatures. The macOS bundle also carries an automatic ad-hoc seal, which is not a Developer ID signature. They lack Windows Authenticode and Apple notarization. Operating systems may warn or block startup.

## Evidence shipped with each build

- **BUILD.txt** identifies the exact revision and gives offline rebuild commands. In the repository, see the [build workflow](https://github.com/wiiii653/free-birth/blob/1.0.0-rc.1/.github/workflows/build.yml) and [verification instructions](https://github.com/wiiii653/free-birth/blob/1.0.0-rc.1/packaging/README.md).
- **MANIFEST.json** records the target, host, revision, completed test programs and SHA-256 file inventory. CI requires the engine suite and render probe on each platform before packaging. On macOS, packaging ad-hoc signs the app first and the manifest hashes therefore cover the sealed bundle. The build host is a CI machine. A green build establishes compilation and automated test results only.
- **profile.csv** gives per-target measurements from the packaged revision. Each row measures 512 calls to the in-memory stereo engine. Four voices on each layered synth with filter modulation, all drum lanes, four hits per step, swing and all master effects including wavefold, chorus and compression are active. Each track uses a different resolution. Take recording and four hold gestures run until a restart halfway through. Drum 08 plays Ember samples. Every 64 blocks the probe publishes a trim change and requests a preview. The second half exercises note capture with both input queues. Rates are 44.1, 48 and 96 kHz at 128, 256 and 512 frames. All four MIDI routes and clock generate messages with Acid A on 16, Acid B on 10, Drum 08 on 2, Drum 09 on 11 and an offset of +25 ms. The test drains them outside the timed region. No device, driver or port worker runs in this measurement.
- Times are microseconds of wall time for one block. Compare the median, p99 and maximum with the time budget. A late block exceeded that interval. Shared CI scheduling can affect these results. The probe checks C++ heap calls on the rendering thread. Linux also checks linked calls to malloc, calloc, realloc, free and pthread mutex lock and trylock. A mutex count of `unmeasured` means that probe is unavailable. The instrumentation does not cover every library, system call, allocator or driver.
- **LICENSE**, **NOTICE.md**, **AGPL-3.0.txt**, **notices/** and **source/** cover the original code, combined desktop terms, upstream notices and sources. Keep them together.

## Accessibility and live checks

Press F1 for the keyboard guide and device report. F6 and Shift+F6 jump between sections. Tab visits individual controls. A double outline marks keyboard focus. Enter activates buttons and edits numeric controls. Backspace resets a focused slider. Drag the window edges or use Ctrl/Cmd with plus, minus or zero. The design scales as a whole. Narrow screens and very small zoom levels reduce target size.

On Linux, the virtual-output regression exercises keyboard navigation, numeric entry, resizing, repeated help dialogs, device reporting, synth and drum editing, chord building, editing individual voices, four-key recording, piano roll gestures, phrase history, scene reordering, exact scene duration, Sound settings, keyboard and pad recording, MIDI file exchange, sampler import, trim, kit exchange and undo, stereo export, crash recovery and stem export. The optional ALSA sequencer test connects to an isolated receiver, checks outgoing channels, transport and clock, then tests Panic, channel swaps, a delayed start, Reset and disconnection. Live statistics come from JUCE's device manager. A device can omit native xrun reporting. Copy diagnostics places the version, device name, sample rate, buffer, load and reported xruns on the clipboard. Review the device name before sharing.

## Known limitations

- [Dual MIDI outputs](ADR/020-dual-output.md) share a worker. [Independent timing](ADR/021-independent-midi-timing.md) uses the first audio block for both minimum lead calculations. A long delay can retain more entries in the shared ring. Drivers can delay each other. Losing one device disconnects both. Check for held notes on the device after unplugging. Splits last only for the current connection.

- [Selective routing import](ADR/019-selective-import.md) preserves checked entries on every page. Oversized selections disable Add. The library and individual files each have a 32-setup limit.
- [Portable routing files](ADR/018-portable-routing.md) include preset names. Check them before sharing. Export selected shares one saved entry. Replacing an existing routing file updates its .bak copy. Rename any legacy names with unsupported characters before export.
- [Routing presets](ADR/017-routing-presets.md) are local to the user account. To recover a previous library, quit all instances, copy both files to a safe place and replace `MidiRoutes.json` with a known good copy of `MidiRoutes.json.bak`. A backup first appears when an existing library is replaced.
- MIDI output uses a base lead of 4–40 ms. Adjusting [live timing](ADR/016-live-routing.md) gives a nominal lead of 1–140 ms. The MIDI worker polls about once per millisecond. Scheduling or a slow driver can delay notes and clock. Disconnect waits for the worker and can delay the interface if the driver stalls. After unplugging, check that the receiving device has stopped. See [MIDI output](ADR/015-midi-output.md).

- Windows and macOS interactive behavior, assistive technology compatibility, physical audio and MIDI devices, long hardware runs, hot unplug and end-to-end latency still need hands-on testing. No claims of universal dropout-free playback or screen reader certification. The macOS bundle is ad-hoc signed and not notarized, so Gatekeeper may still ask for approval.
- JUCE may lock or grow buffers before entering the application callback. The device selector's test signal bypasses the app's mute and master gain. Check output routing and speaker level before playback.
- Recovery is periodic and belongs to the first instance. Edits since the previous checkpoint can be lost. Save explicitly. Poly requires schema 7, including after switching back to Mono. Other sessions use schema 6 with samples and schema 5 without. Move the adjacent FreeBirth Samples folder with each sample project. Versions before 0.8 cannot open upgraded files. Recording uses the internal clock and captures bank launches for up to 16 scenes. Live hold gestures and mix movements do not create automation.
- The FreeBirth name is provisional. No publisher certificates or trademark clearance are included.

## Checking two MIDI returns

The [loopback test](ADR/022-midi-loopback.md) measures the timing of MIDI callbacks. Use dedicated clock paths and check levels before playing. The app plays the current mix and enabled tracks during measurement. Return ports close after each run. A timeout or irregular pulse train produces no result. Busy systems and fast tempos can cause the check to reject a run.

## Maintainer checklist

1. Confirm a clean revision, correct version, changelog, dependency pins, source terms, notices and known limitations.
2. Run Release, Debug, sanitizer, keyboard and virtual-output checks. Review timing outliers and the limits of each measurement.
3. Require the exact commit to pass the three CI jobs. On macOS, confirm the packaging seal, both universal architectures and the launch check. Check every runner artifact digest. Repeat the archive checks, rebuild from the bundled sources and test the packaged Linux app.
4. Sign and verify the tag, archives, demo pack, MIDI, WAV and checksum list using the trusted release identity. Compare draft asset digests before publication. Download the public assets and verify all signatures again.
