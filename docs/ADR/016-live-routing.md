# 016 · Live MIDI channels and timing

Accepted for 0.14.0. Extends [ADR 015](015-midi-output.md).

## Routing

One output port carries up to four independent parts. Start with the file channels 1, 2, 10 and 11. Choosing an occupied channel swaps the two tracks, including disabled tracks. This makes any permutation reachable and prevents a release, mute or choke from cutting off another part playing the same pitch. Sharing one channel would require merging notes across tracks and defining retrigger priority. The existing per-track unison rules stay intact.

The message thread owns the channel choices, switches and offset. Change them while stopped. Keep the rig for the lifetime of the app. Project replacement closes the output and clears Clock. A project can neither select a port nor change the user's channel choices. Reset only restores the channel map and zero offset. File export, project history and recovery contain no live routing.

## Publication and cancellation

Publish one atomic unsigned word. Bits 0–4 are the track and clock flags. Bits 5–20 are four channel numbers minus one, four bits each in track order. Bits 21–28 hold the offset in milliseconds plus 40. Publish before invalidating the generation. The callback captures the generation before the play request and decodes the map on the first enabled block of a new generation. The ring carries the actual wire status byte. The worker ledger uses the channel and pitch actually sent, independent of later mapping changes. It can flush any of 16 channels after Panic, overflow or port closure. No controller-wide reset messages.

## Timing

Use the original sample-based scheduler and 4–40 ms initial buffer lead. Add one signed integer offset from −40 through +100 ms to that lead, limited to a minimum of 1 ms. The displayed lead uses the nominal device buffer. The engine uses the first rendered block. The two can differ on variable-buffer devices. Apply the difference to each block's outgoing timestamp after advancing the unadjusted clock. Carry fractional microseconds of the 0.5% drift budget so very small callbacks still correct the clock. Discard unused whole microseconds at each boundary. This preserves tempo, pulse count, gate lengths and stall handling. An event already due when the worker polls is sent as soon as possible. Negative offsets reduce jitter tolerance. They cannot send events before the engine generates them.

Per-track offsets could reorder queued events and require holding multiple deadlines. One offset shifts Start, clock, note-on and note-off together. At +100 ms, more messages can accumulate within the existing 1,024-event limit. Mute and solo are scheduled. Stop, Panic and overload still cancel immediately, skipping pending events and releasing delivered notes. A driver call in progress can delay cleanup.
