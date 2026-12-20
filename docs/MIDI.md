# Natterjack MIDI guide

This guide covers MIDI output, routing, timing, MIDI files and input controllers. For patterns, sound and the song editor, see the [user guide](GUIDE.md) and the [quick start](../README.md).

## Send MIDI to a synth or DAW

1. Press **T** and stop playback. Check the volume on both devices. In **MIDI out**, select the receiving device. The lower **Scan** disconnects the current output immediately, even during playback, and refreshes the list. If you have enabled **Follow clock**, press Stop first.
2. Enable the parts you want to send. Choose a channel from **1–16** below each track. Picking an occupied channel swaps the two assignments, even if one part is off. For example, give the Drum 08 track channel 2 and Acid B moves to 10. Turn all four off for clock alone. The local mix still plays.
3. Enable **Clock** if Natterjack should start and stop the other device. Set that device to receive MIDI clock. Press **Space**. Notes follow your groove, while the clock ticks evenly at 24 pulses per quarter. Count-in stays local.
4. To align a synth, play matching short notes on both devices. If the external synth sounds late, stop and try **Offset** at −3 ms. If it sounds early, try +3 ms. Repeat in small steps. By default this moves notes and clock together on both outputs. **Lead** estimates how far ahead Natterjack schedules events. **Min lead** means you have reached the 1 ms floor.
5. Use **Mute** and **Solo** to silence outgoing parts. The clock keeps running. **Panic** stops playback and releases outgoing notes. To change routes, stop first. **Reset** restores channels 1, 2, 10 and 11 and links both offsets at zero while keeping the track and clock switches. Choose **Output off** to disconnect.

Only the sequencer and Live drum fills send notes. Playing Keys or connecting an input does not echo your notes back to your controller. Recorded edits can play on the next pass. The output follows gates, shifts, ratchets and same-pitch ties. Synth patches, continuous glide, effects, mixer levels and step locks stay local. In particular, a drum Level lock scales the local hit without changing the velocity sent to external MIDI. Drum hits have 30 ms gates. If a cable is unplugged mid-note, you may need to stop notes at the receiver.

Output starts disconnected. Opening a project disconnects both devices and disarms Clock. Track switches, channels and offset stay until you quit. MIDI files always use the original channel map. The offset range is −40 to +100 ms, relative to one buffer clamped to 4–40 ms. Advancing events can increase jitter. Delaying them also delays mute and solo. Lead uses the device’s reported buffer size. The engine schedules from the first audio block, which may differ on variable-buffer devices. Timing also depends on the system and connected device. See [routing and timing](ADR/016-live-routing.md).

## Split tracks between two devices

1. Stop playback, use internal tempo and press **T**. Choose the first device under **MIDI out**. Open **Split MIDI** and choose a different device for **Output 2**.
2. Start with both synths on output 1 and both kits on output 2. Click a track in the dialog to move it to the other output. The Song track buttons still decide which parts send notes.
3. Choose **Output 1**, **Output 2** or **Both** for transport and clock. Click **Apply**. **Cancel** leaves the previous setup untouched. In Song, **Acid A / 1** means output 1. The number underneath is the MIDI channel. **Clk 1+2** sends clock to both devices when enabled. Leave it off for notes alone.
4. To return to a single device, choose **Off** for output 2 and apply. This moves all enabled parts to output 1 and turns Clock off. **Scan** disconnects both immediately. Losing either connection closes the pair without redirecting the missing parts.

Both outputs start with linked timing. Each output has its own worker, so a stalled device does not delay the other one. If one output overflows while split, only that output stops and the error names it; the other keeps playing. Stop playback, then apply the routing again or Scan and reconnect the failed output to restart it. With a single output, an overflow closes it as before. Changing channels, resetting or recalling a routing preset keeps each part on its chosen output. Device choices and the split are temporary. See [dual MIDI outputs](ADR/020-dual-output.md) and [per-output workers](ADR/031-midi-workers.md).

![Glass Harbor split between two virtual MIDI receivers](images/song.png)

![Split MIDI dialog with synths on output 1, drums on output 2 and clock set to both](images/split.png)

## Align two devices

1. Stop playback. In **Split MIDI**, choose output 2. Click **Linked** to switch to **Independent**. Each output now has its own offset from −40 to +100 ms.
2. Start with both offsets at zero. If the second device sounds late, try −3 ms on output 2. If it sounds early, try +3 ms. **Lead** estimates how far ahead the worker schedules each device. **Min lead** means a further advance would go below 1 ms.
3. Choose **Apply** and play the same pattern again. **Cancel** discards the edits. With independent timing, the Song slider reads **Offset 1**. The two lead values are in output order. Each offset moves notes and clock for that device together.
4. To share timing again, click **Independent** to return to **Linked**, then **Apply**. Output 2 follows output 1. **Reset** in Song restores the default channels and links both offsets at zero.

Routing presets store the primary offset. Recall leaves an independent second offset alone. Disabling output 2 or disconnecting clears its override. The [timing design](ADR/021-independent-midi-timing.md) explains why the actual first audio block can change the effective lead.

## Check MIDI timing with two loopback cables

1. Connect each MIDI output directly to a different MIDI input. A pair of isolated virtual cables also works. Keep other clock sources and MIDI forwarding off. In Song, leave **MIDI in** off to free both return ports.
2. Select both outputs as above. In **Split MIDI**, choose **Both** for Clock and click **Apply**. Enable **Clk 1+2** in Song. Turn off all four MIDI track buttons to send only clock and transport. Mute the master if you want a silent local test.
3. While stopped, click **Timing check** next to **Split MIDI**. Choose the input connected to output 1 under **Return 1**, then the other under **Return 2**. Check levels. **Play & measure** plays the current mix and sends enabled MIDI parts. It stops automatically after collecting 96 pulses per return. **Stop check** cancels early.
4. A positive median means return 2 arrived later. For example, if it is consistently 5 ms late, try reducing output 2's offset by 5 ms in **Split MIDI**. Repeat the check. Offset changes are always manual. **Copy report** copies the measurements, tempo, offsets and audio settings without port names. If either output fails during the check, it ends and reports that an output changed.

