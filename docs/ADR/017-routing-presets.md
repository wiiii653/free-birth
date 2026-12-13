# ADR 017 · MIDI routing presets

Accepted for 0.15.0.

## Context

A live setup often serves several songs. Opening a shared song must never silently select an external device or start sending clock. Device identifiers can change after a disconnect.

## Decision

Store up to 32 named setups in `FreeBirth/MidiRoutes.json` under JUCE's user application data directory. Each row holds the four output channels in Acid A, Acid B, 808, 909 order, a low-four-bit track mask and one signed offset in milliseconds. Disabled tracks retain their channels. The following example disables Acid B.

```json
{"version":1,"presets":[{"name":"Stage B","channels":[16,10,2,11],"tracks":13,"offsetMs":100}]}
```

Open the library on demand on the message thread. Capture the current map once when opening the modal dialog. Compare it with the selected setup, then apply only on explicit Recall. Recheck stopped transport, internal sync and audio readiness. Validate the entire map before changing anything. Preserve the current Clock bit and output connection. Use the existing [live routing publication](016-live-routing.md). There is no new callback work, project field or MIDI file change.

## Integrity and trade-offs

The dialog holds a nonblocking interprocess lock while open. A second instance must wait until the first closes the dialog and then reopen it. Each edit rereads and compares the stored data before atomic replacement with a one-generation backup. A failed edit leaves the displayed list unchanged. This coordinates cooperating instances. An outside editor can still race the final replacement.

Reject malformed data, duplicate keys, unknown fields, unsupported versions, symlinks, oversized files (over 16 KiB) and values outside the live routing ranges. Names are case-sensitive UTF-8 strings of 1–24 code points. The editor trims whitespace. The file reader rejects leading and trailing ASCII spaces and ASCII controls. It does not normalize Unicode.

A song-embedded map would make routing portable at the cost of changing project semantics. Automatically restoring the last map could send unexpected parts to hardware. Local, explicit recall keeps songs portable and leaves the user in control of each connection. Copying presets between machines and merging libraries remain manual.
