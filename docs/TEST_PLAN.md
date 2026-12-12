# TASK-001 verification

Run CTest as in the README. For per-assertion totals execute `build/engine_tests` directly. Cases cover 40, 120, 137, 299 and 300 BPM across 44.1/48/96 kHz, a 25-million-frame fractional clock run, rewind, rapid restart, mid-step tempo changes, reconfiguration, mute, ramp, peak, pitch, DC, stereo and null planes. These are in-memory tests.

## Optional Linux integration test

Requires an X11 build, Xvfb, xauth, evilwm, xdotool, a C compiler and X11 headers, Python 3, ALSA Pulse plugin and a local PulseAudio-compatible server with pactl, parec and null sink support. Run with normal UI scaling. A temporary virtual sink is created and removed. Run on a test desktop with no competing routing changes.

```sh
tests/integration/linux-smoke.sh build/FreeBirth_artefacts/Release/FreeBirth
```

The test launches the executable in a private display, checks its audio route before Play, enters 150 BPM, clicks Play, Mute twice and Stop, opens and dismisses Audio setup and sends WM_DELETE_WINDOW. It requires clean exit, two matching channels, expected peak, two 440 Hz spans, and silent gaps. The monitor records at 48 kHz, which may involve system resampling. Mouse positions assume the current 880 × 452 layout. Verify the step readout and numeric fields visually when changing the layout.

## Physical device checks still needed

Start with low gain. Confirm output through the intended channels. Check tempo edits during playback, stop and mute, then switch device, sample rate and buffer size. Include 128-frame buffers where available. Disconnect and reconnect hardware, inspect error feedback and verify clean relaunch. Record platform, interface, backend, rate, block size, underruns and any glitches. Profile allocation and contention across the backend before making real-time performance claims.
