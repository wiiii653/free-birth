# Changelog

## Unreleased

- The next stable version will be 1.2.0. There will be no 1.0.0; 1.0.0-rc.1 stays available.

- **The app is now called Natterjack** instead of FreeBirth. On first start it copies your favorites, MIDI routing presets and recovery copy from the old settings folder, which stays as it was. Projects and kits keep their file types and open as before. Saving collects samples in **Natterjack Samples**; the old **FreeBirth Samples** folder is still read. FreeBirth 1.1.0-beta.1 does not look in the new folder, so it shows those samples as missing. See [ADR 039](docs/ADR/039-product-name.md).

- Fix **C** in Live, which closed Live and opened Chip instead of launching pattern C.

- Keyboard focus now includes the header in the F6 cycle. Synth rows and the drum grid use arrow navigation. Controls expose contextual names, choice and toggle states, slider values and short status announcements.

- Make the window responsive and keep text readable. Below the standard 1260 × 726 canvas the right column folds into a side panel (**Panels** or **I**), and short windows slim the transport and move Help and License to the header. The minimum window is 880 × 600, text is never below 11 logical pixels or squeezed below 80% width, windows resize freely and Ctrl/Cmd +, -, 0 step through layouts. HiDPI windows draw the Sampler waveform at physical resolution and show the window icon at the desktop scale; PNG and ICNS icon sizes are shipped with the package. See [ADR 037](docs/ADR/037-responsive-layout.md).
- Add a third original factory kit, **Pixel**, to the Sampler's Factory list, previews, pads and both drum tracks. Its 13 one-shots are built only from stepped square sweeps, the chip shift-register noise and 3 dB stepped volume; Ember and Prism are unchanged. Add six chip voice presets after the old eight: **Square lead**, **Thin pulse**, **Chord ladder**, **Grit bass**, **Buzz bass** and **Noise sweep**. A preset sets the synth and chip settings together in one undo step, the old eight still reset the chip settings, and presets do not change Mono/Poly or Crunch. Projects using Crunch or the chip voice need schema 9 and do not open in 1.1.0-beta.1; Pixel saves as ordinary collected samples. See [ADR 035](docs/ADR/035-chip-drums.md).
- Add a **Chip voice** to Acid A and Acid B in the Chip view: switch each synth from its saw/pulse oscillators to divider-snapped squares and pulses, gritty shift-register tones, 17-bit noise, buzzing 32-level ramps, stepped or fading volume and fast arpeggios (octave, minor, major, fourth, seventh and Poly chord). With Filter Off the chip waveform skips Drive, the low-pass, Sub, Saw II and the filter LFO; Filter On keeps them. Existing projects and renders with Chip Off are byte-identical. Projects using Chip save schema 9 with an optional `instruments.chip` member; a second provisional schema 9 fixture and fuzz seeds cover it. See [ADR 034](docs/ADR/034-chip-voice.md).
- Add **Crunch**, a per-track insert effect in the new **Chip** view (press C or click Chip). Each track gets stepped sampling rates from 50066 down to 6258 Hz or full rate, 8-bit/4-bit/16-step levels, push up to 24 dB, a 7 kHz output filter and ±12 dB tone shelves, all blended by mix. Crunch sits before the track fader, so stems include it while master bypass does not. At mix 0 it is skipped bit for bit. Projects with non-default Crunch settings use schema 9; every other project saves and renders as before. See [ADR 033](docs/ADR/033-track-crunch.md).
- Pattern edits that touch several steps or rows, such as paste, clear, restore, mutate, undo/redo, kit and voice pastes, piano-roll pastes and take edits, now reach playback as whole patterns. A playing block can no longer mix old and new steps, rows, locks or pattern lengths. Paste and Double keep their existing undo entries (one for a synth, one per drum row) and undo still leaves the changed length in place. See [ADR 032](docs/ADR/032-whole-pattern-publication.md).
- Development builds now report version 1.2.0-dev in the app, saved projects, the timing report and archive names. The guide images were retaken with the new label.
- Give each MIDI output its own worker, so a stalled device no longer delays the other output or holds up Stop, Panic, route changes, opening a project or quitting. A stopped output is reported by output number and device name, a held device cannot be reopened while its stalled worker still owns it, and the number of abandoned workers is limited. If one split output overflows, only that output stops and the other keeps playing; stop, then apply the routing again or reconnect it to restart it. Single-output overload still closes the output. Existing routing, timing, presets, projects, MIDI files and exports are unchanged. See [ADR 031](docs/ADR/031-midi-workers.md).
- Replace the project loader's overlapping schema flags with stepwise schema 1→8 migrations and add golden project fixtures from releases 0.3.0 through 1.1.0-beta.1, covering schemas 1–8 and 1.0.0-rc.1. Loading, saved bytes and existing malformed-file messages stay unchanged. See [ADR 029](docs/ADR/029-schema-migrations.md).
- Add continuous fuzzing for project, kit, WAV, MIDI and routing files, with committed malformed-file cases replayed in the normal tests. No saved format, accepted file or audio output changed; see [ADR 030](docs/ADR/030-fuzzing.md).

