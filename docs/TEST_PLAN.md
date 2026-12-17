# Verification

Run CTest as in the README. For per-assertion totals execute `build/engine_tests` directly. Cases cover 40, 120, 137, 299 and 300 BPM across 44.1/48/96 kHz, a 25-million-frame fractional clock run, rewind, rapid restart, mid-step tempo changes, reconfiguration, mute, ramp, peak, pitch, DC, stereo and null planes. These are in-memory tests.

The M1 tests compare the folded third harmonic of 10 kHz saw and square against naive oscillators at 48 kHz. They check pitch within one crossing over a second, velocity and accent response, the 1/e filter decay point, chained glides, gate rounding and slide through the loop. Tests also exercise extreme settings, silent rest recovery, exact stop silence, live edits and sample equality across block sizes. The aliasing test is a regression check at one frequency, not a broadband distortion specification.

M2 verifies the output and silence of all 24 drum voices at three rates, rapid retrigger, both hat choke directions, simultaneous hat priority, sample trim and reverse, independent stems and velocity. Timing cases compare all four cursors to 512 rational boundaries per rate across 16/13/7/11-step loops and check actual rimshot onset frames across 20 loops for each kit.

M3 exercises 64-step wrap and slot switching, independent history, stereo mixer and mono fold-down, saved presets, validation failures, staged backup failure, abandoned writes and a save → destroy → reload → play → export round trip. It checks WAV channel layout and duration at each rate and resolution, matches float samples to live playback, compares repeated renders byte for byte and cancels an overwrite.

M4 tests six onset offsets on the rational swing grid at 8, 44.1, 48 and 96 kHz, gate deadlines and tempo changes, deterministic chance, actual drum triplet samples, acid locks, hat choke across repeats, independent track lengths and exact replay across different block sizes. Rack tests exercise manual fallback for all eight lanes, bypass, cross-channel delay onset, changing tempo and feedback stability through 768 kHz. A 20-second impulse run checks tail decay at 8 kHz. Project tests cover migration from version 1, out-of-range controls, malformed lanes, reproducible wet renders and seed changes.

## CI verification, sanitizers and warnings

[build.yml](../.github/workflows/build.yml) runs separate Linux jobs for AddressSanitizer + UndefinedBehaviorSanitizer (Debug engine-only `ctest`), ThreadSanitizer (`engine_threads`) and the Xvfb UI smoke test described below. The desktop matrix configures `FREEBIRTH_WERROR=ON` for every build, so the Linux, macOS and Windows jobs compile the app and tests with warnings as errors where GCC or Clang flags apply.

