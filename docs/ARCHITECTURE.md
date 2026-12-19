# Standalone signal path

JUCE device manager → Device callback → portable Engine → host output planes. No input, scratch buffer or block length assumption. Lifecycle starts a fresh stopped session. The callback reads controls once per block (ADR 002), advances the clock per frame and publishes a step and the maximum peak since the last meter read. The message thread polls independently of audio. No GUI, I/O, allocation, locks or logging in the application render path.

## Clock

Frame zero triggers step 1. At 50% swing, each rendered frame advances by BPM / (15 × sample rate) of a sixteenth. See [the timing spec](SEQUENCER_SPEC.md) for the scaled integer implementation. At the next frame, crossing the threshold emits one edge and subtracts the threshold, retaining the remainder. Straight edge n at constant tempo falls on ceil(n × 15 × rate / BPM). Tempo changes apply from the next rendered block, retaining fractional progress. Play, Stop, gain and mute also apply at the next block boundary. A request can wait up to one buffer before the ramp starts. The transport label shows the requested state. Stop rewinds and freezes musical time, mute leaves time running.

## Four tracks

[ADR 004](ADR/004-four-tracks.md) describes the shared clock, per-track wrap, kit generation and choke behavior. Each synth has independent patch, voice and step state. Each drum row uses a separate pattern. All four tracks advance even under mute. Each track's mono source first passes through its own Crunch insert (stepped sample rate, coarse levels, push, output filter and tone, with a smoothed mix), before track gain, pan, mute and solo; stems include Crunch. After gain, pan, mute and solo each track also feeds its smoothed Delay and Reverb sends; the send returns are added to the stereo sum in front of [the effects rack](ADR/006-performance.md), and the rack output passes through tanh before the master gain. See [ADR 028](ADR/028-track-sends.md) and [ADR 033](ADR/033-track-crunch.md).

## Acid A and B

The pattern editor owns message-thread working storage for each step: a 64-bit main word plus a 32-bit lock word (still using the encoding of [ADR 003](ADR/003-acid.md) and [ADR 027](ADR/027-more-locks.md)). Every edit publishes a complete pattern-slot version from one track publisher: paste, clear, restore, mutate, undo, redo, kit and voice pastes, piano-roll phrases, overdub clear and take edits each copy all rows, locks and the slot length as one unit. Each track slot has three role buffers (writer, mailbox and audio reader); the audio callback exchanges its reader index with the mailbox when a fresh bit is set at the start of a render block, then reads only that complete version for the whole block. No lock, wait, allocation, logging, system call, retry or data copy runs in the audio callback, and a continuous drag cannot starve it of new versions. A single-step edit is heard in the next block, including during a drag. See [ADR 032](ADR/032-whole-pattern-publication.md) and the [DSP spec](DSP_SPEC.md).

The selected waveform feeds drive, a resonant low-pass and the amplitude envelope. Each synth can instead latch the Chip source on at its next fresh note: divider-snapped square, pulse, shift-register grit or noise and buzzing ramps with optional stepped volume, fade, arpeggio and a filtered path. Chip state resets with the voices and the callback stays bounded; the chip voice adds no project fields until used, then writes optional `instruments.chip` under schema 9. See [ADR 034](ADR/034-chip-voice.md). The master crossfades to the sine monitor over 5 ms while the synth keeps playing. A rapid restart blends from the last output sample for 5 ms. The engine is deterministic from stopped silence with the same pattern and settings.

## Monitor oscillator

A continuous 440 Hz sine uses double phase wrapped every cycle. A 5 ms linear amplitude ramp on play, stop, mute and gain changes ends at an exact target to avoid long decays and clicks. Stop finishes the short release outside musical time. Restart from silence starts at zero phase. Identical sample on all active channels, peak capped at 10^(−12/20) (about 0.2512), no normalization. JUCE suppresses denormals in the callback.

## Boundary of the real-time contract

The project callback writes directly to the host's preallocated output planes. JUCE 8.0.6 AudioDeviceManager itself takes an internal callback lock and calls tempBuffer.setSize before dispatch. It may allocate on first use or growth. No guarantee of lock-free operation across the entire backend. The selector's separate Test tone is mixed by JUCE after dispatch and bypasses the engine's mute and gain.

## Projects and offline rendering

