# FreeBirth user guide

This guide covers the instrument views beyond the [quick start](../README.md). For sending MIDI to other devices, see the [MIDI guide](MIDI.md).

## Play a chord

![Glass Harbor in the four-voice piano roll](images/roll.png)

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

![Sampler with a trimmed Ember kick](images/sampler.png)

1. Check **Audio** at low volume. Press **B** for Sampler, or click **Sampler** in either drum grid. Choose **3** for Drum 08 or **4** for Drum 09. Use **Factory kits** to try Ember or Prism without changing the rhythm.
2. Select a pad. **Folder** lists up to 4,096 WAV files in one directory. Type to filter, click to audition, then double-click or press **Assign** to replace the pad. **Star** saves a favorite locally. **Stars** recalls favorites across folders. Drop a WAV directly on a pad here or in **Keys**.
3. Drag the orange markers to trim. Zoom with **+** and **−**. Pan with the wheel or focus the waveform and use Left and Right. Edit pitch, decay, gain, level, attack, fade and reverse. **Normalize** uses the full file peak. **Hear** auditions the edit through master volume and mute, outside the track mix and effects.
4. Use **Undo** or **Redo** for up to 24 sampler changes. **Restore built-in** clears one assignment. **Save kit** writes a reusable `.fbkit` for the same Drum 08 or Drum 09 layout. The kit applies across banks A–D.
5. Keep **FreeBirth Samples** beside the project or kit when moving it. Use **Save as** in an empty folder to collect one song. A red pad indicates missing audio. **Relink** checks the original content and keeps edits. **Assign** replaces it with a different sound. Relink or restore missing pads before exporting audio.

Use little-endian RIFF WAV, mono or stereo, 16/24/32-bit PCM or 32-bit float at 8–192 kHz. Each hit may contain up to 10 seconds, 960,000 frames and 16 MiB. Stereo files are averaged to mono for the drum voice. Rendering and stems remain stereo.

Extract the whole demo pack. Open **01 Glass Harbor.fbproj** for a 16-bar arrangement at 125 BPM or **02 Velvet Circuit.fbproj** for an eight-bar groove at 112 BPM. Both include WAV and MIDI renders.

## Play and record

![Keys view with the Acid A keyboard and pattern steps](images/keys.png)

1. Check **Audio** at low volume and press **R** for **Keys**. Press **1** or **2** for a synth, **3** or **4** for a kit. You can play with the transport stopped.
2. Use **A W S E D F T G Y H U J K** for one chromatic octave or the marked drum hits. Click higher on a key or pad for a louder strike. **Key velocity** sets the computer keyboard level. **Oct −/+** shifts the piano.
3. Choose a bank. Use **Pattern** with internal tempo to record. **Overdub** keeps untouched steps. **Replace** clears this loop on the first new hit. Save a copy first if you want to keep both versions.
4. Press **Record**. From stopped, **Count in** plays four beats before recording. During playback recording starts immediately. Choose **Off**, **Recording** or **Always** for the metronome. Count-in clicks still sound in Off mode. The click never appears in exports.
5. Play the part. **100%** snaps to the nearest local step. **50%** keeps half the timing difference. **Groove** keeps as much as the grid allows, up to 12% of the step in either direction. A held synth note writes ties for up to one loop. The most recent note on a step wins within its voice.
6. Press **Finish** to continue playback or **Panic** to stop and release held notes. Changing track, changing bank, saving or leaving Keys finishes a take. Press **R** or **Esc** to return to the editor. **Undo** and **Redo** in Keys recall up to 32 whole passes or imports. They refuse to overwrite unrelated later changes to the loop.

![Performing with the Drum 08 pads](images/pads.png)

## Shape a sound

![The Sound editor with two synth layers, master effects and linked compressor](images/sound.png)

