# FreeBirth projects · schemas 5 to 8

A `.fbproj` file is a UTF-8 JSON object, at most 4 MiB. A `.fbkit` file remains limited to 1 MiB. All fields below are required. The producer version is informational. Unknown schema versions fail before the live project changes. All numeric controls are integers. Flags are JSON booleans. Track order is Acid A, Acid B, Drum 08, Drum 09. Projects saved by 1.0.0-rc.1 and earlier use `.rbnext` and still open. Versions before 1.1 refuse schema 8 with their existing unsupported-version message.

| Key | Contents |
| --- | --- |
| schemaVersion, appVersion | Integer 5, 6, 7 or 8 and a nonempty version string up to 64 bytes |
| transport | `bpm` from 40 to 300, `swing` from 50 to 75 and `seed` from 1 to 99999 |
| instruments | `acid` contains two patches. `kits` contains arrays of 13 and 11 drum tones. |
| sound | Two six-value patches in `voices` and 13 master controls in `bus`, detailed below |
| patterns | Four tracks each have `selected`, `resolution` (0–3 for sixteenth, eighth, sixteenth triplet and thirty-second) and `banks`. Schemas 5–7 have four banks and `selected` 0–3. Schema 8 has exactly 16 banks, `selected` 0–15, and writes a default pattern (length 16, all steps default) as `null`. Each non-null bank has `length` (1–64) and `lanes`. |
| song | `enabled`, `length` (1–16) and exactly 16 `scenes`. Each has `bars` (1–8), `steps` (0 for whole bars or 1–128 sixteenths), `carry` (preserve unchanged tracks on entry except at loop start) and four `clips` in track order. In schemas 3–7, values 0–3 select A–D and 4 means rest. Schema 8 uses 0–15 and −1 for rest. |
| midiCC | 16 integers in gain, pan, then FX order. −1 is unassigned. Other keys are unique and encode (channel − 1) × 128 + controller, from 0 to 2047. |
| mixer | `masterDb` (−60 to −12), `mute` and four `tracks`, each with `gainDb` (−60 to +6), `pan` (−100 to 100), `mute` and `solo` |
| routing | String `stereo` |
| effects | `division` from 1 to 4, `bypass` flag and eight `values` in the order below |
| automation | Eight arrays of 16 integers. −99 follows the corresponding manual value. |
| assetReferences | Empty for schema 5. Schemas 6, 7 and 8 carry one entry per assigned pad; schemas 7 and 8 may also be empty. |

Each acid patch is an array of cutoff Hz, resonance %, depth %, decay ms, accent %, slide ms, tuning cents, drive %, level % and square (0/1). See [control limits](../src/instruments/acid/Acid.h). Each drum tone stores pitch (−12 to 12 semitones), decay (20–200%), level (0–100%), trim (0–90%) and reverse. Drum order follows [Row](../src/instruments/drums/Drums.h). Trim and reverse only affect sampled voices.

Each sound voice stores sub and second saw amounts (0–100), detune (−50 to 50 cents), pulse width (15–85%), LFO rate (1–120 in tenths of Hz) and filter modulation (0–100). The square flag selects the variable pulse oscillator.

The [bus array](../src/effects/Bus.h) stores distortion gain (0–30 dB), tone and mix (0–100), chorus rate (1–50 in tenths of Hz), depth and mix (0–100), threshold (−48 to 0 dB), ratio (1–20), attack (1–100 ms), release (10–800 ms), makeup (0–12 dB), compressor mix (0–100) and curve (0 soft, 1 clip, 2 fold). Preset names, meter readings and processor histories are transient.

Synth banks have one lane by default. Schemas 7 and 8 require an integer `voicing` on all four pattern tracks. Drums require 0. Synths use 0 for one lane, 1 for four sounding lanes or 2 for four stored lanes with only the first active. All 16 banks in schema 8, or all four banks in schemas 5–7, must match the track mode. Loading a single lane clears any previous harmony. Kit banks have one per drum. Each lane contains 64 arrays of note (24–84), velocity (1–127), gate (1–100%), enabled, accent, slide, probability (0–100), ratchets (1–4), lock A, lock B (−1 off, 0–100 active), timing shift (−12 to 12 percent of a local step) and mutation protection (boolean). Drums ignore note, gate and slide. Inactive steps retain their settings. A `null` bank is rejected in schemas 5–7. The file excludes playback position, monitor tone, editor history, clipboard, export options and device state. Projects open stopped.

The eight effect controls and lane values are drive (0–100), low, mid and high (−12 to +12 dB), delay (0–100), feedback (0–85), reverb and decay (0–100). Delay division counts straight sixteenths. The [sequencer spec](SEQUENCER_SPEC.md) defines lock mappings and precedence.

