# 013 · Piano roll and scene edits

Accepted for 0.11.0.

## One sequence per bank

A separate event list would require reconciliation with step edits, MIDI takes, automation and existing projects. The roll instead edits a copy of the active synth pattern. One cell is one local step. The viewport covers 16, 32 or 64 steps and 18 semitones. Ghost notes use the other bank's step indices, irrespective of differing playback rates.

A slide into a single hit at the same pitch joins adjacent cells within the loop. The editor keeps the wrap boundary visible. Resizing uses full gates and slides inside the phrase. Extensions inherit the old tail's settings except for ratchets, which become one. The final gate and outgoing slide stay editable. Existing probability, locks and shift still operate per step. A chance miss can interrupt a phrase. Scale snapping resolves ties toward the lower pitch inside MIDI 24–84.

The message thread checks all destinations before moving or copying. A failed operation leaves the pattern intact. Mouse release publishes the final state through the existing bank history. Playback reads individual packed steps at scheduling time. A running loop can play an already scheduled step from before an edit. Stop before editing when a whole uninterrupted new pass matters. Preview renders a short dry voice on the message thread and uses the existing sample mailbox. It adds no callback work beyond normal sample audition.

## Consistent scene changes

Moving a scene changes multiple slots. The single message-thread writer increments an unsigned atomic revision before and after storing the packed scenes, mode and length. At each sixteenth, the audio reader tries at most one copy of the 16 slots if a new even revision is available. It accepts the copy only if the revision is unchanged. Otherwise it keeps the previous complete song until another boundary. Operations use sequential consistency. This assumes fewer than 2³¹ song publications during one snapshot. No waiting, allocation or queue is involved.

This supersedes the publication rule in ADR 007. The active scene remains latched until exit. Playback advances by slot number after reorder. Mode changes still latch on a downbeat. Scene duration is in global sixteenths. MIDI end ticks include the final swung fraction using the same musical endpoint as WAV export, rounded to the closest tick.

Insertion consumes the first inactive scene. Removal puts the removed scene there. Session undo restores the entire song including inactive slots. Selection and clipboard are local UI state.
