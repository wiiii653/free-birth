# FreeBirth audit and improvement plan

Audit date: 2026-12-16, at commit `eb8cf2d` (`1.0.0-rc.1`, M20).

## What was checked

| Check | Command or method | Result |
| --- | --- | --- |
| Release build | `cmake --build build -j8` | Up to date; engine, tests, profile and app built |
| Test suite | `ctest --test-dir build -j4 --output-on-failure` | 2/2 passed. `engine_tests` 17.6 s, `engine_profile` 3.7 s |
| Compiler warnings | Engine-only Debug build with `-Wall -Wextra -Wshadow -Wconversion` | No `-Wall`/`-Wextra` warnings. 24 int-to-float `-Wconversion` and 22 `-Wshadow` warnings, mostly `midi/Player.h:41` |
| Stem levels | Scratch program against `libengine.a`, 400 × 512 frames at 48 kHz | Peaks at default track gain: Acid A −3.5, Acid B −8.6, Drum 08 **+2.2**, Drum 09 −1.5 dBFS. With +6 dB track gain and acid level, resonance and accent at maximum, all four stems exceed 0 dBFS (Drum 08 reaches +8.2 dBFS) |
| Code review | Engine, pattern storage, device callback, atomic saves, project loading, WAV export, CI and packaging | Findings below |

Not checked: physical audio, Windows and macOS interactive runs, screen readers, ThreadSanitizer and fuzzing. Clang, clang-tidy and cppcheck are not installed on this machine.

## Strengths to keep

- **Real-time design.** Each step is packed into one lock-free 64-bit atomic word. The callback does bounded work, uses `ScopedNoDenormals`, and suspends the device to apply a project. The profiler wraps `malloc` and mutex calls to check the callback.
- **Persistence.** Saves write to a temporary file, call `fsync`, keep a `.bak` copy and sync the directory. Loading caps the file at 1 MiB, validates every range and rejects unknown schema versions.
- **Supply chain.** Dependency archives are hash-pinned and GitHub Actions are pinned by SHA. Releases have SSH signatures, a manifest and the corresponding source.
- **Determinism.** Probability uses a stateless hash. The song-run test shows renders repeat byte for byte.
- **Records.** There are 22 ADRs, specs, a test plan and an honest status file.

## Findings (ranked)

### High: release and regression risk

1. **The macOS fix is not in the normal packaging path.** `packaging/desktop.py` does not sign the app. The ad-hoc seal is only in the manual `macos-community.yml` workflow. The next release will bring back the "damaged" warning unless someone remembers to run it. `build.yml` also never launches the macOS app.
2. **Name and trademark exposure.** "FreeBirth", the former `.rbnext` extension and the codename in the original brief all point to a third-party trademark. Name clearance is listed as Blocked. Do it before `1.0.0` final, because the file extension and settings paths get harder to change once users have files.
3. **CI is weaker than local verification.** The status file reports Debug, ASan and UBSan passes, but CI runs Release only. CI has no ThreadSanitizer, no enforced warnings and no Linux Xvfb smoke test. The UI is 6,070 lines (35% of `src/`) and has no automated test in CI.
4. **macOS is Apple Silicon only.** Intel Macs get no build.

### Medium: product depth

5. **The roadmap leaned heavily toward external MIDI.** Eight of twenty milestones (M13–M20) went to MIDI output routing, presets, import and loopback timing. Core groovebox depth is still thin:
   - 4 patterns per track (A–D). Hardware-style workflows expect 16–64.
   - The song is capped at 16 scenes of up to 8 bars (128 bars).
   - Parameter locks reach only cutoff and resonance (`lockA`/`lockB`).
   - Effects run on the master bus only. There are no per-track sends or inserts.
6. **Export quality.**
   - 16-bit WAV is rounded without dither (`export/Wave.cpp`).
   - Renders end with a 5 ms fade, so delay and reverb tails are cut off. There is no tail or loop-wrap option.
   - FLAC is disabled (`JUCE_USE_FLAC=0`).
7. **The integer stem path has no clamp.** `Wave::stems` always writes 32-bit float, so current output is safe. However, `Wave::write` with `stem >= 0` and 16- or 24-bit output would wrap samples above full scale. The Drum 08 stem already exceeds full scale at default gain. Add a clamp or assert before anyone exposes integer stems.

### Medium: maintainability

