# FreeBirth 0.14.0 · M14

## Implemented

- Press T for Song and stop playback. Select a channel from 1–16 below each MIDI output switch. Choosing an occupied channel swaps the two tracks. Offset shifts notes and clock together from −40 through +100 ms, with a minimum 1 ms scheduling lead. Reset restores the default map and zero offset.
- The [MIDI output](src/midi/Output.h) publishes one packed routing word. The worker releases notes on the channels that received them. [Song](src/ui/TimelineView.cpp) retains the four switches, channels and offset until quit. Project replacement closes the output and disarms Clock. [ADR 016](docs/ADR/016-live-routing.md) covers timing, publication and cancellation. The project schema and MIDI file channels are unchanged.
- The downloadable demo pack includes Orbit Shift and Night Signal, editable songs with two kits, samples and WAV and MIDI exports. Updated the guide, screenshots, release notices and tests. No dependency changes.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2 and CMake 4.2.3. Ran `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build <dir> -j3` and `ctest --test-dir <dir> -V --output-on-failure`. Release and Debug both passed 115 cases, 91,508 assertions and the render probe. The 17 [output tests](tests/audio/Output.cpp) cover channel swaps, a full engine restart with a new map, offset bounds, gate and pulse timing, small and uneven blocks, cancellation and overflow. Stopped the preliminary tests to rebuild with the audit fixes. Repeated the final Debug and engine-only AddressSanitizer and UndefinedBehaviorSanitizer commands after their outer sessions ended early. See the release for the final sanitizer result.
- Ryzen 7 5800X3D, offline Release under concurrent build and test load. The [probe](tests/audio/Profile.cpp) ran eight synth voices, the full rack and four remapped MIDI routes with Clock and +25 ms. At 48 kHz and 128 frames, the median was 400 µs and p99 was 430 µs against a 2,667 µs budget. One block was late there, 34 of 4,608 across nine settings. No detected heap or mutex calls. The probe excludes the device and MIDI worker. See [measurement limits](docs/RELEASE.md).
- Compiled [song-run.cpp](tests/integration/song-run.cpp) against the Release engine. The internal and simulated MIDI clocks each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. Both 0.13 demo WAVs matched byte for byte. Orbit Shift and Night Signal, their kits, samples, MIDI and WAV matched across three runs. A separate parser checked the four export channels and balanced note pairs.
- Ran [linux-smoke.sh](tests/integration/linux-smoke.sh) with `FB_MIDI_TEST=1`, Xvfb, ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz PipeWire null sink. Release passed the full workflow, including crash recovery and four stems. The ALSA receiver saw the three expected channel sets, balanced releases, a delayed start, Reset, Panic and a mid-playback disconnect. At 120 BPM the three captures measured 116, 79 and 84 clock pulses. Mean intervals were 20.807, 20.817 and 20.818 ms, with individual intervals from 12.09 to 29.94 ms. These measurements include the OS and receiver. A Debug run missed the minimum level in a fixed 300 ms window of the virtual bassline capture. See the release for the repeat result. A separate Xvfb check created a new project with Acid A on channel 3, B disabled and −40 ms offset. The settings survived, the port closed, Clock switched off and the display showed the 1 ms minimum. Removing the reconnected virtual receiver triggered the disconnect warning. The first routing script used unsupported Home and End menu navigation. Arrow-key selection produced the expected swaps.
- opencode2 reviewed the engine and desktop controls, then audited the combined changes. Made the routing argument explicit, guarded invalid blocks and carried fractional drift correction across tiny buffers. Verified that the engine passes the captured output generation on restart. Overflow deliberately closes output and requires reconnection. Scan disconnects immediately even during playback. The follow-up found no confirmed release blocker. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.14.0) for platform results and signed assets.

## Partial

One port with four distinct channels and a shared offset. Lead uses the nominal device buffer. The first actual audio block can differ. The worker polls about once per millisecond. Scheduling, MIDI bandwidth and driver stalls affect delivery. Advancing events reduces jitter tolerance. Delaying them also delays mute and solo. Stop and Panic cancel pending events immediately, but closing a port waits for an in-flight send. A disconnected receiver may need its own panic control.

Physical listening, sustained hardware runs, hardware MIDI timing and hot unplug, screen readers and interactive Windows and macOS checks remain unverified. Small windows reduce target size. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is a physical MIDI loopback timing test across offsets, buffer sizes and device changes. Saving named routing presets across launches, multi-port routing and streaming long samples are future work.
