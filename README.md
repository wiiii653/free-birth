# FreeBirth

[![Build and test](https://github.com/wiiii653/free-birth/actions/workflows/build.yml/badge.svg)](https://github.com/wiiii653/free-birth/actions/workflows/build.yml)
[![Original source: MIT](https://img.shields.io/badge/original_source-MIT-63ebc1)](LICENSE)
[![JUCE 8](https://img.shields.io/badge/JUCE-8.0.6-ffb24f)](NOTICE.md)

FreeBirth is a standalone groovebox built in C++20 with JUCE. **0.2.0** opens on a four-track loop with two acid synths and two drum machines. Shape the sound and edit all 16 steps while the pattern loops. The app runs offline without a DAW or sample library.

## Desktop downloads

[Download FreeBirth 0.2.0](https://github.com/wiiii653/free-birth/releases/tag/0.2.0) for Windows x64, Linux x64 (Ubuntu 24.04 build) or macOS on Apple Silicon. Extract the archive and open FreeBirth. The downloads include the app, corresponding source and notices. No installer is needed.

[Verify the SSH signatures](packaging/README.md) before opening. These are community builds without Windows Authenticode or Apple Developer ID notarization. Your OS may warn or block launch. The GitHub-generated source archives do not include executables.

![FreeBirth playing a pattern with Acid A, the synth controls and the 16-step editor](docs/images/freebirth.png)

[Build from source](#build-from-source) · [Controls](#play-your-first-pattern) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Licensing](NOTICE.md)

## Play your first pattern

1. Open **Audio setup**, check the output device and start at low speaker volume. **Space** starts the loop. The amber step number follows playback.
2. Try **Square**, turn up **Resonance**, then sweep **Cutoff**. **Env mod** sets the amount of filter movement and **Decay** sets how quickly it fades.
3. Click a note to select its column. Change the MIDI note, velocity and gate below the grid. MIDI 60 is C4. Click **On** in any column to add a note or rest.
4. Add **Accent** for a louder, brighter note. Enable **Slide** on the source step to glide into the next note. Slide holds through a short gate. A rest ends the connection.

| Key | Action |
| --- | --- |
| 1 through 4 | Choose Acid A, Acid B, Kit 808 or Kit 909 |
| Space | Play or stop and rewind |
| M | Mute while the clock keeps running |
| [ and ] | Select the previous or next step |
| Z / X | On synths, lower or raise pitch by a semitone |
| Ctrl/Cmd + Z | Undo a pattern edit |
| Ctrl/Cmd + Shift + Z | Redo a pattern edit |
| G | Toggle the selected step on or off |
| A / S | Toggle accent or synth slide |

Use **Clear** to start with 16 rests or **Starter** to recall the opening pattern for the current synth or drum row. Both keep your synth settings. Undo covers the last 128 pattern edits, including clears. A continuous slider drag counts as one gesture.

Drag controls, click values to type or double-click the control to reset. **440 Hz** temporarily replaces the mix with a reference tone. The separate JUCE device test button bypasses the app's mute and gain.

## Program a beat

![Kit 909 with a ride selected and reverse enabled](docs/images/kit.png)

- Select a track at the top. Each **M** mutes its track while playback advances. The transport's **Mute** silences all four.
- Click a drum cell to add or remove a hit. Shift-click to accent it. Choose a row by name and use **[** and **]** to select a step without toggling it.
- Velocity belongs to a hit. Pitch, decay and level apply to the selected drum from its next hit. The 909 hats, ride and crash also support trim and reverse of their built-in, originally synthesized samples.
- Set **Length** independently for each track. Try 13 steps on Acid B against a 16-step kit. Shortening a pattern preserves the dimmed steps.

**Edits last for the current session.** Project files, a full mixer and WAV export are planned for M3. See the [milestone status](IMPLEMENTATION_STATUS.md).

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
./build/FreeBirth_artefacts/Release/FreeBirth
```

Use a separate directory for Debug. For multi-configuration generators add `--config Release` to the build and `-C Release` to CTest. To work on the engine without JUCE:

```sh
cmake -S . -B build-engine -DBUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine --config Release
ctest --test-dir build-engine -C Release --output-on-failure
```

## Inside the project

- [Signal path and real-time boundaries](docs/ARCHITECTURE.md)
- [Synthesis, gate and slide behavior](docs/DSP_SPEC.md)
- [DSP and virtual-device tests](docs/TEST_PLAN.md)
- [Engineering decisions](docs/ADR)

## License

Original FreeBirth code and documentation are [MIT licensed](LICENSE). JUCE has separate terms. Distributing the combined desktop application requires compliance with AGPLv3 or an appropriate JUCE license. Read the [JUCE notice](NOTICE.md) before distributing builds.

Vibecoded by Ognjen. December 2026.