[ADR 005](ADR/005-project.md) supersedes the M2 length and mixing limits. Pattern selection across four pattern pages (16 slots) takes effect at the next sixteenth, independently for each instrument. Active drum tails continue. A slide can connect across the boundary. All rows on the same kit latch the same slot. The bar counter wraps every 16 edges. Independent track lengths intentionally shift against that bar while sharing the same exact edges. A bulk paste can span an edge. Faders approach their target by one linear gain unit per 5 ms, so a +6 dB mute can take nearly 10 ms. Each track meter measures the larger side before master processing. The master meter shows the larger output peak. [ADR 025](ADR/025-pattern-pages.md) records the pattern-page layout, scene packing and schema policy.

The [project schema](PROJECT_SCHEMA.md) describes the saved state. Project files are capped at 4 MiB; kit files remain capped at 1 MiB. Loading parses the document once, validates it under its own schema version and moves schemas 1–8 through stepwise migrations in [src/project/Migrate.cpp](../src/project/Migrate.cpp) without copying at each step; a single decoder then reads only schema 9. Golden fixtures from each release pin the loaded state and saved bytes; see [ADR 029](ADR/029-schema-migrations.md). Steps with new locks use longer schema 8/9 arrays; see [ADR 027](ADR/027-more-locks.md). Schema 8 also stores optional per-track send levels when any send is above zero; see [ADR 028](ADR/028-track-sends.md). Schema 9 adds optional per-track Crunch settings and optional per-synth chip voice settings when any differs from defaults; it stays open until a 1.2 build is published; see [ADR 033](ADR/033-track-crunch.md) and [ADR 034](ADR/034-chip-voice.md). A worker renders a frozen snapshot with the same engine, fixed procedural drum seeds and 512-frame blocks. Pattern mode repeats the selected loops from step one for 1–128 bars of 4/4. Song mode renders exactly one chain of up to 64 scenes and 512 bars. Sample count is ceil(bars × 240 × rate / BPM). Offline renders use the same whole-slot publication: `Project::apply` publishes each track slot (length and all lanes) as one batch; each pass uses a separate `Engine` and never depends on the device. At the end a 5 ms linear fade reaches exact silence in the last frame. Mutes and solos apply, the 440 Hz monitor is excluded. Clip the mix to ±1 before writing little-endian interleaved stereo PCM or IEEE float; 16- and 24-bit samples go through one clamped quantizer with symmetric full scale (±32767 and ±8388607), while 32-bit float stems stay unclipped. Optional 16-bit TPDF dither adds two independent uniform values per channel from a fixed-seed integer generator before clamping; 24-bit and float output ignore it, and dither also applies to digital silence so the last frame need not be exact zero. Optional effect tails enter the offline `Engine::ringOut()` state after the musical frames: the clock and dispatch freeze, held synth notes release and voices, sends, rack and master keep running. Rendering ends at the last frame at or above −90 dBFS on either channel plus a 5 ms fade, or at the 30-second cap with a 1-second fade; the quiet window is 2 seconds, exceeding the rack's and send delay's maximum 1.5-second delay interval. The header is patched to the final length before atomic commit. Identical settings repeat deterministically on the same build. No cross-platform bit identity is promised. See [ADR 024](ADR/024-export-quality.md).

## Song, MIDI and stems

[ADR 007](ADR/007-song.md) records clock ownership, the clip format and stem routing. Musical phase is always engine-owned. The selected MIDI port publishes transport as one atomic word. Each audio block consumes an updated pulse count, estimates BPM over groups of six pulses and smooths changes. At most one quarter of pending work is retained after a long stall. Phase catches up at up to 1.5 times the estimated rate. It cannot run beyond the confirmed pulse count. Expect up to a pulse plus block latency under steady clock. A timeout only pauses the observed generation and count. Start and Continue retry once if a concurrent timeout wins. Local Stop disarms. The UI polls CC mailboxes at 30 Hz and applies mapped targets on the message thread.

Stem export uses four deterministic passes over the frozen snapshot, one tap per channel. Each tap is post-fader and takes the dry track before the sends and master chain; it preserves floating point headroom and fades the first and last 5 ms (or fades only at the end of its tail when tails are enabled). Stem passes never process the send effects, so stems are byte-identical whatever the send levels are. With tails enabled the four files share the longest tail length; shorter files are padded with zero frames and patched to match. All four files finish in a sibling temporary directory before the final rename. Cancellation removes staging data. A crash can leave an abandoned temporary directory.

