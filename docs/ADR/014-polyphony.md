# 014 · Four voices per acid track

Accepted for 0.12.0.

## Decision

Keep the four-track mixer, scene slots and MIDI channels. Give each synth four fixed note lanes and four preallocated acid voices. The original lane is voice 1. It remains the only sounding lane until the user enables Poly. The extra lanes share the track's patch, rate, bank, length and routing. Each owns its note, envelope, filter, locks and slide. A fifth simultaneous live note takes the oldest held voice. File import counts and skips excess notes, so it cannot silently truncate a held chord.

A chord gesture builds a temporary copy of all four lanes on the message thread. The root stays in place. Additional tones occupy the following lanes cyclically. Inversions lower the requested bass and the tones above it by an octave. Any conflict or pitch outside 24–84 rejects the edit. The editor saves one undo entry before publishing the cells. During playback a column already scheduled can still use the previous values.

## Thread ownership

The UI publishes an atomic mode per track. The audio thread reads it once per block. On a change it releases live holds for that track, clears the extra schedules and lets their voices decay. On a track or input generation change the engine releases the previous held rows. The audio thread owns each finger's source, pitch, onset, gate and recording position. The UI reads independent atomic held pitches for key highlights. An in-progress repaint can see an intermediate combination.

Existing input queues and their overflow policy remain in effect. Repeating a held source and pitch retriggers that row. Otherwise the lowest free row wins, then the oldest. A release must match both source and pitch. The sequencer advances underneath held rows. Each row publishes its own tagged recording cells. Take history checks the original lane count and expected bank contents before replay. Switching to Mono leaves the other rows in the file. A new or legacy session clears them.

## Alternatives and costs

Adding separate tracks would need extra mixer channels, song slots, controller mappings and stems. Dynamic allocation on note-on would make rendering cost and slide destinations less predictable. Fixed lanes cost more memory and up to four times the synth work. They allow precise voice leading and bounded processing. A track has one timbre, and MIDI export cannot keep overlapping unisons separately addressable on its single channel. Use the project to preserve exact voicing.
