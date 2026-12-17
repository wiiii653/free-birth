# ADR 024 · Export quality

Accepted for 1.0.0. Adds 16-bit TPDF dither, an optional effect tail and one clamped integer quantizer. The options are session-only and default off; the project schema is unchanged.

## Quantizer and dither

`quantizeSample(value, bits)` converts normalized floats to 16- or 24-bit PCM. It rounds to nearest and clamps to the symmetric full scale already used for exports: ±32767 and ±8388607. Clamping happens after dither is added, so integer renders and stems cannot wrap. Mix and stem paths call the same function. Float output is unchanged; 32-bit float stems still pass values above full scale unclipped.

Dither is available only for 16-bit PCM. Each channel adds the sum of two independent uniform values spanning one 16-bit LSB and centred on zero, giving triangular noise over ±1 LSB. A small xorshift32 generator with a fixed seed supplies the noise. No standard-library distribution or `random_device` is used, so repeated exports are byte-identical and left and right use separate values. Dither is applied before clamping and also to digital silence; the noise floor is constant, so a dithered file does not end on an exact zero. 24-bit PCM, 32-bit float and the 32-bit float stem path ignore the option.

## Tail rendering

`Engine::ringOut()` enters an offline-only state between render calls. In that state the clock does not advance, no steps, live gestures, MIDI frames or automation edges are dispatched, held synth notes are released and the sequencer no longer rewinds track positions. Voices, drums, the effects rack and master gain continue to render normally. `prepare()` clears the state. Live playback never enters it, and `render()` stays allocation-, lock- and wait-free. `stop()` is not used because it ramps the master out in 5 ms and skips the rack.

After the last musical frame the tail renderer runs with `ringOut()` until both channels stay below −90 dBFS for 2 seconds, with a cap of 30 seconds after the musical end. The quiet period is longer than the longest delay interval. The rack computes its delay interval as `rate × 15 × division / bpm` frames for divisions 1–4 and tempos clamped to 40–300 BPM, so the maximum is `rate × 15 × 4 / 40 = 1.5 × rate` frames, or 1.5 seconds at every rate. A shorter quiet period could stop in a gap between repeats.

The natural endpoint is the last frame at or above the −90 dBFS threshold on either channel plus one 5 ms linear fade to zero. A silent or muted project therefore gets the minimum 5 ms tail. If the 30-second cap is reached before the quiet period, the tail is exactly 30 seconds and its final second is a linear fade to zero. With the tail option enabled the musical end has no 5 ms fade; the musical frames before the old fade point are identical to the tail-off export.

The header is written after the final length is known: music streams to the atomic temporary file, the bounded tail is collected in memory (at most 30 seconds of stereo float frames) and trimmed, the tail is written, then the RIFF, `fact` and `data` header fields are patched before commit. Header size arithmetic uses 64-bit frame and byte counts. The longest song is 128 bars at 40 BPM and 96 kHz: 73,728,000 musical frames plus 2,880,000 tail frames is 76,608,000 frames, or 612,864,000 data bytes and a RIFF size of 612,864,050 for 32-bit float stereo. That fits a 32-bit RIFF field.

Stems render each part with the same tail rule. After rendering, shorter stem files are extended with zero frames and their float headers are patched to the longest frame count, so all four files align. Staging remains a sibling folder renamed only after every file and cancel check succeeds.

## UI and tests

The resolution list adds **16-bit dithered** after the existing three items. A **Tail** toggle sits beside the duration and export button. Both default off and are not saved in projects. Tests cover the quantizer clamp, TPDF error statistics, deterministic repeats, ignored 24/32-bit options, pattern and song tails, spaced delay repeats, the 30-second cap and long fade, minimum muted tail, rate changes, equal stem lengths with silent padding, cancellation during the tail with staging cleanup, monotonic progress, and `ringOut()` step freezing. A scratch comparison against the previous commit confirmed byte-identical exports with both options off across pattern and song projects, effects automation, all three rates and depths, and stems.

### Alternatives considered

- **Noise-shaped dither**: lower audible noise in the mid-band, but more code and a different noise floor than plain TPDF.
- **Buffer the whole export**: simpler header handling, but a long float song would need hundreds of megabytes. Patching the header after a bounded tail buffer is smaller.
- **Stop the engine for the tail**: reuses `stop()`, but its 5 ms master ramp and rack bypass destroy the tail and rewind.
- **Fixed-length tail or one short silence test**: simpler, but cuts reverb or pauses between long echoes. The 2-second quiet window and bounded cap preserve repeats without unbounded renders.
