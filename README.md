# FreeBirth

[![Build and test](https://github.com/wiiii653/free-birth/actions/workflows/build.yml/badge.svg)](https://github.com/wiiii653/free-birth/actions/workflows/build.yml)
[![Original source: MIT](https://img.shields.io/badge/original_source-MIT-63ebc1)](LICENSE)
[![JUCE 8](https://img.shields.io/badge/JUCE-8.0.6-ffb24f)](NOTICE.md)

FreeBirth is a standalone groovebox built in C++20 with JUCE. **1.0.0-rc.1** opens on a four-track loop with two acid synths and two drum machines. Play four notes at once on each synth, build chords in the piano roll, program up to 64 steps per pattern, arrange four tracks into a song, record notes, share MIDI routing presets, send notes and clock to two independently timed MIDI outputs, measure their clock gap, follow an incoming clock and export MIDI, a stereo mix or aligned stems. The app runs offline without a DAW or sample library.

## Desktop downloads

[Download FreeBirth 1.0.0-rc.1](https://github.com/wiiii653/free-birth/releases/tag/1.0.0-rc.1) for Windows x64, Linux x64 (Ubuntu 24.04 build) or macOS (the published 1.0.0-rc.1 archive is Apple Silicon only; new packages are universal2 for Apple Silicon and Intel). Extract the archive and open FreeBirth. The downloads include the app, corresponding source and notices. No installer is needed.

[Verify the SSH signatures](packaging/README.md) before opening. These are community builds without Windows Authenticode or Apple Developer ID notarization. Your OS may warn or block launch. The GitHub-generated source archives do not include executables.

[Listen to the demo](https://github.com/wiiii653/free-birth/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-Demo.wav) · [Get both editable songs and kits](https://github.com/wiiii653/free-birth/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-DemoPack.zip)

[Download the four-track MIDI demo](https://github.com/wiiii653/free-birth/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-Demo.mid)

![Glass Harbor split between two virtual MIDI receivers](docs/images/song.png)

## Send MIDI to a synth or DAW

1. Press **T** and stop playback. Check the volume on both devices. In **MIDI out**, select the receiving device. The lower **Scan** disconnects the current output immediately, even during playback, and refreshes the list. If you have enabled **Follow clock**, press Stop first.
2. Enable the parts you want to send. Choose a channel from **1–16** below each track. Picking an occupied channel swaps the two assignments, even if one part is off. For example, give the Drum 08 track channel 2 and Acid B moves to 10. Turn all four off for clock alone. The local mix still plays.
3. Enable **Clock** if FreeBirth should start and stop the other device. Set that device to receive MIDI clock. Press **Space**. Notes follow your groove, while the clock ticks evenly at 24 pulses per quarter. Count-in stays local.
4. To align a synth, play matching short notes on both devices. If the external synth sounds late, stop and try **Offset** at −3 ms. If it sounds early, try +3 ms. Repeat in small steps. By default this moves notes and clock together on both outputs. **Lead** estimates how far ahead FreeBirth schedules events. **Min lead** means you have reached the 1 ms floor.
5. Use **Mute** and **Solo** to silence outgoing parts. The clock keeps running. **Panic** stops playback and releases outgoing notes. To change routes, stop first. **Reset** restores channels 1, 2, 10 and 11 and links both offsets at zero while keeping the track and clock switches. Choose **Output off** to disconnect.

Only the sequencer and Live drum fills send notes. Playing Keys or connecting an input does not echo your notes back to your controller. Recorded edits can play on the next pass. The output follows gates, shifts, ratchets and same-pitch ties. Synth patches, continuous glide, effects and mixer levels stay local. Drum hits have 30 ms gates. If a cable is unplugged mid-note, you may need to stop notes at the receiver.

Output starts disconnected. Opening a project disconnects both devices and disarms Clock. Track switches, channels and offset stay until you quit. MIDI files always use the original channel map. The offset range is −40 to +100 ms, relative to one buffer clamped to 4–40 ms. Advancing events can increase jitter. Delaying them also delays mute and solo. Lead uses the device’s reported buffer size. The engine schedules from the first audio block, which may differ on variable-buffer devices. Timing also depends on the system and connected device. See [routing and timing](docs/ADR/016-live-routing.md).

### Split tracks between two devices

1. Stop playback, use internal tempo and press **T**. Choose the first device under **MIDI out**. Open **Split MIDI** and choose a different device for **Output 2**.
2. Start with both synths on output 1 and both kits on output 2. Click a track in the dialog to move it to the other output. The Song track buttons still decide which parts send notes.
3. Choose **Output 1**, **Output 2** or **Both** for transport and clock. Click **Apply**. **Cancel** leaves the previous setup untouched. In Song, **Acid A / 1** means output 1. The number underneath is the MIDI channel. **Clk 1+2** sends clock to both devices when enabled. Leave it off for notes alone.
4. To return to a single device, choose **Off** for output 2 and apply. This moves all enabled parts to output 1 and turns Clock off. **Scan** disconnects both immediately. Losing either connection closes the pair without redirecting the missing parts.

Both outputs start with linked timing. A slow driver can delay either one. Changing channels, resetting or recalling a routing preset keeps each part on its chosen output. Device choices and the split are temporary. See [dual MIDI outputs](docs/ADR/020-dual-output.md).

![Split MIDI dialog with synths on output 1, drums on output 2 and clock set to both](docs/images/split.png)

### Align two devices

1. Stop playback. In **Split MIDI**, choose output 2. Click **Linked** to switch to **Independent**. Each output now has its own offset from −40 to +100 ms.
2. Start with both offsets at zero. If the second device sounds late, try −3 ms on output 2. If it sounds early, try +3 ms. **Lead** estimates how far ahead the worker schedules each device. **Min lead** means a further advance would go below 1 ms.
3. Choose **Apply** and play the same pattern again. **Cancel** discards the edits. With independent timing, the Song slider reads **Offset 1**. The two lead values are in output order. Each offset moves notes and clock for that device together.
4. To share timing again, click **Independent** to return to **Linked**, then **Apply**. Output 2 follows output 1. **Reset** in Song restores the default channels and links both offsets at zero.

Routing presets store the primary offset. Recall leaves an independent second offset alone. Disabling output 2 or disconnecting clears its override. The [timing design](docs/ADR/021-independent-midi-timing.md) explains why the actual first audio block can change the effective lead.

### Check MIDI timing with two loopback cables

1. Connect each MIDI output directly to a different MIDI input. A pair of isolated virtual cables also works. Keep other clock sources and MIDI forwarding off. In Song, leave **MIDI in** off to free both return ports.
2. Select both outputs as above. In **Split MIDI**, choose **Both** for Clock and click **Apply**. Enable **Clk 1+2** in Song. Turn off all four MIDI track buttons to send only clock and transport. Mute the master if you want a silent local test.
3. While stopped, click **Timing check** next to **Split MIDI**. Choose the input connected to output 1 under **Return 1**, then the other under **Return 2**. Check levels. **Play & measure** plays the current mix and sends enabled MIDI parts. It stops automatically after collecting 96 pulses per return. **Stop check** cancels early.
4. A positive median means return 2 arrived later. For example, if it is consistently 5 ms late, try reducing output 2's offset by 5 ms in **Split MIDI**. Repeat the check. Offset changes are always manual. **Copy report** copies the measurements, tempo, offsets and audio settings without port names.

The graph shows how each pulse pair differs from the median gap. **Jitter p95** is the deviation that covers 95% of the pairs. The result includes both return paths and driver scheduling. It cannot tell you when a synth produces audio. If the check reports an irregular clock, check for missing or doubled pulses and try a slower tempo. See [measurement details](docs/ADR/022-midi-loopback.md).

![Timing check showing two virtual clock returns with a 65 ms offset](docs/images/timing.png)

### Save a routing setup

Stop playback, use internal tempo and press **T**. Set up your four tracks, then choose **Routing presets**. You can do this with the output disconnected.

- Type a name and click **Save new**. FreeBirth remembers up to 32 setups on this computer, including the channel of each disabled track and the primary timing offset.
- Select a setup to compare **Selected** with **Current**. Click **Recall** to apply it. Your devices, split and **Clock** settings stay as they are.
- **Rename** only changes the name. **Update** replaces the selected setup with the current settings. **Delete** removes it. Both Update and Delete ask for confirmation.

Saved setups survive a restart. Choose one manually when you need it. The [local library](docs/ADR/017-routing-presets.md) is separate from your song.

![Saved routing with import and export controls](docs/images/routing.png)

### Move presets between computers

1. On the first computer, open **Routing presets**. Use **Export selected** for one saved setup or **Export all** for the whole library. Copy the resulting `.fbroutes` file to the other computer. To try it now, use [Stage.fbroutes](examples/Stage.fbroutes) from the [demo pack](https://github.com/wiiii653/free-birth/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-DemoPack.zip).
2. On the receiving computer, press **T** while stopped, then choose **Routing presets → Import**. Pick a file. Compare each incoming setup with your current routing. Matching copies are skipped. Conflicting names get a number.
3. Check the setups you want. **Previous** and **Next** preserve your choices. **Select all** and **Clear all** affect every page. When all the new setups fit, they start checked. If there are too few slots, they start unchecked.
4. Choose **Add** to save the checked setups in file order. **Cancel** leaves your library untouched. Select a saved setup and click **Recall** to use it. If needed, choose your MIDI destination separately.

Try **Clear all** with the eight setups in **Stage.fbroutes**. Check **Drums only**, press **Next**, check **Acid A solo**, then click **Add 2 presets**. Recall either to send just those parts to your MIDI output. The local mix stays the same. See [selection and capacity](docs/ADR/019-selective-import.md) and [file format](docs/ADR/018-portable-routing.md).

![Choosing individual MIDI setups across pages](docs/images/import.png)

![Glass Harbor in the four-voice piano roll](docs/images/roll.png)

## Play a chord

1. Choose Acid A or B and check **Audio** at low volume. Press **R** for Keys. Click **Mono** to switch to **Poly / 4**. Hold **A D G J** together for a major seventh chord. Choose **Pattern** and press **Record** to capture chords with independent note lengths.
2. Press **P** to open the piano roll. Click a note to edit its voice. Choose **Voice 1–4** or press **J** and **K** with the grid focused to cycle through voices. Each has a separate colour. In Poly, click a new pitch above an existing note to use a free voice.
3. For a quick harmony, start with an empty bank, draw a note and choose **Minor 7**. Click **Build chord**. This switches on Poly and copies the selected notes and their expression to the other voices. Pick from 12 shapes, with inversions for the first nine. If a target is occupied or out of range, the entire edit is skipped. **Hear** previews the chord at the cursor while stopped.
4. Switch back to **Mono** to hear voice 1 alone. The extra voices stay in your project. The step editor edits voice 1. The roll edits the selected voice. Switching modes is separate from undo.

## Draw a bassline

1. Check **Audio** at low volume. Pick Acid A or B and press **P**. For a blank pattern, use **New** first. Click an empty step to draw. Drag right to sustain, drag a note to move it, or drag its right edge to resize. In Mono, clicking another pitch in an occupied column retunes that note. Right-click a note to erase it.
2. A long note uses same-pitch slides across consecutive steps. **End gate** adjusts its last step. Shift-drag across a range or Ctrl/Cmd-click notes to build a selection. **Repeat** copies the phrase directly after itself. For **Paste**, click the numbered ruler to place the cursor first. Moves and copies need free space. The sidebar has separate controls for whole banks.
3. Pick a root and scale to guide new notes. **Snap** tunes the selection. **Quantize** clears timing shifts. Drag in the velocity strip or use the controls below for selected steps. **Accent** and **Slide** change emphasis and outgoing glide. Click a piano key or **Hear** to preview dry notes while stopped.
4. **Ghost** outlines the other synth's selected bank. **Follow** tracks playback in the current bank. Show 16, 32 or 64 steps at once. The sidebar pages jump in groups of 16. Scroll vertically for pitches. **P** or **Escape** returns to the step editor. Both views share pattern history.

With focus on the roll, **[** and **]** navigate, **Q** adds or removes a note from the selection and **G** clears the selection. With nothing selected, arrows move the cursor and **Enter** draws or selects a note. With notes selected, arrows move them in time and pitch. Shift+Up/Down moves an octave and Shift+Left/Right resizes a single note. Use Ctrl/Cmd+A, C, V or D to select all, copy, paste or repeat. **Delete** removes the selection.

## Build a drum kit

![Sampler with a trimmed Ember kick](docs/images/sampler.png)

1. Check **Audio** at low volume. Press **B** for Sampler, or click **Sampler** in either drum grid. Choose **3** for Drum 08 or **4** for Drum 09. Use **Factory kits** to try Ember or Prism without changing the rhythm.
2. Select a pad. **Folder** lists up to 4,096 WAV files in one directory. Type to filter, click to audition, then double-click or press **Assign** to replace the pad. **Star** saves a favorite locally. **Stars** recalls favorites across folders. Drop a WAV directly on a pad here or in **Keys**.
3. Drag the orange markers to trim. Zoom with **+** and **−**. Pan with the wheel or focus the waveform and use Left and Right. Edit pitch, decay, gain, level, attack, fade and reverse. **Normalize** uses the full file peak. **Hear** auditions the edit through master volume and mute, outside the track mix and effects.
4. Use **Undo** or **Redo** for up to 24 sampler changes. **Restore built-in** clears one assignment. **Save kit** writes a reusable `.fbkit` for the same Drum 08 or Drum 09 layout. The kit applies across banks A–D.
5. Keep **FreeBirth Samples** beside the project or kit when moving it. Use **Save as** in an empty folder to collect one song. A red pad indicates missing audio. **Relink** checks the original content and keeps edits. **Assign** replaces it with a different sound. Relink or restore missing pads before exporting audio.

Use little-endian RIFF WAV, mono or stereo, 16/24/32-bit PCM or 32-bit float at 8–192 kHz. Each hit may contain up to 10 seconds, 960,000 frames and 16 MiB. Stereo files are averaged to mono for the drum voice. Rendering and stems remain stereo.

Extract the whole demo pack. Open **01 Glass Harbor.fbproj** for a 16-bar arrangement at 125 BPM or **02 Velvet Circuit.fbproj** for an eight-bar groove at 112 BPM. Both include WAV and MIDI renders.

![Playing a bassline in Keys](docs/images/keys.png)

[Build from source](#build-from-source) · [Controls](#play-your-first-pattern) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Licensing](NOTICE.md)

## Play and record

1. Check **Audio** at low volume and press **R** for **Keys**. Press **1** or **2** for a synth, **3** or **4** for a kit. You can play with the transport stopped.
2. Use **A W S E D F T G Y H U J K** for one chromatic octave or the marked drum hits. Click higher on a key or pad for a louder strike. **Key velocity** sets the computer keyboard level. **Oct −/+** shifts the piano.
3. Choose a bank. Use **Pattern** with internal tempo to record. **Overdub** keeps untouched steps. **Replace** clears this loop on the first new hit. Save a copy first if you want to keep both versions.
4. Press **Record**. From stopped, **Count in** plays four beats before recording. During playback recording starts immediately. Choose **Off**, **Recording** or **Always** for the metronome. Count-in clicks still sound in Off mode. The click never appears in exports.
5. Play the part. **100%** snaps to the nearest local step. **50%** keeps half the timing difference. **Groove** keeps as much as the grid allows, up to 12% of the step in either direction. A held synth note writes ties for up to one loop. The most recent note on a step wins within its voice.
6. Press **Finish** to continue playback or **Panic** to stop and release held notes. Changing track, changing bank, saving or leaving Keys finishes a take. Press **R** or **Esc** to return to the editor. **Undo** and **Redo** in Keys recall up to 32 whole passes or imports. They refuse to overwrite unrelated later changes to the loop.

![Performing with the Drum 08 pads](docs/images/pads.png)

### Exchange MIDI files

- **Import MIDI** reads a section of a format 0 or 1 PPQ file into the current bank. Select the destination instrument, length and resolution first. **From bar** chooses the first bar, starting at 1. **MIDI channel** filters live notes and file import. All channels merges parts. Use a single channel to isolate a part. The selected quantization and overdub settings apply. Enable Poly before importing chords. Notes that need a fifth voice are skipped and counted.
- **Export MIDI** writes a tempo track and four parts, including muted parts. Choose the number of bars in the WAV duration menu, or enable Song to export one arrangement. Acid A and B use channels 1 and 2. Each synth exports all active voices on its channel. Overlapping unisons share a final release. Drum 08 and Drum 09 use 10 and 11. The demo has ten scenes over 16 bars at 125 BPM.
- Files carry notes, timing and velocity. Import ignores tempo changes, controller data and unsupported notes. Use the native project for automation, synthesis and effects. See [timing and limitations](docs/ADR/011-recording.md).

## Shape a sound

![The Sound editor with two synth layers, master effects and linked compressor](docs/images/sound.png)

1. Check **Audio** at low volume and press **Space**. Press **V** for **Sound**. Switch synths with **1** and **2**. From a drum track, Sound opens Acid A.
2. Select **Sub cellar** on Acid A. Turn up **Sub** for the lower octave. Choose **Pulse** and adjust **Pulse width**. Try **Twin saw** on Acid B, then turn **Detune** while **Saw II** is up. **Filter LFO** sets the sweep amount. Type a rate like 0.5 Hz for a two-second cycle.
3. Choose **Warm glue** in **Master preset**. Raise **Dirt mix** to hear how gain and tone change the distortion. Switch from **Soft saturation** to **Wavefold** for a brighter edge. Raise **Chorus mix** for stereo movement.
4. Lower **Threshold** until the meter moves. It shows compressor gain reduction before makeup and blend. A slower attack lets more of each drum hit through. **Comp mix** blends compressed and dry audio.
5. **Bypass FX** compares the entire master rack, including the effects on **F**. **Clean** resets only distortion, chorus and compression in Sound. **Undo** restores the previous settings. Press **V** or **Esc** to return.

All three Sound effect mixes start at zero. Sound changes are saved with the project. Automation and MIDI control still target the original eight effects controls.

## Perform a set

![Live performance with two banks queued and a snare roll held](docs/images/live.png)

1. Check **Audio** at low volume. Press **L** for Live and **Space** to play. The opening set has four playable banks on each instrument. **New** clears all 16 banks.
2. Choose **Step**, **Beat**, **Bar** or **4 bars**. Press **2** then **B** to launch the second synth’s B pattern. **NEXT** shows the queued bank. **LIVE** marks the sounding one. Click the sounding pad again to cancel a pending switch. Buttons on the right sidebar keep their immediate editor behavior.
3. Choose 1/8, 1/16, 1/16 triplet or 1/32 beside each track. Changing speed restarts that track on the next sixteenth. Hold **Tom fill**, **Snare roll**, **Echo** or **Reverb** for a temporary variation. The two effects follow the rack bypass.
4. In Pattern mode with internal tempo, press **Record song**. Playback starts immediately from stopped. During playback the take starts on the next bar and restarts the four patterns. Queue banks with **1–4** and **A–D** or click pads. **Finish take** keeps playback going and switches to the recorded song at the next bar. Stop, leaving Live or saving also finishes the take.
5. Press **T** to edit the result. A take replaces the arrangement. Use **Undo** in Song to restore it. Each of the 16 scenes can hold up to eight bars. At capacity the app keeps the recorded prefix. Save the project to keep it on disk.

The recorder captures bank launches and their timing. It references the current patterns and settings. Hold gestures, tempo changes and knob movements are not recorded as events. Finish before relying on recovery.

### Shape the groove

In Live, pick a track by its row name. Use Up and Down for drum rows, brackets for steps and the page arrows for longer patterns. A plus marks an enabled note or hit. Set **Shift** from −12% to +12% of the local step. An early first hit starts on the launch boundary. **Protect** marks a step with a star. **Odds** sets the chance that **Mutate** changes each unprotected step within the loop. It edits one bassline or drum row. Undo reverses the whole gesture.

## Play your first pattern

![Acid A with active notes, accent and slide markers](docs/images/freebirth.png)

1. Open **Audio**, check the output device and start at low speaker volume. **Space** starts the loop. The amber step number follows playback.
2. Try **Square**, turn up **Resonance**, then sweep **Cutoff**. **Env mod** sets the amount of filter movement and **Decay** sets how quickly it fades.
3. Click a note to select its column. Change the MIDI note, velocity and gate below the grid. MIDI 60 is C4. Click **On** in any column to add a note or rest.
4. Add **Accent** for a louder, brighter note. Enable **Slide** on the source step to glide into the next note. Slide holds through a short gate. A rest ends the connection.

| Key | Action |
| --- | --- |
| F1 | Keyboard reference, device load, reported xruns and Copy diagnostics |
| F6 / Shift + F6 | Jump forward or back between sections |
| Tab / Shift + Tab | Move between controls |
| Enter / Backspace | Activate or type a value / reset the focused slider |
| Arrow keys | Adjust a focused slider, or change drum rows with Up and Down |
| Ctrl/Cmd + plus, minus or 0 | Enlarge, shrink or restore the window |
| 1 through 4 | Choose Acid A, Acid B, Drum 08 or Drum 09 |
| B | Sampler, browser and kits from the step editor |
| V | Sound, voice presets and master dynamics |
| R | Keys, pads, recording and MIDI files. The marked letters play notes in this view. |
| L | Live launch pads, recording and groove tools |
| P | Open or close the piano roll |
| T | Open or close Song and MIDI controls |
| F | Switch between the step editor and master effects |
| Space | Play or stop and rewind |
| M | Mute while the clock keeps running |
| [ and ] | Select the previous or next step |
| Z / X | On synths, lower or raise pitch by a semitone |
| Ctrl/Cmd + Z | Undo in the open pattern, Keys, automation, sound or song editor |
| Ctrl/Cmd + Shift + Z | Redo in the open editor |
| Ctrl/Cmd + Alt + Z | Undo a sound, song or mixer edit from any view. Add Shift for redo |
| Ctrl/Cmd + N / O / S | New, open or save a project |
| Ctrl/Cmd + Shift + S | Save as |
| Ctrl/Cmd + E | Export WAV or cancel a running render |
| G | Toggle the selected step on or off |
| A / S | Toggle accent or synth slide |

Use **Clear** to start with rests or **Starter** to recall the opening pattern for the current synth or drum row. Both keep your synth settings. Undo covers the last 128 pattern edits, including clears. A continuous slider drag counts as one gesture.

The white outline marks keyboard focus. Use **F6** to jump to tempo, the editor, Song, Save, the selected bank and the track fader. Open **Help** to see your audio output, buffer size, CPU load and reported overruns or underruns. **Copy diagnostics** puts that information on your clipboard. Review the device name before sharing.

![Keyboard shortcuts and audio diagnostics](docs/images/help.png)

Drag controls, click values to type or double-click the control to reset. **440 Hz** temporarily replaces the mix with a reference tone. The separate JUCE device test button bypasses the app's mute and gain.

## Program a beat

![Drum 09 with the step editor and stereo mixer visible](docs/images/kit.png)

- Select a track at the top. Each **M** mutes its track while playback advances. The transport's **Mute** silences all four.
- Click a drum cell to add or remove a hit. Shift-click to accent it. Choose a row by name and use **[** and **]** to select a step without toggling it.
- Velocity belongs to a hit. Pitch, decay and level apply to the selected drum from its next hit. The Drum 09 hats, ride and crash also support trim and reverse of their built-in, originally synthesized samples.
- Set **Length** independently for each track. Try 13 steps on Acid B against a 16-step kit. Shortening a pattern preserves the dimmed steps.

## Make a variation

Choose **Copy** on Acid A, select bank **B**, then **Paste**. Press **Double** and select **17–32** to edit the second half. Each instrument has four slots, A–D. Switching slots starts the new pattern on the next sixteenth. Page buttons change only the view. Double repeats the current loop over the following steps and extends its length, up to 64.

Bank Copy includes length and every active voice or drum row, including inactive steps. Paste works between synths in matching modes or within the same kit. Undo restores step edits per row and bank. Length and sound changes stay in place. **Load preset** changes the selected instrument's sound while keeping its patterns.

## Add movement

Select a note or drum step. The four controls below the editor belong to that step. A purple mark shows which steps have custom settings.

- **Chance** makes a single decision for the entire group of hits. **Ratchet** fits one to four equally spaced hits inside the step.
- **Cut lock** and **Res lock** set cutoff and resonance for one synth step. On drums, **Pitch lock** spans −12 to +12 semitones and **Decay lock** spans 20–200% of the original decay. The sliders show position within these ranges. Double-click to return to **Off**.
- Press **F** for **FX + Swing**. Swing at 50% is straight. Try 58% to delay alternate sixteenths. Change **Seed** to generate another sequence of probability decisions. Keep it unchanged to repeat the same performance from the start.

![Master effects with the delay automation lane selected](docs/images/effects.png)

## Automate the mix

1. Open **FX + Swing**. Choose **Delay** below its knob. **Time** sets the interval for the stereo ping-pong repeats. **Feedback** controls their decay.
2. Drag the bars for steps 4, 8, 12 and 16 above the manual delay amount. Purple numbers mark automated steps. Click a number to return that step to the knob. Each lane repeats every bar, even when individual tracks have different lengths.
3. Try another lane for distortion, three-band EQ or reverb. **Undo**, **Redo** and **Clear lane** work on automation in this view. **Bypass** lets you hear the dry mix. Press **F** to return to the patterns.

## Arrange a song

1. Prepare patterns in banks A–D. Press **T** or click **Song**. Each column is a scene. Choose the number of scenes, then click **Pattern** to switch to **Song on**.
2. Click a scene number to select it. **Capture** writes the four editor banks into that scene. Click a clip to cycle through A, B, C, D and rest. Shift-click cycles backwards. Ctrl/Cmd-click a bank to edit it. Each scene referencing it will hear the change.
3. **Duplicate** inserts a copy using the first inactive slot. Drag the scene number or use **Left** and **Right** to reorder. **Delete** closes the gap and parks the removed scene in the first inactive slot. Shortening a song hides the remaining scenes. Use **Steps** for exact durations of 1–128 sixteenths. The **Length** row shows whole bars or sixteenths with an **s** suffix.
4. Press **Space**. Each track repeats at its own length. **Carry** keeps unchanged banks running into the selected scene. The first scene always restarts. A mint outline marks selection and an amber number follows playback. Switch modes during playback at the next bar. **Back** closes the view while the song keeps playing.
5. The song loops after its last scene. Editing a clip or its duration affects the next visit. Edit a bank in the step editor to change every scene that references it. **Live** identifies the sounding bank when you return to the editor.

Sound and Song share a 128-entry history for synth settings, scenes, MIDI assignments, channel gain, pan, solo and mute, master gain, tempo, swing, seed and manual effects. Changes between UI polls can group together. Continuous MIDI moves group until a short pause. Pattern and automation history stay separate. Drum presets, track length, resolution and global mute are outside these histories.

## Connect a MIDI controller

- Press **T** from the step editor or **MIDI setup** in Keys. Select an input and press **R** to play. Note input is active in Keys only. Velocity zero releases the note. Mono plays the latest note. Poly reuses a matching key and input channel, then a free voice, then the oldest held voice. **Panic** or **Backspace** outside a text field stops playback. A focused slider uses Backspace to reset.
- Synth notes range from MIDI 24 to 84. Drum keys follow the printed pad numbers. Kick, snare, clap, closed hat and open hat use 36, 38, 39, 42 and 46. Low, mid and high toms use 41, 45 and 50. Rim, cowbell or ride, and cymbal or crash use 37, 56 and 49. The Drum 08 also uses 75 and 70 for claves and maracas.

- Press **T**, choose an input and select a gain, pan or effect under **Map to**. Press **Learn** and move one knob. Channel and CC number appear next to **Clear**. Reusing the same CC on the same channel moves its assignment. An active automation point takes priority over an effect knob.
- Choose **Follow clock** to arm MIDI Start, Stop and Continue. Start rewinds and waits for clock. Stop pauses. Continue resumes. A lost clock pauses after about half a second. Send a new Start or Continue to resume. Local **Stop** or **Space** disarms sync and rewinds.
- **Scan** disconnects the current port and refreshes the list. Mappings travel with the project. Input selection and external sync are session-only. Follow clock receives 24 pulses per quarter and is available when MIDI output is off. Export uses the project's internal BPM.

## Save and export

1. Set each track's gain and pan. **S** solos one or more tracks. **M** always silences its track. Check the master level before exporting.
2. **Save** creates a [FreeBirth project](docs/PROJECT_SCHEMA.md) with the tempo, sounds, bank selections, patterns and mix. An asterisk marks changes. The previous save is available as a `.fbproj.bak` file through **Open**. **New** starts with empty patterns. Projects saved by 1.0.0-rc.1 and earlier use `.rbnext` and still open; plain Save writes a sibling `.fbproj` and leaves the legacy file untouched, or asks for **Save as** if that file already exists.
3. Choose 44.1, 48 or 96 kHz, a resolution and a duration in 4/4 bars. **Export WAV** writes the current mix starting at step one, including mutes and solos. The monitor tone is excluded. Export runs offline, so you can keep editing. The last 5 ms fade out and the file keeps your master gain. **16-bit dithered** adds deterministic TPDF dither before clamping; the constant noise floor also dithers digital silence, so a dithered file does not end on an exact zero. 24-bit PCM and 32-bit float ignore dither.

**Song on** exports one full pass at the saved tempo. In Pattern mode, choose the duration in bars. By default delay and reverb stop at the export boundary. Enable **Tail** to keep rings, drum decay and effect repeats after the last musical frame until they stay below −90 dBFS, ending with a 5 ms fade. A still-audible tail stops at 30 seconds with a 1-second fade. A muted project gets the minimum 5 ms tail. Export and stem options are session-only and start off.

**Export stems** in Song view creates a new `.stems` folder. Import all four stereo 32-bit float WAVs from time zero. Channel gain, pan, solos and mutes apply. Master gain, global mute, saturation and shared effects are excluded. Each file has a 5 ms fade at both ends. With **Tail** on, all four files share the longest tail length and shorter tails are padded with silence. Use **Export WAV** to capture the processed mix. Cancel either export from the sidebar, including during the tail; a cancelled export leaves an earlier destination file untouched. See [export quality](docs/ADR/024-export-quality.md).

FreeBirth 1.0.0-rc.1 opens projects from 0.3 through 0.20. Once you enable Poly, saves use schema 7, even after switching back to Mono. Otherwise saves use schema 5 without custom samples and schema 6 with sample assignments. Use **Save as** to keep an editable copy for older versions. The app checkpoints unsaved changes about every three seconds. Following a crash it reopens the latest readable copy, stopped and untitled. Choose **Save as** to keep it. See [recovery details](docs/PROJECT_SCHEMA.md#saving-and-recovery).

See the [milestone status](IMPLEMENTATION_STATUS.md) for what has been tested.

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

- [Desktop checks, profiling and known limitations](docs/RELEASE.md)
- [Signal path and real-time boundaries](docs/ARCHITECTURE.md)
- [Swing, probability, locks and automation](docs/SEQUENCER_SPEC.md)
- [Synthesis, gate and slide behavior](docs/DSP_SPEC.md)
- [DSP and virtual-device tests](docs/TEST_PLAN.md)
- [Engineering decisions](docs/ADR)

## License

Original FreeBirth code and documentation are [MIT licensed](LICENSE). JUCE has separate terms. Distributing the combined desktop application requires compliance with AGPLv3 or an appropriate JUCE license. Read the [JUCE notice](NOTICE.md) before distributing builds.

Vibecoded by Ognjen. December 2026.
