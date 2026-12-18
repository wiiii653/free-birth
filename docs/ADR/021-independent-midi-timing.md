# ADR 021 · Independent MIDI timing

Accepted for 0.19.0. Extends [the live scheduler](016-live-routing.md) and [two-device split](020-dual-output.md).

Replaced by [ADR 031](031-midi-workers.md): per-port queues and workers replace the shared ring and dual cursors, while per-output deadlines and ledgers keep their meaning.

## Decision

Keep the existing offset for output 1. By default output 2 follows it. A performer can unlink the second output and set an absolute offset for each port, in whole milliseconds from −40 through +100. Each applies to notes, Start and clock. Stop and emergency releases still cancel immediately. No offset shifts the audio, transport, count-in or file exports.

Split MIDI stages both values. Apply changes them only while stopped and on internal tempo. Cancel and failed candidate validation preserve the current values. Recall and the Song slider change the primary value. An independent second value stays put. Linking discards that second value. Reset restores the default channels and links both offsets at zero. Removing output 2 or disconnecting clears its override. Only the original primary offset is stored in a routing preset.

## Deadline calculation

The producer keeps the existing output 1 deadline and records the generation's actual first-block lead with each event. This uses one extra integer assignment, with no new atomic, lock or allocation. Base lead is the duration of the first block in whole microseconds, rounded down and clamped to 4–40 ms. Effective lead is the larger of 1,000 µs and the base plus the requested offset in microseconds. The worker adds the difference between the two effective leads to the first deadline. Subtraction saturates at zero. This preserves fractional block drift correction, frame rounding, re-anchoring after stalls and the 1 ms floor independently on each port. The displayed lead uses the nominal device buffer and can differ with variable blocks.

## Queue ownership

Keep one producer and one worker. Equal offsets use the original dispatch path. For unequal offsets the worker keeps two cursors relative to the published read position in the same 1,024-event ring. For each device it skips stale and unrelated entries, then dispatches in order until the next event for that device is in the future. A full pass examines at most one ring per cursor. Only after both cursors advance does the worker release their common prefix and subtract its length from both. The producer's acquire check cannot reclaim entries still needed by the later output. Unsigned index arithmetic handles wrap.

Each independent destination has its own ledger. Cancelling between deadlines sends Stop and note-offs only for messages actually delivered on that output. Overflow invalidates both cursors via the existing generation and closes the pair. Before replacing a worker the message thread invalidates the generation and joins it. The retiring worker flushes its original ledgers. Any retained entries are stale for the next worker.

## Limits

Per-device worker threads could isolate a stalled driver but would introduce a second consumer and more lifecycle states. This design retains the shared worker. A slow driver can delay either port or shutdown. Long positive delays retain more queue entries. Advancing messages reduces scheduling margin. The offsets compensate for measured differences between devices without promising physical alignment.