8. **Schema migration is a chain of booleans.** `Project::load` handles versions 1–7 with flags such as `expanded`, `sampler`, `sound`, `live` and `legacy`. Each new version makes this worse. Replace it with stepwise `vN → vN+1` migrations and add a golden fixture file per version.
9. **The untrusted-file parsers have no fuzzing.** This covers project JSON, the WAV decoder, MIDI files and `.fbroutes`. They have good hand-written tests, but no fuzz corpus.
10. **History is hard to bisect.** There is one large commit per milestone, and 20 milestones landed in two days. The code is dense, and `Panel.cpp`, `TimelineView.cpp`, `RollView.cpp` and `Sampler.cpp` are 600–700 lines each.
11. **The docs have drifted.** Screenshots still show `0.20.0`. The README runs to about 5,700 words, and most of it covers MIDI routing, so a new user has to dig for the basics.

### Low

12. **Multi-step edits can tear for one block.** Paste, clear, mutate and undo write steps one at a time, so the audio thread can play one block that mixes the old and new pattern. This is rarely audible. Either document it or publish whole slots with a double buffer.
13. **The UI scales as a fixed canvas.** The 1260×726 layout is scaled with a transform down to 630×363, where the text is unreadable. The layout does not reflow.
14. **Both MIDI outputs share one worker.** This is already listed under Partial: a stalled driver delays the other device and shutdown.
15. **Local build trees use about 19 GB.** They are ignored by Git and safe to prune.

## Plan

Each phase is a small, demonstrable slice with its own exit evidence, following AGENTS.md.

### Phase A: 1.0 hardening (do first)

| # | Task | Exit evidence |
| --- | --- | --- |
| A1 | Move ad-hoc signing into `desktop.py` for macOS. Add a launch check to the `build.yml` macOS job. Build universal2 (`CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`). | CI shows `codesign --verify --deep --strict` passing and the app staying up. `lipo -info` lists both architectures. |
| A2 | Add CI jobs: (a) Linux Debug with ASan and UBSan; (b) a ThreadSanitizer job running a new stress test with an editor thread, `render()` and the MIDI worker; (c) the Linux Xvfb smoke test; (d) `-Wall -Wextra -Werror` on `engine`, after fixing the `-Wshadow` hits. | All jobs pass on `main`. |
| A3 | Replace `.rbnext` with `.fbproj` and rename user-visible drum tracks to Drum 08 and Drum 09. Keep opening `.rbnext` and `.bak` for compatibility. Record the decision in an ADR. | Done: [ADR 023](ADR/023-project-extension.md). Old projects open and Save uses `.fbproj`. |
| A4 | Export quality: TPDF dither for 16-bit, an optional tail (render until −90 dBFS, capped), and a clamp guard on the integer stem path. | Done: [ADR 024](ADR/024-export-quality.md). Unit tests cover dither statistics, tail length and no wrap; options-off pattern, song, effects, rate, depth and stem renders matched the previous commit by SHA-256. |
| A5 | Docs: refresh screenshots, split the README into a quick start and a MIDI guide, and add macOS signing to `docs/RELEASE.md`. | Done: [user guide](GUIDE.md), [MIDI guide](MIDI.md), refreshed [screenshots](images) at 1.0.0-rc.1, [screenshot script](../packaging/screenshots.sh) and [macOS signing notes](RELEASE.md). |
| A6 | Hands-on verification with the [test checklist](HANDS_ON_TEST.md), which needs you: listen on real hardware, launch on Windows and macOS after a browser download, and do a physical two-cable MIDI loopback. | Recorded results in `IMPLEMENTATION_STATUS.md`. |