## 1.1.0-beta.1 · Groove depth (test version)

- Licensing: the README now starts with what is MIT and what is AGPLv3, and the AGPL text is in the repository as `LICENSE-AGPL`. Desktop archives gain `notices/Additional.txt` with four third-party notices that were only in the bundled sources. A license gate checks every archive in packaging, in CI and before a release. See the [license audit](docs/DEPENDENCIES.md#11-license-audit).
- Add per-track Delay and Reverb sends, 0–100% and post-fader, feeding a shared stereo delay and reverb separate from the master rack. The returns pass through the master rack, bypass keeps sends audible, Feedback and Decay automation apply, and Live gestures stay on the master rack. The right mixer button switches between **Mixer** (gain/pan) and **Sends**, with a lilac dot when sends are active behind the mixer view. Stems stay dry and byte-identical whatever the sends are; the mixed WAV and Tail include the send returns. Schema 8 stores `delaySend` and `reverbSend` per track only when a send is above zero, and all-zero sends keep earlier bytes. See [ADR 028](docs/ADR/028-track-sends.md).
- Retake all guide images with the pattern pages, scene ranges, lock buttons and mixer sends, and add one of the Sends view.
- Add more per-step parameter locks. Synth steps gain decay (20–1200 ms), env mod and accent locks; drum rows gain a level lock that also scales built-in and custom samples without changing outgoing MIDI velocity. The lock labels become buttons that choose which lock each slider edits, with a menu, hidden-lock dot and tooltips; synth and drum choices are session-only. Schema 8 writes longer steps only when a new lock is set, older schemas stay unchanged and existing locks render the same. See [ADR 027](docs/ADR/027-more-locks.md).
- Raise songs and Live takes to 64 scenes, up to 512 bars. Song view keeps its 16 columns and adds a compact scene range control for **Scenes 1-16** through **Scenes 49-64**; Page Up and Page Down change the range, scene numbers use the real 1–64 value and dragging stays inside the visible range while Left and Right cross ranges. Browsing does not change the selection, and the range control reports when another range is playing. Parked scenes survive shortening and saving. Schema 8 is extended for 16–64 scene entries while older projects keep schemas 5–7 with 16 scenes. WAV, stem and MIDI exports handle long songs with 64-bit frame and header arithmetic and 64-bit file seeks. See [ADR 026](docs/ADR/026-long-songs.md).
- Add four pattern pages with 16 patterns per track. Banks A–D stay on page 1; other pages show labels such as A2 and C4. The sidebar page control, comma and full stop, Live pads and Song clip cycling use the visible page, while old page-1 projects keep their meaning. Schema 8 stores page 2–4 content, selected patterns and clips; projects that only use page 1 still save as schemas 5–7, and versions before 1.1 refuse schema 8. The project file limit rises to 4 MiB while kits stay at 1 MiB. See [ADR 025](docs/ADR/025-pattern-pages.md).
- Windows: start without the Microsoft Visual C++ Redistributable. The runtime is now part of `FreeBirth.exe`, and packaging rejects a build that needs the separate DLLs.
- Fix guide links in the desktop archives. The guides now sit in `docs` with their screenshots, `examples/Stage.fbroutes` is included and links to other repository files open the matching commit on GitHub.
- Rebuild the demo pack with `.fbproj` songs, `Ember 08.fbkit`, `Prism 09.fbkit` and Drum 08 and Drum 09 names throughout. The songs sound the same. Add `packaging/demo_pack.py` to repeat the rebuild for each release.
- Widen the duration box so "Song 16 bars" is no longer cut off beside the new Tail toggle.
- Split the README into a quick start, a user guide ([docs/GUIDE.md](docs/GUIDE.md)) and a MIDI guide ([docs/MIDI.md](docs/MIDI.md)). Desktop archives now include both guides, and the release checks verify them.
- Refresh all 15 documentation screenshots from the release build and add `packaging/screenshots.sh` to retake them under a private Xvfb display, virtual audio sink and virtual MIDI receivers.
- Document the automatic macOS ad-hoc seal, the CI seal and launch checks, first-launch Gatekeeper steps, the untested Developer ID and notarization path and the updated release checklist in [docs/RELEASE.md](docs/RELEASE.md).
- Add 16-bit TPDF dither and an optional effect tail to WAV and stem exports. Tails follow delay and reverb below −90 dBFS, cap at 30 seconds and share an equal frame count across stems. Both options default off and are not saved in projects. See [ADR 024](docs/ADR/024-export-quality.md).
- Route all 16- and 24-bit samples through one clamped quantizer so integer renders and stems stop at symmetric full scale instead of wrapping. 32-bit float stems remain unclipped.
- Projects now use the `.fbproj` extension. Projects saved by 1.0.0-rc.1 and earlier use `.rbnext` and still open; plain Save writes a sibling `.fbproj` and leaves the legacy file untouched, refusing to overwrite an existing sibling and offering Save as. Recovery checkpoints move to `Recovery.fbproj` and `Recovery.fbproj.bak`, while old `Recovery.rbnext` files still restore.
- Rename the user-visible drum tracks to Drum 08 and Drum 09, with D08/D09 compact labels, matching MIDI track names and stems `03-Drum-08.wav` and `04-Drum-09.wav`. Internal kit identifiers, JSON keys, schemas and existing kit, routing and project files are unchanged. See [ADR 023](docs/ADR/023-project-extension.md).
- CI now runs Linux Debug AddressSanitizer + UndefinedBehaviorSanitizer engine tests, a ThreadSanitizer stress test, a warnings-as-errors app build and the Xvfb UI smoke test. The smoke job uploads logs and a screenshot when it fails.
- Add `FREEBIRTH_SANITIZE` and `FREEBIRTH_WERROR` CMake options, the `engine_threads` concurrency stress test, and fix shadowed local names in first-party code.
- macOS packaging ad-hoc signs the complete app before writing the archive and manifest, verifies the seal, and fails instead of shipping an unsigned bundle.
- The macOS CI job launches the extracted app and confirms the executable contains both arm64 and x86_64.
- macOS downloads are universal2 for Apple Silicon and Intel and use the `macOS-universal` archive suffix.

## 1.0.0-rc.1 · M20 release candidate

- Show the full release candidate version in the app, project metadata and signed desktop archives.

## 0.20.0 · MIDI loopback timing

- Compare two clock returns in Song with Timing check. See the median gap, jitter and all 96 pairs. Copy a report without device names.
- Stop early, reconnect or repeat a test without changing your output assignments. Incomplete or irregular runs give a diagnostic instead of a timing recommendation.
- Try Glass Harbor and Velvet Circuit in the demo pack.

## 0.19.0 · Independent MIDI timing

- Adjust output 2 separately or keep it linked to output 1. Compare both estimated leads in Split MIDI before applying changes.
- Keep an independent second offset when recalling a preset. Reset restores linked timing at zero. The audio timeline and file exports stay unchanged.
- Try Signal Lake and Orbit Lines in the demo pack.

## 0.18.0 · Dual MIDI outputs

- Route each part to one of two MIDI devices. Send clock to either or both with the same offset.
- See output numbers on the Song track buttons. Keep the split across channel swaps and preset recall. Disconnecting disarms Clock.
- Try Copper Sky and After Hours in the demo pack.

## 0.17.0 · Selective MIDI preset import

- Choose individual setups from a routing file. Review five at a time beside the current routing. Checkboxes keep their state when you change pages.
- Import a smaller selection when the whole file would exceed the 32-slot library. Add saves the checked rows in file order. Recall stays manual.
- Try eight Stage.fbroutes setups with Silver Current and Night Ferry in the demo pack.

## 0.16.0 · Portable MIDI routing

- Export a single saved setup or the whole library as a `.fbroutes` file. Review incoming channels, track switches and timing before adding them.
- Skip exact matches and keep both versions when names clash. Cancel without changing the library. Recall stays manual.
- Try Glass Harbor and Neon Circuit with three routing setups in Stage.fbroutes. Song files and MIDI exports keep their previous formats.

## 0.15.0 · MIDI routing presets

- Save up to 32 named setups in Song. Compare four channels, track switches and timing offset before recall. Your output port and Clock switch stay unchanged.
- Rename, update and delete local presets across launches. Edits keep a backup and refuse to overwrite unreadable or changed libraries.
- Try Signal Garden and Late Train from the new demo pack. Projects and MIDI file exports keep their previous formats.

## 0.14.0 · MIDI routing and timing

- Choose channels 1–16 for each track in Song. Occupied channels swap. Panic releases notes on their original channels even after a routing change.
- Align live notes and clock with one adjustable offset. The lead display shows the nominal delay and indicates when an advance reaches the minimum. Reset restores the default map and timing.
- Keep the live setup across songs while disconnecting the port and disarming Clock. MIDI files and saved projects remain compatible. Play Orbit Shift and Night Signal from the new demo pack.

## 0.13.0 · Live MIDI output and clock

- Press T and select a MIDI output. Send any combination of the four tracks on channels 1, 2, 10 and 11. Clock can independently send Start, 24 pulses per quarter and Stop.
- Output follows pattern and song playback, polyphonic gates, groove, live fills, mute and solo. Panic releases outgoing notes. The port stays out of project files and disconnects on project replacement.
- Improve the contrast of active buttons during playback. Add Pulse Courier and Blue Relay to the downloadable demo pack.

## 0.12.0 · Four-voice synths and chord editing

- Play and record up to four notes on each synth. Each note has its own gate, slide, filter and step settings. Mono remains the default.
- In the piano roll, select a voice with J or K. Turn a note or phrase into a chord with 12 shapes, preview the result and undo it in one edit.
- Exchange chords over MIDI files. Expanded synths use schema 7. Returning to Mono preserves the other voices. Existing mono sessions keep their format.
- Try Glass Arcade and Violet Hour in the demo pack.

## 0.11.0 · Piano roll and song editing

- Press P to edit either acid part. Draw sustained notes, drag a selection, transpose, resize, repeat and copy phrases between banks. Use scale highlighting, Snap, Ghost and Follow. Edit velocity, end gate, chance, timing, ratchets, accent and slide.
- Press T to select, capture, duplicate, delete or drag scenes. Set a precise length in sixteenths. Carry unchanged clips into the next scene. Ctrl/Cmd-click a clip to edit its bank.
- Playback reads a consistent arrangement when scenes change. MIDI files now end on the same swung sixteenth as the mix, including songs with an odd number of steps. Existing projects keep their format.
- Try Counterpoint and Night Ferry in the demo pack. Both include editable projects, original one-shots, kits and MIDI and WAV renders.

## 0.10.0 · Sampler and custom drum kits

- Press B to browse, search, preview and favorite WAVs. Drop a file on a drum pad in Keys or Sampler. Try two original kits, Ember and Prism.
- Trim the waveform, zoom and pan. Adjust attack, fade, pitch, decay, gain and level. Reverse and normalize without changing the original WAV. Undo or redo a pad edit or whole kit.
- Exchange reusable 808 and 909 kits. Sample projects use schema 6 and collect audio beside the project in FreeBirth Samples. Relink missing files. Projects without custom samples still write schema 5.
- The demo pack includes two editable songs with their samples, kits and WAV and MIDI renders.

## 0.9.0 · Live playing and MIDI recording

- Press R for a two-octave piano and velocity-sensitive drum pads. Play using the computer keyboard, mouse or a MIDI controller.
- Record into a pattern with a count-in, metronome, adjustable quantization and overdub. Undo a complete pass across drum rows. Panic releases notes and stops playback.
- Import a section of a MIDI file into the selected bank. Export patterns or a complete song as four MIDI parts with a tempo track.
- Native projects remain on schema 5. Notes, ties and timing shifts use the existing step fields. The click stays out of exports.

## 0.8.0 · Sound design and dynamics

- Press V to edit either synth. Add a sine sub, blend a detuned second saw, shape the pulse and modulate cutoff. Four new voice presets keep the current sequence.
- Choose soft saturation, hard clipping or wavefolding. Add stereo chorus and parallel compression. Five master presets include a clean setting.
- Monitor gain reduction, compare the whole rack with bypass and undo changes from Sound or Song.
- Save schema 5 projects. Schemas 1–4 open with the new layers and processors dry. Existing Drive automation and MIDI assignments keep their original destinations.

## 0.7.0 · Live performance and groove

- Press L for 16 launch pads with playable startup variations, four launch boundaries and visible pending changes.
- Record launches into an editable song. Recorded scene changes preserve the phase of unchanged tracks. WAV and stem export include partial bars.
- Set independent track resolutions and shift individual hits early or late. Protect important steps, mutate one row or bassline and undo the result.
- Hold a tom fill, snare roll, echo or reverb without changing saved settings.
- Open project schemas 1–3 and save schema 4. Use Save as to preserve an older copy.

## 0.6.0 · Desktop release checks

- Resize the workspace, jump between sections with F6 and edit or reset a focused slider from the keyboard.
- Press F1 for a shortcut guide and live device diagnostics. Copy the report to the clipboard when troubleshooting.
- Read explicit On, A and S markers and contextual step labels. Keyboard focus has a distinct double outline.
- Each desktop package includes a file manifest, a render profile, component notices, an original icon and a release checklist. CI verifies the executable architecture, project sources, license files and checksums before upload.
- Project schema 3 and the sound engine are unchanged.

## 0.5.0 · Song and MIDI

- Chain up to 16 scenes, set independent bank references or rests, and repeat each scene for up to eight bars.
- Learn channel-specific MIDI controls, follow external clock and pause on clock loss. Stop locally to return to the internal tempo.
- Undo song, mapping and mixer changes in a separate history.
- Recover unsaved edits after a crash. Open project schemas 1 and 2, save as schema 3.
- Export one song pass or four aligned stereo float stems with per-channel gain, pan, mute and solo.

## 0.4.0 · Swing and effects

- Set a repeatable probability, one to four hits and two sound locks on each step. Swing changes preserve the duration of a sixteenth-note pair.
- Add distortion, three-band EQ, tempo-synced ping-pong delay and stereo reverb to the master mix.
- Automate all eight continuous effects controls in one-bar lanes, with independent automation history.
- Save the seed, locks, swing, effects and automation in schema 2 projects. Open schema 1 with dry, straight defaults.

## 0.3.0 · Projects and stereo export

- Save and reopen a complete four-track session with a recoverable previous version.
- Switch four pattern slots per instrument and edit up to 64 steps per slot. Copy, paste or double a loop.
- Recall factory sounds, mix with gain, pan, mute and solo, and watch per-track peaks.
- Export a snapshot in the background to 16-bit, 24-bit or floating-point stereo WAV.
- Fit the workspace to smaller screens and confirm before discarding changes.

## 0.2.0 · Four tracks

- Added Acid B with an independent square-wave starter part and controls.
- Added two original kits with 24 voices in total, per-hit accent and velocity, drum tuning, decay, level and mutual hat choke.
- Added original procedural samples for the 909-inspired metallic sounds with trim and reverse.
- Added linked transport, independent 1–16 step loops, track mute and history per synth or drum row.
- CI now packages tested desktop applications and matching source on Linux, Windows and macOS. Release archives have detached SSH signatures.

## 0.1.0 · Acid A

- Play and edit an original 16-step monophonic bassline with per-step pitch, velocity, gate, accent and slide.
- Shape saw or square waves with a resonant low-pass, filter envelope, tuning, drive and level controls.
- Undo and redo pattern edits, start with rests or recall the starter loop.
- Switch to a 440 Hz reference tone without losing the pattern position.
- Added deterministic DSP tests and extended the Linux virtual-output test.
- Added the MIT license for original sources and a separate JUCE notice.

### Foundation included in this release

- Introduced the JUCE standalone, output selector, transport, 16-step clock, reference oscillator, gain, mute and peak meter.
- Added CMake builds, unit tests and a Linux audio smoke test.