`FREEBIRTH_SANITIZE=address,undefined` or `thread` compiles first-party targets with `-fsanitize=... -fno-omit-frame-pointer -fno-sanitize-recover=all`; CTest sets `ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` and `TSAN_OPTIONS=halt_on_error=1`. JUCE, doctest and json are built without sanitizer or warning flags, and no suppression files are used. Reproduce locally as shown in [CONTRIBUTING.md](../CONTRIBUTING.md#sanitizers-and-warnings).

`engine_threads` ([tests/audio/Threads.cpp](../tests/audio/Threads.cpp)) runs for a bounded 2.5 seconds with an audio thread calling `Engine::render()` in uneven blocks after `prepare()` and `play()`, a message thread editing both synths and both kits through `PatternEditor` (edits, paste, undo/redo, drag, mutate, clear, reset) including the new decay, env mod, accent and level locks, changing all 16 pattern slots, updating long songs of up to 64 scenes with all 16 clips and rest plus carry and partial durations, track length, gain, pan, mute, solo, resolution, delay send, reverb send, tempo, master gain/mute, synth patches, kit tones and effect controls, and a worker thread consuming the MIDI output queue through `SplitSender` with synthetic destinations. It asserts finite output, valid MIDI messages and concurrent activity. TSan must report zero races.

`FREEBIRTH_WERROR=ON` adds `-Werror` to `-Wall -Wextra -Wshadow` on GCC/Clang for engine, test and app translation units. It is off by default locally. `-Wconversion` is not enabled and MSVC `/W4` is not enabled in CMake until a Windows CI run can verify it.

## Optional Linux integration test

Requires an X11 build, Xvfb, xauth, evilwm, xdotool, a C compiler and X11 headers, Python 3 with tkinter, ALSA Pulse plugin and a local PulseAudio-compatible server with pactl, parec and null sink support. Run with normal UI scaling. A temporary virtual sink is created and removed. The app reads only the generated ALSA configuration and the isolated sink is verified before Play, so the script does not touch a real audio device. Run on a test desktop with no competing routing changes.

```sh
tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth
```

CI runs the base test on ubuntu-24.04 with PulseAudio, Xvfb, evilwm (with `xfonts-base`, which it needs to start), xdotool, ALSA Pulse plugin, python3-tk and ImageMagick installed. `FB_MIDI_TEST` and `FB_LOOPBACK_TEST` stay off in CI because GitHub-hosted runners do not provide reliable `snd-seq`/`snd-virmidi` virtual MIDI modules. Set `FB_SMOKE_ARTIFACTS=/path` to copy app and window-manager logs, window geometry and a root screenshot there when the script fails; CI uploads them as the `smoke-xvfb-failure` artifact on failure. `FB_SMOKE_TIMEOUT` sets the overall limit in seconds (default 350; CI uses 900 for slower hosted runners). The limit applies inside the virtual display, so a timeout still collects artifacts with exit status 124. `FB_SMOKE_TRACE=1` adds a timestamped command trace, `trace.log`. After each window close the script waits up to `FB_SMOKE_EXIT_TIMEOUT` seconds (default 30) for the app to exit. If it hangs, the script saves a screenshot and window list (`hang.png`, `hang-windows.log`) and every thread's stack (`stacks.log`, via gdb; CI installs gdb and allows attaching), then stops the app and fails. An open dialog makes FreeBirth ignore a close request. Failure artifacts capture the screen before any process is stopped. The script fails at once if evilwm does not start: without a window manager FreeBirth never receives the close request. CI starts PulseAudio with anonymous access on its private socket, because the app runs with a temporary HOME and has no client cookie.

The test launches the executable in a private display, checks its audio route before Play, enters 150 BPM, tests the 440 Hz monitor with mute and stop, plays Acid A while editing waveform, note and step flags, clears the pattern, undoes the clear with Ctrl+Z, unmutes all tracks, edits Acid B and both kits, opens and dismisses Audio setup and saves a panned 32-step variation with swing, chance, four hits, both locks, delay automation, automation undo/redo and a low EQ point. It closes the app, relaunches, verifies the new route, opens the project, captures stereo playback and checks the exported 307,200-frame 24-bit WAV. It requires clean exit, two matching channels before panning, expected peak, two 440 Hz spans, silent gaps, a distinct bassline, at least 300 ms of silence on clear and resumed playback after undo. The monitor records at 48 kHz, which may involve system resampling. Mouse positions assume the current 1260 × 726 layout. Verify the step readout and numeric fields visually when changing the layout. A later pass uses only the mouse to choose locks: Env lock on the first synth slider, Acc lock on the second, then Level lock on a drum step, sets them, saves, revisits another step and changes the same sliders, and checks that only the expected lock fields in the file differ. A mouse-only sends pass opens a schema 8 project, switches to **Sends**, drags the Delay send of Acid A and the Reverb send of Drum 09, switches back, changes Acid A gain, saves and verifies that only those three values differ while pan and other sends do not. It then undoes in Song, saves again and checks the sends returned to zero and the file matches the baseline.

## Pattern pages and schema 8

- Run CTest cases for 16-slot startup defaults, all 16 slot labels, launch quantization and per-pattern lengths above slot 3, song playback and carry with high slots and rests, take recording above slot 3, and MIDI export in pattern and carried song mode. Check Scene packing round trips every clip value with bars 1/8, durations 0–128 and carry, plus Timeline publication.
- Check schema 8 round trips patterns on every page, poly and solo synths, samples, rest clips and selected page 4. Check schema choice writes 5/6/7 for page 1 projects and 8 for each single page reason, then returns to the lower schema after clearing it. Check rest maps to 4 in schemas 3–7 and back, malformed schema 8 bank/clip/selection values and null legacy banks are rejected, and a full 16-pattern project over 1 MiB stays inside the 4 MiB limit while kits stay at 1 MiB. Check encoded text parses and dumps unchanged for schemas 5–8, and invalid UTF-8 sample names fail without replacing an existing project in schemas 6 and 8.
- Measure Release capture, comparison and schema 8 encode with all 16 patterns filled. Inspect the step editor, Live and Song on pages 1 and 2 at 1260×726; check no clipped or overlapping text and compare page 1 against the existing documentation screenshots. Verify old projects render and re-save byte-identically against the base commit; do not commit comparison hashes.

## Long songs and scene ranges

- Check schema 8 round trips of 17 and 64 scenes with rests, carry, step overrides, patterns from every page and parked scenes after the song length. Check shortening and lengthening preserves parked scenes across ranges and save/open. Check scenes 17–64 returning to default restore the lower schema with 16 scenes byte-identically. Check 15 or 65 scene entries, length 65 and length greater than entries are rejected in schema 8, schemas 3–7 still require 16 entries and length 1–16, and a 16-entry schema 8 file from B1 loads.
- Check scene packing over all 64 scenes and playback across scene 16 to 17 and the loop from scene 64 to 1 with carry on and off in uneven blocks. Check arrangement duplicate, remove, move and duration at indices 15, 16 and 63 and at full capacity. Check a 64-scene take reaches capacity and completes, and a shorter take after a longer one exposes no old scenes.
- Check WAV frame and header arithmetic without rendering: 8,192 sixteenths at 40 BPM and 96 kHz is 294,912,000 musical frames, 297,792,000 with the 30-second tail, 2,382,336,000 data bytes and a RIFF size of 2,382,336,050 for 32-bit stereo float. Check a 129-bar song renders matching WAV and stem lengths and a MIDI file with 129 notes and the same swung endpoint.
- In the Linux smoke script, set the song to 20 scenes, show range 17–32, select scene 18 by mouse, toggle Carry, change its Acid A clip and length cell by mouse, drag its scene number within the range and back, move ranges with Page Down and Page Up, save and verify only scene 18 changed in the file. Inspect 1260×726 Song screenshots for range 1–16 with 16 scenes, range 17–32 with a 64-scene 512-bar song stopped, and the same song playing while another range is visible. Check the duration box shows "Song 512 bars" and "Song 8191 steps" in full and check the longest header and 64-entry lists. Compare range 1–16 with the `develop/1.1` view.
- Report the Release worst-case project size with 64 maximum scenes inside 4 MiB, `sizeof(Session)` and worst-case `SessionHistory` memory, and the 30 Hz history poll cost.

## More locks

- Pack and unpack every lock at −1, 0, 50 and 100 and their combinations; verify the first 64-bit word is unchanged when the new locks are off and that `Step::customized()` covers the new fields. Exercise undo, redo, drag grouping, copy, paste, doubling, roll resize, move and paste, chord building, NoteBank history, mutation on protected and unprotected steps, presets, project capture/apply and recording a take (which still drops locks).
- Render each new synth lock on one step, verify the rendered audio changes, the manual patch stays the same, and the separated next unlocked step matches the reference. Use three ratchets to check every hit, probability zero to silence the locked step, polyphony for independent rows, held keys for the manual-patch override, and an unaccented step for the accent lock no-op. For drum Level lock verify 0 is silent and 100 matches row level 100 on a synthesised row, a built-in sampled row and a custom sample; verify row level stays unchanged, ratchets hold and probability zero skips it.
- Check schema 8 round trips new locks on all pages, both synth voicings and drums; check long forms are 15 fields on synth lanes and 13 on drum lanes, short steps stay 12 fields, missing fields load off, other lengths and out-of-range values and long forms in schemas 3–7 are rejected, drum env or accent locks fail validation, and clearing the new locks restores the lower schema or byte-identical schema 8 without long forms.
- Check `engine_threads` edits the new locks concurrently. Measure the worst full long-form project inside 4 MiB, `sizeof(Engine)` and pattern storage, ex-engine undo memory, and the render probe before and after. Compare WAV at 44.1, 48 and 96 kHz, stems, MIDI and re-saved projects byte for byte against `origin/develop/1.1` for both demo songs, a schema 5 project with random lock A/B on every track, and a schema 8 project written by B2 with more than 16 scenes and pattern pages.
- Inspect 1260 × 726 Xvfb screenshots of the default synth and drum views, both lock menus open, a selected step with a hidden lock dot and map value, and the changed button tooltip. Check that no text is clipped, squeezed or overlaps, and compare the default views with `origin/develop/1.1`; only the lock label row should differ.

## Track sends

- Check that all-zero sends leave the mix unchanged and that a send raised and returned to zero gives the same audio after restart. Check delay echo timing, side alternation and level at 44.1, 48 and 96 kHz; reverb excited only by tracks with a reverb send; post-fader gain, pan, mute and solo with muted tails ringing out; master bypass keeping sends, Live gestures not changing sends, and Feedback/Decay automation applying to sends.
- Exercise uneven blocks at three rates, restart, tempo changes, stop, count-in, stopped preview keys, external clock, 440 Hz monitor and master mute with sends. Run feedback 85%, Decay 100% and all sends at 100% with hot tracks to check finite bounded output, and verify idle shutdown after a quiet ring-out. Check stems are byte-identical at sends 0 and 100 with and without Tail, mixed WAV changes with sends, Tail contains send ring-out and respects the 30-second cap.
- Check schema 8 send round trips, malformed values and wrong types, missing fields loading as zero, lower-schema bytes returning at zero, schema 8 bytes unchanged at zero, and schemas 1–7 ignoring unknown send fields. Check Session undo/redo restores sends and `engine_threads` changes sends concurrently. Compare WAV rates, plain and Tail, stems, MIDI, re-saved projects and engine renders with gestures and bypass against `origin/develop/1.1` for both demo songs, a schema 5 project with all eight automation lanes filled, and a schema 8 project written by B3 with new locks, long song and pattern pages.
- In the Linux smoke script use only the mouse to open a schema 8 project, switch to Sends, drag Acid A Delay send and Drum 09 Reverb send, switch back, change Acid A gain, save and check only those three values changed with pan and other sends untouched; then undo in Song and check sends return to zero. Inspect 1260×726 screenshots of both mixer views, the dot, a tooltip in each view and the mixer beside Song, Live and FX; check no text is clipped, squeezed or overlaps and compare Gain/Pan with `origin/develop/1.1`.
- Measure `sizeof(Session)`, worst-case `SessionHistory`, send buffer allocation and offline mix/stem resident memory, and run `engine_profile` before and after for sends off and on. Verify zero heap calls, zero mutex calls and zero late blocks.

## Physical device checks still needed

Start with low gain. Confirm output through the intended channels. Check tempo edits during playback, stop and mute, then switch device, sample rate and buffer size. Include 128-frame buffers where available. Disconnect and reconnect hardware, inspect error feedback and verify clean relaunch. Record platform, interface, backend, rate, block size, underruns and any glitches. Profile allocation and contention across the backend before making real-time performance claims.

## Song regression

CTest exercises mixed-length patterns, a tempo change at a scene boundary, independently latched clips and rests including slots above 3, loop wrap, CC reassignment across channels, undo/redo, clock dropout and Continue, stale timeout rejection, schema migration through schema 8, malformed scenes and mapping keys, and cancelled or completed stem exports. The Linux smoke script uses an isolated home for recovery. It also edits a five-bar song, undoes and redoes the duration change, waits for two recovery copies, forcibly terminates its test instance, reopens and saves the restored song and checks all four 480,000-frame stereo float files.

To run the longer offline check with the same compiler as the Release build on Linux, from the project root run

```sh
c++ -std=c++20 -O2 -Isrc tests/integration/song-run.cpp build/libengine.a -o build/song-run
build/song-run
```

The two passes each process 30 minutes at 48 kHz in 128-frame blocks, 137 BPM and 64% swing. Each must produce 16,440 steps, follow the expected scenes, keep rest positions inactive and produce bounded finite samples. The second pass feeds integer MIDI pulse counts at block boundaries. This measures musical time offline. Hardware clock jitter and device underruns require separate tests.

For the input path, connect a virtual MIDI source, select the port, learn channel 3 CC 71 for Acid A gain and send value 100. Verify −8 dB and key 327 in the saved project. Arm Follow clock, send Start followed by 180 clock pulses at 20 ms intervals, observe the transition to the second one-bar scene, then send Stop. Verify that local Stop restores the internal clock and that opening the project does not arm a device.

## Export quality

- Run the export tests in [tests/unit/Export.cpp](../tests/unit/Export.cpp). They cover the clamped integer quantizer at 16 and 24 bits, TPDF mean and quarter-LSB error variance around several fractional code levels, repeatable dithered exports, ignored dither at 24 and 32 bits, muted minimum tails, pattern and song tails with a matching pre-fade prefix, no restarted sequence, gaps longer than 5 ms between delay repeats, the 30-second cap with a 1-second fade, equal stem frame counts with silent padding, cancellation during the tail preserving an earlier file and removing stem staging, monotonic progress reaching 100 only on success, and `ringOut()` leaving steps and track positions frozen while audio continues.
- Keep the new options off and compare several pattern and song renders with effects and automation across 44.1, 48 and 96 kHz and 16, 24 and 32 bits, plus stems, against the previous commit's scratch renderer by SHA-256. Do not commit those hashes as a test.
- In the Linux smoke run, check the export controls at the top right still fit: the duration, Tail toggle and Export WAV button match the click coordinates, and the 16-bit dithered resolution item is fully visible with the menu open. Inspect a 1260×726 Xvfb screenshot.

## Release and accessibility checks

CTest also runs `engine_profile`, which writes `profile.csv` in the build tree. Run the executable without arguments to print the table. It measures 18 rows: nine rate/block combinations with sends silent and the same nine with all four tracks sending 100% Delay and Reverb while the master effects stay active. The [release guide](RELEASE.md) defines the workload, timing and instrumentation limits. The probe validates its allocation and lock counters with deliberate calls before measuring audio. Any detected heap or mutex calls, missing signal or invalid samples fail the test. Review timing data separately.

The Linux script also shrinks the window, edits tempo by keyboard, selects the snare row, accents its second hit, restores the original window size, reopens Help twice, reads the clipboard on the test display and checks the saved project. A final pass changes to pattern page 2, edits A2, clicks its song clip in page 2 view, opens Live on page 2, clicks the Drum 09 C2 pad, saves and verifies schema 8 with 16 banks, selected 4 for Acid A, selected 6 for Drum 09 and the A2 clip. Use a private display and an isolated user configuration. Run instances sequentially so the test process owns the recovery lock.

## Live performance

The Live suite covers replacement and cancellation at four launch boundaries, all track rates in uneven blocks, early and late drum triggers, slide and ratchet collisions, protected mutation, momentary overrides, recording limits, high pattern slots, exact replay through a second engine and take clipping. The project suite checks disk round trips, validation, an odd swung final step and matching stem duration. The Linux smoke script opens Live, changes timing and protection, mutates and undoes, records keyboard and mouse launches, holds a snare roll, reopens the take and checks the exported frame count. During an interactive pass also test changing the device while armed, stopping before a downbeat and returning to the previous song with Undo.

## Sound and dynamics

- Run the audio and project tests. Check pulse DC, the sub octave, exact dry bypass, distinct distortion responses, chorus impulse timing and reset, linked stereo gain, attack and release across sample rates and extreme live changes. Verify malformed schema 5 controls fail before applying any edits.
- The Linux script enters Sound from a kit, selects Acid B, enters an LFO rate in Hz and edits the shared rack. Undo, redo, switch to A, play, save, reopen and compare the project with a second save.
- Render the previous release demo with the same Linux toolchain at 48 kHz and 24 bits. Compare WAV bytes. Render the new demo through the desktop and compare it with the offline reference. Stems retain layers and exclude master processing.
- On physical hardware, check changes in level at the three curve transitions, pitch at narrow pulse widths, mono compatibility at full chorus and compressor pumping at short release times. Compare at matched loudness.

## Playing and MIDI recording

- Run the engine suite with uneven buffer sizes at 44.1, 48 and 96 kHz. Check input channel filtering, exact timestamp offsets, late events, queue overflow, stopped audition, mismatched releases and panic. Exercise all four local rates under swing, count-in exclusion, held ties, overdub and whole-pass undo.
- Check format 0 running status and format 1 multi-track song exchange. Reject truncated files, SMPTE timing, overlong deltas and empty selections. Check carried clips, partial scenes, ties, step shifts, non-default first bars and pattern slots above 3. Compare a reloaded recording's WAV bytes with the original render.
- The Linux script captures stopped keyboard audition and silence after release. It records a bassline and drum rows, tests two strike velocities, uses undo and redo, saves, exports MIDI, imports on another track and checks the saved steps.
- For MIDI input, select a virtual source in Song and return to Keys. Send note 63 at velocity 94 on channel 3, release, then play 67 at 118. Remove the source while the second note is held. Confirm the held light clears and the recorded ties stop extending. Save and inspect both pitches and velocities. Repeat on physical hardware and measure latency separately.

## Sampler and kits

- Run tests/audio/Sampler.cpp through CTest. Cover malformed chunks, PCM and float, stereo fold-down, bounds, signed zero, pitch, reverse, trim and level shaping. Exercise both reader ownership and concurrent updates. Check hat priority, choke, stopped preview, mute, panic, missing assets and independent stems.
- In the Linux script, apply Ember, import a stereo WAV, trim the end, normalize, reverse, restore and undo. Save and reload a kit, inspect all 13 assignments, remove the original file, reopen the collected project and export.
- Drop a WAV from a file manager onto a drum pad in Keys. Check the target drum in Sampler and in the saved project. Browse a folder, filter, audition and star a file. Verify Stars after restart. Pan a zoomed waveform using the arrow keys. Move a collected file away, reopen, check the missing indicator and relink the original. Verify the edits survive.
- Rebuild from the bundled sources. Extract the entire demo pack and compare Counterpoint WAV and MIDI exports on the same platform. Test a pre-sampler song to detect changes to built-in voices. Repeat with physical speakers at a safe level before making listening claims.

## Piano roll and arrangement

- Check ties across pages, sparse selection, collision rollback, bounds, scale snapping, ratchets, lock retention, undo in different banks, inactive scenes and concurrent song publication. Compare reopened WAV and MIDI bytes. At 75% swing a one-step song ends at tick 3600 with 9600 PPQ, including the final note-off.
- The Linux script draws a sustained note, transposes, repeats, undoes and redoes, pastes across banks, duplicates a scene, sets Carry and 23 steps, drags it to fourth place and opens its bank. It checks the saved project and reopens it.
- Manually compare both synth banks in Ghost mode at all widths. Check Follow across pages, keyboard navigation, selection with Q, velocity editing and announcements with assistive technology. Test slow storage during recovery and interaction during playback.

## M12 · Chords and independent voices

- Compare the four-voice stem to four separate mono renders with the Poly trim at 44.1, 48 and 96 kHz and uneven buffer sizes. Verify stale releases, note stealing and stop silence. Exercise both expanded tracks in the render probe.
- Check all-or-nothing chord editing, range failures, phrase undo, take history across mode changes, MIDI unisons and full columns. Round-trip schema 7 including muted rows and samples. Compare old demo audio on the same host.
- The Linux script builds a chord, undoes and redoes it, switches voice, transposes one tone, auditions, saves and reopens. It records four held keys on another bank and checks all four rows. Compare Glass Arcade WAV and MIDI exports from the extracted pack.
- On hardware, check five-note stealing and releases with a MIDI keyboard, focus and screen reader feedback, long sessions at 128 frames and gain changes at matched listening levels.

## M13 · MIDI output

- Check unswung clock against integer frame deadlines at 44.1, 48 and 96 kHz in uneven blocks. Test gates, shifts, chance, repeated notes, slides, unisons, hat choke, mute, solo, count-in and mode changes. Simulate alternating callback delays and a stall. Check average pulse intervals at the ALSA receiver and report the extrema. Force overflow and cancel during delivery. Verify stale messages never start another take. The render probe includes all four routes and clock, with the consumer outside the measured region.
- On Linux, run the virtual audio workflow with `FB_MIDI_TEST=1` in the environment. This requires ALSA sequencer, alsa-utils and only the default MIDI Through output at startup. The optional test creates its own ALSA destination and checks the sender PID before playing. It checks channels 1, 2, 10 and 11, then 1, 10 and 11, balanced note pairs, clock, Start, Panic and a port disconnect while running.
- On hardware, compare output against an external clock monitor across tempo changes, long sessions and device replacement. Test receiver recovery after a cable disconnect and verify behavior on each desktop system. Virtual capture does not establish physical timing.

## M14 · Live routing and timing

- Exercise every channel number and occupied-channel swaps. Change the map before a queued release, cancel with delayed notes pending and overflow on channel 16. Verify that only delivered notes receive cleanup on their original channels.
- At 44.1, 48 and 96 kHz, check offset bounds, pulse and gate deadlines, variable callback sizes and stall recovery. Compare both previous demo WAVs and verify MIDI file channels remain 1, 2, 10 and 11.
- The optional ALSA test adds a pass between the two M13 routes. Send Acid A to 16, move Drum 08 to 2, turn off Acid B and enter +100 ms. Confirm the first pulse waits at least 100 ms from the play request, the receiver observes 16, 2 and 11, and Reset restores the original map without changing switches.
- On hardware, compare matching transients on a local and external recording. Sweep the offset in both directions. Check the lead floor, clock drift and disconnect recovery on each platform.

## M15 · MIDI routing presets

- Run [the storage tests](../tests/unit/Presets.cpp). Check offset limits, disabled channels, both Clock states, malformed files, duplicate names and keys, 24-code-point UTF-8 names, capacity, stale edits, backups, failed writes and all-or-nothing recall.
- The optional ALSA test saves the M14 custom route with Clock enabled, renames it and inspects both files. After restart verify the default map first, then recall while connected and measure the custom route. Keep the M14 Reset and disconnect checks.
- With a disposable settings folder, compare two setups side by side. Cancel Update and Delete before confirming each. Check the current routing stays unchanged until Recall. Verify the control is unavailable in playback and Follow clock. Try a second instance with the library open. Check invalid files are preserved. Repeat with keyboard navigation and a screen reader on each platform.

## M16 · Portable routing

- Run [Presets.cpp](../tests/unit/Presets.cpp). Check reserved names, repeated imports, UTF-8 suffixes, legacy names, invalid portable data, duplicate skipping at capacity, stale replacement, unreadable files and backups.
- Run the optional Linux MIDI test. Export one setup, restart with a conflicting library, cancel the first preview, import the numbered copy and export both. Check exact file contents, the backup, the connected receiver, clock, delayed start, note pairs and Reset.
- Extract the demo pack and import Stage.fbroutes. Review Drums only, Synth pair and Full band. Confirm that importing twice leaves the backup unchanged. Cancel an overwrite, then confirm it. Check the replaced file and its backup. Try a read-only destination and a source on removable media. Verify keyboard focus and screen reader feedback on each platform.

## M17 · Selective MIDI preset import

- Run [the preset tests](../tests/unit/Presets.cpp). Check initially selected rows, exact duplicates, conflict suffixes, missing source after preview, stale destination, invalid selection bits and the last two free slots. An oversized selection must never commit a prefix.
- In the optional Linux MIDI test start with one saved setup and a 32-entry file. Check that empty and over-capacity selections cannot save. Cancel, reopen, clear all, check row 32 and then row 1. Confirm saved order, backup and full export contents. Recall the first appended setup while connected. Verify Clock, channels, delayed start, Reset, Panic and balanced releases.
- Import the example Stage.fbroutes. Choose Clear all, check Drums only and on the next page check Acid A solo. Add both, reimport the remaining six, then repeat. The final pass should skip all eight without writing. Check navigation and checkbox feedback with a keyboard and assistive technology on each platform.

## M18 · Dual MIDI outputs

- Run [Output.cpp](../tests/audio/Output.cpp) for all 16 track masks and three clock choices. Cover same-port and cross-port swaps, old-channel releases, cancellation with future events, queue overflow and single-output defaults.
- Run the optional Linux MIDI test above. [midi-split.sh](../tests/integration/midi-split.sh) creates two named ALSA receivers and checks the sender PID before playback. Cancel a split, apply it, remove a proposed replacement before Apply and check the original pair. Verify matching clock counts, switch two parts across outputs, remap Acid A to channel 16, send clock to the second port alone, then turn off the split. Check note balance and disarmed clock on return to one port.
- With two known external receivers, recall setups and adjust offset. Verify clock on 1, 2, both and neither. Test Scan while playing and remove a connected device. Check surviving note releases, no automatic fallback and manual reconnect. Check project replacement clears the devices and clock. Measure inter-device skew with a physical loopback.

## M19 · Independent MIDI timing

- Run [the sender tests](../tests/audio/Output.cpp) at 44.1, 48 and 96 kHz. Compare exact note, gate and clock deadlines on both sides of the 1 ms floor. Vary the first block, reverse the offset order, wrap the ring repeatedly, interrupt between Starts and force overflow with the slower device pending.
- Run the optional [Linux split regression](../tests/integration/midi-split.sh). Pair pulses by their order since Start. Check the median difference after a 65 ms delay, a cancelled edit, a clipped advance with output 1 at +55 ms, and Reset. Stop may cancel more future pulses on the later device. Check each receiver for balanced releases.
- Try independent offsets across a preset recall and device removal. Check the primary follows the preset and the second stays independent. Reconnect and confirm default linking. For physical loopback use two known receivers, check levels first, measure both cable paths at several buffer sizes and record the hardware, backend and timing distribution separately from virtual results.

## M20 · MIDI loopback timing

- Run [Loopback.cpp](../tests/unit/Loopback.cpp) for positive and negative delays across 40–300 BPM, interrupted transport, extra clocks, dropped pulses, partial captures, signed medians and the nearest-rank 95th percentile.
- On the isolated Linux system described above, use `FB_MIDI_TEST=1 FB_LOOPBACK_TEST=1 tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth`. The extra test needs Python's tkinter module. The ALSA test receivers return transport and clock to the app. [The test](../tests/integration/midi-loopback.sh) cancels, retries, checks both Stops and reads the clipboard report for a 65 ms offset. Confirm the Debug log has no JUCE assertions.
- Check **Timing check** with Clock off, duplicate input choices, a silent return and a return removed during playback. Escape should stop the transport and close both temporary inputs. With two physical loopback cables, log the interface, backend, sample rate, buffer, tempo and offsets. Compare linked, delayed and advanced runs. Swap cables to check the return paths. Results include both driver paths. Keep hardware results separate from virtual runs.
