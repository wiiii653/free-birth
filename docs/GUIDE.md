# Natterjack user guide

This guide covers the instrument views beyond the [quick start](../README.md). For sending MIDI to other devices, see the [MIDI guide](MIDI.md).

## Play a chord

![Glass Harbor in the four-voice piano roll](images/roll.png)

1. Choose Acid A or B and check **Audio** at low volume. Press **R** for Keys. Click **Mono** to switch to **Poly / 4**. Hold **A D G J** together for a major seventh chord. Choose **Pattern** and press **Record** to capture chords with independent note lengths.
2. Press **P** to open the piano roll. Click a note to edit its voice. Choose **Voice 1–4** or press **J** and **K** with the grid focused to cycle through voices. Each has a separate colour. In Poly, click a new pitch above an existing note to use a free voice.
3. For a quick harmony, start with an empty pattern, draw a note and choose **Minor 7**. Click **Build chord**. This switches on Poly and copies the selected notes and their expression to the other voices. Pick from 12 shapes, with inversions for the first nine. If a target is occupied or out of range, the entire edit is skipped. **Hear** previews the chord at the cursor while stopped.
4. Switch back to **Mono** to hear voice 1 alone. The extra voices stay in your project. The step editor edits voice 1. The roll edits the selected voice. Switching modes is separate from undo.

## Draw a bassline

1. Check **Audio** at low volume. Pick Acid A or B and press **P**. For a blank pattern, use **New** first; it clears all 16 patterns per track. Choose a pattern on any of the four pattern pages before editing. Click an empty step to draw. Drag right to sustain, drag a note to move it, or drag its right edge to resize. In Mono, clicking another pitch in an occupied column retunes that note. Right-click a note to erase it.
2. A long note uses same-pitch slides across consecutive steps. **End gate** adjusts its last step. Shift-drag across a range or Ctrl/Cmd-click notes to build a selection. **Repeat** copies the phrase directly after itself. For **Paste**, click the numbered ruler to place the cursor first. Moves and copies need free space. The sidebar has separate controls for whole patterns.
3. Pick a root and scale to guide new notes. **Snap** tunes the selection. **Quantize** clears timing shifts. Drag in the velocity strip or use the controls below for selected steps. **Accent** and **Slide** change emphasis and outgoing glide. Click a piano key or **Hear** to preview dry notes while stopped.
4. **Ghost** outlines the other synth's selected pattern. **Follow** tracks playback in the current pattern. Show 16, 32 or 64 steps at once. The step-view buttons 1–16 through 49–64 show groups of 16 steps. Scroll vertically for pitches. **P** or **Escape** returns to the step editor. Both views share pattern history.

With focus on the roll, **[** and **]** navigate, **Q** adds or removes a note from the selection and **G** clears the selection. With nothing selected, arrows move the cursor and **Enter** draws or selects a note. With notes selected, arrows move them in time and pitch. Shift+Up/Down moves an octave and Shift+Left/Right resizes a single note. Use Ctrl/Cmd+A, C, V or D to select all, copy, paste or repeat. **Delete** removes the selection.

## Build a drum kit

![Sampler with a trimmed Ember kick](images/sampler.png)

1. Check **Audio** at low volume. Press **B** for Sampler, or click **Sampler** in either drum grid. Choose **3** for Drum 08 or **4** for Drum 09. Use **Factory kits** to try Ember, Prism or Pixel without changing the rhythm.
2. Select a pad. **Folder** lists up to 4,096 WAV files in one directory. Type to filter, click to audition, then double-click or press **Assign** to replace the pad. **Star** saves a favorite locally. **Stars** recalls favorites across folders. Drop a WAV directly on a pad here or in **Keys**.
3. Drag the orange markers to trim. Zoom with **+** and **−**. Pan with the wheel or focus the waveform and use Left and Right. Edit pitch, decay, gain, level, attack, fade and reverse. **Normalize** uses the full file peak. **Hear** auditions the edit through master volume and mute, outside the track mix and effects.
4. Use **Undo** or **Redo** for up to 24 sampler changes. **Restore built-in** clears one assignment. **Save kit** writes a reusable `.fbkit` for the same Drum 08 or Drum 09 layout. The kit applies across every pattern on all four pattern pages.
5. Keep **Natterjack Samples** beside the project or kit when moving it. Older songs may have a **FreeBirth Samples** folder instead. Keep that one too until you have saved the song and its kits again. Use **Save as** in an empty folder to collect one song. A red pad indicates missing audio. **Relink** checks the original content and keeps edits. **Assign** replaces it with a different sound. Relink or restore missing pads before exporting audio.

