# 011 · Playable tracks, recording and MIDI exchange

Accepted for 0.9.0.

## Scope

Play the selected track in Keys. Keep a single monophonic note per synth with last-note priority. A new press retriggers the voice. Release matches the pitch and source channel, with no stack of earlier notes to resume. A held key temporarily overrides that synth's sequencer triggers. Drum rows retain their existing envelope and choke rules. Mute, solo, pan, gain and the master rack apply to preview. Preview from stopped leaves the clock still. A drum audition has three seconds for decay, a released synth has one second. Local Stop or Panic disarms input capture, invalidates held notes and ramps the output down.

## Thread handoff

The message thread and the selected MIDI port each write to their own single-producer ring with 128 events. Keyboard and mouse share the message-thread ring. The producer fills a slot before publishing its unsigned write counter with release ordering. The audio thread snapshots both counters with acquire ordering once per block. It copies events before releasing read slots. The two ordered streams merge by offset, with keyboard first for a tie. A callback can examine at most 256 entries. An overflow drops that event, signals the UI and advances an input generation. Panic, input changes and track changes also advance the generation. The next block releases a held note and discards stale entries. The UI checks for removal of the selected port about once a second.

The device timestamps each callback and both input sources use the same monotonic microsecond counter on receipt. The previous callback interval maps to the current buffer. Round elapsed microseconds times sample rate to the nearest frame and clamp to the block. Late events land on frame zero. Events newer than the block boundary wait for the next snapshot. This retains within-block spacing with roughly one buffer of input latency. Operating system delivery jitter and changing block sizes affect placement. The engine never polls a device or wall clock itself.

## Recording

An internal-clock Pattern pass targets one track and bank. From stopped, Count in consumes 16 global sixteenths on the same integer clock before the first sequencer edge. Starting while playing punches in directly. A 25 ms sine burst with a quadratic decay marks each quarter, 1760 Hz on the downbeat and 1100 Hz otherwise. Add the click after rack processing and before master saturation. A new offline engine has no live events or click enabled during playback.

Choose the closest local step in the swung timeline. Halfway ties round forward. Quantize reduces the residual by 0, 50 or 100% and the saved shift is limited to ±12%. Record velocity and the elapsed gate in local ticks. A held synth note extends with tied steps up to one loop. The last strike in a cell wins. A new recording uses ordinary steps with no locks or accent.

The audio writer publishes a pass number in the high 32 bits of each fixed-size atomic cell. The remaining bits contain note, velocity, gate, shift and slide. The UI polls only the active bank and applies matching cells to the existing pattern atomics. An edit becomes audible on a subsequent sequencer read. Finish includes cells published by that read, without waiting for an in-flight block. Replace clears the active loop only after the first recorded hit. Overdub changes only touched cells. Undo stores up to 32 whole-bank before/after pairs on the message thread and checks the current contents before restoring. This avoids overwriting unrelated edits made since a take. The step editor retains its own history.

## Files

Save performances as ordinary schema 5 patterns. A separate raw event timeline would preserve off-grid timing but require another transport, project format and editor. Keep port selection, click, count, input channel and undo state session-local.

Use a bounded Standard MIDI File reader for formats 0 and 1. Accept up to 8 MiB, 256 tracks and 524,288 selected notes with positive PPQ timing. Validate chunk boundaries, data bytes, running status, deltas and track ends before applying anything. Map a chosen section to the destination loop using the project's swing and grid. Imports skip unsupported notes, controller data, tempo changes and non-note events. Same-cell overlaps use the last onset.

The format 1 writer uses 9,600 ticks per quarter, one tempo track and four note tracks. It walks pattern or scene runs, including carry, rests, swing, local rates, gates, ratchets, shifts and seeded probability. Repeated tied pitches merge. The active MIDI channels are 1, 2, 10 and 11. Export includes muted parts for later editing. Files carry note events, velocity and timing. They cannot reproduce synth patches, continuous glide, automation, routing or effects. Use WAV for the sound and the native project for full editing.
