# 010 · Voice layers and master dynamics

Accepted for 0.8.0.

## Decision

Keep one note, glide and envelope per acid track. A second saw and a sine sub follow the same pitch. A filter LFO runs independently of the gate. This adds timbre without changing note scheduling, polyphony or stem alignment. See the [signal equations](../DSP_SPEC.md).

Keep the eight existing automation and MIDI effect destinations in their current order. Insert a separate distortion and chorus after Drive, then a linked compressor after the delay and reverb returns. One bypass crossfades the entire rack. A linked detector keeps the stereo image stable. There is no lookahead, latency compensation or extra stem processing. The compressor cannot guarantee a peak ceiling.

The message thread writes bounded integer controls. The audio thread reads them once per block with the existing atomic control model. A preset can span two snapshots. Five-millisecond parameter smoothing limits jumps. Only the rendering thread touches the delay line, oscillator phases, filter and compressor state. Restart invalidates old chorus taps by resetting a counter. The engine publishes a single gain reduction value per block. The UI can skip intermediate values and decays the display independently.

## Compatibility and alternatives

Replacing Drive would alter automated projects. Extending existing patch arrays on disk would also change the older field counts. Schema 5 adds a separate sound section. Older sessions keep their saved Drive, a 50% pulse and zero new blends. Sound and Song share history so a master bypass or a voice preset can be undone from either view.

Independent polyphonic voices, a full modulation matrix and per-track effects would require new routing, controls and resource limits. They remain outside this release.