Use little-endian RIFF WAV, mono or stereo, 16/24/32-bit PCM or 32-bit float at 8–192 kHz. Each hit may contain up to 10 seconds, 960,000 frames and 16 MiB. Stereo files are averaged to mono for the drum voice. Rendering and stems remain stereo.

Extract the whole demo pack. Open **01 Glass Harbor.fbproj** for a 16-bar arrangement at 125 BPM or **02 Velvet Circuit.fbproj** for an eight-bar groove at 112 BPM. Both include WAV and MIDI renders.

## Play and record

![Keys view with the Acid A keyboard and pattern steps](images/keys.png)

1. Check **Audio** at low volume and press **R** for **Keys**. Press **1** or **2** for a synth, **3** or **4** for a kit. You can play with the transport stopped.
2. Use **A W S E D F T G Y H U J K** for one chromatic octave or the marked drum hits. Click higher on a key or pad for a louder strike. **Key velocity** sets the computer keyboard level. **Oct −/+** shifts the piano.
3. Choose a pattern on the visible pattern page (banks A–D, pages 1–4). Use **Pattern** with internal tempo to record. **Overdub** keeps untouched steps. **Replace** clears this loop on the first new hit. Save a copy first if you want to keep both versions.
4. Press **Record**. From stopped, **Count in** plays four beats before recording. During playback recording starts immediately. Choose **Off**, **Recording** or **Always** for the metronome. Count-in clicks still sound in Off mode. The click never appears in exports.
5. Play the part. **100%** snaps to the nearest local step. **50%** keeps half the timing difference. **Groove** keeps as much as the grid allows, up to 12% of the step in either direction. A held synth note writes ties for up to one loop. The most recent note on a step wins within its voice.
6. Press **Finish** to continue playback or **Panic** to stop and release held notes. Changing track, changing pattern, saving or leaving Keys finishes a take. Press **R** or **Esc** to return to the editor. **Undo** and **Redo** in Keys recall up to 32 whole passes or imports. They refuse to overwrite unrelated later changes to the loop.

![Performing with the Drum 08 pads](images/pads.png)

## Shape a sound

![The Sound editor with two synth layers, master effects and linked compressor](images/sound.png)

1. Check **Audio** at low volume and press **Space**. Press **V** for **Sound**. Switch synths with **1** and **2**. From a drum track, Sound opens Acid A.
2. Select **Sub cellar** on Acid A. Turn up **Sub** for the lower octave. Choose **Pulse** and adjust **Pulse width**. Try **Twin saw** on Acid B, then turn **Detune** while **Saw II** is up. **Filter LFO** sets the sweep amount. Type a rate like 0.5 Hz for a two-second cycle.
3. Choose **Warm glue** in **Master preset**. Raise **Dirt mix** to hear how gain and tone change the distortion. Switch from **Soft saturation** to **Wavefold** for a brighter edge. Raise **Chorus mix** for stereo movement.
4. Lower **Threshold** until the meter moves. It shows compressor gain reduction before makeup and blend. A slower attack lets more of each drum hit through. **Comp mix** blends compressed and dry audio.
5. **Bypass FX** compares the entire master rack, including the effects on **F**. **Clean** resets only distortion, chorus and compression in Sound. **Undo** restores the previous settings. Press **V** or **Esc** to return.

All three Sound effect mixes start at zero. Sound changes are saved with the project. Automation and MIDI control still target the original eight effects controls.

## Chip sound: Crunch, the chip voice and Pixel

Press **C** or click **Chip** beside **Track length** to open the **Chip** view. The top four rows control **Crunch**, a stepped, lo-fi insert on each track. The two rows below control the **Chip voice** for Acid A and Acid B. Press **C**, **Back**, **Escape** or the **Chip** button to return to the steps. Opening Chip closes the other views, and it works from a synth or drum track without changing the selected track.

**Crunch** sits before each track fader, so it is included in that track's stem. Each track has **Level steps** (8 bit, 4 bit or 16 steps 3 dB apart), **Rate** (Full or 50066 down to 6258 Hz), **Push** up to 24 dB, **Low** and **High** shelves by ±12 dB, a 7 kHz output **Filter**, and **Mix**. At Mix 0% Crunch is skipped exactly. Turn Mix up on one or more tracks to hear it; push, tone, filter and mix smooth over 5 ms, and rate or level changes step at the next latch.

