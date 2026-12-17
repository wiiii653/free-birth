# 023 • Project extension and drum track names

Use `.fbproj` for FreeBirth projects and name the user-visible drum tracks **Drum 08** and **Drum 09**. The product stays "FreeBirth"; the application name and bundle ID are unchanged. Public name clearance for "FreeBirth" itself remains open and is the user's call.

## Context and trademark rationale

The old `.rbnext` extension, and the Roland-style numbers on the two drum tracks, point at third-party trademarks. Project names and visible labels are harder to change after users have files and habits, so A3 makes both changes before the 1.0.0 final release while keeping existing files compatible. `.fbproj` also matches the existing `.fbkit` kit and `.fbroutes` routing extensions.

## Project extension decision

Plain Save and Save as write `<name>.fbproj`. A chosen name without an extension gets `.fbproj`, and AtomicFile keeps backups as `<name>.fbproj.bak`. The JSON schema, field names and schema versions stay unchanged; there is no schema bump or file-content change.

Open accepts `*.fbproj;*.fbproj.bak;*.rbnext;*.rbnext.bak`. A backup opens as a recovered, untitled project as before. A `.rbnext` file opens as a normal document at its original path, not as a recovered copy merely because of its extension. Legacy `.rbnext` files load exactly as before.

### Legacy-save rule

Plain Save on a legacy `.rbnext` document writes `<same stem>.fbproj` next to the original and moves the document's path to that new file. The `.rbnext` file is left untouched. If a different `<same stem>.fbproj` already exists beside it, Save refuses with a clear error instead of overwriting it, and asks the user to use **Save as**. Save as remains the explicit way to choose any other destination or overwrite an existing `.fbproj`.

### Recovery

Recovery checkpoints move from `Recovery.rbnext` and `Recovery.rbnext.bak` to `FreeBirth/Recovery.fbproj` and `FreeBirth/Recovery.fbproj.bak` in the application data directory. On startup the app tries `Recovery.fbproj`, `Recovery.fbproj.bak`, `Recovery.rbnext` and `Recovery.rbnext.bak`, in that order, restoring the first readable file. Saving or discarding clears both the current and legacy names so an old checkpoint cannot return later.

### Alternatives considered

- **Keep `.rbnext`**: avoids changing files, but keeps the association with a third-party product name in every saved project.
- **`.freebirth`**: descriptive, but long and unlike the existing short `.fbkit` and `.fbroutes` family.
- **`.fbsong`**: clear enough, but says "song" even though a project stores patterns, sound, mixer, automation, routing mappings and optional sample assignments as well as a song.
- **`.fbproj`**: short, consistent with `.fbkit` and `.fbroutes`, and clearly a project. Selected.

## Drum track names decision

Every person-visible name changes without touching saved-file identifiers:

- Track tabs and labels use `Drum 08` and `Drum 09`. Compact column and routing buttons use `D08` and `D09`. The editor and Sampler headings use `DRUM / 08`, `DRUM / 09`, `DRUM 08` and `DRUM 09`.
- Error text and accessibility titles use the new names.
- MIDI file track names are `Drum 08` and `Drum 09`.
- Stem files are `03-Drum-08.wav` and `04-Drum-09.wav` beside the unchanged Acid stems.
- The demo routing presets use `Acid A and Drum 08`, `Acid B and Drum 09`, `Synths and Drum 08` and `Synths and Drum 09`. Future demo packs ship drum kit files and project files with the new names.

### Compatibility

Internal identifiers (`Kit::round`, `Kit::punch`), JSON keys, schema versions, kit formats and routing file formats are unchanged. Existing `.fbkit`, `.fbroutes` and project files load unchanged, and user-named kit or routing files keep their names. The visible rename is presentation and export naming only; audio and engine behaviour do not change.
