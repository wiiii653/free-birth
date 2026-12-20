# ADR 039 — Product name

Call the product Natterjack. FreeBirth pointed at another company's product and is also the name of an existing Linux synthesizer package. The owner chose the new name and renamed the repository in December 2026. No trademark clearance has been done for it.

The window, executables, packages, guides, build options and bundle ID (`local.natterjack.standalone`) use the new name. Earlier decision records, reviews and release notes keep the name that was current when they were written.

## What carries over

- **Settings.** On start the app copies the `FreeBirth` folder in the application data directory to `Natterjack` if that does not exist yet. It copies to a temporary sibling first and renames it, so a failure or a second instance cannot leave half a folder. The old folder is never changed, so an installed FreeBirth keeps working with its own settings.
- **Samples.** Projects, kits and recovery copies collect WAV files in `Natterjack Samples`. Loading looks there first, then in `FreeBirth Samples`. A document refers to samples by ID, not by folder, so the schema does not change.
- **File types.** `.fbproj`, `.fbkit` and `.fbroutes` stay, and `.rbnext` projects still open. The `freeBirthKit` key is part of the kit format and stays.
- **Published downloads.** Files up to 1.1.0-beta.1 keep their names. The license gate, the release check and the macOS repackaging accept both names. The signature namespace `freebirth-release` stays for every release.

## Trade-offs

An app from before the rename does not know the new samples folder and shows those samples as missing. Writing to the old folder would avoid that but keep the old name in every new song. Moving the settings folder instead of copying it would save space, but would take the settings away from an older version still in use.
