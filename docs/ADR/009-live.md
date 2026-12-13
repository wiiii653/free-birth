# 009 • Live launching, recording and groove

## Bank changes

A per-track atomic integer combines the requested bank in the low two bits with the launch interval (1, 4, 16 or 64 sixteenths) above it. The editor follows the request immediately. The callback samples one request per track at each global edge. The latest request wins, so replacing a pending pad never fills a queue. Choosing the sounding bank cancels the switch. Starting playback uses the current selections. Song mode owns playback until the next bar after switching back to Pattern.

## Capturing a take

Use the existing 16-column timeline. Storing only bar-length snapshots would lose beat and step launches. Storing audio would lose editability. Record the four actual bank numbers at each global sixteenth and merge consecutive identical sets for up to 128 steps per column. A continuation preserves the cursor for any unchanged clip. The first column always restarts all tracks on loop. Old projects retain their full resets.

The message thread assigns a take number and publishes an arm request. A conditional transport update lets a concurrent Stop invalidate the start. On the first eligible downbeat the audio thread starts a fresh sequence with its own probability origin. The effects and running device clock keep their history. Recording uses internal clock in Pattern mode. From stopped, the first edge is eligible. The callback alone writes 16 lock-free 64-bit words. Each combines the take number with a packed scene. The UI reads the matching prefix. Finish includes published edges up to that read, including the current sixteenth. It never waits for a block. Overflow freezes the complete prefix and signals Full. Stop and device loss disarm capture. The UI commits the result through the atomic Timeline and existing Song history. Whole-project replacement still requires suspension. An unfinished capture is transient until committed.

Hold pads publish a bit mask. The two drum gestures add hits on the existing swung subdivisions, skipping a coincident hit on the same row. The two wet effects override the smoothed rack targets until release. Bypass still wins. No DSP or project settings are copied back. This records the arrangement of patterns. Live gestures, note edits, tempo and mix movements do not create automation.
