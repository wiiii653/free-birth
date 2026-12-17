# ADR 026 · Long songs and scene ranges

Accepted for 1.1. A song now has 1–64 scenes, each 1–8 bars or 1–128 sixteenths, so the longest arrangement is 512 bars. This extends [ADR 007](007-song.md), [ADR 013](013-piano-roll.md) and [ADR 025](025-pattern-pages.md) where they limit songs or takes to 16 scenes.

## Editing and playback

`Song::capacity` is 64. `Scene::pack`, the 32-bit scene word, the 64-bit atomic timeline words and the take tag layout are unchanged. `Timeline::apply()` publishes all 64 words. At a sixteenth boundary, `Timeline::advance()` copies one complete 64-scene snapshot (1,800 bytes) if a new even revision is ready. This bounded copy stays allocation-free, lock-free and wait-free in the audio callback. Copying 64 scenes at scene entry is small next to a render block; a torn or unbounded queue is still rejected.

Song view keeps its 16 columns at the same positions and sizes and shows one of four ranges: scenes 1–16, 17–32, 33–48 or 49–64. The compact **Scenes 17–32** control sits where the old Scene row heading was, so no existing button moves. It is named **Scene range** for accessibility and tooltips. Page Up and Page Down change the visible range; they are unused in Song view. The range follows the selected scene when the scene list, Duplicate, Delete, Left, Right, undo or redo changes the selection, so those operations cannot leave the selection hidden. Browsing a range with the control or Page keys does not change the selection; the selection outline is omitted when the selected scene is outside the visible range. Playback never moves the view, and the range control shows the playing range when it is not visible. Scene numbers, titles and tooltips use the real 1–64 number. Dragging a scene number moves it only inside the visible range; Left and Right cross range boundaries. Parked scenes beyond the song length remain in memory and in schema 8.

Live takes keep the same tag rule across 64 scene words. A reader stops at the first word whose take id differs from the current take, so a shorter take after a longer one never exposes the older tail. On the 32-bit take-id wrap, `arm()` clears all 64 words on the message thread before reusing id 1. The status and guide texts show 64 scenes.

## Schema 8

Schema 8 is still unreleased, so it is extended instead of adding schema 9. The single encoder writes schema 8 when a pattern page is used as before, or when `song.length > 16`, or when any scene after the 16th differs from the default four A clips, one bar, no step override and no carry. Otherwise it keeps schema 5, 6 or 7 with exactly 16 scenes, byte-identical to the previous encoder.

In schema 8 `song.length` is 1–64 and `scenes` has 16–64 entries: write up to the last scene that is inside the length or is not default, but at least 16. Missing entries load as default scenes. Loading rejects 15 or 65 entries, length 65, and a length greater than the entry count; schema 8 files with 16 entries written by B1 still load. Schemas 3–7 still require exactly 16 entries and length 1–16.

The worst valid project still fits the 4 MiB limit. Four tracks of 32 lanes × 16 banks × 64 steps with 54-byte step arrays take 1,769,472 bytes; 64 maximum scene objects add at most 64 × 57 + 63 = 3,711 bytes. A project with every pattern filled and all 64 scenes at maximum encoded to 1,290,852 bytes, leaving about 2.9 MiB headroom below 4 MiB.

## Export arithmetic and limits

Pattern-mode WAV choices remain 1–128 bars; song mode renders up to 512 bars. `Wave::write` no longer caps song durations at 128 bars. `waveFrames()` computes musical frames in 64-bit integers and `waveSizes()` computes data and RIFF byte counts. The longest case is 64 scenes of 8 bars (8,192 sixteenths) at 40 BPM and 96 kHz with the 30-second tail: 294,912,000 musical frames plus 2,880,000 tail frames is 297,792,000 frames, or 2,382,336,000 data bytes and a RIFF size of 2,382,336,050 for 32-bit stereo float. Both fit an unsigned 32-bit header field; 24-bit and 16-bit are smaller. Frame and loop counters use 64-bit values. `AtomicFile::patch` and stem padding seek with `_fseeki64` on Windows and `fseeko` elsewhere so file offsets are not limited to Windows' 32-bit `long`. A unit test checks this maximum arithmetic without rendering the file.

MIDI export handles the full song length: a 129-bar test song at 300 BPM exports all 129 notes with the swung endpoint matching the WAV duration. MIDI import is unchanged and still starts at bar 1–128.

## Memory and poll cost

`sizeof(Session)` is 2,296 bytes with the larger song. `SessionHistory` keeps at most 128 past or future snapshots plus the current one: 129 × 2,296 = 296,184 bytes (about 289 KiB) plus small deque overhead. `TimelineView::poll()` calls `SessionHistory::record()` at 30 Hz, which reads and compares one session; in Release with 64 full scenes it measured about 1.2 µs per poll.

### Alternatives considered

- Keep 16 scene words and swap pages for playback. Rejected: playback would have to cross two atomics safely.
- Store a heap-allocated timeline and swap pointers. Rejected: the audio callback cannot allocate or free and the bounded fixed copy is simpler.
- Add schema 9 for long songs. Rejected: schema 8 is unreleased and one encoder covers both B1 and B2.
- Render long WAVs in 32-bit frame offsets. Rejected: 32-bit signed offsets and Windows `long` seeks do not cover the maximum case.
