# ADR 038 — Accessibility and keyboard focus

Keep keyboard traversal in the assembled UI. The same ordered sections drive Tab and F6. Traversal skips disabled or hidden controls and uses the applied layout to skip controls covered by the side panel. Synth rows keep one Tab stop each and the drum grid uses one moving cursor component. Existing mouse controls and project state remain in place. F6 and opening a view share one anchor per section: the control in use, or the first one available while that is covered or disabled. A view's anchor is a button or a grid, so arrow keys pressed right after opening it do not change a setting.

Small button and group handlers extend the JUCE controls. Drawn surfaces expose a read-only cursor value on request. The message thread posts status announcements at transitions. Normal playback and meters need no accessibility announcements. The engine is independent of these changes.

We considered individual focusable cells for every step and drum. That made common edits require too many Tab presses and added accessibility objects for information the cursor can provide. The pinned JUCE bridge is available on Windows and macOS. Testing on both platforms with a screen reader remains a separate manual check.
