# Verification

Run CTest as in the README. For per-assertion totals execute `build/engine_tests` directly. Cases cover 40, 120, 137, 299 and 300 BPM across 44.1/48/96 kHz, a 25-million-frame fractional clock run, rewind, rapid restart, mid-step tempo changes, reconfiguration, mute, ramp, peak, pitch, DC, stereo and null planes. These are in-memory tests.

The M1 tests compare the folded third harmonic of 10 kHz saw and square against naive oscillators at 48 kHz. They check pitch within one crossing over a second, velocity and accent response, the 1/e filter decay point, chained glides, gate rounding and slide through the loop. Tests also exercise extreme settings, silent rest recovery, exact stop silence, live edits and sample equality across block sizes. The aliasing test is a regression check at one frequency, not a broadband distortion specification.

M2 verifies the output and silence of all 24 drum voices at three rates, rapid retrigger, both hat choke directions, simultaneous hat priority, sample trim and reverse, independent stems and velocity. Timing cases compare all four cursors to 512 rational boundaries per rate across 16/13/7/11-step loops and check actual rimshot onset frames across 20 loops for each kit.

M3 exercises 64-step wrap and slot switching, independent history, stereo mixer and mono fold-down, saved presets, validation failures, staged backup failure, abandoned writes and a save → destroy → reload → play → export round trip. It checks WAV channel layout and duration at each rate and resolution, matches float samples to live playback, compares repeated renders byte for byte and cancels an overwrite.

M4 tests six onset offsets on the rational swing grid at 8, 44.1, 48 and 96 kHz, gate deadlines and tempo changes, deterministic chance, actual drum triplet samples, acid locks, hat choke across repeats, independent track lengths and exact replay across different block sizes. Rack tests exercise manual fallback for all eight lanes, bypass, cross-channel delay onset, changing tempo and feedback stability through 768 kHz. A 20-second impulse run checks tail decay at 8 kHz. Project tests cover migration from version 1, out-of-range controls, malformed lanes, reproducible wet renders and seed changes.

## Optional Linux integration test

Requires an X11 build, Xvfb, xauth, evilwm, xdotool, a C compiler and X11 headers, Python 3, ALSA Pulse plugin and a local PulseAudio-compatible server with pactl, parec and null sink support. Run with normal UI scaling. A temporary virtual sink is created and removed. Run on a test desktop with no competing routing changes.

```sh
tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth
```

The test launches the executable in a private display, checks its audio route before Play, enters 150 BPM, tests the 440 Hz monitor with mute and stop, plays Acid A while editing waveform, note and step flags, clears the pattern, undoes the clear with Ctrl+Z, unmutes all tracks, edits Acid B and both kits, opens and dismisses Audio setup and saves a panned 32-step variation with swing, chance, four hits, both locks, delay automation, automation undo/redo and a low EQ point. It closes the app, relaunches, verifies the new route, opens the project, captures stereo playback and checks the exported 307,200-frame 24-bit WAV. It requires clean exit, two matching channels before panning, expected peak, two 440 Hz spans, silent gaps, a distinct bassline, at least 300 ms of silence on clear and resumed playback after undo. The monitor records at 48 kHz, which may involve system resampling. Mouse positions assume the current 1260 × 726 layout. Verify the step readout and numeric fields visually when changing the layout.

## Physical device checks still needed

Start with low gain. Confirm output through the intended channels. Check tempo edits during playback, stop and mute, then switch device, sample rate and buffer size. Include 128-frame buffers where available. Disconnect and reconnect hardware, inspect error feedback and verify clean relaunch. Record platform, interface, backend, rate, block size, underruns and any glitches. Profile allocation and contention across the backend before making real-time performance claims.