## Live performance

[ADR 009](ADR/009-live.md) extends pattern switching, per-lane timing and scene durations. The engine converts the master phase to local integer deadlines, reads the next column before its earliest possible hit and dispatches only tracks with a due event. All lane state and take storage are fixed-size for up to 64 scenes. The message thread owns mutation, its undo snapshots and committing a completed take to Song. [ADR 025](ADR/025-pattern-pages.md) extends pattern switching to 16 slots and stores scenes in one 64-bit atomic word per scene, with the take id above the 32-bit scene; [ADR 026](ADR/026-long-songs.md) raises songs and takes to 64 scenes and documents the bounded snapshot copy, export arithmetic and history cost.

## Sound editor

The [Sound design decision](ADR/010-sound.md) defines the voice layers, master chain and control handoff. Sound and Song use the same message-thread session snapshots. The original automated Drive stays upstream of the new distortion. The master chain runs once per stereo frame. Aligned stems retain synth settings and skip the master chain. The reduction meter reads an atomic block-end value. See the [DSP specification](DSP_SPEC.md).

## Playing notes

[ADR 011](ADR/011-recording.md) details the two input queues, conversion from callback times to frames, click generator and recording handoff. The audio writer publishes tagged note cells. The message thread polls and commits them to the normal pattern slot. Keys history spans every row in the take. File import builds a temporary bank before changing any live steps. MIDI export reads a project snapshot and writes through AtomicFile.

Project replacement removes the application callback under JUCE's audio callback lock before applying the project; the loader publishes each track slot as one batch, so its steps and length match even across a later resume. Offline rendering constructs a separate Engine for each pass. Device stop and error paths can cancel note input and disarm the transport through atomic writes. Neither callback edits the message-thread bank history; recorded cells, overdub clear and take undo/redo publish through the same whole-slot publisher.

## Drum samples

[ADR 012](ADR/012-sampler.md) covers the WAV decoder, sample readers, three-slot handoff, preview bus and collected files. Browser operations decode off the audio and message threads. Each drum hit uses the same sequencer and voice slot as the built-in source. A project snapshot keeps its immutable samples alive for offline renders, including when a new kit is loaded during export. Three factory kits (Ember, Prism and Pixel) are baked once on the message thread at startup; Pixel uses the chip source's band-limited squares, shift registers and 3 dB stepped volume, and all three travel as ordinary collected samples. See [ADR 035](ADR/035-chip-drums.md).

## Piano roll and arrangement

[ADR 013](ADR/013-piano-roll.md) defines note grouping, gesture commits and bounded song publication. The roll and step grid share pattern storage and history. Song edits copy complete scenes, including clip references, carry and duration. The audio thread retains its previous snapshot when a write overlaps a boundary; each snapshot copy covers 64 scenes and stays free of allocation and locks. The MIDI tempo track and instrument tracks use the swung endpoint, including partial bars. Song view shows one 16-scene range at a time with a range control and Page Up/Down; selection and range are transient UI state. See [ADR 026](ADR/026-long-songs.md).

## Four-voice playback

[ADR 014](ADR/014-polyphony.md) describes the fixed lanes, mode handoff, held-note priority and recording cells. The roll, Keys, file import and project loader address the same voice rows. The step editor targets row one. Pattern history stores all four synth rows together. A controller take uses its own history. Offline sessions restore the mode before preparation and sum the voices into the original stereo channel and stem.

## MIDI output

[ADR 015](ADR/015-midi-output.md) adds an optional path from engine dispatch through a fixed ring to a JUCE port worker. The worker owns the sent-note ledger and handles Stop independently of audio callbacks. The Song view manages routing, port lifetime and removal checks on the message thread. A fresh offline engine has no connected output. The project schema and file export remain unchanged.

[ADR 016](ADR/016-live-routing.md) describes the packed live channel map and timing offset. The sender records delivered pitches by wire channel so cancellation always addresses the original destination. The output delay changes queued deadlines without shifting the audio timeline.

[ADR 017](ADR/017-routing-presets.md) adds a local MIDI routing library. The Song dialog compares the current settings with a saved setup. File reads, validation and atomic edits run on the message thread. Recall uses the existing stopped routing controls and preserves the current connection and Clock switch.

