# Hands-on test checklist

Automated tests cannot hear the output, click through Windows and macOS dialogs or measure real MIDI cables. This list covers those gaps (item A6 in the [improvement plan](IMPROVEMENT_PLAN.md)). Builds from `main` are now 1.1.0-beta.1. They include all of the 1.0 work, so parts 1–4 apply to both lines; part 5 covers what is new in 1.1. The parts are independent, so do them in any order.

Mark each line **pass**, **fail** or **skipped**. For a failure, note what you did, what you saw and the exact message. A screenshot helps.

## Get ready

- [ ] In a browser, open the [builds on main](https://github.com/wiiii653/free-birth/actions/workflows/build.yml?query=branch%3Amain). Sign in to GitHub, open the newest green run and scroll to **Artifacts**.
- [ ] On each test computer, download its artifact with the browser: `FreeBirth-windows-2022`, `FreeBirth-macos-15` or `FreeBirth-ubuntu-24.04`. Copying it from a USB stick or network share can skip the security warnings you want to see.
- [ ] Extract twice. The artifact is a ZIP that contains the real archive.
- [ ] Copy the rebuilt demo pack to each computer and extract the whole folder.
- [ ] Write down the commit from `BUILD.txt`.

These test builds have no detached signature. Use them only from this repository's own Actions page.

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

- [ ] Open `FreeBirth.exe`. If SmartScreen appears, choose **More info**, then **Run anyway**. Note the wording.
- [ ] If Windows says `VCRUNTIME140.dll` or `MSVCP140.dll` is missing, record a **fail** and stop. Current builds should not need them.
- [ ] Run the checks under [Both systems](#both-systems).

Use a PC without developer tools or many games installed if you can. Those often install the missing files for you.

## 3. macOS

- [ ] Note the macOS version and whether the Mac is Apple Silicon or Intel. One of each is ideal.
- [ ] Open `FreeBirth.app`. If macOS blocks it, go to **System Settings → Privacy & Security**, choose **Open Anyway** and confirm. Note the wording.
- [ ] If macOS says the app is **damaged**, stop and record a **fail**. Do not work around it.
- [ ] Quit and open it again. There is no second warning.
- [ ] Run the checks under [Both systems](#both-systems).

## Both systems

- [ ] The window is sharp and all text fits. Resize it and use Ctrl/Cmd with plus, minus and 0.
- [ ] Open the Glass Harbor project with **Open** and play it. You hear sound from the chosen device.
- [ ] Change a note, then **Save as** with a new name in a new folder. Close the app, reopen it and open that file. The change and all drum sounds are there.
- [ ] Save again over the same file. The earlier version appears beside it as `.fbproj.bak`.
- [ ] Download the old [1.0.0-rc.1 demo pack](https://github.com/wiiii653/free-birth/releases/download/1.0.0-rc.1/FreeBirth-1.0.0-rc.1-DemoPack.zip). Open a `.rbnext` song and press **Save**. A new `.fbproj` appears and the `.rbnext` file is still there.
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

Work on a copy of a project. 1.0 cannot open a project saved with these features.

- [ ] Use **<** and **>** beside the pattern letters to open page 2. Pick **A2**, program a few steps and play it. Page 1 still plays as before.
- [ ] In **Song**, use the **Scenes** button left of the scene numbers to reach 17–32. Set the song to more than 16 scenes with clips from pages 1 and 2, and listen across the 16 to 17 boundary. There is no gap or click.
- [ ] On Acid A, click **Cut lock** and choose **Decay lock**, then **Env lock** and **Acc lock**. Set different values on several steps. Each step changes clearly and the knob does not move.
- [ ] On a drum track choose **Level lock** and set a few quiet steps. The hits get softer without clicks.
- [ ] Click **Mixer** above the track sliders. Raise **Delay** on Acid A and **Reverb** on Drum 09. The echoes sound clean, and the other tracks stay dry.
- [ ] Lower both sends to 0 while playing. The echoes ring out instead of stopping. Press **Bypass** in **FX + Swing** with a send raised: the send stays audible.
- [ ] Export a WAV with **Tail** on and export stems. The WAV has the echoes; the stems do not.
- [ ] **Save as**, close and reopen the project. Patterns, scenes, locks and sends are all there.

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
Security message at first launch:
CPU load and xruns after 30 minutes:
Timing reports:
Problems:
```

Fix these before a release: the app does not start, crashes, loses saved work, or produces clicks, dropouts or a wrong export. Anything else can be listed as a known limitation and fixed later.
