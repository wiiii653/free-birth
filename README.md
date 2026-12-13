# FreeBirth

A standalone C++20 groovebox in development. This first build is a transport and audio test bench. It plays a continuous 440 Hz sine while an independent sixteenth-note indicator cycles through 16 positions. FreeBirth is a working name.

## Build and run

Use CMake 3.24+, a C++20 toolchain and internet access on first configure for the [pinned sources](docs/DEPENDENCIES.md). Linux needs ALSA, X11, fontconfig and FreeType development headers. For Ubuntu, install these packages if needed.

```sh
sudo apt install build-essential cmake pkg-config libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig-dev
```

From the project directory on Linux with Make or Ninja:

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=4
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/FreeBirth_artefacts/Release/FreeBirth
```

For Debug use another build directory and replace Release with Debug. Use `-DBUILD_APP=OFF` for portable engine tests without JUCE. With a multi-configuration generator select `--config Release` at build time and `-C Release` for CTest. Only Linux has been exercised.

## Controls

- Check **Audio setup** for the output, sample rate and buffer size. Changing the device stops playback. Start with low speaker volume. The selector’s own Test button plays a separate device tone that bypasses oscillator mute and gain.
- **Play** starts the tone at −30 dB by default. **Stop** rewinds. Space toggles transport outside text entry.
- **Mute** or M silences the oscillator while the step clock continues.
- Drag tempo (40–300 BPM) or gain (−60 to −12 dB), click the number to type or double-click the slider to reset. At 120 BPM the lights complete a cycle in two seconds.

See [implementation status](IMPLEMENTATION_STATUS.md), [architecture](docs/ARCHITECTURE.md) and [verification](docs/TEST_PLAN.md). This repository provides original project source only. JUCE is fetched separately. No packaged release or project-wide license grant is included.
