# 005 • Workspace, stereo and export

Use four preallocated slots per instrument and 64 atomic step words per lane per slot. The UI owns editor selection and history. It publishes the track slot after selecting all rows. At the next sixteenth the callback reads one slot index for the entire track and resets its cursor if the slot changed. Independent column writes retain ADR 003 semantics. This bounds callback work without a project queue. Stop and detach the device callback for complete replacements.

Track faders use dB, with linear attenuation of the opposite channel for pan. Centre preserves the existing mix. Solo gates other channels and mute always wins. Slew left/right coefficients, apply tanh independently, crossfade to the same mono monitor on both sides and apply the existing master ramp. Publish post-fader peaks as in ADR 002. Mono devices receive the mean.

A message-thread snapshot owns all settings independently of hardware and runtime DSP. Strict versioned JSON is inspectable and keeps the engine portable. Write a flushed sibling, preserve the previous project via a staged backup and rename atomically. Render the snapshot on a worker with a private engine. Only progress and cancellation cross threads. No live engine state, queued buffers or active device are needed to export.
