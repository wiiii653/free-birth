# ADR 018 · Portable MIDI routing

Accepted for 0.16.0. Extends [ADR 017](017-routing-presets.md).

## Context

A performer may want to move a whole library to a second computer or share one setup without sharing other preset names. Loading a file must never start sending MIDI or overwrite a receiver's saved setups.

## Decision

Use the version 1 JSON structure from ADR 017 with a `.fbroutes` extension. The file contains one to 32 entries. Export the selected saved row or the entire saved library. Unsaved controls, ports, Clock and input mappings stay out of the file. The extension guides the import chooser. Content is always validated.

Review the file before writing. Retain the checked rows in memory so replacing the source file during review cannot change the approved data. The selector shows proposed names and the incoming settings next to the current ones. Add appends the entire preview in one atomic save. Cancel discards it. Recall remains a separate action with its existing transport checks. The message thread owns this workflow and the library lock. No new audio or MIDI worker protocol.

## Merge rules

1. Validate both lists. Enforce the 16 KiB file cap, UTF-8, strict version and fields, channel uniqueness and ranges. Reject duplicate names within either list. New and exchanged names reject C1 controls, directional overrides, isolates and marks, line separators, zero-width space, word joiner, BOM and Unicode edge spaces. Legacy local names stay editable. Rename incompatible entries before sharing them.
2. Reserve every name in the incoming file before assigning aliases. Process entries in file order. If a local name and all routing fields match, skip that row. Different names may intentionally refer to the same settings.
3. On a conflict, try numbered names starting with ` (2)`. Shorten the prefix as necessary at UTF-8 code point boundaries to fit 24 characters. Skip reserved names. Reuse an existing numbered match by skipping the incoming row. Otherwise add the first free name.
4. Reject the entire plan if the additions would exceed 32 slots. Check the destination snapshot again on save. Keep the previous file as a sibling `.bak`. Replacing an exported file requires explicit confirmation and a readable routing file.

## Trade-offs

A replace-all import could erase unrelated setups. Per-row decisions add more steps for a full transfer. Exporting just one row provides a way to send a smaller selection. Names remain case-sensitive and byte-exact. No Unicode normalization or grapheme segmentation is performed. Different spellings can look alike. A noncooperating writer can still race the final file operation. Slow removable or network filesystems can delay the dialog. POSIX directory sync remains best effort.
