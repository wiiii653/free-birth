# Natterjack

[![Build and test](https://github.com/wiiii653/natterjack/actions/workflows/build.yml/badge.svg)](https://github.com/wiiii653/natterjack/actions/workflows/build.yml)
[![Original source: MIT](https://img.shields.io/badge/original_source-MIT-63ebc1)](LICENSE)
[![Desktop app: AGPL v3](https://img.shields.io/badge/desktop_app-AGPL_v3-b9a5ff)](LICENSE-AGPL)
[![JUCE 8](https://img.shields.io/badge/JUCE-8.0.6-ffb24f)](NOTICE.md)

## License

**The MIT license covers only Natterjack's own source code. It does not cover the desktop app.**

- **Original source code and documentation:** [MIT](LICENSE).
- **Desktop app and every download:** [GNU AGPL version 3](LICENSE-AGPL), without warranty, because the app is linked with [JUCE](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md). Each archive contains the complete corresponding source in its `source` folder.
- **Your own builds of the app:** if you distribute them, follow the AGPLv3. The alternative is a [JUCE license](https://juce.com/get-juce/) of your own.

The [licensing notice](NOTICE.md) has the details and the third-party terms.

## About Natterjack

Natterjack was called FreeBirth until December 2026. Your projects, kits and settings [carry over](docs/ADR/039-product-name.md).

Natterjack is a standalone groovebox built in C++20 with JUCE. It opens on a four-track loop with two acid synths and two drum machines. Play four notes at once on each synth, build chords in the piano roll, program up to 64 steps in each of 16 patterns per track, arrange songs of up to 64 scenes, record notes, share MIDI routing presets, send notes and clock to two independently timed MIDI outputs, measure their clock gap, follow an incoming clock and export MIDI, a stereo mix or aligned stems. It also has a chip sound mode on both synths with six chip presets, a per-track Crunch insert and a third original factory kit called Pixel. The app runs offline without a DAW or sample library.

This branch is the development version **1.2.0-dev**. It contains the published test version 1.1.0-beta.1 and later unreleased changes; builds made from it are not releases. There will be no 1.0.0: the first stable version will be Natterjack 1.2.0. See the [changelog](CHANGELOG.md) for what changed.

## Desktop downloads

The published downloads still use the earlier name, FreeBirth. [Download FreeBirth 1.1.0-beta.1](https://github.com/wiiii653/natterjack/releases/tag/1.1.0-beta.1), the newest test version, for Windows x64, Linux x64 (Ubuntu 24.04 build) or macOS (Apple Silicon and Intel). Projects that use its new features do not open in 1.0.0-rc.1. [FreeBirth 1.0.0-rc.1](https://github.com/wiiii653/natterjack/releases/tag/1.0.0-rc.1) is also available; its macOS archive is Apple Silicon only. Extract the archive and open the app. The downloads include the app, corresponding source and notices. No installer is needed.

[Verify the SSH signatures](packaging/README.md) before opening. These are community builds without Windows Authenticode or Apple Developer ID notarization. Your OS may warn or block launch. The GitHub-generated source archives do not include executables.

[Listen to the demo](https://github.com/wiiii653/natterjack/releases/download/1.1.0-beta.1/FreeBirth-1.1.0-beta.1-Demo.wav) · [Get both editable songs and kits](https://github.com/wiiii653/natterjack/releases/download/1.1.0-beta.1/FreeBirth-1.1.0-beta.1-DemoPack.zip)

[Download the four-track MIDI demo](https://github.com/wiiii653/natterjack/releases/download/1.1.0-beta.1/FreeBirth-1.1.0-beta.1-Demo.mid)

## Play your first pattern

![Acid A with active notes, accent and slide markers](docs/images/natterjack.png)

1. Open **Audio**, check the output device and start at low speaker volume. **Space** starts the loop. The amber step number follows playback.
2. Try **Square**, turn up **Resonance**, then sweep **Cutoff**. **Env mod** sets the amount of filter movement and **Decay** sets how quickly it fades.
3. Click a note to select its column. Change the MIDI note, velocity and gate below the grid. MIDI 60 is C4. Click **On** in any column to add a note or rest.
4. Add **Accent** for a louder, brighter note. Enable **Slide** on the source step to glide into the next note. Slide holds through a short gate. A rest ends the connection.

## Program a beat

![Drum 09 with the step editor and stereo mixer visible](docs/images/kit.png)

- Select a track at the top. Each **M** mutes its track while playback advances. The transport's **Mute** silences all four.
- Click a drum cell to add or remove a hit. Shift-click to accent it. Choose a row by name and use **[** and **]** to select a step without toggling it.
- Velocity belongs to a hit. Pitch, decay and level apply to the selected drum from its next hit. The Drum 09 hats, ride and crash also support trim and reverse of their built-in, originally synthesized samples.
- Set **Length** independently for each track. Try 13 steps on Acid B against a 16-step kit. Shortening a pattern preserves the dimmed steps.

## Try the chip sound

![Chip view with Crunch on two tracks and the chip voice on](docs/images/chip.png)

Press **C** to open the **Chip** view. Turn up **Crunch** mix on a track to hear its stepped, filtered and toned lo-fi version; stems include Crunch. Below the track rows, switch **Chip voice** on for Acid A or Acid B and choose a wave, clock, stepped volume, fade, arpeggio and filter. The **Sound** and sidebar preset lists add six chip presets after the original eight, including **Thin pulse**, **Chord ladder** for Poly and **Buzz bass**. In the Sampler, **Factory kits** now includes **Pixel**, an original third kit made from stepped square sweeps and shift-register noise. The [user guide](docs/GUIDE.md#chip-sound-crunch-the-chip-voice-and-pixel) covers the controls and three short recipes.

## Save and export

1. Set each track's gain and pan. **S** solos one or more tracks. **M** always silences its track. Check the master level before exporting.
2. **Save** creates a [Natterjack project](docs/PROJECT_SCHEMA.md) with the tempo, sounds, bank selections, patterns and mix. An asterisk marks changes. The previous save is available as a `.fbproj.bak` file through **Open**. **New** starts with empty patterns. Projects saved by 1.0.0-rc.1 and earlier use `.rbnext` and still open; plain Save writes a sibling `.fbproj` and leaves the legacy file untouched, or asks for **Save as** if that file already exists.
3. Choose 44.1, 48 or 96 kHz, a resolution and a duration in 4/4 bars. **Export WAV** writes the current mix starting at step one, including mutes and solos. The monitor tone is excluded. Export runs offline, so you can keep editing. The last 5 ms fade out and the file keeps your master gain. **16-bit dithered** adds deterministic TPDF dither before clamping; the constant noise floor also dithers digital silence, so a dithered file does not end on an exact zero. 24-bit PCM and 32-bit float ignore dither.

**Song on** exports one full pass at the saved tempo. In Pattern mode, choose the duration in bars. By default delay and reverb stop at the export boundary. Enable **Tail** to keep rings, drum decay and effect repeats after the last musical frame until they stay below −90 dBFS, ending with a 5 ms fade. A still-audible tail stops at 30 seconds with a 1-second fade. A muted project gets the minimum 5 ms tail. Export and stem options are session-only and start off.

**Export stems** in Song view creates a new `.stems` folder. Import all four stereo 32-bit float WAVs from time zero. Channel gain, pan, solos, mutes and per-track Crunch apply. Master gain, global mute, saturation and shared effects are excluded. Each file has a 5 ms fade at both ends. With **Tail** on, all four files share the longest tail length and shorter tails are padded with silence. Use **Export WAV** to capture the processed mix. Cancel either export from the sidebar, including during the tail; a cancelled export leaves an earlier destination file untouched. See [export quality](docs/ADR/024-export-quality.md).

Natterjack 1.1 opens projects from 0.3 onward. Saves use the lowest schema that fits. A project with non-default Crunch or chip voice settings uses schema 9, which 1.1 (including 1.1.0-beta.1) cannot open. A project that uses a 1.1 feature (patterns on pages 2–4, more than 16 scenes, the new step locks or track sends) uses schema 8, which 1.0 cannot open. Otherwise, once you enable Poly, saves use schema 7, even after switching back to Mono. Other saves use schema 5 without custom samples and schema 6 with sample assignments; Pixel and other factory kit samples are collected as ordinary files. Use **Save as** to keep an editable copy for older versions. The app checkpoints unsaved changes about every three seconds. Following a crash it reopens the latest readable copy, stopped and untitled. Choose **Save as** to keep it. See [recovery details](docs/PROJECT_SCHEMA.md#saving-and-recovery).

See the [milestone status](IMPLEMENTATION_STATUS.md) for what has been tested.

## Guides and reference

- [User guide](docs/GUIDE.md): chords, basslines, drum kits, recording, shaping sounds, chip sound, performing, groove, variations, movement, automation, arranging, shortcuts and controls.
- [Accessibility and keyboard use](docs/ACCESSIBILITY.md)
- [MIDI guide](docs/MIDI.md): sending MIDI to a synth or DAW, splitting tracks, aligning devices, loopback timing, routing presets, MIDI files and controllers.
- [Desktop checks, profiling and known limitations](docs/RELEASE.md)
- [Signal path and real-time boundaries](docs/ARCHITECTURE.md)
- [Swing, probability, locks and automation](docs/SEQUENCER_SPEC.md)
- [Synthesis, gate and slide behavior](docs/DSP_SPEC.md)
- [DSP and virtual-device tests](docs/TEST_PLAN.md)
- [Engineering decisions](docs/ADR)
- [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Licensing](NOTICE.md)

## Build from source

Use CMake 3.24+, a C++20 compiler and internet access on first configure for the [pinned dependencies](docs/DEPENDENCIES.md). The desktop app has been exercised on Linux. For Ubuntu, install the build prerequisites:

```sh
sudo apt install build-essential cmake pkg-config libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig-dev
```

From the repository root with Make or Ninja:

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=4
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/Natterjack_artefacts/Release/Natterjack
```

Use a separate directory for Debug. For multi-configuration generators add `--config Release` to the build and `-C Release` to CTest. To work on the engine without JUCE:

```sh
cmake -S . -B build-engine -DBUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine --config Release
ctest --test-dir build-engine -C Release --output-on-failure
```

Vibecoded by Ognjen. December 2026.