The **Chip voice** replaces a synth's usual oscillators when its **On** button is lit. Choose **Wave** (square, 25% or 12.5% pulse, short or long gritty shift-register loops, 17-bit noise, buzz saw or buzz triangle), **Clock** (fine or coarse), **Volume** (smooth or 15 stepped levels on a 20 ms frame), **Fade** (how far Decay pulls the volume down while held), **Arp** (off, octave, minor, major, fourth, seventh or chord), **Speed** (frames per arpeggio note) and **Filter**. Switching On or Off takes effect at the next fresh note; a held or slid note keeps its source. With **Filter Off** the waveform skips Drive, the low-pass, Sub, Saw II, Detune and the filter LFO; with **Filter On** it runs through them. In **Poly**, **Chord** plays the gated notes one at a time, lowest first, on one voice; in **Mono** it is off. Arpeggio notes are heard only and are never recorded or exported.

![Chip view with Crunch on two tracks and the chip voice on](images/chip.png)

The **Sound** and sidebar preset lists add six chip presets after the old eight: **Square lead**, **Thin pulse**, **Chord ladder**, **Grit bass**, **Buzz bass** and **Noise sweep**. A preset sets the synth and chip controls together in one undo step, leaves Mono/Poly and Crunch alone, and the old eight presets still reset the chip settings. **Pixel** is the third **Factory kit** in the Sampler, beside Ember and Prism. It is an original set of 13 one-shots made only from stepped square waves, shift-register noise and stepped volume, so it loads onto Drum 08 and the 11 rows of Drum 09 like any other kit.

- **Crunchy drums:** press **B**, choose **Factory kits** and load **Pixel** on Drum 08 or Drum 09. Press **C**, set Drum 08 **Level steps** to 4 bit, **Rate** to 15700 Hz and **Mix** to 60%. Try a little **Push** and **High**.
- **Arpeggio lead:** select Acid A, choose **Thin pulse** in the preset list, then press **C** and keep the chip voice **On** with **Arp** Octave and **Speed** 1 or 2. For chords, switch to **Poly** and try **Chord ladder** with **Arp** Chord.
- **Buzz bass:** select Acid A or B, choose **Buzz bass** (or **Grit bass**), press **C** and keep **Filter On**. Lower **Cutoff** for weight or raise **Resonance** for edge.

Crunch and chip settings save with the project in schema 9 only when used; **New** resets them. Stems include Crunch, while sends stay out of stems. Projects using Crunch or the chip voice need Natterjack 1.2: **1.1.0-beta.1 cannot open them**. See [ADR 033](ADR/033-track-crunch.md), [ADR 034](ADR/034-chip-voice.md) and [ADR 035](ADR/035-chip-drums.md).

## Perform a set

![Live performance with two patterns queued and a snare roll held](images/live.png)

1. Check **Audio** at low volume. Press **L** for Live and **Space** to play. The opening set has four playable patterns per track on the first pattern page; pages 2–4 start empty. **New** clears all 16 patterns per track.
2. Choose **Step**, **Beat**, **Bar** or **4 bars**. Pick a pattern page with the sidebar page control, comma and full stop, or choose the page shown on the pad labels. Pads show that visible pattern page for all four tracks. Press **2** then **B** to launch the second synth’s B pattern on the visible page. **NEXT** shows the queued pattern and **LIVE** marks the sounding one. If a track sounds or is queued on another page, the status line below the pads names it. Click the sounding pad again to cancel a pending switch. Buttons on the right sidebar keep their immediate editor behavior.
3. Choose 1/8, 1/16, 1/16 triplet or 1/32 beside each track. Changing speed restarts that track on the next sixteenth. Hold **Tom fill**, **Snare roll**, **Echo** or **Reverb** for a temporary variation. The two effects follow the rack bypass.
4. In Pattern mode with internal tempo, press **Record song**. Playback starts immediately from stopped. During playback the take starts on the next bar and restarts the four patterns. Queue patterns with **1–4** and **A–D** or click pads on the visible pattern page. **Finish take** keeps playback going and switches to the recorded song at the next bar. Stop, leaving Live or saving also finishes the take.
5. Press **T** to edit the result. A take replaces the arrangement. Use **Undo** in Song to restore it. Each of the 64 scenes can hold up to eight bars. At capacity the app keeps the recorded prefix. Save the project to keep it on disk.

