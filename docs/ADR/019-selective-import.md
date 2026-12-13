# ADR 019 · Selective MIDI preset import

Accepted for 0.17.0. Updates the preview and capacity rules in [ADR 018](018-portable-routing.md).

## Context

An eight-setup file should be useful to a performer with only one free slot. Importing the first available rows automatically would choose for the performer. Choosing one file per setup would push that work onto the sender.

## Decision

Validate the whole file, skip matching copies and assign conflict names before showing the preview. Keep the final names fixed, including numbers reserved by unchecked rows. The name that appears in review is the name saved. Existing library entries never move.

The message thread holds the proposed additions in file order and one selection bit per addition. Five checkboxes show one page at a time. Page changes preserve the bits. Select all and Clear all affect every page. Check all new entries initially when they fit, preserving the previous one-click workflow. Otherwise start with an empty selection so no arbitrary subset is preferred. A full library can still be inspected.

Enable Add only for a nonempty selection that fits the remaining slots. Recheck the selection and capacity in the domain code, assemble the checked rows in original order, then use the existing stale-write check, library lock and atomic replacement with backup. A failure keeps the preview available. Cancel discards it. After success, highlight the first appended setup and leave Recall to the user.

## Trade-offs

A file still holds at most 32 setups, and the library holds at most 32. The review can span seven pages. Paging keeps each row legible at the existing dialog size. Bad data anywhere in the file prevents import. Duplicate detection and numbering follow the whole file, so an unchecked name may leave a gap in the suffixes. No new file schema, device selection, worker or callback state.
