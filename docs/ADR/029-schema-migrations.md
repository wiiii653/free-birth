# 029 · Schema migrations

Loading a project now moves the parsed JSON document through one small step per schema version, 1 → 2 through 7 → 8, and then one decoder reads only the schema 8 form. The old decoder mixed eight versions with flags (`legacy`, `live`, `sound`, `sampler`, `expanded`, `pages`), so every new version touched several branches. The chain keeps each version's rules in one place and lets the fixtures from [tests/fixtures/projects](../../tests/fixtures/projects/README.md) prove that users still get the same project and the same saved bytes.

## Chain

`Project::load` parses the file once, including the duplicate-key, null-byte and nesting checks, then calls `migrateProject` in [src/project/Migrate.cpp](../../src/project/Migrate.cpp). That function checks `schemaVersion`, `appVersion` and `routing`, applies a check that belongs only to an original schema 6 file, and dispatches into these functions:

| Step | What the version changed |
| --- | --- |
| `migrateV1toV2` | Validates empty version 1 effects/automation/assets, adds swing 50, seed 338, neutral effect values and automation lanes, and appends 100, 1, −1, −1 to six-field steps |
| `migrateV2toV3` | Adds the default song (length 4, 16 default scenes) and 16 unassigned MIDI controls, replacing ignored keys |
| `migrateV3toV4` | Adds scene step override 0 and carry false, pattern resolution 0, and step shift 0 and protect false |
| `migrateV4toV5` | Adds the default sound bus and neutral synth layers |
| `migrateV5toV6` | Validates empty version 5 sample references; schema 6 has no other document change |
| `migrateV6toV7` | Adds voicing 0 to all four pattern tracks, replacing any ignored value |
| `migrateV7toV8` | Applies version 7 song, clip, pattern, bank, step-length and selection limits; converts rest clip 4 to −1, expands four banks to 16 with `null` defaults, and removes ignored send fields |

Each function takes a `nlohmann::json` document by value and returns the next version, and `migrateProject` moves the document from step to step. The large step arrays and banks are not copied wholesale; the schema 7 → 8 step moves the four existing banks into the new 16-entry array. After the chain, the single decoder in [src/project/Project.cpp](../../src/project/Project.cpp) reads only schema 8: 12-field or 15/13-field lock steps, optional `delaySend`/`reverbSend` (missing means zero), 16–64 scenes and `null` banks. The `.fbkit` reader is unchanged.

## Version rules and later fields

A file is judged by its own version before migration fills or replaces anything. Checks that belong only to an older version stay in or before that version's step: empty references in schemas 1–5 and nonempty references in schema 6; empty version 1 effects and automation; 6, 10 or 12-field old step arrays; 4 banks and `selected` 0–3 in schemas 1–7; 16 scenes, length 1–16 and clips 0–4 in schemas 3–7; required voicing in schema 7. A broken old file cannot become valid because a migration supplied a default over a bad value. The same error messages as before are used.

Fields introduced by a later version are ignored in older files, as before. A migration therefore writes the new version's defaults over keys that belong to a later version instead of keeping what it finds: schema 1 overwrites `swing`/`seed` and effects, schema 2 overwrites `song`/`midiCC`, schema 3 overwrites scene steps/carry and resolution, schema 4 overwrites `sound`, schema 6 overwrites `voicing`, and schema 7 removes ignored `delaySend`/`reverbSend`. Array shapes from later versions are not ignored: a schema 5 file with 17 scenes, a 15-field step or a null bank still fails with its old message, just as it did before.

## Differential check

The decoder before this refactor and the new decoder were built as separate libraries and given the same 2,000 deterministic random documents for each fixture schema (seed `20261217`; 18,000 documents across the nine fixture origins, covering schemas 1–8). Documents included valid files, removed fields, wrong types, out-of-range numbers, wrong array sizes, injected later-version fields and swapped version numbers. Both decoders accepted the same documents with identical saved bytes (two independent 64-bit hashes and length matched) and rejected the same documents. Some rejections differed only in message text when a document had two independent faults, including schema number swaps across incompatible shapes: the old decoder reported whichever field it reached first, while a migration step reported its earlier structural check. Those order-only cases were listed separately; no accept/reject or saved-byte difference remained. The differential harness is not committed.

