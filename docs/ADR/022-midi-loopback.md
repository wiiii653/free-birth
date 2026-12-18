# ADR 022 · Measuring MIDI clock returns

Accepted for 0.20.0. Extends [the dual output](020-dual-output.md) and [independent timing](021-independent-midi-timing.md) checks.

## Scope

Measure the difference between two dedicated MIDI return paths using ordinary internal playback. A worker dispatch timestamp alone misses the USB, driver and cable paths. A synthetic sender would bypass the queue under test. Timing check therefore uses the current mix, tempo, MIDI routes, clock destinations and offsets. The user must explicitly arm clock on both devices and press Play & measure. The dialog never changes the routing, connects an output or applies compensation. Muting the master and disabling all four MIDI tracks allows a clock-only test.

## Ownership and cancellation

The message thread enumerates available inputs when opening the dialog. Exclude the current controller and require distinct return identifiers. For each run, open both devices and verify their names and identifiers before starting playback. A failed open unwinds the entire candidate. Each port has its own callback and fixed array. Destroy both input handles before the callback objects on every exit. Allocate a fresh capture for each retry. Nothing is added to the engine callback or output worker.

One input callback writes each array. Ignore everything until Start. Accept only clock ticks after Start. A new Start, Continue or Stop interrupts a partial capture. Store arrival times in microseconds on the same monotonic clock. Publish the pulse count with release ordering and freeze after 96 ticks. The message thread polls the counts at 30 Hz with acquire loads. It reads a timestamp array only when complete. Extra ticks are ignored. No queue, waiting, allocation, file access or GUI work in the application input callback.

Stop playback on completion, cancellation, dialog destruction, loss of a running output, tempo change, interrupted transport or timeout. The time limit is four beats at the initial BPM plus two seconds. Recheck clock arming and offsets throughout playback. Recheck input and output availability, sample rate and buffer before playback, roughly every half second and on completion. Missing pulses time out even if the driver still reports the port. The existing sender handles note releases and Stop. MIDI may continue beyond pulse 96 while the other return catches up or the UI thread is busy.

## Measurement

Pair pulses by their order after Start. Subtract the time on return 1 from the time on return 2. A positive value means the second path arrived later. At 24 PPQN the expected interval is 60,000 / (24 × BPM) milliseconds. The first clock is due with Start. Reject a backwards timestamp or an interval off by half a pulse or more, including the first arrival relative to Start. This conservative rule can reject valid but heavily jittered runs. A gap of a full pulse between the two paths is fine.

The median averages the two middle gaps. Jitter is the nearest-rank 95th percentile of the absolute deviations from that median, element 92 of 96 in sorted order. The graph shows each signed deviation at a symmetric scale of at least ±1 ms. The clipboard report includes nominal rate, buffer, offsets and tempo without device identifiers. Results are temporary. The measurement includes input scheduling and cannot isolate a synth's audio latency, detect every duplicate source or establish absolute one-way travel time. With separate output workers (ADR 031) the two clock returns are scheduled independently; the median measures their path difference and does not compensate for worker polling or a stalled device.
