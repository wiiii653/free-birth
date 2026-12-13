# 002 • Block controls

Prefer lock-free scalar atomics to a command FIFO for this small set of independent controls. BPM, gain and mute are latest-value mailboxes. One unsigned word includes a run bit and a generation advanced on Stop so a quick Stop/Play still rewinds. Only the callback owns the running clock, ramp and oscillator. Lifecycle resets happen with rendering suspended. UI polls atomic telemetry. No coherent multi-parameter snapshot required, no queue overflow, no sample-accurate UI automation. Revisit for sequencer edits.

## Meter and error reporting

A single producer publishes the maximum peak until the UI exchanges it for zero. If the exchange intervenes during an attempted increase, the producer can store its value directly since the reader can only clear it. This avoids an unbounded retry loop.

Device state changes set a dirty flag. The message thread refreshes its status on changes and retains no device pointer. An error may arrive on any thread. Copy at most 255 UTF-8 bytes plus terminator to a fixed buffer. A non-waiting atomic flag protects the copy, with generic failure text on contention. The user can retry in Audio setup. Never reopen the device from an audio callback.
