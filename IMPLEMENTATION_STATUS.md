# FreeBirth 0.11.0 · M11

## Implemented

- Press P on either acid part to draw sustained notes, resize, move, transpose, copy and repeat phrases. Select a root and scale, snap pitches, highlight the other bank and follow playback. Adjust velocity, end gate, chance, shift, ratchets, accent and slide. The piano roll shares undo and redo with the step editor.
- Press T to select, capture, duplicate, move and delete scenes. Set an exact 1–128 sixteenth duration and choose whether unchanged clips continue. Ctrl/Cmd-click opens the referenced bank. A bounded song snapshot keeps a scene reorder consistent during playback. See [ADR 013](docs/ADR/013-piano-roll.md).
- MIDI export follows the swung song endpoint even for an odd number of steps. Projects still use [schemas 5 and 6](docs/PROJECT_SCHEMA.md). The demo pack includes Counterpoint and Night Ferry, original kits and samples, editable projects, WAV and MIDI.

## Tested

- Ubuntu 26.04.1 x86-64, GCC 15.2, CMake 4.2.3. Release, Debug and engine-only Debug with AddressSanitizer and UndefinedBehaviorSanitizer passed 91 cases and 89,735 assertions. Tests include scale roots, bounds, collisions, ties, hidden steps, simultaneous playback and scene edits, session history, project round trips and exact MIDI end ticks.
- On a Ryzen 7 5800X3D the Release render probe measured 249 µs p99 at 48 kHz and 128 frames. Across 4,608 blocks it reported no late blocks, heap calls or mutex calls. The probe runs offline without a device or driver. See [measurement limits](docs/RELEASE.md).
- The internal and simulated MIDI clock runs each completed 86,400,000 frames with 16,440 steps at 48 kHz, 128 frames, 137 BPM and 64% swing. The 0.10 Signal Fire WAV matched byte for byte. Both new demo projects, kits, samples and exports matched across two runs. The Linux app reproduced Counterpoint's WAV and MIDI from the extracted pack.
- The [Linux desktop test](tests/integration/linux-smoke.sh) uses Xvfb and ALSA Pulse at 44.1 kHz and 512 frames feeding a 48 kHz virtual PipeWire sink. It checks a three-step draw, octave transpose, repeat, undo/redo, cross-bank paste, a dragged 23-step scene with carry, clip navigation, save and reopen. A separate keyboard pass verified Enter, resize, bracket navigation, Q and multi-note transposition.
- Release and Debug completed the virtual workflow. Early Debug attempts failed a post-stop silence check, X11 focus and a shell pipeline. The silence check passed unchanged on retry. The script now allows the monitor to drain, waits for the main window to settle and reads complete pipeline output. The completed Debug pass needed a second click on Import MIDI, now covered by a bounded retry.
- opencode2 reviewed note editing, MIDI export, song publication and the UI. Follow-up fixes cover the swung MIDI endpoint, inherited expression on extended notes, consistent scene reads, keyboard selection and shortcut hints. The reported MIDI mapping race was ruled out by checking its message-thread consumers. Stop already disarms external sync. See the [release](https://github.com/wiiii653/free-birth/releases/tag/0.11.0) for platform results and signed assets.

## Partial

The two synths are monophonic. A sustained note uses per-step slides. A running pattern can play steps already scheduled before an edit. Ghost shows step indices even when rates differ. The dry preview, project load and recovery run on the message thread. Slow storage can delay interaction. Move the FreeBirth Samples folder with each sample project.

Physical listening, hardware MIDI, sustained hardware runs, screen readers and interactive Windows and macOS testing remain unverified. Small windows reduce target size. JUCE may lock or grow buffers before application dispatch. Its device test signal bypasses master mute.

## Blocked

Native publisher signing, Apple notarization and public name clearance remain open. Downloads use [detached SSH signatures](packaging/README.md).

## Not started

Next validation work is hands-on testing with assistive technology and physical interfaces. Polyphonic sequencing, live MIDI output and streaming long samples are future work.
