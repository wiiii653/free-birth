# FreeBirth 0.4.0 · M4

## Implemented

- Four patterns of up to 64 steps on each of two acid and two drum tracks. Probability, one to four hits per step, two sound locks, pair-latched swing and a repeatable project seed.
- Stereo master drive, three-band EQ, tempo-synced ping-pong delay and reverb. Eight 16-step automation lanes with undo and redo. All continuous effects parameters can follow the lanes.
- Schema 2 projects with schema 1 import, previous-save backups and offline WAV export through the same engine. Release archives contain source and notices. See [signature verification](packaging/README.md).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer each passed 49 cases and 57,432 assertions.
- Exact swung offsets across rates, deterministic playback across uneven block sizes, restarts, actual triplet onset samples, retrigger, hat choke, manual automation fallback, maximum feedback, retiming and tail decay. See [test details](docs/TEST_PLAN.md).
- Linux Release and Debug with Xvfb, ALSA Pulse plugin and a virtual PipeWire sink. Edited chance, four hits, both locks, swing and automation. Saved, restarted, captured stereo playback and exported 307,200 frames at 48 kHz, 24-bit. The GUI reported 44.1 kHz and 512 frames. The original 0.3.0 demo project rendered a byte-identical WAV on this Linux build.

## Partial

Automation repeats over one bar on the stereo master. Export fades the final 5 ms inside the requested duration. Four factory presets per instrument. The 1260 × 726 workspace scales down at launch. No physical listening assessment, hardware latency figures, hot-unplug exercise or Windows/macOS interactive checks. JUCE may lock or grow buffers before dispatch. Its device test bypasses master mute. Crash recovery covers committed local saves. No autosave or power-loss testing.

## Blocked

No known M4 release blocker. Native publisher signing, Apple notarization and public name clearance remain open.

## Not started

The [foundation review](docs/reviews/foundation-review.md) records open questions about MIDI clock ownership, stem routing and song regression tests.

M5 covers arrangement, MIDI, clock sync, recovery, broader undo and stems. Per-step microtiming and alternative track resolutions remain future sequencing work. M6 covers release hardening.