The recorder captures pattern launches and their timing. It references the current patterns and settings. Hold gestures, tempo changes and knob movements are not recorded as events. Finish before relying on recovery.

### Shape the groove

In Live, pick a track by its row name. Use Up and Down for drum rows, brackets for steps and the page arrows for longer patterns. A plus marks an enabled note or hit. Set **Shift** from −12% to +12% of the local step. An early first hit starts on the launch boundary. **Protect** marks a step with a star. **Odds** sets the chance that **Mutate** changes each unprotected step within the loop. It edits one bassline or drum row. Undo reverses the whole gesture.

## Make a variation

Each instrument has 16 patterns: banks **A–D** on pattern pages 1–4. Page 1 shows **A**–**D**; other pages show **A2**–**D4**. The page control beside the letter buttons changes only the view, and picking a letter selects the pattern on that visible page. **, / .** change the pattern page in the step editor and Live. Selecting a track shows the page of its selected pattern. Switching patterns starts the new pattern on the next sixteenth. The **1–16**, **17–32**, **33–48** and **49–64** buttons are step-view pages and do not change the pattern page.

Choose **Copy** on Acid A, select pattern **B**, then **Paste**. Press **Double** and select **17–32** to edit the second half. Double repeats the current loop over the following steps and extends its length, up to 64.

Pattern Copy includes length and every active voice or drum row, including inactive steps. Paste works between synths in matching modes or within the same kit. Undo restores step edits per row and pattern. Length and sound changes stay in place. **Load preset** changes the selected instrument's sound while keeping its patterns.

## Add movement

Select a note or drum step. The four controls below the editor belong to that step. A purple mark shows which steps have custom settings.

- **Chance** makes a single decision for the entire group of hits. **Ratchet** fits one to four equally spaced hits inside the step.
- On synths, **Cut lock** and **Res lock** set cutoff and resonance for one step. **Decay lock** spans 20 ms to 1200 ms, **Env lock** sets filter env mod 0–100%, and **Acc lock** sets accent 0–100% on accented steps. On drums, **Pitch lock** spans −12 to +12 semitones, **Decay lock** spans 20–200% of the original decay, and **Level lock** sets 0–100% for that hit, including samples.
- The two buttons in front of the lock sliders name the lock each slider edits. Click one to choose any lock for the current track type: Cut, Res, Decay, Env and Acc lock on synths, Pitch, Decay and Level lock on drums. Picking the other slider's lock swaps them. The synth and drum choices are remembered separately while the app runs and are not saved in the project. A lock set on the selected step but hidden from both sliders shows a lilac dot on the buttons and its value in the menu.
- The sliders show position within the chosen ranges or **Off**. Double-click to return to **Off**. Titles and tooltips name the chosen lock, range and Off gesture. Locks hold for the step's ratchets and never change the manual knob or row level. The drum **Level lock** changes only local audio; external MIDI velocity and exported MIDI files do not carry locks.
- Press **F** for **FX + Swing**. Swing at 50% is straight. Try 58% to delay alternate sixteenths. Change **Seed** to generate another sequence of probability decisions. Keep it unchanged to repeat the same performance from the start.

## Mix the tracks

![The mixer showing Delay and Reverb sends](images/sends.png)

The mixer panel on the right shows each track's stereo meter and its **M** and **S** buttons. The compact button at its top reads **Mixer** while each track shows **Gain** and **Pan**. Click it to switch the two sliders to **Delay** and **Reverb** sends and its label becomes **Sends**; click again to return. Controls stay in the same places, the starting view is **Mixer**, and the view choice is not saved in the project.

Each track has a Delay send and a Reverb send from 0% to 100%, default 0%. Sends are post-fader: they follow track gain, pan, mute and solo. They feed a shared stereo delay and reverb separate from the master rack. The send delay follows **Time** and **Feedback**, and the send reverb follows **Decay**, including Feedback and Decay automation. The master **Delay** and **Reverb** amount knobs and the held **Echo** and **Reverb** gestures affect only the master rack, not the sends. There is no separate return level.

