# 028 • Track sends

Accepted for 1.1. Each of the four tracks has a Delay send and a Reverb send, 0–100% and default 0. The master rack keeps its Delay, Reverb, Time and Decay controls on the whole mix, including the send returns. This extends the shared stereo effects in [ADR 006](006-performance.md) and the export rules in [ADR 024](024-export-quality.md).

## Signal flow

Both send levels are sampled after track gain, pan, mute and solo, while those faders are smoothing. The dry stereo track still sums into the mix directly. Its post-fader sample also feeds two shared stereo effects in parallel: Delay is fed by the Delay send and Reverb by the Reverb send. Each send level is smoothed per sample with the same 5 ms one-pole as other controls.

The returns are summed and added to the track mix before the master rack. EQ, Drive, distortion, chorus, the master Delay and Reverb, linked compression and master tanh therefore all process the combined mix. Master bypass crossfades the entire rack to dry; it does not bypass the sends. There is no separate return level: a send at 100% feeds the effect at full level and the effect return is added at its normal rack level. The master Delay and Reverb amount knobs do not scale the send returns.

The send Delay follows Time and Feedback and the send Reverb follows Decay. Feedback and Decay use the same manual values, clamping, smoothing and automation lanes as the rack. Live Echo and Reverb gestures override only the rack, not the sends. Turning a send level down stops new input while the effect histories continue to ring out. A restart clears both send histories like the rack. The send effects contain no MIDI mapping, automation lanes, step locks or separate return controls.

## Shared DSP

`fx::Delay` and `fx::Reverb` hold the cross-feedback delay line, fractional read tap, retiming slew, damped four-line reverb, saturating writes and denormal flushing. `Rack` and `Sends` compose the same classes instead of copying their equations. The rack still processes every block in its original order and keeps its own state, so a project with all sends at zero is byte-identical to the pre-send engine.

Each `Delay` owns a fixed `History<2, 1152002>` frame array allocated with the other engine members, not from the audio callback. That is 9,216,016 bytes (about 9.2 MB) per instance, matching the rack's delay memory, plus 614,416 bytes for each stereo reverb's four lines. The send bus adds one of each. History validity counters reset without clearing memory during rendering.

## Idle rule

The sends are skipped completely while no send has been used since the last restart. When a send is first raised, its effect becomes active and starts from an empty history. After every send for that effect returns to zero, the effect continues to process its ring-out until both channels stay below −90 dBFS for longer than the maximum delay time of 1.5 s, then its history resets and processing stops. The quiet limit is `3 × rate / 2` frames, so block-size changes and 44.1, 48 and 96 kHz give the same timing in seconds. The condition is evaluated per sample inside the audio path, so it does not depend on buffer boundaries. No allocation, locks, logging or I/O occurs in the callback; sending and track samples have fixed bounds.

## Stem rule

Stems are dry. A stem pass taps the post-fader stereo track before the sends and before the master rack, and never updates, processes or resets the send effects. A stem therefore contains no send signal and is byte-identical whatever the sends are, with or without Tail. The mixed WAV includes the send returns and the offline `ringOut()` tail continues both send histories until they fall below the existing −90 dBFS threshold for two seconds, with the same 30-second cap. The guide, the Export stems tooltip and the send slider tooltips state this behavior.

## Schema, history and interface

Schema 8 is extended while it is unreleased. If any send is above zero, the encoder writes schema 8 and adds integer `delaySend` and `reverbSend` fields to every mixer track. If every send is zero it writes neither field, leaving schemas 5–7 and schema 8 byte-identical to B3. Missing schema 8 fields load as zero; schema 8 rejects out-of-range or non-integer values. Schemas 1–7 continue to ignore unknown fields, including these names. B1, B2 and B3 files still load.

The right mixer panel keeps all existing controls and positions. The old **MIXER** heading becomes a compact button labelled **Mixer** or **Sends**. It switches both sliders on each track between gain/pan and delay send/reverb send; meters, M and S stay in place. The Send view uses violet controls, matching column headings and titles/tooltips. When gain and pan are shown and any send is above zero, a lilac dot appears on the button and its tooltip explains the dot. The view choice is not saved. Send values share the existing `Session` snapshot and song/mixer undo history, so changes mark the project dirty and New resets them.

### Alternatives considered

- **Per-track send effects**: four delay lines per type multiply the fixed memory and remove shared tails; one shared send bus matches the rack sound and resource limit.
- **Returns after the rack**: cheaper, but master EQ and dynamics would miss the wet signal and bypass would silence the send returns unless special-cased.
- **Always process the send effects**: simpler, but every project would pay the processing time and touch the histories even with no sends. The memory is reserved either way. The idle rule costs only a couple of flags while silent.
- **Sends in stems**: would make stems depend on send settings and break the summing check; dry stems preserve their existing contract.
- **Schema 9**: schema 8 is unreleased, so one encoder extends it conditionally and keeps older bytes intact.
