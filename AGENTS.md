# Working on Natterjack

## Start here

Read README.md, IMPLEMENTATION_STATUS.md, docs/ARCHITECTURE.md and the relevant decisions under docs/ADR/. Check `git status --short` before editing. Preserve existing work. Read the actual source and tests before relying on an earlier report.

Natterjack, called FreeBirth until December 2026, is an independent, offline, standalone electronic groovebox. Keep the workflow focused on fast pattern programming and performance. Use original DSP, visuals and sounds. Do not copy proprietary artwork, code or samples. Original code is MIT. Keep LICENSE and NOTICE.md together and verify JUCE distribution terms. Trademark clearance of the name is pending.

## Scope and milestones

Work in small, demonstrable slices. Complete the requested task and report its evidence before advancing to another milestone. Keep these gates in order unless the user changes priorities.

| Milestone | Exit evidence |
| --- | --- |
| M0 foundation | Runnable standalone, device selection, test tone, sample-frame clock, tempo changes and clean shutdown |
| M1 first acid voice | Editable 16-step pattern, anti-aliased saw/square, stable resonant low-pass, envelope, accent and slide with DSP tests |
| M2 second acid and drums | Two independent acid voices and two original drum kits play together without drift. Verify retrigger and hat choke. |
| M3 usable MVP | Pattern banks, mixer, presets, versioned projects, crash-safe save and WAV export pass a create → save → reopen → play → export test |
| M4 advanced sequencing and effects | Fixed-seed sequencing, automation and effect stability tests |
| M5 arrangement and MIDI | Song workflow, clock sync, recovery, undo and stems pass regressions |
| M6 release | Platform results, packaging, licensing, accessibility and profiling evidence |
| M7 live performance and groove | Quantized launches, mixed track rates, microtiming, protected mutation and live gestures. A recorded take reopens and exports with its original timing. |
| M8 sound design and dynamics | Voice layers, filter modulation, distortion, chorus and linked compression. Check legacy audio, master bypass, stereo timing and dry stems. |
| M9 playing and MIDI recording | Keyboard, pads, external note input, count-in, groove, overdub and take undo. Reopen recorded patterns and verify MIDI import, MIDI export and WAV rendering. |
| M10 sampler and custom kits | Import and preview WAVs, edit samples, exchange kits, move and relink collected projects and verify deterministic mix and stem exports. |
| M11 piano roll and arrangement | Edit, transpose, resize and repeat tied notes. Reorder scenes with exact lengths and carry. Verify undo, save, reopen and swung MIDI and WAV boundaries. |
| M12 polyphony | Play, edit and record four voices on either synth. Verify chord building, voice stealing, take undo, MIDI exchange, schema 7 and unchanged mono renders. |
| M13 live MIDI output | Route sequenced notes and optional clock to an external port. Test pulse timing, gates, mute, Panic, overflow and disconnect with a virtual receiver. |
| M14 MIDI routing and timing | Swap channels, adjust lead, preserve clock phase and release notes on the original channel. Verify reset and unchanged exports. |
| M15 routing presets | Save, rename, restart and recall on a virtual MIDI receiver. Verify private backups, channel swaps, note releases, timing, port and Clock preservation. |
| M16 portable routing | Export one or all setups, preview, cancel and merge a conflicting file. Verify backups, capacity, Unicode names and explicit recall on a virtual receiver. |
| M17 selective import | Choose rows across pages from an over-capacity file. Verify cancellation, slot limits, order, backup, export and explicit recall on a virtual receiver. |
| M18 dual MIDI outputs | Split parts across two isolated receivers. Check clock selection, stale device choices, port changes, old-channel releases, Panic and return to one output. |
| M19 independent MIDI timing | Measure delay and advance on two receivers. Check linked defaults, Cancel, Reset, minimum lead, queue wrap, overflow and Panic before a delayed Start. |
| M20 MIDI loopback timing | Measure 96 paired clock returns. Check median, jitter, irregular and incomplete runs, cancellation, retry, report copying and unchanged audio exports. |

Plugin targets and expansion instruments are later work. Avoid speculative scaffolding. Keep the hardware-inspired graphite interface legible, with distinct focus, playback and step states.

## Engineering rules

- Use C++20, CMake and pinned JUCE. Keep transport, DSP and the engine independent of GUI and device APIs. UI and persistence adapt to domain state.
- Before adding or changing dependencies, record pins, licenses, notices and distribution obligations in docs/DEPENDENCIES.md. Do not silently upgrade. If rights are unclear, stop that integration and propose an original or appropriately licensed substitute.
- Write a short design note for each new DSP algorithm or cross-thread protocol. Record major choices, alternatives and trade-offs in docs/ADR/.
- The audio callback must do bounded work. No allocation, waiting, locks, logging, GUI, file I/O or escaping exceptions. Use preallocated buffers, document overflow behavior, smooth discontinuities and handle denormals. Prepare or reset mutable DSP state only with rendering suspended.
- Preserve integer sample-frame timing and exact step offsets. Document rounding, tempo boundaries, restart, gate and slide behavior. Test across rates and uneven block sizes. Use deterministic seeds for stochastic playback and export.
- Validate imported state and version schemas. Use atomic replacement with backup for saves. Never serialize process handles. Keep offline rendering independent of the current device.

## Build and verification

Run from the root. The first configure fetches hash-pinned archives. See README.md for Linux packages.

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=4
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Use a separate Debug build for assertions. Use `-DBUILD_APP=OFF` for engine-only checks. Add tests alongside changes. Exercise UI and callback changes with the optional Linux virtual-output test in docs/TEST_PLAN.md or a documented equivalent. Keep playback off until the output route is known. Never infer a physical listening result from a virtual capture. Record the platform, device, backend, sample rate and buffer size for performance claims.

## Handoff

Update IMPLEMENTATION_STATUS.md under Implemented, Tested, Partial, Blocked and Not started. Report changed files, actual commands and outcomes, unverified checks and the next task. Never claim a build, benchmark or listening test you did not run. Keep build trees, downloads, local credentials and machine-specific paths out of commits.
