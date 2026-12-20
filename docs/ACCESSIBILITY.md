# Accessibility

Use Tab and Shift+Tab to move between controls. F6 and Shift+F6 jump between sections. F6 lands on the control in use: the selected track, Tempo, the selected step or drum hit, Song, Save, the selected pattern and the track's gain. Opening a view puts focus on one of its buttons or grids, never on a slider or list that the arrow keys would change. Enter presses a button, opens a choice or starts typing a number. The main window keeps Space for Play and Stop. See the [shortcut table](GUIDE.md#shortcuts-and-controls).

The order is Header, Transport, editor or the open view, step tools and Footer, Project, Pattern bank, then Mixer. In a narrow window F6 opens the side panel to reach the last three sections. Escape closes the panel before the view. Close the panel to reach a control under it. A light and dark outline follows keyboard focus.

Natterjack exposes names, roles, values and states through JUCE 8.0.6 on Windows and macOS. This includes toggle and choice states, slider units, step and grid information, cursor moves, step edits made by key, and short notices for project and recording events. The meters and playhead do not announce changes during playback. JUCE 8.0.6 has no screen reader bridge on Linux. The Linux app says nothing to a screen reader.

Tests check names, roles, values and states. Nobody has yet used the app with a screen reader. Native dialogs and how screen readers announce the controls still need manual checks. See the [hands-on checklist](HANDS_ON_TEST.md#keyboard-and-screen-reader-check).

To report a problem, include your operating system, Natterjack version, window size or scaling, and the keys you pressed. If you used a screen reader, include its name and what it said. Review any device names before sharing diagnostics. [Report an issue](https://github.com/wiiii653/natterjack/issues).
