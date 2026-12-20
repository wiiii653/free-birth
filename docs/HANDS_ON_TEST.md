# Hands-on test checklist

Automated tests cannot hear the output, click through Windows and macOS dialogs or measure real MIDI cables. This list covers those gaps (item A6 in the [improvement plan](IMPROVEMENT_PLAN.md)). It covers Natterjack 1.2.0. The parts are independent, so do them in any order.

Mark each line **pass**, **fail** or **skipped**. For a failure, note what you did, what you saw and the exact message. A screenshot helps.

## Get ready

- [ ] On each test computer, open the [1.2.0 release](https://github.com/wiiii653/natterjack/releases/tag/1.2.0) in a browser, download the archive for that system and its `.sig` file, and [verify the signature](../packaging/README.md). Until it is published, sign in to GitHub, open the newest green [Build and test run on `main`](https://github.com/wiiii653/natterjack/actions/workflows/build.yml?query=branch%3Amain) and download the artifact for that system: `Natterjack-windows-2022`, `Natterjack-macos-15` or `Natterjack-ubuntu-24.04`. Copying files from a USB stick or network share can skip the security warnings you want to see.
- [ ] Extract the whole archive. A build from the Actions page is a ZIP with the archive inside.
- [ ] Download and extract the whole [1.1.0-beta.1 demo pack](https://github.com/wiiii653/natterjack/releases/download/1.1.0-beta.1/FreeBirth-1.1.0-beta.1-DemoPack.zip). It still has the old name, which also tests that older songs open.
- [ ] Write down the commit from `BUILD.txt`.

Builds from the Actions page have no detached signature. Use them only from this repository's own page.

## 1. Listen

Use speakers or headphones you know well. **Start with the volume low.**

- [ ] Open **Audio** and choose your device. Note the device, sample rate and buffer size.
- [ ] Press **440 Hz**. You hear a steady, clean tone in both ears. Press it again to return.
- [ ] Open **01 Glass Harbor.fbproj** and press **Space**. Listen to all 16 bars, then do the same with **02 Velvet Circuit.fbproj**. There are no clicks, dropouts or harsh clipping.
- [ ] On Acid A, turn **Resonance** up and sweep **Cutoff** slowly, then fast. The sound moves smoothly, without zipper noise or sudden loud peaks.
- [ ] Mute, unmute and change banks while playing. There are no clicks.
- [ ] Press **F**. Raise and lower **Delay** and **Reverb**, then press **Bypass**. The stereo image stays balanced.
- [ ] Press **Export WAV** with **Tail** off and play the file in another player. It sounds like the app.
- [ ] Export again with **Tail** on. The ending fades out naturally and is not cut off.
- [ ] Export once with **16-bit dithered**. A quiet ending fades smoothly into very soft noise.
- [ ] Play for at least 30 minutes. Press **F1** and note the CPU load and reported xruns.

## 2. Windows

- [ ] Open `Natterjack.exe`. If SmartScreen appears, choose **More info**, then **Run anyway**. Note the wording.
- [ ] If Windows says `VCRUNTIME140.dll` or `MSVCP140.dll` is missing, record a **fail** and stop. Current builds should not need them.
- [ ] Run the checks under [Both systems](#both-systems).

Use a PC without developer tools or many games installed if you can. Those often install the missing files for you.

## 3. macOS

- [ ] Note the macOS version and whether the Mac is Apple Silicon or Intel. One of each is ideal.
- [ ] Open `Natterjack.app`. If macOS blocks it, go to **System Settings → Privacy & Security**, choose **Open Anyway** and confirm. Note the wording.
- [ ] If macOS says the app is **damaged**, stop and record a **fail**. Do not work around it.
- [ ] Quit and open it again. There is no second warning.
- [ ] Run the checks under [Both systems](#both-systems).

## Both systems

- [ ] The window is sharp and all text fits. Resize it and use Ctrl/Cmd with plus, minus and 0.
- [ ] Open the Glass Harbor project with **Open** and play it. You hear sound from the chosen device.
- [ ] Change a note, then **Save as** with a new name in a new folder. Close the app, reopen it and open that file. The change and all drum sounds are there.
- [ ] Save again over the same file. The earlier version appears beside it as `.fbproj.bak`.
- [ ] Download the old [1.0.0-rc.1 demo pack](https://github.com/wiiii653/natterjack/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-DemoPack.zip). Open a `.rbnext` song and press **Save**. A new `.fbproj` appears and the `.rbnext` file is still there.
- [ ] Use **Export WAV**, **Export stems** (in Song) and **Export MIDI** (in Keys). Each file appears where you chose.
- [ ] Try to export over an existing WAV. The app asks before replacing it.
- [ ] Change something and close the window. The app asks about unsaved changes.
- [ ] Read `README.md` and follow its links to the user guide and MIDI guide. The screenshots load.

## 4. MIDI timing with two cables

You need an interface with two MIDI outputs and two MIDI inputs, and two ordinary MIDI cables. Two single-port USB interfaces also work.

- [ ] Connect output 1 to input 1 and output 2 to input 2. Disconnect other MIDI clock sources.
- [ ] Press **T**, stop playback and leave **MIDI in** off. Choose the first port under **MIDI out**.
- [ ] Open **Split MIDI**. Choose the second port for **Output 2**, choose **Both** for clock and press **Apply**. Turn on **Clk 1+2**.
- [ ] Turn off all four MIDI track buttons and press **Mute** for a clock-only run.
- [ ] Open **Timing check**. Choose the matching input for **Return 1** and **Return 2**, then press **Play & measure**. It stops by itself after 96 pulses per return.
- [ ] Press **Copy report** and paste it into your notes. Repeat twice more. The medians agree closely.
- [ ] In **Split MIDI**, switch **Linked** to **Independent**, set output 2 to +10 ms and press **Apply**. Measure again. The median is about 10 ms higher than before.
- [ ] Set output 2 back to 0, swap the two cables at the inputs only and swap the two **Return** choices to match. Measure again and keep the report.
- [ ] Repeat one run with a different audio buffer size.
- [ ] Optional: start playback and unplug one cable's USB interface. The app stays responsive, and you can reconnect by hand.

If you own a synth with MIDI in, connect it, enable one track and play. Notes start and stop correctly, and **Panic** leaves nothing sounding.

## 5. New in 1.1

Work on a copy of a project. 1.0.0-rc.1 cannot open a project saved with these features.

- [ ] Use **<** and **>** beside the pattern letters to open page 2. Pick **A2**, program a few steps and play it. Page 1 still plays as before.
- [ ] In **Song**, use the **Scenes** button left of the scene numbers to reach 17–32. Set the song to more than 16 scenes with clips from pages 1 and 2, and listen across the 16 to 17 boundary. There is no gap or click.
- [ ] On Acid A, click **Cut lock** and choose **Decay lock**, then **Env lock** and **Acc lock**. Set different values on several steps. Each step changes clearly and the knob does not move.
- [ ] On a drum track choose **Level lock** and set a few quiet steps. The hits get softer without clicks.
- [ ] Click **Mixer** above the track sliders. Raise **Delay** on Acid A and **Reverb** on Drum 09. The echoes sound clean, and the other tracks stay dry.
- [ ] Lower both sends to 0 while playing. The echoes ring out instead of stopping. Press **Bypass** in **FX + Swing** with a send raised: the send stays audible.
- [ ] Export a WAV with **Tail** on and export stems. The WAV has the echoes; the stems do not.
- [ ] **Save as**, close and reopen the project. Patterns, scenes, locks and sends are all there.

## 6. New chip sounds (1.2)

Use speakers or headphones at low volume. Work on a copy of a project; 1.1.0-beta.1 cannot open a project that uses Crunch or the chip voice.

- [ ] Press **B** for Sampler, choose **Factory kits** and load **Pixel** on Drum 08 and then Drum 09. Listen to each row on its own and preview the factory sounds. The kick falls in steps, snare has a tone plus grit, clap has repeated bursts, hats are short and long bright noise, the three toms fall at different pitches, rim and claves are short high blips, cowbell is two squares, cymbal is long noise and maracas is a short tick. Nothing clips or thumps at the start or end.
- [ ] Press **C** for the Chip view. Set **Crunch** Mix on Acid A and Drum 08, play, and change **Level steps**, **Rate**, **Push**, **Low**, **High** and **Filter**. The track sounds stepped and filtered. Check **Export stems**: both stems include their Crunch sound, while changing a send does not change the stems. **Bypass FX** in FX + Swing leaves Crunch audible.
- [ ] In Chip view switch **Chip voice** On for Acid A and try each **Wave**, **Clock**, **Volume**, **Fade**, **Arp**, **Speed** and **Filter**. A new note picks up On/Off, a held note keeps its source, stepped volume is audible from the first frame, and **Filter Off** skips Drive, the low-pass, Sub, Saw II and the filter LFO.
- [ ] In the **Sound** view and the sidebar preset list try the six new presets: **Square lead**, **Thin pulse**, **Chord ladder** (switch to **Poly** for the chord arpeggio), **Grit bass**, **Buzz bass** and **Noise sweep**. Their loudness is close to the old eight presets. Loading an old preset resets the chip controls, a preset leaves Mono/Poly and Crunch alone, and **Undo** restores the synth and chip together in one step.
- [ ] Save a project with Pixel on a drum track, a chip preset and Crunch, close and reopen it, and export WAV, stems and MIDI. The sounds and settings return. Move or save the kit as `.fbkit`, load it on the matching drum track, and confirm it still plays.

## 7. New responsive layout and display scaling (1.2)

Work on a copy of a project. Keep playback stopped until you have checked the output device.

- [ ] Resize the window freely in width and height. At 1260 × 726 and larger the whole design scales uniformly and stays centred; leftover space is a dark margin.
- [ ] Shrink the width below about 1155 pixels. The right column folds away and the header shows **Panels**. Click **Panels** and press **I** to open and close the side panel. With it open, change a mixer value, switch tracks and views, and confirm the controls left of the panel still work. Press **Esc** with a view open and the panel open: the panel closes first, the view stays, and a second Esc closes the view. Press **F6** until it reaches Save, the pattern bank and the mixer: the panel opens, stays open between those parts, and closes when F6 moves back out.
- [ ] Make the window short (below about 666 pixels high). The transport is one slimmer row, Help and License are in the header, and the footer shows one line. Hover **Audio** to read the device status. If audio is not available, confirm the Audio button and header show the error.
- [ ] Try the minimum window size, **880 × 600**. All text stays readable, nothing overlaps or is clipped, and the side panel, footer and views still work. Press **Ctrl/Cmd + 0** to return to 1260 × 726, then **Ctrl/Cmd + −** and **+** to step through the compact sizes.
- [ ] On a display smaller than 1260 × 726, start the app: it opens at the largest size that fits and picks standard, narrow, short or narrow+short by itself. Test a 1024 × 600 work area if available and note any missing pixels.
- [ ] On a HiDPI display at 150% or 200% scaling, inspect the window icon, transport and mixer meters, one-pixel separators, focus outline and Sampler waveform. They should stay sharp and visible. On Linux, test a private display with Xft.dpi 192 (desktop scale 2).
- [ ] Open **Help** (F1) and confirm the new **I** row is readable and the dialog fits the smallest window. Open **License**, **Audio** setup, MIDI routing, Split MIDI and Timing check at the minimum window size and check their text and controls fit.

## 8. Coming from FreeBirth (1.2)

Do this on a computer where FreeBirth was used before. Close FreeBirth first.

- [ ] Start Natterjack for the first time. Your starred samples (**B**, then **Stars**) and MIDI routing presets (**T**, then **Routing presets**) are there.
- [ ] Open a song you saved in FreeBirth that uses your own samples. It plays with all its sounds.
- [ ] **Save as** into a new folder. A **Natterjack Samples** folder appears beside it. Close the app, reopen the song and check that its sounds are there.
- [ ] Start FreeBirth again. Its own stars and presets are unchanged.

## 9. Keyboard and screen reader (1.2)

1. Plug in or choose a known audio output, lower the volume and keep playback stopped. Start with a blank project. Use Tab and Shift+Tab around the window and F6 in both directions. Shrink to 880 × 600, open Panels with I, visit Project, Pattern bank and Mixer, then close with Escape. Check for a clear outline on each stop and after closing Help and Audio setup.
2. Select Acid A with 1. Use brackets to move to step 5 and G, A and S to turn it on, accent it and slide it. Tab to Cutoff and use arrows, Enter to type a value, then Backspace to reset. Select a preset. Select Drum 08 with 3. Use arrows to find the snare and Enter to add a hit. Open all eight views from the shortcut table. In Song, duplicate a scene, move it left, add a clip and enable Song mode. Adjust a mixer fader, start and stop with Space, undo and redo, save, reopen and export. Open Audio and check the output. In Song choose a known MIDI output with Clock off. Open Help with F1.
3. On Windows, repeat with Narrator or NVDA. In Acid A, check that the focused step says the track, number and kind, with On or Off after toggling. In the header and pattern bank, check that the chosen track and slot are selected. On Cutoff check that the numeric value includes Hz. In the drum grid expect the drum, step and hit or rest. Check that the mixer mute has On and Off states and that a disabled control is skipped.
4. On macOS, repeat those steps with VoiceOver. For each reader, also open and close Piano roll and Panels, save, then export. Expect one brief notice per transition, and silence from the playhead and meters during playback. Record the reader and operating system versions, what was heard, and any missing, repeated or unclear feedback.

## Results

Copy this for each computer and send it back, or add it to the Tested section of [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md). Remove device names you prefer to keep private.

```text
Date:
Commit (BUILD.txt):
Computer and OS version:
Audio device, sample rate, buffer:
MIDI interface:
1 Listen:          pass / fail / skipped
2 Windows:         pass / fail / skipped
3 macOS:           pass / fail / skipped
  Both systems:    pass / fail / skipped
4 MIDI timing:     pass / fail / skipped
5 New in 1.1:      pass / fail / skipped
6 New chip sounds: pass / fail / skipped
7 Layout, scaling: pass / fail / skipped
8 From FreeBirth:  pass / fail / skipped
9 Keyboard:        pass / fail / skipped
Security message at first launch:
CPU load and xruns after 30 minutes:
Timing reports:
Problems:
```

Fix these before a release: the app does not start, crashes, loses saved work, or produces clicks, dropouts or a wrong export. Anything else can be listed as a known limitation and fixed later.
