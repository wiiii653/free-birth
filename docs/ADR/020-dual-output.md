# ADR 020 · Dual MIDI outputs

Accepted for 0.18.0. Extends [live routing](016-live-routing.md) and [sender lifetime](015-midi-output.md).

Replaced by [ADR 031](031-midi-workers.md): each output has its own queue and worker instead of one shared worker, so a blocked device cannot delay the other output or shutdown.

## Decision

Use a single ordered stream, one worker and at most two explicitly opened JUCE outputs. Select a primary device before opening Split MIDI. Exclude its identifier from the second list. The four track switches still control whether notes are sent. A separate bit per track picks one destination. Default to both synths on output 1 and both kits on output 2. A two-bit destination mask routes Start, clock and Stop to 1, 2 or both. The main Clock button still gates transport. A second device receives no clock by default.

Preserve four distinct channels and one signed timing offset. On the message thread, translate the four track choices into a 16-bit set of wire channels for output 2. Recompute it after every channel assignment, Reset or preset recall. The worker tests the actual channel of each note-on and note-off against that set. Nothing changes in the audio callback, queue capacity, lead calculation or offline engine.

## Lifetime and failure

Open a proposed replacement while stopped. Check its identifier and name against the current device list before touching the old connection. Close the candidate on failure. Losing an existing endpoint instead shuts down the pair. Scan remains an immediate disconnect even in playback. Project replacement and disconnect clear the split and disarm Clock. Explicitly choosing Off for output 2 returns all parts to output 1 and disarms Clock.

Before changing either device or the channel or clock destination map, invalidate the output generation, signal the worker and join it. It flushes through its original map and device handles before either changes. Publish the new settings before starting the next consumer. Only one thread may consume the ring at a time. If the destination map is identical, the ordinary generation change is enough. The sender ledger already records pitches on the actual channels used, including when two parts on the same output exchange channels. A worker startup failure closes both devices. A missing device can leave notes sounding on disconnected equipment.

## Alternatives and limits

Per-device queues could isolate driver stalls and support different offsets, at the cost of more lifetime and overflow states and another clock schedule. With a single worker, shared clock events go to output 1 first. A blocking call delays both outputs and can delay shutdown. No guarantee of simultaneous electrical arrival. Output choices stay local to the current connection. Presets still contain only channels, enabled tracks and offset. A shared file cannot select hardware or arm clock.
