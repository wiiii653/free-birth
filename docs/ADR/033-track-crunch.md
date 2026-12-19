# 033 · Track Crunch

Accepted for 1.2 (Phase E1). Each of the four tracks with both synths and both
kits gets its own mono insert effect named **Crunch**, a stepped sample-rate,
coarse-level, filtered and toned version of the track source. It is original
DSP written from the published behaviour below, with no third-party or emulator
source.

## Placement and controls

Crunch sits directly on the mono track source, before the track fader, pan,
mute/solo, sends and master rack. A track's stem is tapped after its fader and
before the sends and master rack, so a stem contains Crunch; that is the main
difference from sends, which are excluded from stems. Changing one track's
Crunch settings cannot change another track's stem. Master bypass does not
bypass Crunch. This slice adds no MIDI mapping, automation lane or step lock.

The seven integer settings for each track are:

| Field | Range | Default | Meaning |
| --- | --- | --- | --- |
| `levelSteps` | 0–2 | 0 | 0 = 8-bit, 1 = 4-bit, 2 = 15 stepped magnitudes plus zero |
| `rate` | 0–5 | 2 | 0 = full device rate, then 50066, 25033, 15700, 12517 and 6258 Hz |
| `push` | 0–24 dB | 0 | gain into the sampler before clamping |
| `low` | −12–12 dB | 0 | low shelf at 240 Hz |
| `high` | −12–12 dB | 0 | high shelf at 2700 Hz |
| `filter` | 0–1 | 1 | 1 = one-pole output low-pass at 7 kHz |
| `mix` | 0–100% | 0 | blend from untouched source to the wet track insert |

Controls live in lock-free `std::atomic<int>` values per track, clamped on
every write like the sends, and are read once per render block. The audio
thread never allocates, locks, waits, logs or performs I/O.

## Signal order

`source → push gain → clamp to ±1 → latch at chosen rate → quantise → hold →
output filter → low/high tone → blend with untouched source by mix`.

Push gain is `10^(push/20)`. The pushed signal is clamped to `[−1, 1]` before
sampling, so every later stage is bounded. When `mix` is 0% the wet path is
skipped bit for bit.

## Sample rate and latch

The chosen rate is the table entry above; the effective rate is the smaller of
that and the device rate. The latch grid is `t_k = k × deviceRate /
effectiveRate` frames, held in a double-precision fractional phase. Input at a
fractional latch time is linearly interpolated between the adjacent device
frames. There is no anti-alias filter before the latch, so low-rate aliasing is
intentional.

Output frame `n` covers the interval `(n−1, n]`; frame 0 is the initial latch at
`t = 0`. A latch strictly inside an interval produces the time-weighted
average of the old and new held values over that frame:
`r × old + (1 − r) × new`, where `r` is the fraction of the frame before the
latch. A latch exactly on a frame boundary takes effect for the following
interval. When the effective rate is the device rate (rate index 0, or a
selected rate at or above the device rate), the effect behaves like full mode:
every frame is latched and quantised directly with no hold.

Changing `rate` or `levelSteps` is allowed to step at the next latch; `push`,
the tone gains, the filter blend and `mix` smooth with the existing 5 ms
one-pole coefficient `1 − exp(−200 / rate)`.

## Quantisation

- **8 bit:** mid-tread with 127 positive and 127 negative levels plus zero:
  `round(x × 127) / 127`, clamped to ±127.
- **4 bit:** mid-tread with 7 positive and 7 negative levels plus zero:
  `round(x × 7) / 7`, clamped to ±7.
- **16 steps:** the magnitude snaps to zero or one of 15 magnitudes 3 dB apart,
  `m_k = 10^(−3k/20)` for `k = 0…14`, with `m_0 = 1`. Sign is kept. The
  decision threshold between adjacent magnitudes is their geometric mean
  `10^(−3(k+0.5)/20)`; values at or above a threshold choose the larger
  magnitude. The zero threshold is half the bottom magnitude,
  `0.5 × 10^(−42/20)`; values below it become zero. This gives 31 signed
  levels including zero.

