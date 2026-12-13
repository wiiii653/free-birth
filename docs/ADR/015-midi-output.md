# 015 · Live sequencer MIDI output

Accepted for 0.13.0.

## Scope

Send the internally clocked sequencer, including live snare and tom gestures, to one explicitly chosen output. Reuse the four file-export channels and drum map. Users can select any combination of tracks or clock alone. Follow clock and output are mutually exclusive. Keeping port identifiers out of projects prevents a downloaded song from selecting a device. Stop before changing routing. The output Scan button can disconnect immediately. Opening or creating a project disconnects the output and restores the default routes with clock off.

Route the actual step decisions instead of playing a precomputed MIDI file. Pattern edits, probability, ties, rates, launches, song scenes and groove then share the engine timeline. A key played over a sequence does not replace the external part. The app does not echo incoming messages. A later pass can play recorded notes.

## Timing

At the first musical frame after any count-in, optionally emit Start followed by the first clock pulse. For each frame, subtract the threshold if due and accumulate 50 times BPM. The threshold is 125 times the sample rate. This gives 24 pulses per quarter independent of swing. It preserves excess phase on tempo changes and advances silently during count-in. Anchor the first block to the incoming device timestamp plus the duration of its buffer, clamped to 4–40 ms. Predict subsequent block deadlines from frame count and sample rate, carrying the fractional microseconds. Correct 1/128 of the discrepancy with the observed callback time on each block, limited to 0.5% of the block duration and 100 µs. A callback later than its deadline starts a new schedule at the current time plus the original lead. Add the event offset in frames divided by the sample rate, rounded to the nearest microsecond. Preserve producer order.

Using each callback timestamp directly let the virtual device's uneven callback intervals reach the wire. The extra lead time trades latency for steadier timing. It also delays mute and solo. Stop still cancels immediately. Previously queued events cannot be timed more accurately than the worker and device permit.

A dedicated worker polls approximately once per millisecond and delivers due messages with JUCE. Late events stay in order. The clock aligns to rendered frames. Audio device latency, worker scheduling and the external MIDI link can all affect observed alignment. No hardware latency compensation. The alternative of sending from the callback risks driver blocking. Polling on the UI timer would add up to a display interval of jitter.

## Queue and recovery

A 1,024-entry single-producer, single-consumer ring holds timestamped messages and a generation. Only the audio thread touches sequencer note state and write position. It fills an entry before publishing the unsigned counter with release ordering. The consumer acquires the write position, copies the event and releases the read position. The producer checks that position before reusing a slot. The worker drains at most one ring per pass. The audio thread never waits for space.

Stop, routing changes and overflow invalidate pending events even when the device stops invoking the callback. The producer reads the generation before the play request. A stale event bypasses the deadline check and is discarded. The worker tracks the notes and Start it actually sent. It sends Stop if needed and releases tracked notes on a generation change or worker exit. A message already inside the driver cannot be recalled. Recheck after sending to catch concurrent cancellation. Close disables the route, joins the worker and then frees the port. Driver calls may delay a disconnect. Avoid channel-wide resets that could silence unrelated parts.

A full queue disables output and invalidates pending events. The UI reports the error and closes the port. Reconnect manually while stopped. Port removal is checked about once per second. JUCE sends without delivery confirmation. If the receiver disconnects or messages are lost in transit, it may need its own panic control.
