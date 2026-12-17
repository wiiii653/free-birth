# 025 • Pattern pages

Give each track 16 patterns: banks A–D on four pattern pages. Slot index is `(page - 1) × 4 + letter`, so old slots 0–3 remain page 1 and existing projects keep their meaning. Page 1 labels stay `A`–`D`; other pages use `A2`, `C4` and so on through one helper, `Pattern::label`. Pattern pages are separate from the 16-step view pages.

## Interface and playback

The sidebar letter buttons act on the visible pattern page. A small page control sits beside them; changing it only changes the view, and picking a letter selects that slot. Selecting a track shows the page of its selected pattern. Comma and full stop change the pattern page in the step editor and Live; they are free in other views and text entry. Live pads show the visible page for all four tracks, A–D keys launch that page, and a status line names any sounding, selected or queued pattern on another page. Song clicks cycle A–D of the visible page then rest; a clip from another page first moves to A of the visible page. Shift-click reverses the cycle, and Ctrl/Cmd-click opens the clip's pattern and page. Capture still stores each track's selected slot. The song stays at 16 scenes.

## Scene and take packing

Internal `Scene::rest` is `-1`. `Scene::pack` uses 32 bits: four 5-bit clip fields (`0–15`, `16` means rest), 3 bits for `bars - 1` (1–8), 8 bits for duration (0–128) and one carry bit. Timeline stores each scene in one lock-free 64-bit atomic word. `Take` stores the scene in the lower 32 bits and a 32-bit take id in the upper 32. A reader stops at the first word whose id differs from the current take, so a new take never exposes old scenes. Take ids wrap after `2^32` recordings; on wrap, `arm()` clears the 16 scene words on the message thread before reusing id 1. Any concurrent old writer still carries the previous id and cannot match the new take. Engine slot requests keep the quantum above four slot bits, and dispatch rejects rest instead of indexing the lengths array. Changes stay allocation-free and lock-free in the audio callback.

## Schema policy and limits

Internal rest maps to stored clip `4` when reading or writing schemas 3–7, and to `-1` in schema 8. Save writes the lowest schema that represents the project: schema 8 only if a pattern on pages 2–4 is not default (length 16, all steps default), a selected pattern is on pages 2–4, or a song clip refers to pages 2–4. Otherwise it writes schema 5, 6 or 7 with four banks as before. Schema 8 has exactly 16 banks, writes default patterns as `null`, allows selected 0–15 and clips 0–15 or rest `-1`, and always includes `voicing` and `assetReferences` (which may be empty). Loading rejects wrong bank counts, clip 16, clip −2, selected 16 and null banks in schemas 5–7. Versions before 1.1 refuse schema 8 with their existing unsupported-version message. New projects and starter content remain on page 1; `New` clears all 16 patterns.

The project file limit rises to 4 MiB; kits stay at 1 MiB. The worst valid project has 4 tracks with 4 + 4 + 13 + 11 = 32 lanes, 16 banks and 64 steps per lane. A worst-case step array is at most 54 JSON bytes, so step arrays take 16 × 32 × 64 × 54 = 1,769,472 bytes; punctuation, bank wrappers, sample names and remaining fields bring the worst case below 2 MiB. Four MiB leaves headroom. A filled benchmark project encoded to 1,288,023 bytes. One direct text encoder writes schemas 5 to 8; `nlohmann::json` still parses loaded documents and quotes strings, so invalid UTF-8 fails a save before any file is replaced. Save validates the project, encodes, checks the size, collects samples and writes atomically. Schemas 5–7 stay byte-identical to the previous encoder. With every pattern filled in a Release build, encode took 3.36 ms versus 18.14 ms before optimization, capture 0.64 ms and comparison 0.08 ms.

## Memory cost

`Pattern::slots` grows from 4 to 16, so `sizeof(Engine)` grows from 239,752 to 448,904 bytes (438 KiB). The application owns its `Device` and `Engine` on the heap, as does the offline renderer; tests that keep two engines alive also allocate them on the heap. A single engine on the main thread remains below the 1 MiB Windows stack limit.

## Alternatives considered

- Keep 3-bit clips and add a second atomic word for pattern bits or rest. Rejected: two words cannot be updated atomically together, and Take already needs a tag.
- Use a mutex around scene publication. Rejected: the audio callback forbids locks and waits.
- Always write schema 8 as soon as pages exist in memory. Rejected: it would needlessly stop pre-1.1 versions opening untouched page-1 projects.
- Store rest as `16` internally instead of `-1`. Rejected: `-1` matches schema 8 directly and makes an accidental index fail visibly; pack still maps it to 16.
- Raise every file limit to 4 MiB. Rejected: kits remain bounded by 1 MiB.