Silence in gives exact positive zero out in every mode, including after tone
or filter processing of a zero input.

## Output filter and tone

The output filter is a one-pole low-pass with a fixed 7 kHz corner, clamped to
`min(7000, 0.45 × deviceRate)` Hz so low device rates stay below Nyquist. Its
on/off blend smooths with the 5 ms one-pole; while fully off its state clears.
The measured gains at several frequencies are checked against the documented
response, and with the filter off, full rate, neutral tone and 100% mix the
output differs from the input only by the chosen quantiser.

The tone controls are one-pole shelving terms at fixed corners (240 Hz low and
2700 Hz high, each clamped to `0.45 × deviceRate`):

`y = x + (gLow − 1) × lpLow(x) + (gHigh − 1) × (x − lpHigh(x))`

where `gLow = 10^(low/20)` and `gHigh = 10^(high/20)`, with gains of exactly 1
at 0 dB so neutral settings are exact. The filter and shelf states flush
denormals and remain finite for any finite input.

## Idle rule, smoothing and reset

When a track's `mix` target and smoothed mix are both zero, Crunch is skipped
completely: the source is returned bit for bit and latch, filter and shelf
state stay cleared. Its smoothed push, tone and filter controls adopt their
targets while idle, so raising `mix` starts a clean wet chain with only the
mix fade-in. When mix falls to zero the wet path keeps processing during the
short fade and clears its state once both values are zero.

`reset()` clears the latch, filter, shelf and smoothing state. It is called
wherever the voices reset on restart and in `prepare()`/`resetTracks()`, so
renders are independent of block size and previous audio. `ringOut()` keeps
Crunch running with the rest of the track path.

## Stems and identity

Because Crunch is before the fader, stems include it and the mixed WAV
includes it. With all Crunch defaults (or any non-default settings at mix 0),
every project renders byte-identically to the pre-E1 engine; existing golden
fixture render hashes remain unchanged. Other tracks' stems do not change when
one track uses Crunch. Deterministic renders match across block sizes, restart,
offline export and repeated exports. Summing the four track stems still equals
the dry mix before the master stage (for example after applying the master
gain/tanh relationship), as the track inserts are independent.

## Schema 9

Schema 8 was published in 1.1.0-beta.1 and is frozen. Schema 9 stays open until
a 1.2 build is published. Schema 9 has the same rules as schema 8 for every
field except `crunch`, so `migrateV8toV9` only removes stray `crunch` keys that
schema 8 ignored like other later fields (tolerating wrong mixer-track
container types) and bumps the version; the single schema 9 decoder then
validates every unchanged field with the existing messages and reads the
optional per-track `crunch` arrays of seven integers in the table order.

A track's `crunch` field is written only when that track differs from the
defaults; a missing field loads as the defaults. Wrong array sizes, types or
out-of-range values are rejected. Schema 9 is selected only when some track has
non-default Crunch settings, including when its mix is 0 so no setting is lost.
Every other project keeps the previous schema choice and exact saved bytes.
Session undo/redo, dirty state, New/reset, recovery and `Project` validation and
equality cover the new fields.

## Alternatives considered

- **Post-fader insert or a send**: sends are excluded from stems and master
  bypass would remove a rack insert. Crunch is part of the track's sound, so it
  sits before the fader and is included in stems.
- **Band-limited resampling before the latch**: cleaner, but removes the
  wanted aliasing of the low device rates and adds latency and state. No
  pre-latch anti-alias filter is used.
- **Smooth rate or level changes**: would smear the coarse stair steps and
  complicate latch timing. Rate and level steps change at the next latch;
  push, tone, filter blend and mix keep the existing 5 ms smoothing.
- **Store Crunch in schema 8**: schema 8 was already published in
  1.1.0-beta.1, so extending it would change an existing format. Schema 9 is
  opt-in only when non-default settings exist, keeping all other bytes intact.
- **Per-track memory or lookahead**: the effect needs only a few scalar states
  and a fractional phase, so it is allocation-free and bounded.
