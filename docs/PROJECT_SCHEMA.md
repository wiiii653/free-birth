# FreeBirth projects · schema 2

A `.rbnext` file is a UTF-8 JSON object, at most 1 MiB. All fields below are required. The producer version is informational. Unknown schema versions fail before the live project changes. All numeric controls are integers. Flags are JSON booleans. Track order is Acid A, Acid B, Kit 808, Kit 909.

| Key | Contents |
| --- | --- |
| schemaVersion, appVersion | Integer 2 and a nonempty version string up to 64 bytes |
| transport | `bpm` from 40 to 300, `swing` from 50 to 75 and `seed` from 1 to 99999 |
| instruments | `acid` contains two patches. `kits` contains arrays of 13 and 11 drum tones. |
| patterns | Four tracks each have `selected` (0–3) and four `banks`. Each bank has `length` (1–64) and `lanes`. |
| mixer | `masterDb` (−60 to −12), `mute` and four `tracks`, each with `gainDb` (−60 to +6), `pan` (−100 to 100), `mute` and `solo` |
| routing | String `stereo` |
| effects | `division` from 1 to 4, `bypass` flag and eight `values` in the order below |
| automation | Eight arrays of 16 integers. −99 follows the corresponding manual value. |
| assetReferences | Empty array. The app reads no external sound files. |

Each acid patch is an array of cutoff Hz, resonance %, depth %, decay ms, accent %, slide ms, tuning cents, drive %, level % and square (0/1). See [control limits](../src/instruments/acid/Acid.h). Each drum tone stores pitch (−12 to 12 semitones), decay (20–200%), level (0–100%), trim (0–90%) and reverse. Drum order follows [Row](../src/instruments/drums/Drums.h). Trim and reverse only affect sampled voices.

Synth banks have one lane. Kit banks have one per drum. Each lane contains 64 arrays of note (24–84), velocity (1–127), gate (1–100%), enabled, accent, slide, probability (0–100), ratchets (1–4), lock A and lock B (−1 off, 0–100 active). Drums ignore note, gate and slide. Inactive steps retain their settings. The file excludes playback position, monitor tone, editor history, clipboard, export options and device state. Projects open stopped.

The eight effect controls and lane values are drive (0–100), low, mid and high (−12 to +12 dB), delay (0–100), feedback (0–85), reverb and decay (0–100). Delay division counts straight sixteenths. The [sequencer spec](SEQUENCER_SPEC.md) defines lock mappings and precedence.

Schema 1 files have six fields per step through slide, empty effects and automation arrays and only BPM under transport. They load with 50% swing, seed 338, 100% chance, one hit, no locks, neutral effects and empty automation. All writes use schema 2. Use Save as for a separate copy. Older versions cannot open the new format.

## Saving and recovery

A save writes and syncs a unique sibling temporary file. When replacing an existing project it copies the previous file into a separate temporary file, syncs and renames that backup to `.rbnext.bak`, then replaces the project. Files created or replaced on POSIX are owner-only. Directory sync is best effort. Windows requests write-through replacement. Durability depends on local filesystem support. Use one writer per project. There is no autosave.

Open a backup with **Open**, then save the recovered project under a fresh name. A crash may leave an uncommitted `.tmp` file. The loader never selects such files automatically.