The graph shows how each pulse pair differs from the median gap. **Jitter p95** is the deviation that covers 95% of the pairs. The result includes both return paths and driver scheduling. Each output has its own worker, so the median measures the difference between the two paths and does not subtract worker polling or repair a stalled device. It cannot tell you when a synth produces audio. If the check reports an irregular clock, check for missing or doubled pulses and try a slower tempo. See [measurement details](ADR/022-midi-loopback.md).

![Timing check showing two virtual clock returns with a 65 ms offset](images/timing.png)

## Save a routing setup

Stop playback, use internal tempo and press **T**. Set up your four tracks, then choose **Routing presets**. You can do this with the output disconnected.

- Type a name and click **Save new**. Natterjack remembers up to 32 setups on this computer, including the channel of each disabled track and the primary timing offset.
- Select a setup to compare **Selected** with **Current**. Click **Recall** to apply it. Your devices, split and **Clock** settings stay as they are.
- **Rename** only changes the name. **Update** replaces the selected setup with the current settings. **Delete** removes it. Both Update and Delete ask for confirmation.

Saved setups survive a restart. Choose one manually when you need it. The [local library](ADR/017-routing-presets.md) is separate from your song.

![Saved routing with import and export controls](images/routing.png)

## Move presets between computers

1. On the first computer, open **Routing presets**. Use **Export selected** for one saved setup or **Export all** for the whole library. Copy the resulting `.fbroutes` file to the other computer. To try it now, use [Stage.fbroutes](../examples/Stage.fbroutes) from the [demo pack](https://github.com/wiiii653/natterjack/releases/download/1.1.0-beta.1/FreeBirth-1.1.0-beta.1-DemoPack.zip).
2. On the receiving computer, press **T** while stopped, then choose **Routing presets → Import**. Pick a file. Compare each incoming setup with your current routing. Matching copies are skipped. Conflicting names get a number.
3. Check the setups you want. **Previous** and **Next** preserve your choices. **Select all** and **Clear all** affect every page. When all the new setups fit, they start checked. If there are too few slots, they start unchecked.
4. Choose **Add** to save the checked setups in file order. **Cancel** leaves your library untouched. Select a saved setup and click **Recall** to use it. If needed, choose your MIDI destination separately.

Try **Clear all** with the eight setups in **Stage.fbroutes**. Check **Drums only**, press **Next**, check **Acid A solo**, then click **Add 2 presets**. Recall either to send just those parts to your MIDI output. The local mix stays the same. See [selection and capacity](ADR/019-selective-import.md) and [file format](ADR/018-portable-routing.md).

![Choosing individual MIDI setups across pages](images/import.png)

## Exchange MIDI files

- **Import MIDI** reads a section of a format 0 or 1 PPQ file into the current bank. Select the destination instrument, length and resolution first. **From bar** chooses the first bar, from 1 to 128. **MIDI channel** filters live notes and file import. All channels merges parts. Use a single channel to isolate a part. The selected quantization and overdub settings apply. Enable Poly before importing chords. Notes that need a fifth voice are skipped and counted.
- **Export MIDI** writes a tempo track and four parts, including muted parts. Choose 1–128 bars in the WAV duration menu in Pattern mode, or enable Song to export one complete arrangement of up to 64 scenes and 512 bars. Acid A and B use channels 1 and 2. Each synth exports all active voices on its channel. Overlapping unisons share a final release. Drum 08 and Drum 09 use 10 and 11. The demo has ten scenes over 16 bars at 125 BPM.
- Files carry notes, timing and velocity; they do not contain step locks. Import ignores tempo changes, controller data and unsupported notes. Use the native project for automation, locks, synthesis and effects. See [timing and limitations](ADR/011-recording.md).

## Connect a MIDI controller

- Press **T** from the step editor or **MIDI setup** in Keys. Select an input and press **R** to play. Note input is active in Keys only. Velocity zero releases the note. Mono plays the latest note. Poly reuses a matching key and input channel, then a free voice, then the oldest held voice. **Panic** or **Backspace** outside a text field stops playback. A focused slider uses Backspace to reset.
- Synth notes range from MIDI 24 to 84. Drum keys follow the printed pad numbers. Kick, snare, clap, closed hat and open hat use 36, 38, 39, 42 and 46. Low, mid and high toms use 41, 45 and 50. Rim, cowbell or ride, and cymbal or crash use 37, 56 and 49. The Drum 08 also uses 75 and 70 for claves and maracas.
- Press **T**, choose an input and select a gain, pan or effect under **Map to**. Press **Learn** and move one knob. Channel and CC number appear next to **Clear**. Reusing the same CC on the same channel moves its assignment. An active automation point takes priority over an effect knob.
- Choose **Follow clock** to arm MIDI Start, Stop and Continue. Start rewinds and waits for clock. Stop pauses. Continue resumes. A lost clock pauses after about half a second. Send a new Start or Continue to resume. Local **Stop** or **Space** disarms sync and rewinds.
- **Scan** disconnects the current port and refreshes the list. Mappings travel with the project. Input selection and external sync are session-only. Follow clock receives 24 pulses per quarter and is available when MIDI output is off. Export uses the project's internal BPM.