Schema 1 files have six fields per step through slide, empty effects and automation arrays and only BPM under transport. They load with 50% swing, seed 338, 100% chance, one hit, no locks, neutral effects and empty automation. Schema 2 includes M4 fields. Both earlier formats open with Song off, four one-bar scenes referencing A and no MIDI mappings. Schema 3 adds Song and MIDI. Schemas 1–3 default to sixteenths, zero shift, unprotected steps and whole-bar scenes with no carry. Schema 4 adds launch timing and groove. Schemas 1–4 use `[0,0,8,50,20,0]` for both layers and `[9,65,0,6,45,0,-18,4,10,140,0,0,0]` for the bus. Schemas 3–7 store rest as clip 4; schema 8 stores rest as −1 so clip 4 is the A2 pattern.

Save writes the lowest schema that represents the project. Use schema 8 only if a pattern on pages 2–4 is not default (length 16, all steps default), or a selected pattern or song clip refers to pages 2–4. Otherwise use schema 7 if either synth has expanded to four lanes, even when only the first is audible; otherwise schema 6 with samples or schema 5 without. Schema 8 always includes `voicing` and `assetReferences`, which may be empty. It writes exactly 16 banks and `null` for default patterns. New projects and starter content stay on page 1. Use Save as for a separate copy. Older versions cannot open schema 8 and report the unsupported project version message.

## Sample assignments

Each entry includes kit (0 or 1), row (zero-based), name (1–255 UTF-8 bytes), id (positive unsigned 64-bit integer), start and end (hundredths of one percent, 0 ≤ start < end ≤ 10000), attack (1–500 ms), fade (1–1000 ms), gain (−36 to +12 dB) and normalize (boolean). Pitch, decay, level and reverse remain in the row tone. The built-in Drum 09 trim control is independent of these markers. Reject duplicate assignments. A version 1 `.fbkit` has `freeBirthKit` set to 1, an array of 11 or 13 `tones`, and `assetReferences` using kit 0. Kit files remain limited to 1 MiB.

WAVs live beside the document under `FreeBirth Samples/<id>.wav`. Only the numeric key determines the filename. The name is for display. A rolling 64-bit fingerprint uses the source rate and the mono float words. It serves as a lookup key, without authenticating content. Saving checks existing samples against the actual audio. A conflicting or damaged file blocks overwrite. Use a new folder in this case. Missing audio opens silently on the affected pad, keeps its reference and prevents WAV, stem and kit exports until resolved. Save the project after relinking to restore the sidecar.

Samples are collected before the JSON commit. A failed save can leave unused WAVs. Projects, backups and recovery copies can share collected files, so they are retained after edits and after discarding recovery. Only remove them when no documents in that directory need them. Favorites are local paths or factory names in the application data directory. They are never copied into projects.

## Saving and recovery

A save writes and syncs a unique sibling temporary file. When replacing an existing project it copies the previous file into a separate temporary file, syncs and renames that backup to `.fbproj.bak`, then replaces the project. Files created or replaced on POSIX are owner-only. Directory sync is best effort. Windows requests write-through replacement. Durability depends on local filesystem support. Use one writer per project. **Open** accepts `.fbproj`, `.fbproj.bak`, `.rbnext` and `.rbnext.bak`; backups open as recovered, untitled projects. A legacy `.rbnext` opens as a normal document at its original path. Plain **Save** on it writes a sibling `<stem>.fbproj`, leaves the `.rbnext` untouched and moves the document to the new path; if that sibling already exists, Save refuses and asks for **Save as** instead. Recovery uses the same atomic save and backup procedure. About every three seconds the first instance checkpoints changed, unsaved projects to `FreeBirth/Recovery.fbproj` in the user application data directory, with `Recovery.fbproj.bak` as its backup. On Linux this is normally under `~/.config`. Closing with Discard, replacing the project or saving successfully clears both current and legacy checkpoints. Other instances warn and require manual saving. An interrupted write may lose the newest edits. On startup the app tries the current checkpoint and backup, then the legacy `Recovery.rbnext` checkpoint and its `.bak`, restoring a stopped, untitled project. If all are unreadable it preserves them and disables automatic recovery for that session. The schema and JSON contents did not change with the extension.

Open a backup with **Open**, then save the recovered project under a fresh name. A crash may leave an uncommitted `.tmp` file. The loader never selects such files automatically.

## Recorded notes

Version 0.9 continues writing schema 5. Keys commits to the selected pattern using existing velocity, gate, slide and timing fields. It saves neither raw input events nor a separate take. MIDI ports, input channel filter, keyboard octave, recording preferences, metronome and undo history are transient. Standard MIDI files exchange note data independently of the project format.

## Piano roll and arrangement

Version 0.11 uses existing schemas 5 and 6. Version 1.1 adds schema 8 for pattern pages; schemas 5–7 are still written for page-1 projects. Consecutive same-pitch slides store sustained notes. Every constituent step retains its own settings. The roll selection, scale, viewport, clipboard and selected scene are transient. Scene moves preserve all fields. The Steps control writes whole bars using a zero override or the exact sixteenth count with bars rounded up.