The send returns join the mix before the master rack, so master EQ, drive, distortion, chorus, compression and master tanh apply to them. **Bypass** switches off the master rack only; the sends stay audible. Turning a send down stops new input and lets its echoes ring out. Restarting clears both send effects. While **Mixer** is shown, a small lilac dot on the button marks any send above zero and its tooltip explains the dot. Send changes are part of the shared song and mixer undo, mark the project changed, and **New** resets them to zero. Sends have no MIDI mapping, automation lane or step lock.

## Automate the mix

![Master effects with the delay automation lane selected](images/effects.png)

1. Open **FX + Swing**. Choose **Delay** below its knob. **Time** sets the interval for the stereo ping-pong repeats. **Feedback** controls their decay.
2. Drag the bars for steps 4, 8, 12 and 16 above the manual delay amount. Purple numbers mark automated steps. Click a number to return that step to the knob. Each lane repeats every bar, even when individual tracks have different lengths.
3. Try another lane for distortion, three-band EQ or reverb. **Undo**, **Redo** and **Clear lane** work on automation in this view. **Bypass** lets you hear the dry mix, with track sends still audible. Feedback and Decay automation also drives the track send effects; the master Delay and Reverb amount knobs still act only on the rack. Press **F** to return to the patterns.

## Arrange a song

1. Prepare patterns on pattern pages 1–4. Press **T** or click **Song**. Each column is a scene; a song has up to 64 scenes of up to eight bars, so the longest arrangement is 512 bars. Choose the number of scenes (up to 64), then click **Pattern** to switch to **Song on**.
2. The 16 columns show one scene range at a time: **Scenes 1-16**, **Scenes 17-32**, **Scenes 33-48** or **Scenes 49-64**. Use the compact scene range control at the left of the scene number row or **Page Up** and **Page Down** to browse ranges. Browsing another range does not change the selection; the mint selection outline appears only when the selected scene is in the visible range. Selecting a scene from the list, **Duplicate**, **Delete**, **Left**, **Right**, undo and redo bring the selected scene into view. Playback does not move the view; if the playing scene is in another range, the range control shows **Playing** and that range.
3. Click a scene number to select it. Scene numbers, titles and tooltips use the real scene number, 1–64. **Capture** writes each track’s selected pattern into that scene. With the visible pattern page, click a clip to cycle through its A–D patterns and then rest. If a clip is on another pattern page, the first click moves it to A of the visible page. Shift-click cycles backwards. Ctrl/Cmd-click a clip to edit its pattern and show its pattern page. Each scene referencing that pattern will hear the change.
4. **Duplicate** inserts a copy using the first inactive slot. Drag a scene number to reorder inside the visible range, or use **Left** and **Right**, which carry on into the next range. **Delete** closes the gap and parks the removed scene in the first inactive slot. Shortening a song hides the remaining scenes but keeps their contents when you lengthen it again, including across ranges and saved files. Use **Steps** for exact durations of 1–128 sixteenths. The **Length** row shows whole bars or sixteenths with an **s** suffix.
5. Press **Space**. Each track repeats at its own length. **Carry** keeps unchanged patterns running into the selected scene. The first scene always restarts. A mint outline marks selection and an amber number follows playback. Switch modes during playback at the next bar. **Back** closes the view while the song keeps playing.
6. The song loops after its last scene. Editing a clip or its duration affects the next visit. Edit a pattern in the step editor to change every scene that references it. **Live** identifies the sounding pattern when you return to the editor.

Sound and Song share a 128-entry history for synth settings, scenes, MIDI assignments, channel gain, pan, solo, mute, delay send, reverb send, master gain, tempo, swing, seed and manual effects. Changes between UI polls can group together. Continuous MIDI moves group until a short pause. Pattern and automation history stay separate. Drum presets, track length, resolution and global mute are outside these histories.

## Export

**Export WAV** renders the mix from step one, including mutes, solos, track sends and the master rack. **Tail** keeps ringing delay, reverb, send and release tails, up to 30 seconds.

**Export stems** in Song writes four dry stereo 32-bit float WAV files to a new folder before the master rack. Each stem contains its track Crunch sound but no send signal, and the files are byte-identical whatever the sends are, with or without Tail. The mixed WAV contains Crunch and the send returns, and Tail includes their ring-out. Stems align to the longest tail when Tail is enabled.

## Window sizes and display

