# TASK-001 • Standalone foundation

## Implemented

C++20/CMake, hash-pinned JUCE and doctest, JUCE standalone app, output selector, device lifecycle, output-only callback, gain and mute with 5 ms ramps, 440 Hz sine, peak indication, integer sample-frame clock, 16 sixteenth-note positions, rewind, live tempo edits and keyboard controls.

## Tested

- Local Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Fresh Debug and Release builds with Make. Both passed CTest with six original cases. Both builds passed all eight cases and 18,399 assertions after review. Engine-only Debug with AddressSanitizer and UndefinedBehaviorSanitizer passed.
- Xvfb with evilwm, JUCE ALSA via Pulse plugin into a PipeWire virtual sink. Debug and Release launched, accepted UI input, opened and dismissed the selector, and exited successfully on WM_DELETE_WINDOW. The virtual monitor at 48 kHz captured equal channels, two 440 Hz spans, peak about 0.03162, mute and stop silence. Observed the 150 BPM readout and step progression. See [test plan](docs/TEST_PLAN.md).
- Debug startup with no ALSA output displayed an offline message and disabled Play. The app closed cleanly.
- OpenCode 2 review prompted device error reporting, a sample-rate guard, peak hold, consistent gain limits, explicit block timing and additional edge-case tests.
- An initial bare Xvfb run lacked window-manager protocol atoms. The automated test now runs a window manager. One preliminary routing attempt used the default system output. Final checks verify the virtual sink before Play.

## Partial

Only Linux tested. No automated fault injection for device errors. No physical listening assessment, hot-unplug exercise, latency or underrun measurements, or whole-backend real-time audit. The interface uses fixed dimensions with OS scaling. The selector's own Test button uses JUCE's independent device tone. No persistence of device preferences.

## Blocked

No blocker for local development. Release licensing, name clearance and a supported platform matrix remain open.

## Not started

M1 acid voice and editable pattern, M2 additional instruments, M3 persistence, mixer and export, M4–M6 advanced features and release work. Next task is M1 after a DSP design note and test criteria.
