# 003 • First acid voice and editor

Use a PolyBLEP oscillator rather than a wavetable bank. Correct the saw discontinuity and both square edges over adjacent samples. This reduces folded harmonics at a fixed cost without a table generator. Blend the two phase-aligned shapes on waveform changes. Some aliasing remains, especially with drive.

Use a trapezoidal-integrator state-variable filter (TPT SVF) rather than an iterative ladder model. Two integrators and an algebraically solved feedback path give a resonant 12 dB/octave low-pass with no iteration. Limit the cutoff to 0.42 times the sample rate and keep damping positive. Use tanh for drive and output limiting. Aim for expressive musical controls, not component-level circuit emulation. Verify pitch and folded spectral energy, envelope timing, glide continuity, accent, silence, bounded output and filter states under modulation.

Transfer each step as one 32-bit lock-free atomic word. This prevents torn edits without queuing individual mouse events. The audio thread reads a step at its edge, so later edits wait until the next pass. Continuous synth parameters use independent integer atomics read at block boundaries with smoothing in the voice. No coherent whole-pattern operation in M1. Presets, persistence and history are later work.

## Review follow-up

Clear accent on release and skip unnecessary synthesis while silent, retaining oscillator phase advancement at the last increment. A regression test compares subsequent notes after accented and unaccented releases. Retain the 35% accent reserve to bound output and verify the energy increase. Keep the integer phase remainder for accurate fractional gate deadlines. The UI is the sole step writer. Sliders now update just their field, and shortcuts ignore modified keys and text entry. The existing JUCE modal dialog lifetime remains unchanged.

## Editor history

The message thread retains up to 128 pattern snapshots. Slider drags coalesce into one edit. Undo, redo, clear and starter recall publish columns separately through the same atomic path. A step edge concurrent with a bulk edit can observe either version of its column. There is no shared history container on the audio thread. History is session-local and excludes knobs and transport.

Whole-pattern publication: [ADR 032](032-whole-pattern-publication.md) replaces the single-column audio transfer and the no-coherent-whole-pattern rule above; the step encoding and editor history stay unchanged.
