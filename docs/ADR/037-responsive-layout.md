# ADR 037: Responsive layout and HiDPI drawing

Date: 2026-12-19

## Decision

One pure function in `src/ui/Layout.h` maps the window size and side-panel state to the layout mode, uniform scale, centring offset and design-space rectangle of every part. It contains no GUI objects. `Frame` applies the centring transform and `Panel` applies the component rectangles; neither decides the layout.

The design canvas is 1260 × 726. Every design text is at least 12 px high, so the readable minimum of 11 logical px means the uniform scale never drops below 11/12 (about 0.92).

- **Standard** (`width >= 1155` and `height >= 666`): the 1260 × 726 design scales uniformly and centres. At exactly 1260 × 726 every pixel is unchanged apart from raised small texts.
- **Narrow** (`width < 1155`): the right column (Project, Pattern bank, Mixer) folds away. A header button or `I` opens it as a side panel over the right edge of the editor with the same three parts at the same 288 design width. The header, transport and footer keep their controls left of the panel. `Esc` closes an open panel before a view. `F6` opens the panel when it moves to one of those parts and closes it afterwards only if `F6` opened it. While closed, the button shows an amber unsaved dot and export percentage. The editor left of the panel stays usable.
- **Short** (`height < 666`): the transport becomes one slimmer row and the footer drops its status/credit/version line. Help and License move to the header. The device status stays in the Audio tooltip; in short mode the Audio button shows an alert, the header shows "Audio error" and, when the side panel is open, the footer shows the full status. Wide short uses a 644-design-high canvas; narrow+short uses 654 so the two-line compact footer fits.
- Narrow and short combine. The minimum window is 880 × 600 (scale 11/12). Free resizing uses leftover space as a dark margin. On a display smaller than 1260 × 726 the window opens at the largest fitting size and picks its mode; Ctrl/Cmd +, - and 0 step through scales and return to the standard size when it fits.
- The eight overlay views keep their 920 × 488 design. Dialogs keep their sizes and fonts; the Guide gains the `I` shortcut row and still fits the minimum work area.
- Layout tests sweep sizes and record text through a `LowLevelGraphicsContext`; assembled tests check controls, side panel, resize while playing and side-panel indicators.

## Why a side panel

The three sidebar parts total almost the full 726 design height, so they cannot shrink vertically into the editor without hiding controls or making text unreadable. A drawer over the right edge preserves all three parts at full size and keeps the left part of the editor, transport, header and footer usable. Wide short mode still docks the column; narrow windows fold it away.

## HiDPI

The Sampler waveform draws one peak column per physical pixel when the desktop scale is above 1; the standard 1260 × 726 capture at desktop scale 1 keeps the original logical-pixel path, so the standard pixel comparison is unchanged. The window icon is rendered from the project's own SVG artwork at the current desktop scale on Linux (64 px at 100%, 128 px at 200%). The package also ships PNG sizes 16–1024 and a complete ICNS set for platform shells; Windows uses the pinned SVG through JUCE's icon generator.

## Alternatives considered

- Scaling the whole canvas below 0.92 was rejected: it is the original readability problem.
- Shrinking or scrolling the sidebar inside the editor was rejected: the parts would lose controls or require a new interaction.
- Reflowing the synth, drum and overlay editors to a narrow column was rejected for this slice: the eight overlay views are kept at 920 × 488 and the side panel overlays the right edge.
- Per-component transforms were rejected: one pure layout function gives a single source of truth and is easy to sweep in tests.
