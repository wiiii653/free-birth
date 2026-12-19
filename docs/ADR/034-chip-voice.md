# 034 · Chip voice

Accepted for 1.2 (Phase E2). Each synth (Acid A and Acid B) can switch from
its saw/pulse oscillators to an original **Chip** source: divider-snapped
squares and pulses, shift-register grit and noise, buzzing ramps and
stepped or fading volume, with fast per-voice arpeggios. It is written from the
published behaviour below, with no emulator, tracker-player or plugin source.

## Settings and controls

Each synth has eight integer controls, defaulting **off** so existing projects
and renders are unchanged. Controls are lock-free `std::atomic<int>` values in
`fb::chip::Controls`, clamped on every write and read once per render block.

| Field | Values | Default |
| --- | --- | --- |
| `on` | 0 off, 1 on | 0 |
| `wave` | 0 square 50%, 1 pulse 25%, 2 pulse 12.5%, 3 grit short, 4 grit long, 5 noise, 6 buzz saw, 7 buzz triangle | 0 |
| `clock` | 0 fine, 1 coarse | 0 |
| `volume` | 0 smooth, 1 stepped | 1 |
| `fade` | 0–100%, how far the Decay envelope pulls volume down while gated | 0 |
| `arp` | 0 off, 1 octave, 2 minor, 3 major, 4 fourth, 5 seventh, 6 chord | 0 |
| `speed` | 1–6 twenty-millisecond frames per arpeggio note | 1 |
| `filter` | 0 direct, 1 through Drive and the low-pass | 0 |

Switching **on** or **off** waits for the next note that is not slid into:
each voice latches the `on` bit at that trigger, also when a full gate never
lets the voice close between steps. A held or slid note keeps its old source. Wave and clock changes may step immediately. Switching the filter
on or off also takes effect at the next sample (a native, bounded step).

## Pitch and dividers

The wanted frequency is `f = 440 × 2^((note + tune/100 + arpOffset − 69)/12)`,
where `note` includes the current slide glide. It is snapped to an integer
divider `N`; the resulting sounding pitch is **not** corrected afterwards, so
high coarse notes are deliberately a little wrong.

| Waves | Clock | Sounding pitch or step rate | N range |
| --- | --- | --- | --- |
| 0–2 | Fine | `f = 125000 / N` | 1–4095 |
| 0–2 | Coarse | `N = round(31960 / f)`; if that exceeds 256, `f = 7850 / N` | 1–256 |
| 3, 4 | Fine | step rate `1789773 / N`, `L = 15` or `31` steps per note period | ≥ 1 |
| 3, 4 | Coarse | step rate `63920 / N` | ≥ 1 |
| 5 noise | Fine / Coarse | stepped at `16 ×` wanted frequency using the same 1789773 / 63920 clocks | ≥ 1 |
| 6 saw | either | ramp frequency `f = 7812.5 / N` | ≥ 1 |
| 7 triangle | either | ramp frequency `7812.5 / N`, full fall+rise cycle at `f = 7812.5 / (2N)` | ≥ 1 |

For triangle, `N` is chosen for the wanted note of the full fall-and-rise
cycle, so the ramp runs at twice the note frequency. The buzz formula is fixed
at 7812.5 Hz and does not use the clock bit.

Squares and pulses use ±1 amplitude with the pulse's ideal mean removed
(`offset = 1 − 2 × duty`), so their DC is zero. Pulses are 25% and 12.5% duty.
Short and long grit use maximal-length Fibonacci registers tapped at bit 3:
`x^4 + x^3 + 1` (period 15) and `x^5 + x^3 + 1` (period 31). Noise uses the
17-bit `x^17 + x^3 + 1` (period 131071). Registers seed all ones and can never
reach the all-zero state; their ±1 output has a bounded DC of at most `1/L`
(about 0.067 for short grit, 0.032 for long grit and 0.000008 for noise).

Buzz ramps have 32 levels: `10^(−1.5k/20)` for `k = 0…30` (0 dB down to
−45 dB in 1.5 dB steps) and zero for `k = 31`. Saw falls through those levels
each ramp period; triangle falls in one ramp period and rises in the next.
The ramps sound around the mean of their 32 levels (0.196), like the pulses, so
they carry no DC. The first version was unipolar; its constant offset was
larger than the audible part of a buzz bass and took headroom from the mix.

## Band-limited edges and bounded work

Every discontinuity is placed at its exact fractional time inside the device
frame and corrected with the same two-point polyBLEP residual as the acid
oscillators. The generator works from an event list in `(0, 1]` of the frame,
so several edges in one frame, multi-step ramp boundaries and multiple divider
cycles are all handled at their true fractional positions. The event loop is
capped at 64 events per frame (`chip::maxEventsPerFrame`); if an artificial
increment would exceed that cap, the remaining corrections are skipped and
the phase and state jump to the end of the interval, keeping the callback
bounded at every device rate from 8 to 768 kHz. Normal note, clock, glide and
arpeggio ranges stay well under the cap (the worst case is about 16 ramp steps
per frame at 8 kHz).

The RMS error against the ideal band-limited square over notes 24–84 is
below 6.5% (about −24 dB) of the ideal RMS at 44.1 and 48 kHz. The test uses
that direct ratio; exact sample values are not promised across compilers.

## Volume, fade and frames

The existing gate, velocity, accent, attack and release amplitude envelope is
used. The `fade` control multiplies it by
`1 − (fade / 100) × (1 − decayEnv)` while the gate is held, where `decayEnv`
is the existing Decay envelope (also driven by the Decay step lock). With
smooth volume the output follows that envelope every sample.

