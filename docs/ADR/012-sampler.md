# 012 · WAV one-shots and portable kits

Accepted for 0.10.0.

## Scope

Replace the source of any of the 24 drum rows. Keep its MIDI note, step stream, locks, accent, retrigger, mutual hat choke, pan, routing and stem. Pads are per instrument, shared by banks A–D. A new kit changes sounds only. A matching layout is required because the two kits have different row counts. Use the same portable decoder in the desktop app and headless tests.

## Decoding and playback

A file worker reads little-endian RIFF/WAVE PCM16, PCM24, PCM32 or float32. Reject unsupported encodings, incomplete or duplicate chunks, nonfinite or out-of-range floats, rates outside 8–192 kHz, files above 16 MiB, fewer than two frames, more than 960,000 frames or more than ten seconds. Average stereo channels into mono before measuring peak. Opposite polarity can cancel. Each row remains one mono voice, preserving existing kit panning. A long clip pitched down an octave can play for up to twenty seconds.

Round the start down and the exclusive end down to source frames, keeping at least two frames inside the source. The signed advance per output frame is source rate divided by output rate times 2 raised to the semitone offset divided by 12. Reverse starts at the last included frame. Linear interpolation is inexpensive but does not suppress all aliasing when pitching up. Clamp reads at both boundaries. The last output index is the floor of the included index span divided by absolute advance. Very short selections can fade entirely to silence.

Normalize scales by the full source peak above a silence floor, before dB gain. Multiply by the lesser of attack progress, remaining fade time fraction and unity. The additional exponential amplitude at fraction t of the hit is exp(−t × (200 − decay) / 100). At 200% this leaves the natural decay intact. Tone controls and locks latch on trigger. Replacement ends the previous voice with the existing one-millisecond de-click. Preview has its own reader, passes through master gain and mute and never enters tracks, capture or export. Stopped Keys audition extends its three-second window to cover long hits.

Ember and Prism bake original hit waveforms from pitched phase sweeps, decaying phase modulation, inharmonic partials and seeded filtered noise at startup. The first uses stronger saturation and shorter bodies. The second uses higher pitch and longer tails. Each provides 13 one-shots. The 909 loads the first 11. The third kit, Pixel, arrives in 1.2; see [ADR 035](035-chip-drums.md).

## Ownership and timing

Use one single-producer, single-consumer three-slot exchange per kit and another for preview. The message thread owns its snapshot and a writable slot. The audio thread owns a readable slot. An atomic index holds the spare slot and a pending bit. After copying immutable PCM handles and metadata, the writer exchanges its index for the spare. Superseded, unread edits coalesce. At block entry the reader takes the pending slot and returns its previous slot in one exchange. Only the consumer clears the bit. Only the producer assigns and releases shared ownership. No reference counting, memory reclamation, locks, retry loops or file access in the callback.

Active readers hold playback coordinates and a numeric content key. They read PCM through the current front slot. A source change or missing assignment chokes the old voice before its next read. An edit to the same source affects the next strike. Existing row tone atomics publish independently. Simultaneous changes to a kit and its tone can land a block apart. A preview token invalidates pending playback on Stop. Offline renders take independent engine snapshots.

The browser uses one asynchronous file task with one replaceable follow-up during preview. A late load cannot commit to a different pad, kit or changed snapshot. Leaving the view drops the callback. Normal close waits for the task to finish via the message loop. Saving a kit captures the state at the button press. Project open, save and recovery remain synchronous on the message thread.

## Storage

See [project schema](../PROJECT_SCHEMA.md). A shared folder of original-length float WAVs keeps JSON small and lets users inspect or reuse files. The cost is an extra folder to copy. Save as in a fresh directory collects just that project's samples. Avoid absolute source paths and keep older projects readable. Static samples occupy memory while in use or retained by history. Streaming and automatic cleanup of shared assets are outside this release.