The main window resizes freely. At 1260 × 726 and larger it shows the full design scaled uniformly and centred. When the window is narrower, the right column folds away; click **Panels** in the header or press **I** to open it as a side panel. The panel shows the same Project, Pattern bank and Mixer controls. **Esc** closes an open side panel before it closes a view. **F6** opens the panel when it moves to one of its parts and closes it again when it moves out if F6 opened it. The closed button shows an amber dot for unsaved changes and a render percentage during export.

When the window is short, the transport uses one slimmer row and the footer drops its status line. **Help** and **License** move to the header. The audio device status remains in the **Audio** tooltip, and an audio error is shown on the **Audio** button and in the header or footer. The smallest window is 880 × 600; text stays at least 11 logical pixels high and is never squeezed below 80% of its normal width. **Ctrl/Cmd +** and **−** step through scales, including the compact sizes, and **Ctrl/Cmd + 0** returns to 1260 × 726 when the display fits it. On a smaller display the app opens at the largest size that fits and picks the compact mode itself.

![Compact layout at the minimum 880 x 600 window with the side panel closed](images/compact.png)

![The side panel open at the minimum window size](images/compact-side.png)

Dialogs fit the minimum display. On a HiDPI display the window icon and Sampler waveform are drawn at the physical resolution.

## Shortcuts and controls

| Key | Action |
| --- | --- |
| F1 | Keyboard reference, device load, reported xruns and Copy diagnostics |
| F6 / Shift + F6 | Header, Transport, editor or open view, Footer, Project, Pattern bank, Mixer |
| I | Open or close the side panel in a narrow window |
| Tab / Shift + Tab | Move between controls |
| Enter / Backspace | Activate or type a value / reset the focused slider |
| Arrow keys | Adjust a focused slider. Left and Right move along a focused synth row or drum grid. Up and Down change drum rows. |
| Enter / Shift+Enter on a song cell | Activate the cell / cycle a clip or duration backwards |
| Ctrl/Cmd+Enter on a song clip | Open the clip for editing |
| Ctrl/Cmd+Shift+M | Open Song and focus the MIDI output port |
| Alt/Option+Up or Down in Roll | Pan the pitch view without moving notes |
| Alt/Option+Enter in Roll | Audition the pitch at the cursor |
| Ctrl/Cmd + plus, minus or 0 | Enlarge, shrink or restore the standard window |
| 1 through 4 | Choose Acid A, Acid B, Drum 08 or Drum 09 |
| , / . | Previous or next pattern page in the step editor and Live |
| B | Sampler, browser and kits from the step editor |
| V | Sound, voice presets and master dynamics |
| C | Chip: per-track Crunch insert. In Live, C launches pattern C instead. |
| R | Keys, pads, recording and MIDI files. The marked letters play notes in this view. |
| Page Up / Page Down | Previous or next scene range in Song view |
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

The light and dark outline marks keyboard focus. **Tab** visits the controls in each section and **F6** jumps to the next section, landing on the selected track, Tempo, the selected step or hit, Song, Save, the selected pattern or the track's gain. Use **Enter** to operate the focused button and **Space** to start or stop playback in the main window. An open menu or text box handles its own keys. In a file chooser, Ctrl/Cmd+L focuses the file name.

Use **Left** and **Right** to move across a focused synth row. Each row has one Tab stop. The drum grid has one Tab stop. Enter toggles the hit, A accents it, and arrows move the cursor. Brackets still move steps. Arrow and bracket moves repeat when held.

In Song, select a scene and use **Left** or **Right** buttons to replace dragging its number. In Sampler, focus **Start** or **End** to enter a trim percentage. Use the waveform arrows to pan. In the piano roll, arrows and Shift+Left/Right replace dragging and resizing notes, and **Gate** sets the final note length. Load a WAV through the **Load WAV** button in Sampler to assign it without dragging.

JUCE 8.0.6 has no screen reader bridge on Linux. The Linux app says nothing to a screen reader. See [Accessibility](ACCESSIBILITY.md) for what the controls expose on Windows and macOS and what still needs testing. Open **Help** to see your audio output, buffer size, CPU load and reported overruns or underruns. **Copy diagnostics** puts that information on your clipboard. Review the device name before sharing.

![Keyboard shortcuts and audio diagnostics](images/help.png)

Drag controls, click values to type or double-click the control to reset. **440 Hz** temporarily replaces the mix with a reference tone. The separate JUCE device test button bypasses the app's mute and gain.
