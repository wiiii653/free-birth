# 027 • More step locks

Add three appended `Step` fields, `lockC`, `lockD` and `lockE`, each −1 for off or 0–100. On synths they are decay, env mod and accent; on drum rows only `lockC` is used, as level. Synth decay maps to 20 × 60^(x/100) ms, env mod to the depth percentage, accent to the accent percentage (audible only on accented steps), and drum level replaces the row level for that hit, including sampler and custom samples. Existing `lockA`/`lockB` meanings and rendering are unchanged. Locks apply to the latched accepted group for all its ratchets, per voice in polyphony, and never write manual controls. Held keys keep the manual patch. External MIDI velocity and MIDI files do not include locks.

## Storage and publication

The first 64-bit word keeps its exact layout. A second lock-free 32-bit word packs the three 7-bit locks (`x + 1` in bits 0–6, 7–13 and 14–20). Separate atomic arrays avoid padding the 12-byte pair into 16 bytes in every slot. The writer stores the lock word with release first, then the main word with release. The reader loads the main word with acquire, then the lock word. A reader that sees the new main word therefore sees locks at least as new. When both words change, a reader can still see the old main word with new locks for that one read, because it sampled the main word before the second store; the reverse mix cannot be returned. Undo packs both words into `Pattern::Packed`, so undo, redo, paste and copies cannot drop the new locks.

Whole-pattern publication: [ADR 032](032-whole-pattern-publication.md) replaces the separate main-word/lock-word audio publication and the old-main/new-locks read window above; the two-word encoding and lock meanings stay unchanged. `sizeof(Pattern::Packed)` is 16 bytes; one lane snapshot is 64 × 16 = 1,024 bytes. A synth `PatternEditor` (four lanes, 16 slots, at most 128 entries per slot) has a worst case of 8,388,608 bytes plus container overhead; one single-lane drum row editor has 2,097,152 bytes. All two synth and 24 drum row editors in the window have a combined worst case of 64 MiB.

## Schema 8 and limits

Schema 8 is selected also when any step has a new lock; otherwise lower schemas remain byte-identical to B2. In schema 8 a step is 12 fields, or the long form only when a new lock is set: 15 fields on synth lanes (decay, env mod, accent) and 13 on drum lanes (level). Missing fields in the 12-field form load as off. Other lengths, values outside −1–100, long forms in schemas 3–7 and drum env/accent locks are rejected. A schema 8 project without new locks writes the same bytes as B2. The worst full project with every step in the long form and 64 maximum scenes encoded to 2,007,146 bytes in Release; the 1,966,080-byte step-array bound plus scenes and wrappers leaves 2,187,158 bytes below the 4 MiB limit.

## Interface

The two lock labels become compact buttons over the sliders. A menu lists the current step's locks for the track type with Off or percentage values; choosing the other slider's lock swaps them. Synth and drum choices are separate and last only for the process, outside undo and project state. A hidden active lock shows a lilac dot on both buttons and its value in the menu. Titles and tooltips name the chosen lock, range and Off gesture.

`sizeof(Engine)` grows from 451,016 to 618,072 bytes because of the wider packed step storage and appended fields. The application owns its engine through a heap `Device`; tests allocate engines on the heap, and the MSVC test executables also ask for a 4 MiB stack so the test harness is not limited by the 1 MiB default.

## Alternatives considered

- Squeeze three locks into the first word. Rejected: only eight bits remain.
- Keep the second word beside the first in one struct. Rejected: alignment raised every stored step from 12 to 16 bytes and added about 130 KB to the engine.
- Always write 15 or 13 fields in schema 8. Rejected: changes B2 files and enlarges projects without new locks.
- Save the lock-selector choices in the project. Rejected: they are transient view preferences and would make choices look like pattern edits.