[ADR 018](ADR/018-portable-routing.md) extends the same parser and atomic writer to portable routing files. The message thread stages a bounded merge, previews the proposed names and appends the approved rows without changing the engine. A separate Recall applies the selected route.

[ADR 019](ADR/019-selective-import.md) separates the file preview from the import selection. The message thread retains one bit per proposed addition across pages. Only the checked rows are appended, in file order, after a second capacity check.

[ADR 020](ADR/020-dual-output.md) adds an optional second destination downstream of the MIDI queue. A single worker routes note messages by wire channel and transport by clock destination. The message thread joins that worker before changing either endpoint or its destination map. The old ledger flushes through the old map. No extra audio-thread publishing or saved routing fields.

[ADR 021](ADR/021-independent-midi-timing.md) adds an optional independent offset to the output split. Each queued event carries its actual base lead. When offsets differ, two worker cursors share the existing ring. The worker releases only the prefix processed by both and maintains a separate note and transport ledger for each port.

[ADR 022](ADR/022-midi-loopback.md) adds two temporary MIDI inputs for a clock comparison. Each writes one fixed array of arrival times. After both captures finish, the UI stops the transport, computes the median difference and reports the 95th percentile of absolute deviations. The engine and the sender use the normal playback path.

[ADR 031](ADR/031-midi-workers.md) replaces the shared worker and dual cursors of ADRs 020 and 021 with one single-producer queue and one worker thread per output. Both queues share one transport generation; events are stamped with the id `Engine::render` captured before reading the transport command, so a concurrent Stop leaves the block stale. The audio callback writes each message into its destination port queues with that port's deadline and uses no locks, waits, allocation or system calls. Overflow sets only the affected port's fault and leaves the generation, session, clock phase and held notes alone; the faulted worker flushes its own ledger and drops events until a route advances the generation and clears the fault. Each worker owns its immutable map, sent-note ledger, queue reference and device handle and uses the same JUCE high-resolution clock as the engine block timestamps (required explicitly in `Ports` and `WorkerBank`). Stop, route changes, device replacement, project opening and shutdown wait at most 500 ms total for all workers; a worker still inside a driver call is detached with that self-contained state and closes its device and releases its own notes when the call returns. A newer worker uses a fresh queue sharing the transport generation, a held device identifier cannot be reopened while abandoned, and at most four active plus abandoned workers are allowed. The message thread reports the output number and device name for stall, overflow and refusal errors in the existing error style; a new overflow is reported once, and with two outputs only the failed output stops while the other keeps playing until the user applies the route again or reconnects. The timing check still uses the normal clock path; its median measures the return-path difference and does not subtract worker scheduling.

## User interface

The standalone window is coordinated by `Panel` (`src/ui/Panel.cpp`) and
built from components in `src/ui`: header, transport, project and export
settings, pattern bank, mixer, footer/tools and the track editor
(`SynthVoicePanel`, `SynthPatternPanel`, `DrumPanel` and `TrackControls`).
Each component owns its controls and layout, paints its own labels and
background, and receives engine references plus callbacks from `Panel`; the
shared palette and look-and-feel live in `UiStyle.h`. Overlay views use
public `Panel` accessors rather than friendship. `RecoveryStore` and
`ExportWorker` in `ProjectFiles.h` own recovery checkpoints and background
rendering. See [ADR 036](ADR/036-ui-components.md).

The responsive window layout is decided by the pure function in
`src/ui/Layout.h`: window size and side-panel state in, mode, uniform scale,
centring offset and design rectangles out. Standard windows scale the
1260 × 726 canvas uniformly; narrower windows fold the right column into a
side panel over the editor; shorter windows use a slimmer transport and
footer. The minimum window is 880 × 600 and design text is at least 12 px, so
the uniform scale never drops below 11/12. `Frame` and `Panel` only apply the
result, so resizing keeps views, focus, values and playback. The Sampler
waveform draws at physical resolution on HiDPI desktops and the window icon
comes from the project's own SVG artwork. See
[ADR 037](ADR/037-responsive-layout.md).


## Keyboard and accessibility

The panel's focus traverser supplies both Tab and the F6 section jumps. It uses the same component bounds that the layout applies. Drawn grids answer cursor value requests through a small shared accessibility handler. Events such as saving and recording are announced on the message thread. Playback meters and lights only draw. See [ADR 038](ADR/038-accessibility.md).
