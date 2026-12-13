# FreeBirth initial documentation review

13 December 2026 · Grok 4.7 · Reviewed against FreeBirth [0.4.0](https://github.com/wiiii653/free-birth/releases/tag/0.4.0)

Grok reviewed the original project charter alongside eight documents from the [foundation commit](https://github.com/wiiii653/free-birth/tree/568ed6a). Its verdict concerns what the early plan could guarantee. It had no access to the later implementation in this review. The analysis below compares its six findings with the shipped project. The complete response follows.

## What changed by M4

1. **Scheduling.** Each step fits in one atomic 64-bit word. The engine reads it at the step boundary and schedules individual hits by frame. This prevents a torn step. A live multi-step edit can still span an audio boundary. M5 should define when a whole arrangement edit becomes visible. The released ratchet range is one to four hits. Grok’s eight-hit example exceeds it. See [ADR 006](https://github.com/wiiii653/free-birth/blob/0.4.0/docs/ADR/006-performance.md).
2. **Step behavior.** The [sequencer spec](https://github.com/wiiii653/free-birth/blob/0.4.0/docs/SEQUENCER_SPEC.md) defines ratchets, slide, gates, locks, probability and manual fallback. Instrument locks and master automation control different targets. MIDI precedence remains open.
3. **Effects.** The release implements the four effects in the M4 gate. Delay storage is preallocated. Export holds the requested length and fades its last 5 ms. [Effect tests](https://github.com/wiiii653/free-birth/blob/0.4.0/tests/audio/Performance.cpp) exercise retiming, feedback and decay. Sanitizers alone cannot prove allocation-free playback. A dedicated allocation counter would strengthen the real-time checks.
4. **Clock.** The shared frame clock handles swing and independent track lengths. Tracks currently switch on sixteenth boundaries. External sync, additional resolutions and selectable switch boundaries still need decisions.
5. **Compatibility.** [Project tests](https://github.com/wiiii653/free-birth/blob/0.4.0/tests/unit/Project.cpp) cover schema 1 import and repeatable schema 2 renders. The 0.3.0 demo also matched its released WAV byte for byte on Linux. For M5, define stem routing before requiring a sum comparison. Separate tracks processed through distortion and saturation generally cannot sum to the processed master.
6. **Acceptance.** The M5 gate still needs a repeatable song test with specific pass criteria. The hardware run proposed by Grok is a suggestion. It has not been run.

## Recommended first M5 decisions

- Record who owns tempo and transport when external clock arrives, drops out or recovers. Specify start, stop, continue, resync, jitter tolerance and the priority of MIDI, automation and manual edits.
- Define stem tap points, shared effects, tail duration and an appropriate reference mix. Compare aligned pre-master stems against a linear pre-master render, and check the processed master separately.
- Exercise a two-pattern loop with unequal track lengths, a tempo change at a clip boundary, MIDI mapping and undo. Interrupt a save, reopen the last committed version and verify an export. Record the device, backend, rate, buffer, duration and underruns during a sustained run.

---

## Original Grok response

The following assessment is reproduced verbatim. It covers the foundation documents only.

### Verdict

M0 is internally consistent: an integer-BPM sample-frame clock, block-boundary scalar atomics, JUCE 8.0.6 under AGPLv3 for local development, and a real-time boundary at the application callback. M4 cannot exit on that foundation. The charter leaves sequencer transport, step semantics, and effect policy unspecified.

### Settled decisions

Settled in ADR 001, ADR 002, ARCHITECTURE, and DEPENDENCIES: JUCE 8.0.6 on C++20/CMake, a GUI-free engine, integer BPM with denominator `15 × rate`, one edge per sixteenth, block-boundary tempo and transport, 5 ms ramps, latest-value mailboxes without a snapshot or event queue, Stop rewind outside musical time, and Linux-only evidence.

### Open questions that now block

Charter §15 is still open for parameter transport, filter topology, schema and samples, render determinism and tails, and MIDI clock precedence. Name, commercial JUCE terms, and OS coverage stay M6 (§16, ADR 001).

### Findings

1. **M4 scheduling does not fit ADR 002.** ADR 002 specifies latest-value atomics without a coherent snapshot and defers sequencer edits. Charter §4 requires sample-offset note, accent, and slide events and an overflow policy. §6 requires lock-free live edits. Two locks in one callback collapse to the last store, and a mid-edit read can tear pitch from slide. **Fix:** an ADR for a double-buffered pattern and a preallocated breakpoint list, swapped on block boundaries. **Test:** one block longer than a step (2205 frames at 300 BPM and 44.1 kHz) contains two cutoff locks and an 8× ratchet at calculated indices and no torn fields.

2. **The M4 gate has no oracle.** §5 requires tie, overlapping-slide, and rest semantics and does not give them. §6 says interpolation and precedence exist and does not state them. AGENTS.md M4 omits the charter §12 feature list. **Fix:** `SEQUENCER_SPEC.md` with numeric ranges and one order among manual input, locks, lanes, and later MIDI. Seed probability by project, track, and step. **Test:** a tied slide into a rest, an accented ratchet, a lock against a lane, and a mute on A that leaves B’s draws unchanged.

3. **Effect scope is three lists, and tails are undecided.** §2 P1 names distortion, tempo-synced delay, reverb, EQ, and dynamics. §7 adds chorus, flanger, phaser, compressor, and limiter and requires latency and channel declarations. §12 M4 keeps four effects and accepts “stable.” §15 leaves tail policy open. Reallocating a synced delay on tempo breaks the no-allocation rule in §4. **Fix:** publish one M4 list, preallocate at least one bar at 40 BPM and 96 kHz, and write tail length and clip policy. **Test:** two offline renders match, and an ASan tempo sweep allocates nothing in the callback.

4. **Polymeter, swing, and MIDI clock have no formula.** ARCHITECTURE is a single integer-BPM edge. §6 requires independent lengths and swing. §4 forbids drift and double triggers and makes transport the sample authority. §15 leaves MIDI slave precedence open. **Fix:** per-track phase on the shared frame clock, swing as alternating thresholds, and an ADR that external clock changes integer BPM only at block boundaries. **Test:** 16-step and 15-step tracks at 137 BPM for 25 million frames, one tempo edit, closed-form times, and a single hat on a quantized switch.

5. **Migration and export checks never became gates.** §9 versions effects, automation, and assets and rejects unknown versions. §13 requires migration and repeated renders. §12’s M4 and M5 sentences do not. **Fix:** M4 exits when a pre-M4 fixture migrates and renders twice identically. M5 exits when stems match the master after the written tail.

6. **M5 acceptance is undefined.** Undo sits in §6 Playback, §2 P1, and M5 (§12, AGENTS.md). Atomic save is P0/§9; recovery is M5. “Long-run” has no duration or hardware, which §13 requires before any performance claim. **Fix:** chain two patterns, loop, change tempo on a clip boundary, map one MIDI control, undo on the message thread, kill mid-save, reopen the backup, and export stems. Long-run means 30 minutes at 48 kHz and 128 frames on a named device, with underruns logged. Merge the clock ADR before sync code.

### Limitations

This uses only the charter and the M0 README, AGENTS.md, IMPLEMENTATION_STATUS.md, ARCHITECTURE.md, ADR 001, ADR 002, DEPENDENCIES.md, and TEST_PLAN.md. It does not see source, later ADRs, or M1–M4 work. Unstarted M1–M3 items in the M0 status are not foundation defects. No build or test was run.