## Golden fixtures and expected files

The fixtures under `tests/fixtures/projects/` were written by the real release code, not by hand: tag `0.3.0` (schema 1), `0.4.0` (2), `0.5.0` (3), `0.7.0` (4), `0.8.0` (5), `0.10.0` (6), `0.12.0` (7), `1.0.0-rc.1` (7) and this branch before C1 (8). Temporary Git worktrees were built engine-only, a scratch generator filled every field of that schema with non-default varied values and called that release's `Project::save`, and the schema 6–8 fixtures collected five tiny original 8 kHz WAVs in `FreeBirth Samples`. The fixtures and generated WAVs are read-only test inputs.

Each `.expected` file records the bytes written by loading its fixture with the unchanged 1.1.0-beta.1 decoder and saving with the unchanged encoder, with only `appVersion` replaced by `0.0.0`. The tests compare the loaded Project field by field and compare the re-saved bytes after the same `appVersion` normalisation. No rendered-audio hash is stored: renders are deterministic on a build but cross-compiler bit identity is not promised. `.gitattributes` marks the project, expected and WAV fixtures as binary/`-text` so Windows checkouts keep the exact bytes.

Do not regenerate fixtures or edit `.expected` files merely because `appVersion` or the encoder changed. Change them only for a deliberate, reviewed format decision or a new fixture, and record the reason in the commit. A deliberate save-format change must include the expected-file diff.

## Adding version 9

1. Add `migrateV8toV9` (and its header declaration only if it is exposed) beside the other steps. It returns the schema 9 document and validates only what the version actually changes; rules that schema 9 keeps unchanged stay in the single decoder (schema 9 repeats all schema 8 rules except the new fields). Move, do not copy, large arrays.
2. Raise the supported range in `migrateProject` from 8 to 9 and add the `case 8` fallthrough to the new step. Keep earlier steps unchanged.
3. Put the new optional and required fields in the single schema 9 decoder, with missing-field defaults only where schema 9 allows them.
4. Add a real fixture from the release that writes schema 9 plus its `.expected` file, extend the golden fixture test table, and update the schema documentation, this ADR and `CHANGELOG.md`.
5. Run a differential check against the previous decoder and measure load time for the largest schema 5, 7, 8 and 9 projects. Do not edit older fixtures or `.expected` files for the new version.

Version 9 now exists: E1 added `migrateV8toV9`, keeps schema 8's published rules frozen by leaving unchanged validation to the schema 9 decoder, removes stray later `crunch` keys (tolerating wrong mixer-track container types for the decoder to reject), raises the supported range to 1–9 and puts the optional per-track `crunch` field in the single schema 9 decoder. Schema 9 stays open for changes until a 1.2 build is published; see [ADR 033](033-track-crunch.md).

## Alternatives considered

- Keep the flag decoder and add another flag per version. Rejected: every new version would keep modifying old branches and the rules would remain hard to audit.
- Decode each old version directly into a typed struct, then upgrade structs in memory. Rejected: it duplicates a full parser per schema and makes the exact old error messages harder to preserve.
- Keep the old fields in a schema 8 document and let the new decoder guess which version wrote it. Rejected: it breaks the rule that later-version keys are ignored and lets a malformed old value reach the new decoder.
- Store fixtures gzipped to save repository space. Rejected: readable `.fbproj` and `.expected` files make a failing byte comparison inspectable, and Git and the source archive already compress them.
- Add a rendered-audio hash to the golden test. Rejected: exact sample bits are not promised across compilers; field and saved-byte equality already proves the loaded state.
