# ADR 036: UI components and headless component tests

Date: 2026-12-19

## Decision

The `Panel` window is split along its visible panels into classes under
`src/ui`: `HeaderPanel`, `TransportPanel`, `ProjectPanel`,
`PatternBankPanel`, `MixerPanel`, `FooterPanel`, `SynthVoicePanel`,
`SynthPatternPanel`, `DrumPanel` and `TrackControls`. `Panel` remains the
coordinator for the selected track and pattern page, open view, keyboard
shortcuts, file chooser and dialogs, and installation of a project.

Each component:

- takes the engine part it edits and `std::function` callbacks for actions
  owned elsewhere;
- owns its controls and a `ui::Style` look-and-feel from `UiStyle.h`;
- places its children in `resized()` from its own bounds using local design
  coordinates;
- paints its own boxes and labels and repaints only the area it changes;
- does not include `Panel.h` and is not a friend of `Panel`.

Timer updates stay inside the components that own the changed pixels:
`TransportPanel` repaints only meter bars whose lit state changes,
`MixerPanel` only changed peak bars, and `SynthPatternPanel` only when the
current step or play state changes. `Panel::pollWorkspace()` therefore no
longer invalidates the whole sidebar on every tick. `ui::focus()` ignores
focus requests for components that are not on screen, which keeps component
tests from requesting focus without a display peer.

The repeated palette, `label`, `box`, button/slider setup and the custom
`LookAndFeel` live in `src/ui/UiStyle.h` and are shared by every component.
The `Panel` keeps one private look-and-feel for the existing overlay views
and exposes `style()` for their helpers. The overlay views no longer have
friend access to `Panel`: they use public `Panel` accessors and methods for
the engine, current track/step/page, the active editor/grid, component
visibility and dialog state.

`TrackControls` holds the controls shared by synth and drum editors
(Length, Sampler, Undo/Redo/Clear/Starter at their two layouts, and the Chip
button). `DrumPanel` wraps the two existing `DrumGrid`s and paints the kit
header. This avoids duplicating controls and lets `Chip`, which applies to
both synths and drums, stay visible in both modes.

File persistence and offline rendering are separated into
`src/ui/ProjectFiles.h`:

- `RecoveryStore` owns the inter-process lock, recovery folder and
  checkpoint/backup state, with an injectable folder and its own tests.
- `ExportWorker` owns the render thread, cancellation, progress and error
  text, with its own tests that use a short render.
- File chooser interaction, confirmation dialogs, project load/save guards
  and applying a loaded `Project` to the device remain in `Panel` because
  they are modal UI and device-lifecycle concerns.

Destruction order is explicit: overlays and their callbacks are reset first
(timer stopped, focus listener removed), then the export worker is joined and
the recovery lock exits; components own their style before their controls.
Asynchronous window callbacks capture `Component::SafePointer`.

Keyboard focus follows the component tree, so Tab finishes one panel before it
enters the next. Before the split it crossed the whole window row by row.

## Tests

`ui_tests` is a doctest program in `tests/ui`, built when `BUILD_APP` and
`BUILD_TESTING` are on and registered in CTest as `ui_tests`. The UI sources
and JUCE modules are compiled once into the static library
`freebirth_ui`; the application and test executable both link it and take
JUCE's compile definitions and headers from it, so class layouts agree.

Tests run with no display, audio or MIDI device. `Device(false)` constructs
the engine and launch banks without opening default audio devices. `Panel`
accepts an optional recovery folder; tests pass a temporary directory and
never touch the user's home or settings folder. Component tests construct
one panel at a time with a heap `Engine` and a temporary `PatternEditor`,
check bounds and non-overlap at the design size, check values from the
engine, drive controls through callbacks, check that synchronization does
not send an edit back, and exercise page/slot selection, track types, mixer
views, meters and external-clock disabling. Assembled tests create the
window against an offline device, switch every track and overlay view via
shortcuts, run save/reopen and undo through visible controls, and destroy
the window in every view state.

## Alternatives considered

- Keeping `Panel` as one class and adding a service locator for UI state was
  rejected: it keeps the god class and makes tests depend on global state.
- Splitting one widget per class was rejected; components follow the
  visible panels and shared editor groups so each owns meaningful layout and
  callbacks without one-line wrappers.
- Recompiling JUCE sources separately into the test executable would double
  build time and risk test-only behavior drift; the shared static library
  keeps a single compiled set of modules and app sources.
