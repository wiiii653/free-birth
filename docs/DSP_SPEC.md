# Acid A

MIDI 69 is 440 Hz. Free-running phase advances by frequency/rate, capped at 0.45 cycles/sample. Tune offsets pitch in cents. A gated amplitude envelope follows velocity, with 1 ms attack and 3 ms release time constants and an exact silence floor. A fresh note excites a separate exponential filter envelope. Decay is the time to 1/e. Depth spans five octaves. Unaccented steps use 65% of the velocity-scaled amplitude. Full accent raises that to 100% and adds an octave to cutoff. Emphasis relaxes on release. Resonance maps to positive damping from 1.8 to 0.12. Audible controls approach targets with a 5 ms time constant. Silent voices adopt new settings directly. Drive precedes the filter. The voice level scales its bounded output before the master gain.

Step 01 begins at frame zero. A normal gate closes at the first sample at or beyond its percentage of a sixteenth, using the clock's integer phase even across tempo changes. A full gate alone retriggers the next note. Slide holds through the entire source step regardless of the gate setting. An enabled destination glides linearly in semitones from the current pitch over the slide time sampled at its onset, retaining the envelopes. Equal notes tie. Chained slides retarget a glide in progress. Destination velocity and accent apply during legato. Rests release immediately and cancel ties. The last step can slide into the first. Mute keeps advancing the voice. Stop fades the master over 5 ms and rewinds.

## Drum kits

The round kit has 13 parts, the punch kit 11. Both trigger a single finite voice per row. Repeating a hit resets pitch sweep, phase and the deterministic xorshift noise seed. A 1 ms crossfade carries the last active sample across retriggers or hat choke. Simultaneous hats favor closed. Decay is a percentage of the voice's nominal time to −60 dB. Level and velocity scale amplitude, accent multiplies it by 1.25. Pitch is a ±12 semitone ratio.

Sine sweeps generate kick and tom bodies. Snare combines a tuned body and first-differenced noise. A short cluster of noise bursts makes the clap. Rim, bell, cymbal and hats use inharmonic partials. The punch kit adds a saturated kick with a faster sweep. Its hats, ride and crash use two-second mono 48 kHz buffers synthesized on construction from noise and detuned, modulated partials. Trim skips 0–90% from the chosen playback direction. Linear interpolation and a final 1 ms fade prevent abrupt truncation. No third-party recordings or external samples are used.

## Stereo effects

All stages process two channels in place with zero added dry-path latency. Processing order is EQ, distortion, delay, reverb, master tanh, monitor crossfade and master gain. All eight continuous controls support [step automation](SEQUENCER_SPEC.md). Bypass crossfades to dry while processing continues. Effects never change the sample count of an export.

- EQ splits the signal with one-pole filters at 240 and 2700 Hz. Add the gain correction for the low band, the difference between the filters and the high residual. Neutral gains preserve the input.
- Drive blends the EQ output with tanh of five times that output. It is a creative saturation effect without oversampling. High settings may alias.
- The delay reads a linearly interpolated tap at 1–4 straight sixteenths. Each channel writes the opposite line through tanh with feedback capped at 85%. Tempo and division edits slew the tap by up to half a sample per frame, producing a pitch bend.
- The reverb uses four damped feedback lines at approximately 29.7, 34.1, 39.3 and 43.7 ms. Mix each return as half the sum minus that return, an orthogonal reflection. The feedback gain spans 0.32–0.95. Feed alternating channels into the lines, saturate writes and sum two returns per side. Very small filter and feedback values flush to zero.
- Delay and reverb mix controls add returns to the dry path. Reaching zero clears the corresponding history. Ring storage covers the maximum supported 768 kHz rate and 40 BPM. Resetting the valid-frame counters excludes stale data without clearing memory on the audio thread.