With stepped volume the combined amplitude is snapped on the first sample of
each **20 ms frame** to zero or one of 15 magnitudes `10^(−3k/20)`
(`k = 0…14`, 0 dB to −42 dB) and held for the whole frame. Adjacent levels use
their geometric mean as threshold and values below half the bottom magnitude
become exact zero. The frame length in device frames is
`max(1, (rate + 25) / 50)`: nearest whole frame, half up (44100 → 882,
48000 → 960, 96000 → 1920, 8000 → 160, 768000 → 15360). Frame zero starts at
the note trigger, not at engine or block start. Level changes click as
intended; after note-off the normal amplitude envelope decays and the voice
returns exact zero, and Stop/Panic/master mute reach exact silence. While the
gate is held, a frame snaps the level the note is heading for, not the 1 ms
attack in progress. Sampling the attack would hold the first frame near zero
and make every note sound 20 ms late.

## Arpeggio and chord rule

Arpeggio offsets are counted from the note trigger in integer device frames.
For `arp` modes 1–5 an offset index changes every `speed` frames; the index
is `(elapsedFrames / (speed × frameFrames)) % sequenceLength` and pitch
changes at that sample immediately, with no smoothing. Sequences are:
octave `{0,12}`, minor `{0,3,7}`, major `{0,4,7}`, fourth `{0,5,12}` and
seventh `{0,4,7,10}` semitones. Mode 6 in Mono equals off. Arpeggio notes are
never written to patterns, MIDI output or MIDI files; only the base step is
dispatched and exported.

In Poly, mode 6 (`chord`) gathers the gated notes of the group (held keys or
pattern lanes) and plays them one at a time on one dedicated voice, lowest
first, changing every `speed` frames. A joining note extends the sorted group
and restarts the decay envelope and the turn order, so chord steps with full
gates keep their fade; a note slid into from the same row continues both.
Notes leaving shrink the group. The shared voice uses the step locks of the
row that sounds, also across render blocks and in the release tail. When the
last note releases the dedicated voice is released. Every release (gate end,
key up, track change, rest scene, lost clock) goes through the same path, so
no row can stay gated.
Poly→Mono clears the chord state and releases that voice; Stop, Panic, mute
and note-off all finish in exact silence. Entering or leaving chord mode takes
effect at the next note: that note releases everything the old mode held.

## Filter path and loudness

With `filter = 0` the chip waveform goes directly to the volume multiplier:
Drive, the resonant low-pass, Sine Sub, Saw II, Detune and the filter LFO are
skipped for the synthesis (the existing envelopes, accent, velocity, Level,
Tune and Slide still apply). With `filter = 1` the chip source replaces the
oscillator mix and runs through the existing Drive `tanh`, low-pass, envelope,
accent and LFO. Step locks keep their meanings: Cutoff, Resonance, Env mod
and Accent affect the filtered path, Decay affects both the filter envelope
and `fade`, and the manual knobs never change.

A fixed trim of **0.80** is applied inside the chip path. At default settings
(square, smooth volume, filter off, same Level) the measured RMS ratio of the
chip voice to the acid voice is about 1.005 at 44.1, 48 and 96 kHz.

## Reset and real-time rules

The chip oscillator, pending BLEP corrections, phase, register, volume frame
and arpeggio age reset with the voices in `resetTracks()`/`prepare()` and on
restart; silent voices coast their chip phase at the last increment just like
the acid oscillators. The callback performs no allocation, locks, waits, I/O
or escaping exceptions. Denormals decay to exact zero or are removed by the
existing flushed filter/amp branches. Renders do not depend on block size.

## Project format and interface

Schema 9 gains an optional `instruments.chip` array of two arrays of the eight
integers in table order. It is written only when at least one synth differs
from the defaults; a missing member means both defaults. Schema 9 is selected
only when a synth differs, so Crunch-only and all other projects keep their
previous schema and exact bytes. Wrong sizes, types and ranges are rejected
in schema 9; schemas 1–8 ignore a stray `instruments.chip` and
`migrateV8toV9` removes it while still only removing later keys and setting the
version. Session undo/redo, dirty state, New, recovery, validation and
equality include the settings. Loading one of the original eight factory voice
presets resets that synth's chip settings to defaults; the six chip presets
added in 1.2 set the acid values and chip settings together, see
[ADR 035](035-chip-drums.md).

The Chip view's lower half has one row each for Acid A and Acid B with On,
Wave, Clock, Volume, Fade, Arp, Speed and Filter controls. Accessible names
use the form `Acid A chip wave`, sliders carry units and double-click reset,
and tab order follows the control creation order. Cutoff, Resonance, Env mod
and Drive remain visible; the step editor shows a short line and updated
tooltips when the selected synth has Chip on with Filter off.

## Alternatives considered

- **Correct the divider pitch**: rejected because the coarse wrongness is the
  wanted character; tests pin the snapped pitch.
- **Oversample and decimate**: cleaner but adds latency and state; event-based
  polyBLEP at exact fractional edge time keeps the code small and bounded.
- **Crossfade on/off immediately**: adds per-voice dual paths and smoothing
  state; waiting for the next fresh note is deterministic and keeps old
  renders exact.
- **DC-block the output with a filter**: adds state and bends the held levels.
  Subtracting the known mean keeps the 32 levels and their 1.5 dB spacing; the
  registers' bounded DC is stated.
- **Per-synth project field outside schema 9**: would make existing projects
  change schema; the optional schema 9 field keeps all older saves identical.