Status: A1 is implemented on `improve/a1-macos-packaging` (automatic ad-hoc seal, macOS launch check, universal2 build and archive suffix). A2 is implemented on `improve/a2-ci-hardening` (ASan/UBSan, ThreadSanitizer stress test, Xvfb UI smoke and warnings-as-errors CI jobs plus `FREEBIRTH_SANITIZE` and `FREEBIRTH_WERROR` options). Both are verified in GitHub CI: A1 in [PR #1](https://github.com/wiiii653/natterjack/pull/1) and A2 in [PR #2](https://github.com/wiiii653/natterjack/pull/2), [run 49938126062](https://github.com/wiiii653/natterjack/actions/runs/49938126062). A3 is merged in [PR #3](https://github.com/wiiii653/natterjack/pull/3) and verified in [run 49943112390](https://github.com/wiiii653/natterjack/actions/runs/49943112390): the product keeps the name "FreeBirth", projects use `.fbproj` with legacy `.rbnext` compatibility and visible drum tracks are Drum 08 and Drum 09. Public name clearance for "FreeBirth" itself remains open and is the user's call; see [ADR 023](ADR/023-project-extension.md). A4 is merged in [PR #5](https://github.com/wiiii653/natterjack/pull/5) and verified in [run 49956201914](https://github.com/wiiii653/natterjack/actions/runs/49956201914) (one clamped integer quantizer, optional 16-bit TPDF dither, optional effect tail up to 30 seconds with matching stems, UI options and tests); see [ADR 024](ADR/024-export-quality.md). A5 is merged in [PR #6](https://github.com/wiiii653/natterjack/pull/6) and verified in [run 49963154720](https://github.com/wiiii653/natterjack/actions/runs/49963154720): README split into the landing page plus `docs/GUIDE.md` and `docs/MIDI.md`, both guides packaged and verified, all 15 screenshots retaken from the 1.0.0-rc.1 Release build with `packaging/screenshots.sh`, and macOS signing and release checks documented in `docs/RELEASE.md`. Local checks passed: Markdown links/anchors, `bash -n`, full 15-image capture from a clean output folder, 10-image partial capture with MIDI skip exit 3, Release build, `ctest` 3/3, local Linux package and `check.py`. The Developer ID/notarization path with a real certificate and hands-on macOS first launch remain untested here; A6 needs real hardware.

The owner decided on 2026-12-20 to skip `1.0.0`. Its candidate, commit `c5a49d2`, carries the old name. The first stable version will be Natterjack 1.2.0, from `main`. 1.0.0-rc.1 stays published as it is. The signing key and the release itself remain the owner's decisions.

### Phase B: M21 groove depth (1.1)

Phase B is developed on the `develop/1.1` branch so `main` stays the tested 1.0.0 candidate. Each slice is its own pull request into that branch. Schema 8 was open for changes until 1.1.0-beta.1 was published on 2026-12-17. Later format changes need schema 9.

| ID | Change | Acceptance |
| --- | --- | --- |
| B1 **done** | 16 patterns per track using banks A–D × 4 pages. Requires schema 8 with migration. Implemented on `improve/b1-sixteen-patterns`; see [ADR 025](ADR/025-pattern-pages.md). | Schema 5–7 projects load and render unchanged. All 16 patterns play, launch, arrange, save and export. |
| B2 **done** | Raise the song cap to 64 scenes. Implemented on `improve/b2-long-songs`; see [ADR 026](ADR/026-long-songs.md). | Long songs edit, record, save and export. Older songs are unchanged. |
| B3 **done** | More lock destinations: acid decay, env mod and accent; drum pitch, decay and level per row. Implemented on `improve/b3-more-locks`; see [ADR 027](ADR/027-more-locks.md). | Each lock has tests and existing locks sound the same. |
| B4 **done** | Per-track delay and reverb sends, while keeping the master rack. Sends are post-fader, return before the master rack, and stems stay dry. Implemented on `improve/b4-sends`; see [ADR 028](ADR/028-track-sends.md). | Sends at zero give unchanged audio. Stem behavior is documented and tested. |

Exit evidence: old projects load unchanged and render identical WAVs. Tests cover locks, sends and bank switching. A create → save → reopen → export round trip passes.

Status: B1 is implemented on `improve/b1-sixteen-patterns` with schema 8, pattern-page UI and controls, 4 MiB project limit and compatibility checks against `c5a49d2`; see [ADR 025](ADR/025-pattern-pages.md). B2 is implemented on `improve/b2-long-songs` with 64-scene songs, four scene ranges, extended schema 8 and long-song export; see [ADR 026](ADR/026-long-songs.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). B3 is implemented on `improve/b3-more-locks` with synth decay, env mod and accent locks, drum level locks, the lock-selector menu and schema 8 long steps; see [ADR 027](ADR/027-more-locks.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). B4 is implemented on `improve/b4-sends` with post-fader track Delay and Reverb sends, a shared send bus before the master rack, dry stems, the Mixer/Sends view toggle and optional schema 8 send fields; see [ADR 028](ADR/028-track-sends.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md).

### Phase C: M22 robustness (1.2)

Phase C is developed on `develop/1.2`. Each slice is its own pull request into that branch. Finished slices reach `main` by merging the branch, as C1 did in [PR #18](https://github.com/wiiii653/natterjack/pull/18). The published 1.1.0-beta.1 is the tag on commit `7d21002`, not the tip of `main`. Crashes or data loss found here that also affect 1.1 are fixed on `main` first.

| ID | Change | Acceptance |
| --- | --- | --- |
| C1 **done** | Golden fixtures for schemas 1–8 and stepwise migrations: each step upgrades one version, then one decoder reads the current form. | Every fixture loads to the same project and saves the same bytes as before the change. Malformed and unknown-version files still fail with their current messages. |
| C2 **done** | Fuzz harnesses for project, kit, WAV, MIDI and routing files, built with clang/libFuzzer. CI runs each for a bounded time; crash cases join the corpus and the normal tests. Implemented on `improve/c2-fuzzing`; see [ADR 030](ADR/030-fuzzing.md). | Five targets run clean under ASan and UBSan for their bounded time, with the corpus replayed by `engine_tests`. |
| C3 **done** | One worker per MIDI output, so a stalled driver cannot block the other port or shutdown. Merged in [PR #20](https://github.com/wiiii653/natterjack/pull/20); see [ADR 031](ADR/031-midi-workers.md). | A stalled-port test passes: the other port keeps its timing, Panic still works and the app closes in bounded time. |
| C4 **done** | Publish multi-step edits (paste, clear, mutate, undo) as whole patterns. Merged in [PR #22](https://github.com/wiiii653/natterjack/pull/22); see [ADR 032](ADR/032-whole-pattern-publication.md). | A concurrent test proves that a block never mixes old and new steps. Unedited projects render identically. |

Status: C1 is merged into `develop/1.2` in [PR #16](https://github.com/wiiii653/natterjack/pull/16), verified by all seven jobs of [run 50057887037](https://github.com/wiiii653/natterjack/actions/runs/50057887037), with real-release golden fixtures for schemas 1–8 and 1.0.0-rc.1, stepwise schema 1→8 migrations and one schema 8 decoder; loading, saved bytes and malformed-file messages were verified unchanged, and load timing stayed within budget. See [ADR 029](ADR/029-schema-migrations.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). C2 is merged into `develop/1.2` in [PR #19](https://github.com/wiiii653/natterjack/pull/19), verified by all eight jobs of [run 50136608481](https://github.com/wiiii653/natterjack/actions/runs/50136608481), with Clang libFuzzer targets for project, kit, WAV, MIDI and routing files, a structure-aware JSON mutator, schema-isolated project runs for schemas 1–8, a 57,138-byte committed seed corpus reusing the golden fixtures, normal-test corpus replay, a bounded-time CI job and [ADR 030](ADR/030-fuzzing.md). Each target ran for 30 minutes locally under ASan and UBSan with `_GLIBCXX_ASSERTIONS` and no crash, timeout, OOM, leak or failed property; see [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). No production-code bug was found, so no fix was needed on `main`. C3 is merged into `develop/1.2` in [PR #20](https://github.com/wiiii653/natterjack/pull/20), verified by all eight jobs of [run 50174814593](https://github.com/wiiii653/natterjack/actions/runs/50174814593), with one queue and worker per MIDI output, one shared transport generation stamped from the block id, per-port overflow that leaves the healthy output's session and clocks intact, a shared 500 ms stop bound, self-contained abandoned workers, a four-worker limit, one-time dual overflow reporting that keeps the healthy output playing, the required JUCE clock passed through `Port.h`, stalled/overflow/bound tests and old-`SplitSender` equivalence tests; see [ADR 031](ADR/031-midi-workers.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md).

C4 is merged into `develop/1.2` in [PR #22](https://github.com/wiiii653/natterjack/pull/22), verified by all eight jobs of [run 50210929080](https://github.com/wiiii653/natterjack/actions/runs/50210929080), with whole-slot three-buffer publication for all step, bank-paste, Overdub-clear and take-edit writers, concurrent block-consistency checks in the normal tests and in `engine_threads`, a continuous single-step drag bound test, and recorded fixture render hashes; see [ADR 032](ADR/032-whole-pattern-publication.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). Its review round restored caller-owned editor undo history for bank Paste/Double (one synth entry, one per kit row) and 1.1 length-on-undo behaviour while keeping one published version. Phase C is complete: `develop/1.2` was merged into `main` in [PR #23](https://github.com/wiiii653/natterjack/pull/23) after all eight jobs of [run 50213043447](https://github.com/wiiii653/natterjack/actions/runs/50213043447) passed. Development builds are labelled 1.2.0-dev; no 1.2 release has been made.

Exit evidence: fuzzing runs clean for the stated time per target. A test proves an edit is never torn. A stalled-port test passes.

### Phase D: M23 UI and accessibility

The owner started this phase on 2026-12-19. Each slice is its own pull request into `develop/1.2`. The window was one fixed 1260 × 726 drawing scaled as a picture, so at the smallest size its small text was about 5 pixels high. The split comes first because a layout that adapts needs parts that can place themselves.

| ID | Change | Acceptance |
| --- | --- | --- |
| D1 **done** | **Components**: split `Panel` and `Workspace` into parts that lay out, paint and update themselves through narrow interfaces, with a `ui_tests` program that needs no audio device or screen. No visible change. Merged in [PR #28](https://github.com/wiiii653/natterjack/pull/28); see [ADR 036](ADR/036-ui-components.md). | Stopped views match the code before the split, apart from edge smoothing. Component tests run in `ctest` on Linux, Windows and macOS. The app test passes with unchanged click positions. |
| D2 **done** | **Responsive layout**: parts rearrange instead of shrinking, text stays readable at the smallest window, and drawing stays sharp on HiDPI displays. Merged in [PR #29](https://github.com/wiiii653/natterjack/pull/29); see [ADR 037](ADR/037-responsive-layout.md). | Screenshots at three sizes. Tests find no overlapping, clipped or unreachable control and no text below the stated minimum size. |
| D3 **done** | **Accessibility and keyboard**: names, values and states for screen readers, announcements for status changes, a sensible focus order and full use without a mouse. | Component tests check names, roles and focus order. The main workflow passes with the keyboard only. Accessibility notes state the platform bridge limits and that nobody has used the app with a screen reader. |

Status: D1 is merged in [PR #28](https://github.com/wiiii653/natterjack/pull/28), verified by all eight jobs of [run 50525132284](https://github.com/wiiii653/natterjack/actions/runs/50525132284). The review compared 60 stopped states at three window sizes, every change from one view to another and the F6 order with the app before the split: only edge smoothing differs. It fixed six faults that the first component tests missed. Tab now finishes one panel before the next; D3 will set the final order. D2 is merged in [PR #29](https://github.com/wiiii653/natterjack/pull/29), verified by all eight jobs of [run 50546322747](https://github.com/wiiii653/natterjack/actions/runs/50546322747), with a pure layout function, four modes and an 880 × 600 minimum, the folding side panel and `I` shortcut, a compact short layout with header Help/License and visible audio errors, physically sampled HiDPI waveforms and icons, headless layout/control/recording-text tests, a new minimum-window smoke pass and `compact.png` / `compact-side.png`; it passed local GCC and Clang warnings-as-errors builds, Debug ASan + UBSan `ui_tests`, the Linux smoke test, the pre-branch comparison and the planted-bug checks. The review fixed four more faults, among them step tools touching the step numbers in short windows and a Chip button left behind after resizing.

D3 adds one section order for Tab and F6, compact navigation in the step editor, contextual control names and values, status notices and a keyboard-only Linux smoke pass. See [Accessibility](ACCESSIBILITY.md) and [ADR 038](ADR/038-accessibility.md). The review made F6 and opened views land on the control in use, kept focus on the selected synth step and reported cursor moves. Native screen reader checks are pending. D3 is merged in [PR #30](https://github.com/wiiii653/natterjack/pull/30), verified by all eight jobs of [run 50554560171](https://github.com/wiiii653/natterjack/actions/runs/50554560171).

The owner chose the name **Natterjack** and renamed the repository. The app, packages and guides followed in [PR #31](https://github.com/wiiii653/natterjack/pull/31), merged into `develop/1.2` after all eight jobs of [run 50559048246](https://github.com/wiiii653/natterjack/actions/runs/50559048246) passed; see [ADR 039](ADR/039-product-name.md). Earlier entries in this plan keep the old name.

### Phase E: M24 chip sound (1.2)

The owner asked on 2026-12-19 for the character of 1980s home-computer sound chips, as a track effect and as a synth sound mode. It comes before Phase D. Each slice is its own pull request into `develop/1.2`. Use our own names in the app, files, code and documents, never the names of computers or chips. Write all DSP from published behaviour; do not read or copy emulator source. The new fields need schema 9, which stays open for changes until a 1.2 build is published.

| ID | Change | Acceptance |
| --- | --- | --- |
| E1 **done** | **Crunch**, an insert effect on each of the four tracks: stepped sample rate, 8-bit or 16-level volume, input push, output filter and tone, with a mix control. It sits before the track fader, so stems include it. Adds the Chip view and schema 9. Merged in [PR #25](https://github.com/wiiii653/natterjack/pull/25); see [ADR 033](ADR/033-track-crunch.md). | Crunch at its defaults leaves every render byte-identical. Rate, level steps and tone are measured in tests. Projects save, reopen, undo and export with it. |
| E2 **done** | **Chip voice**, a sound mode on both synths: square and pulse waves, clock-divided pitch, gritty shift-register tones, stepped volume, buzzing envelope bass and fast arpeggios. Adds the chip voice rows to the Chip view, schema 9 `instruments.chip` and fuzz coverage. Merged in [PR #26](https://github.com/wiiii653/natterjack/pull/26); see [ADR 034](ADR/034-chip-voice.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). | Existing sounds render byte-identical. Pitch steps, tone periods, volume levels and arpeggio timing match the documented formulas at several sample rates. |
| E3 **done** | **Chip drums**, an original third factory kit **Pixel** made from the chip source's band-limited square sweeps and shift-register noise with 3 dB stepped volume, plus six chip voice presets, guide and new screenshots. Merged in [PR #27](https://github.com/wiiii653/natterjack/pull/27); see [ADR 035](ADR/035-chip-drums.md). | Pixel loads, previews, plays and exports on Drum 08 and Drum 09 as ordinary collected samples; Ember and Prism are unchanged. The kit, presets, Chip view and combined pattern/song project pass tests, and the guide covers the whole phase. |

Status: E1 is merged into `develop/1.2` in [PR #25](https://github.com/wiiii653/natterjack/pull/25), verified by all eight jobs of [run 50470710031](https://github.com/wiiii653/natterjack/actions/runs/50470710031) (the app test needed a rerun after a start-up window race in the test script), with the per-track Crunch DSP, lock-free controls, Chip view shortcut C, schema 9 migrations and fixtures, tests and fuzz coverage; see [ADR 033](ADR/033-track-crunch.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). E2 is merged in [PR #26](https://github.com/wiiii653/natterjack/pull/26), verified by all eight jobs of [run 50482496363](https://github.com/wiiii653/natterjack/actions/runs/50482496363), after a review that fixed six playing faults; see [ADR 034](ADR/034-chip-voice.md). E3 is merged in [PR #27](https://github.com/wiiii653/natterjack/pull/27), verified by all eight jobs of [run 50494535690](https://github.com/wiiii653/natterjack/actions/runs/50494535690), after a review that rebuilt the clap and snare noise and centred the buzz waves, with the Pixel factory kit (shared chip oscillator and shift registers, no new schema fields), six chip voice presets after the old eight, exact schema 9 reject-message and boundary checks, the combined pattern and song round trip, a single chip-sound guide section and `chip.png`; see [ADR 035](ADR/035-chip-drums.md) and [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md).

### Later

FLAC export, a polyphonic synth (P2), VST3/CLAP plugins (check the JUCE AGPL terms against plugin distribution), Linux ARM and Flatpak/AppImage packaging.

## Recommended next task

Phases A to E are built. The owner approved merging `develop/1.2` into `main` on 2026-12-20. What is left before Natterjack 1.2.0:

1. The owner tests a 1.2 build by hand with the [checklist](HANDS_ON_TEST.md). Fix what it finds.
2. The owner has the name Natterjack searched as a trademark. Nobody has done this yet.
3. Set the version to 1.2.0, retake the screenshots, rebuild the demo pack and write the release notes. From then on schema 9 is fixed.
4. Run the [release checklist](RELEASE.md#maintainer-checklist). The owner approves the release and it is signed with the owner's key.
