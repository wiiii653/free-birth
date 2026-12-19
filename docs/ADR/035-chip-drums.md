# 035 · Pixel chip drums and voice presets

Accepted for 1.2 (Phase E3). **Pixel** is the third original factory kit,
beside Ember and Prism, and six chip voice presets join the eight original
voice presets. It uses only FreeBirth DSP written for this project, with no
third-party or recorded samples and no new project fields.

## The Pixel kit

`drums::factory(2)` returns 13 mono 48 kHz one-shots, named `Pixel <row>.wav`,
for every row of the kit. Drum 08 uses all 13 rows and Drum 09 uses the first
11, like the other factory kits.

The generator uses the chip source directly instead of a second implementation:

- **Square waves** come from `chip::Oscillator` with its band-limited polyBLEP
  edges. Kick, snare tone, toms and rim change pitch in steps every 10 ms.
  Claves is a high square blip and cowbell mixes two squares (540 and 800 Hz).
- **Shift-register noise** uses the same oscillator's 17-bit register
  (`x^17+x^3+1`) for clap, hats, cymbal, maracas and most of the snare. The
  snare adds a little of the 5-bit loop (`x^5+x^3+1`) as grit. The short loops
  are not used alone: they repeat so fast that they sound as a tone. A first
  clap made from the 15-step loop was mostly an 8.7 kHz whistle. A test now
  compares each noise row with itself to catch this.
- **Volume** is snapped with `chip::snapVolume` to zero or one of the 15
  magnitudes 3 dB apart, updated on 2 ms frames (shorter than the 20 ms
  limit). The last frame of every row is exact zero and the first sample is
  already audible.

Each row has its own duration, pitch range and decay: kick 600 ms, snare 340 ms
(short tone plus noise), clap 340 ms (three repeated bursts then a tail),
closed hat 100 ms, open hat 500 ms, low/mid/high toms 540/460/400 ms, rim 80 ms,
cowbell 360 ms, cymbal 1200 ms, claves 110 ms and maracas 60 ms. Peaks are
0.82–0.90 and whole-sample RMS is 0.126–0.248, between the matching Ember and
Prism rows; the largest absolute mean is 0.0041, within the 0.006 bound.

Baking at startup reuses the existing factory-sample path: Pixel is an ordinary
`drums::Samples` value, so preview, pad assignment, project collection into
`FreeBirth Samples`, `.fbkit` exchange, the audio callback and offline export
need no new code and no synthesis runs during rendering. The kit is
deterministic: two calls produce identical samples. In the Release build it
adds about 6.9 ms to startup and 244,320 mono float frames (about 0.93 MiB of
sample data).

## Preset rule

The eight original voice presets keep their index, name and exact acid values.
Loading any of them still resets that synth's chip settings to the defaults.
Six presets follow them: **Square lead**, **Thin pulse**, **Chord ladder**,
**Grit bass**, **Buzz bass** and **Noise sweep**. Each sets its acid patch and
all eight chip settings together in one call, so the shared Sound/Song undo
history records both changes as one step. A preset never changes Mono/Poly or
any track's Crunch settings. Measured over a fixed full-gate pattern, the old
eight span 0.049–0.086 RMS and the new six 0.051–0.081 at the same master gain,
without any constant offset.

## Schema and alternatives

Pixel needs no schema change because its samples are collected as ordinary
WAVs beside the project or kit. Crunch and the chip voice continue to use the
optional schema 9 fields from [ADR 033](033-track-crunch.md) and
[ADR 034](034-chip-voice.md).

- **Synthesize Pixel in the callback**: rejected. Existing drum voices already
  accept baked factory samples; baking keeps the callback bounded and shared
  with preview, kits, stems and export.
- **Copy the shift-register or pulse code into the drum generator**: rejected
  in favour of the existing `chip::Oscillator` and `chip::snapVolume` helpers.
- **Store a factory kit id in the project**: rejected. Collected samples keep
  projects portable and the saved format unchanged.
- **Let presets change voicing**: rejected. Chord ladder is meant for Poly, but
  changing Mono/Poly is a separate edit that users can undo on its own.
