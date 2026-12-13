# FreeBirth

[![Build and test](https://github.com/wiiii653/free-birth/actions/workflows/build.yml/badge.svg)](https://github.com/wiiii653/free-birth/actions/workflows/build.yml)
[![Original source: MIT](https://img.shields.io/badge/original_source-MIT-63ebc1)](LICENSE)
[![JUCE 8](https://img.shields.io/badge/JUCE-8.0.6-ffb24f)](NOTICE.md)

FreeBirth is a standalone groovebox built in C++20 with JUCE. **0.1.0** opens on a playable acid bassline. Shape the sound and edit all 16 steps while the pattern loops. The app runs offline without a DAW or sample library.

![FreeBirth playing a pattern with Acid A, the synth controls and the 16-step editor](docs/images/freebirth.png)

[Build from source](#build-from-source) · [Controls](#play-your-first-pattern) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Licensing](NOTICE.md)

## Play your first pattern

1. Open **Audio setup**, check the output device and start at low speaker volume. **Space** starts the loop. The amber step number follows playback.
2. Try **Square**, turn up **Resonance**, then sweep **Cutoff**. **Env mod** sets the amount of filter movement and **Decay** sets how quickly it fades.
3. Click a note to select its column. Change the MIDI note, velocity and gate below the grid. MIDI 60 is C4. Click **On** in any column to add a note or rest.
4. Add **Accent** for a louder, brighter note. Enable **Slide** on the source step to glide into the next note. Slide holds through a short gate. A rest ends the connection.

| Key | Action |
| --- | --- |
| Space | Play or stop and rewind |
| M | Mute while the clock keeps running |
| [ and ] | Select the previous or next step |
| Z / X | Lower or raise pitch by a semitone |
| Ctrl/Cmd + Z | Undo a pattern edit |
| Ctrl/Cmd + Shift + Z | Redo a pattern edit |
| G | Toggle the selected step on or off |
| A / S | Toggle accent or slide |

Use **Clear** to start with 16 rests or **Starter** to recall the opening pattern. Both keep your synth settings. Undo covers the last 128 pattern edits, including clears. A continuous slider drag counts as one gesture.

Drag controls, click values to type or double-click the control to reset. **440 Hz** temporarily replaces the bassline with a reference tone. The separate JUCE device test button bypasses the app's mute and gain.

**Edits last for the current session.** This first source release includes one synth. A second voice, drum machines, project files and WAV export are planned. See the [milestone status](IMPLEMENTATION_STATUS.md).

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
