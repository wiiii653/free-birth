# FreeBirth 0.3.0 · M3

## Implemented

- Two acid voices and two original drum kits with 24 voices total. Four banks per instrument, 1–64 steps per bank, copy, paste, double, starter, clear and per-row, per-bank undo and redo.
- Four factory presets per instrument. Stereo gain, pan, mute, solo and peak meters. Sample-frame transport, reference tone and device selection.
- Schema 1 projects, validation before replacement, previous-version backups and unsaved change prompts. Cancellable offline WAV export at 44.1/48/96 kHz in 16/24-bit PCM or 32-bit float.
- Desktop CI and source-inclusive packaging for Windows x64, Linux x64 and macOS arm64. See [release verification](packaging/README.md).

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer plus UndefinedBehaviorSanitizer passed 37 cases and 36,837 assertions.
- Linux Release and Debug with Xvfb, ALSA Pulse plugin and a virtual PipeWire sink. Created a variation, saved, closed the process, reopened, played stereo and exported 307,200 frames at 48 kHz, 24-bit. The GUI reported 44.1 kHz and 512 frames on the default virtual output. [Test details](docs/TEST_PLAN.md).
- Verified deterministic render, invalid file rejection, interrupted writes and a failed backup. A malformed large integer exposed a signed conversion problem, now covered by regression tests.
- OpenCode 2 review prompted compact undo snapshots, stricter project checks, private POSIX writes and reuse of the initial sounds on New. Project changes clear the clipboard and wait for an export to finish or be cancelled. A 1024 × 650 keyboard check exposed missing shortcuts at launch. The integration test now reopens with Ctrl+O before any click.

## Partial

The 1260 × 726 workspace scales down at launch. Presets are factory sounds. Save custom settings inside a project. No physical listening assessment, hardware latency figures, hot-unplug exercise or Windows/macOS interactive checks. JUCE may lock or grow buffers before dispatch. Its device test bypasses master mute. Crash recovery covers committed local saves. No autosave or power-loss testing.

## Blocked

No blocker for M3. Native publisher signing, Apple notarization and name clearance remain open.

## Not started

M4 covers advanced sequencing, deterministic probability, automation and effects. Later work includes arrangement, MIDI, stems and release hardening.
