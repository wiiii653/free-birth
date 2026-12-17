# Timing and modulation

## Swung sixteenths

Frame zero starts the first note. Let R be the integer device or export sample rate, B the current integer BPM and S the swing percentage. Each frame adds 50 × B to an integer phase. The first sixteenth of a pair spans 15 × R × S phase units and the second spans 15 × R × (100 − S). An edge occurs on the first frame at or beyond its threshold. Subtract the threshold and keep the remainder. At constant tempo the nth pair starts at ceil(n × 30 × R / B). Tempo changes apply on block boundaries. Swing changes wait for the next pair.

A group of N hits (1–4) uses offsets k/N within the swung step. Compare twelve times the phase against 0, 3, 4, 6, 8 and 9 times the duration, then dispatch only the offsets divisible by 12/N. At most one offset falls on any sample at supported device rates and tempos. The acid gate percentage applies to each subdivision, with a minimum of one frame per accepted hit. Only the last hit can slide out. An incoming slide ties to the first hit. A skipped group releases the acid voice. Previous drum tails continue. If two hats land together after probability and ratchet scheduling, closed wins.

## Probability and locks

At each edge the callback reads one seed and latches one step: a main 64-bit word and its 32-bit lock word, loaded in that order with acquire after the writer publishes the lock word then the main word with release. A 32-bit integer hash combines the seed, absolute sixteenth ordinal, track and drum row. Multiply the hash by 100 and take the high 32 bits. Play when this number is below Chance. A single decision covers all hits in a group. All 16 patterns share a track's sequence of draws. Muting or editing other tracks cannot shift the sequence. Restart resets the ordinal and clears delay and reverb history. Offline export starts at ordinal zero.

Each lock is off at −1 or uses a normalized percentage x from 0 to 100. On synths, lock A sets cutoff to 40 × 250^(x/100) Hz, lock B sets resonance directly, lock C sets decay to 20 × 60^(x/100) ms, lock D sets env mod directly and lock E sets accent directly, audible only on accented steps. On drums, lock A sets pitch to round(24x/100) − 12 semitones, lock B sets decay to 20 + round(180x/100) percent and lock C sets level directly for that hit, replacing the row level for built-in and custom samples alike. Locks hold for all ratchets of the accepted group, follow probability and apply per voice in poly mode. A lock overrides manual settings only for that accepted group; held keys keep the manual patch. Synth targets smooth as usual, including during gate release. Drum controls latch per hit. Off follows the manual controls. Edits to a latched group wait until its next pass. The Level lock does not change velocity sent to external MIDI, and MIDI files contain no locks. A step with any new lock also receives the purple custom mark. See [ADR 027](ADR/027-more-locks.md).

## Effect automation

The master has eight independent lanes with 16 positions indexed by the shared bar. At each swung edge latch a value or the manual sentinel. That target holds until the next edge, with roughly 5 ms exponential smoothing per sample. Manual knob changes update unautomated targets at the next block. The first point takes effect immediately on restart. A lane edit does not move its knob. The rack has its own 128-edit history for points and lane clears. Bypass, delay time, swing, seed and manual knobs are outside automation history. Step locks and effect automation address separate parameters.

## Local timing in 0.7

The shared swung clock remains authoritative. Its instantaneous position is the sixteenth ordinal times 28,800 plus the floor of 28,800 times the elapsed fraction of that sixteenth. The remainder stays in the transport. Each track counts local spans of 28,800 (sixteenth), 57,600 (eighth), 19,200 (sixteenth triplet) or 14,400 (thirty-second) ticks. All follow swing. An edited resolution restarts that track on the next global edge. A fresh clip or transport starts at local step one.

The engine reads a column 12% of its local interval early. Each lane shifts the group by a signed integer percentage from −12 to +12. The cursor follows the nominal edge. The first step cannot precede a launch. Notes already anticipated by an outgoing pattern can sound before the change. On the switch, discard its remaining scheduled hits. An edit after preview takes effect on a later pass. One probability draw covers the group. The counter starts at the launch's global sixteenth and advances once per local step.

Each track has 16 patterns in slots `(pattern page − 1) × 4 + letter`. The per-track slot request packs the four-bit slot below the launch quantum. A selected pattern latches at the next eligible edge; rest never indexes a pattern length or bank. A song has 1–64 scenes of up to 8 bars or 128 sixteenths, at most 512 bars. Song scenes store four clips (0–15 or rest) in a 32-bit packed scene, published one lock-free 64-bit atomic per scene. `Timeline::advance()` copies one bounded 64-scene snapshot at a sixteenth when a publication is ready, without allocation, locks or waiting. Recorded takes put a 32-bit take id above the scene; a reader stops at the first word with another take id, and a take id wrap clears all 64 scene words before reusing an id. See [ADR 025](ADR/025-pattern-pages.md) and [ADR 026](ADR/026-long-songs.md).

Ratchets use equal subdivisions of the local span from the shifted onset. At maximum late shift the fourth hit falls at 87%, before the earliest next onset at 88%. A new hit takes precedence over a coincident release. The final hit may slide. Stereo and stem exports round up to the first frame after the song's full duration, including an odd final swung sixteenth. See [ADR 009](ADR/009-live.md) for recording and launches.

## Synth polyphony

The four rows share one track clock and pattern slot. The row number participates in the seeded chance decision. Each row schedules its own shift, locks, ratchets, gate and outgoing slide. A held key temporarily overrides triggers and releases on its row. The next scheduled onset after release can sound again. Changing the mode does not rewind the transport.

MIDI export includes the sounding lanes on the existing track channel. Retriggers preserve a new onset and overlapping unisons share a final release. Import in Poly chooses a free lane at the quantized onset. Extra notes at a full onset count as collisions. A MIDI file does not describe the original row assignments. See [ADR 014](ADR/014-polyphony.md).

## Live MIDI events

A routed synth uses the sequencer's actual onsets and release deadlines. A same-pitch slide continues without a new attack unless the destination ratchets. Different pitches retrigger. Each voice holds one pitch. A new attack on an already sounding unison releases and retriggers that channel pitch. Only the last remaining voice releases it. Rests, shrinking a synth to Mono and muting a track release affected notes. Unmuting waits for the next onset. Solo, master mute and the reference tone also gate outgoing notes. Gain and pan have no MIDI effect.

Drums use the printed key map with 30 ms gates rounded to frames. Retrigger and opposite hats release the earlier hit. A simultaneous closed hat takes priority. Start and 24 pulses per quarter follow the internal unswung tempo. Clock keeps running through mute. Stop invalidates the queue and ends the external transport when clock was enabled. See [ADR 015](ADR/015-midi-output.md).

Live channels can be reassigned independently of MIDI files. One offset shifts notes and clock together after frame scheduling. The nominal lead is the initial buffer length limited to 4–40 ms, plus the offset (−40 to +100 ms), with a 1 ms floor. Stop and Panic still bypass scheduled deadlines. See [ADR 016](ADR/016-live-routing.md).
