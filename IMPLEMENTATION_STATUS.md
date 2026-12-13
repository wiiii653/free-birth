# FreeBirth 0.10.0 · M10

## Implemented

- Press B to open Sampler. Browse and filter a folder of WAVs, preview sounds, star favorites or use 26 original factory sounds. Drop a WAV on any drum pad in Keys or Sampler. Ember and Prism supply two full kit presets.
- Trim and zoom the waveform, reverse or normalize and adjust attack, fade, pitch, decay, gain and level. Keep the existing MIDI mapping, velocity, timing, locks, hat choke and stereo routing. Sampler has a 24-edit history. See [ADR 012](docs/ADR/012-sampler.md).
- Exchange matching 808 and 909 kits as .fbkit files. Collect audio in a neighboring FreeBirth Samples folder. Missing sounds keep their edits and can be relinked. The project format is [schema 6](docs/PROJECT_SCHEMA.md) with samples and schema 5 otherwise.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only AddressSanitizer and UndefinedBehaviorSanitizer builds passed 84 cases and 78,664 assertions plus the render probe. Tests cover invalid WAVs and project parameters, stereo fold-down, fades and pitch, concurrent sample publication, stopped preview and mute, backup, missing files, moving a song and deterministic mix and stem exports.
- The Ryzen 7 5800X3D Release probe with Ember, live trim changes, preview and four tracks measured 345 µs p99 at 48 kHz and 128 frames. Zero late blocks and no detected heap or mutex calls across all 4,608 blocks. These offline measurements exclude the driver. See [measurement limits](docs/RELEASE.md).
- Two simulated half hours at 48 kHz, 128 frames, 137 BPM and 64% swing produced 16,440 steps each with internal and simulated MIDI clock. The 0.9 demo rendered byte-identically on Linux. Signal Fire and Afterglow reproduced project, kit, sample, WAV and MIDI files on repeat runs. The desktop app reproduced the first song's WAV and MIDI exactly from the extracted demo pack.
- Linux Release and Debug with Xvfb and ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink passed the [desktop workflow](tests/integration/linux-smoke.sh). The sampler test imports a stereo WAV, trims, normalizes, reverses, restores and undoes, saves and reloads a kit, removes the original WAV, reopens the project and exports audio. Folder selection, filtering, starring a WAV and assigning the result passed. A separate GTK drag placed a WAV on the snare pad in Keys. After removing the kick sidecar in a copy of Signal Fire, relinking and saving in the desktop app reproduced the original WAV byte for byte. The first Debug run began timing before a full monitor interval was available. The script now waits for the isolated signal before timing, with the original signal assertions intact. The Debug rerun passed.
- opencode2 reviewed the audio, persistence and UI changes. Follow-up fixes covered bounds checking, signed zero, keyboard waveform panning, asynchronous work at close, save feedback and avoiding unwanted previews when marking favorites. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.10.0) for CI results and signed assets.

## Partial

Stereo samples are averaged to mono. Files are limited to 16 MiB, 10 seconds and 960,000 frames. Linear interpolation can alias at high pitches. Whole-project loading, collection and recovery can take time on the UI thread, particularly on slow disks. A project and its folder must move together. Shared and recovery WAVs are retained after edits. Browser folder scans are nonrecursive and limited to 4,096 WAVs.

Recording uses internal tempo and one selected bank. MIDI import takes one section into a bank. Small windows reduce target size. Physical listening, hardware MIDI, sustained hardware runs, screen readers and interactive Windows and macOS testing remain unverified. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces. Piano roll editing, live MIDI output and streaming long samples are future work.
