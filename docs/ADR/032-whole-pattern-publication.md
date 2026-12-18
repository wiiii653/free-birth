# 032 · Whole-pattern publication

Accepted for 1.2 (Phase C4).

## Decision

Every edit of a track slot publishes one complete version of that slot: all
lanes of the track, all 64 steps with their 64-bit main word and 32-bit lock
word, and the slot length. The audio thread latches one version of every track
slot at the start of each render block and reads only those latched versions
until the block ends. A step, a row, a lock word and a length therefore always
belong to the same published version within a block, including when a block
crosses several step edges or a pattern-slot change.

Pattern storage, step encoding and the lock mapping are unchanged. `Pattern`
remains the message-thread working store. Single-step edits and slider/wheel
drags (`Pattern::set`) publish one slot version each. Nested multi-step edits
(`PatternEditor` operations, `NoteBank` apply/clear, bank paste and duplicate,
`Project::apply`, starter loads) open one publication through the track's
`Pattern::Publisher` and write the working steps raw inside it; the outer end
copies the whole slot once.

## Version and ownership rules

Each track has 16 independent slot publishers. A publisher owns three
immutable-role buffers per slot and one `std::atomic<unsigned>` mailbox whose
low two bits are the buffer index and a fresh bit marks a new version. The
writer owns its back buffer, fills it from the working `Pattern` rows and the
slot length, then exchanges `back | fresh` with the mailbox. The reader owns a
front buffer. At each `render()` start the reader checks every slot's mailbox:
without `fresh` it keeps its front buffer; with `fresh` it exchanges its front
index with the mailbox and reads the complete version it received. The three
roles are always distinct, so writer and reader never touch the same buffer.
Plain fields are safe because ownership moves only through acq_rel exchanges.

The reader never copies published storage in the callback, never retries and
never accepts a partial write. If a publication lands after a block's latch,
the block keeps the previous complete slot version and the next block latch
sees `fresh` and takes the newer version. The delay is at most one block: a
single-step edit completed before a block starts is heard in that block; one
completed during a block is heard in the next block. A writer that keeps
dragging cannot starve the reader: every publish replaces the mailbox with a
fresh complete version, and the reader takes the latest one at every latch.
There is no lock, wait, allocation, logging, system call or unbounded loop in
the audio callback.

Bank paste and duplicate use the shared `pasteBank` helper with the caller's
long-lived editors. A synth paste records one undo entry in the panel's synth
editor for all voices; a kit paste records one entry in each row's own editor,
as before C4. Undo and redo restore steps only; the slot length changed by
paste or duplicate stays, matching 1.1 where length changes were outside
editor history. An outer batch still publishes the pasted steps and length as
one version.

At each block start the engine latches all 16 slots of all four tracks: 64
atomic mailbox loads, plus one index exchange per fresh slot. Dispatch,
`playNote`, slide, probability and wrap read words, locks and the length from
the playing slot's latched `AudibleSlot`. A slot change or scene change inside
a block uses that slot's version latched at block start, so publication timing
inside the block cannot mix versions. Scene, slot-launch and song timing are
unchanged.

## Bounds and memory

The writer copies one mutated slot when its outermost batch ends. The largest
slot is the 13-lane kit: 13 × 64 × (8 + 4) bytes of words and locks plus a
4-byte length, 9,992 bytes including alignment. The copy runs on the message
thread only. The audio callback copies nothing; it performs 64 mailbox loads
and at most 64 index exchanges per block, then reads only the latched slot
words and length.

`sizeof(Engine)` measures 1,841,584 bytes (about 1.76 MiB) on this build;
the same header before C4 measured 585,632 bytes (earlier milestone notes
recorded 618,072 or 618,312 bytes), a growth of 1,255,952 bytes. The new
`AudibleTrack` members account for 1,255,296 bytes: three role buffers for
every track slot, with both kits reserving the 13-row maximum (34 lanes × 16
slots × 64 steps × 12 bytes = 417,792 bytes of payload per copy, three copies
plus alignment padding) and the small mailbox/index arrays. The rest is the
per-pattern publisher pointer, per-track publisher metadata and the pair of
test-only playback-observer fields (16 bytes). Three buffers
are the minimum for a single writer and single reader to exchange complete
versions without a copy, lock or wait in the audio callback. The application
and offline renderer own engines on the heap; tests keep engines on the heap.

## Offline rendering and other writers

`Wave::render` and `Wave::stems` construct a separate `Engine` for each pass,
`Project::apply` publishes each track slot's length and all lanes as one batch
and `prepare()`/`render()` latch those versions like live playback. Offline
exports therefore do not depend on the device.

`Project::apply` is also called by `Device::replace` while the JUCE callback is
removed under the audio callback lock, and by the offline worker before
rendering starts; its batch publication is therefore safe in both places.
`loadLaunchBanks` and starter construction run before an audio callback exists
or publish through the same slots. All UI, piano-roll, `NoteBank` and
`PatternEditor` writers go through the publisher. Raw `Pattern::write` is only
used inside a held `beginEdit`/`endEdit` batch.

The step encoding, project format, MIDI export, routing and the undo-history
layout are unchanged. No schema version, project version or dependency changes.

## Tests

`tests/audio/Publication.cpp` runs real message/audio threads while applying
whole-pattern edits to a four-voice synth and a kit, checks every block's
latched slot across all rows, steps, locks and length, and covers paste, clear,
restore, mutate, undo, redo, kit paste and duplicate, synth `pasteParts`,
piano-roll paste and duplicate, overdub clear, take replace/undo/redo and a
continuous drag. An engine playback observer records the raw step column and
length that dispatch actually schedules, and each test checks those reads
against the same latched slot version and verifies the final version is heard
after the operation. It also pastes and duplicates synth and kit banks through
the shared caller-editor path, checks undo/redo steps, the unchanged post-paste
length and one-version publication of undo/redo. `tests/audio/Threads.cpp`
runs the same whole-pattern observer check in
the ThreadSanitizer job. `tests/unit/RenderIdentity.cpp` records fixture render
hashes (compared on Linux x86-64 GCC 15; other builds check repeatability and
block-size invariance) and checks fixed versus uneven blocks at all rates.

## Alternatives considered

- Copy the published slot into an audio-owned snapshot with a revision check
  (the ADR 013 song pattern): rejected because the audio callback would copy up
  to 24 KiB every block in normal playback and could keep an older version when
  a continuous drag overlaps every copy; bounding retries still needs a
  freshness guarantee.
- Double-buffer with a lock or wait between writer and reader: rejected because
  the audio callback cannot lock or wait.
- Triple-buffer each whole track instead of each slot: same memory, but every
  single-step edit would copy all 16 slots of the track (up to ~160 KiB);
  per-slot publication copies only the edited slot (at most 9,992 bytes).
- Keep only the playing slot and republish on slot or scene changes: rejected
  because a block crossing a slot change could mix versions or miss the exact
  edge without doing publication work in the callback.
- Use a heap snapshot and pointer swap with reference counting: rejected
  because reclamation is not safe without waits in the callback and adds an
  allocator to the writer path.

## Relationship to earlier decisions

- [ADR 003](003-acid.md): the single-column atomic publication and "no coherent
  whole-pattern operation" rule are replaced by whole-slot publication; its
  64-bit step encoding and editor history rules remain.
- [ADR 027](027-more-locks.md): the separate main-word/lock-word publication
  and old-main/new-locks read window are replaced by whole-slot publication;
  the lock encoding and meanings remain.