1. Check **Audio** at low volume and press **Space**. Press **V** for **Sound**. Switch synths with **1** and **2**. From a drum track, Sound opens Acid A.
2. Select **Sub cellar** on Acid A. Turn up **Sub** for the lower octave. Choose **Pulse** and adjust **Pulse width**. Try **Twin saw** on Acid B, then turn **Detune** while **Saw II** is up. **Filter LFO** sets the sweep amount. Type a rate like 0.5 Hz for a two-second cycle.
3. Choose **Warm glue** in **Master preset**. Raise **Dirt mix** to hear how gain and tone change the distortion. Switch from **Soft saturation** to **Wavefold** for a brighter edge. Raise **Chorus mix** for stereo movement.
4. Lower **Threshold** until the meter moves. It shows compressor gain reduction before makeup and blend. A slower attack lets more of each drum hit through. **Comp mix** blends compressed and dry audio.
5. **Bypass FX** compares the entire master rack, including the effects on **F**. **Clean** resets only distortion, chorus and compression in Sound. **Undo** restores the previous settings. Press **V** or **Esc** to return.

All three Sound effect mixes start at zero. Sound changes are saved with the project. Automation and MIDI control still target the original eight effects controls.

## Perform a set

![Live performance with two banks queued and a snare roll held](images/live.png)

1. Check **Audio** at low volume. Press **L** for Live and **Space** to play. The opening set has four playable banks on each instrument. **New** clears all 16 banks.
2. Choose **Step**, **Beat**, **Bar** or **4 bars**. Press **2** then **B** to launch the second synth’s B pattern. **NEXT** shows the queued bank. **LIVE** marks the sounding one. Click the sounding pad again to cancel a pending switch. Buttons on the right sidebar keep their immediate editor behavior.
3. Choose 1/8, 1/16, 1/16 triplet or 1/32 beside each track. Changing speed restarts that track on the next sixteenth. Hold **Tom fill**, **Snare roll**, **Echo** or **Reverb** for a temporary variation. The two effects follow the rack bypass.
4. In Pattern mode with internal tempo, press **Record song**. Playback starts immediately from stopped. During playback the take starts on the next bar and restarts the four patterns. Queue banks with **1–4** and **A–D** or click pads. **Finish take** keeps playback going and switches to the recorded song at the next bar. Stop, leaving Live or saving also finishes the take.
5. Press **T** to edit the result. A take replaces the arrangement. Use **Undo** in Song to restore it. Each of the 16 scenes can hold up to eight bars. At capacity the app keeps the recorded prefix. Save the project to keep it on disk.

The recorder captures bank launches and their timing. It references the current patterns and settings. Hold gestures, tempo changes and knob movements are not recorded as events. Finish before relying on recovery.

### Shape the groove

In Live, pick a track by its row name. Use Up and Down for drum rows, brackets for steps and the page arrows for longer patterns. A plus marks an enabled note or hit. Set **Shift** from −12% to +12% of the local step. An early first hit starts on the launch boundary. **Protect** marks a step with a star. **Odds** sets the chance that **Mutate** changes each unprotected step within the loop. It edits one bassline or drum row. Undo reverses the whole gesture.

## Make a variation

Choose **Copy** on Acid A, select bank **B**, then **Paste**. Press **Double** and select **17–32** to edit the second half. Each instrument has four slots, A–D. Switching slots starts the new pattern on the next sixteenth. Page buttons change only the view. Double repeats the current loop over the following steps and extends its length, up to 64.

Bank Copy includes length and every active voice or drum row, including inactive steps. Paste works between synths in matching modes or within the same kit. Undo restores step edits per row and bank. Length and sound changes stay in place. **Load preset** changes the selected instrument's sound while keeping its patterns.

## Add movement

Select a note or drum step. The four controls below the editor belong to that step. A purple mark shows which steps have custom settings.

- **Chance** makes a single decision for the entire group of hits. **Ratchet** fits one to four equally spaced hits inside the step.
- **Cut lock** and **Res lock** set cutoff and resonance for one synth step. On drums, **Pitch lock** spans −12 to +12 semitones and **Decay lock** spans 20–200% of the original decay. The sliders show position within these ranges. Double-click to return to **Off**.
- Press **F** for **FX + Swing**. Swing at 50% is straight. Try 58% to delay alternate sixteenths. Change **Seed** to generate another sequence of probability decisions. Keep it unchanged to repeat the same performance from the start.

## Automate the mix

![Master effects with the delay automation lane selected](images/effects.png)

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

## Shortcuts and controls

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

![Keyboard shortcuts and audio diagnostics](images/help.png)

Drag controls, click values to type or double-click the control to reset. **440 Hz** temporarily replaces the mix with a reference tone. The separate JUCE device test button bypasses the app's mute and gain.
