#include "TrackControls.h"

namespace fb {
using namespace juce;

TrackControls::TrackControls(Engine& e, Actions a) : engine(e), actions(std::move(a)) {
    setComponentID("TrackControls");
    setTitle("Track controls");
    setInterceptsMouseClicks(false, true);
    ui::addButton(style, *this, sampleButton, {}, ui::mint);
    sampleButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    sampleButton.setTooltip("Browse, edit and save one-shot samples (B)");
    sampleButton.onClick = [this] { if (actions.onSample) actions.onSample(); };
    ui::addButton(style, *this, chipButton, {}, ui::violet);
    chipButton.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    chipButton.setTooltip("Per-track Crunch insert: stepped rate, levels, push, filter and tone (C)");
    chipButton.onClick = [this] { if (actions.onChip) actions.onChip(); };
    ui::addSlider(style, *this, length, {}, "Track length", 1, Pattern::capacity, 16, "");
    length.onValueChange = [this] {
        engine.tracks[size_t(currentTrack)].setLength(roundToInt(length.getValue()));
        if (actions.onLengthChanged) actions.onLengthChanged();
    };
    ui::addButton(style, *this, undo, {}, ui::mint);
    ui::addButton(style, *this, redo, {}, ui::mint);
    ui::addButton(style, *this, clear, {}, ui::mint);
    ui::addButton(style, *this, restore, {}, ui::mint);
    undo.setTooltip("Undo the last pattern edit (Ctrl/Cmd + Z).");
    redo.setTooltip("Redo a pattern edit (Ctrl/Cmd + Shift + Z).");
    undo.onClick = [this] { actions.activeEditor().undo(); if (actions.onEditorChanged) actions.onEditorChanged(); };
    redo.onClick = [this] { actions.activeEditor().redo(); if (actions.onEditorChanged) actions.onEditorChanged(); };
    clear.onClick = [this] { actions.activeEditor().clear(); if (actions.onEditorChanged) actions.onEditorChanged(); };
    restore.onClick = [this] { actions.activeEditor().restore(); if (actions.onEditorChanged) actions.onEditorChanged(); };
}

void TrackControls::resized() {
    sampleButton.setBounds(13, 10, 139, 33);
    chipButton.setBounds(462, 10, 63, 33);
    length.setBounds(603, 10, 169, 32);
    if (kitMode) {
        undo.setBounds(164, 11, 68, 30);
        redo.setBounds(235, 11, 68, 30);
        clear.setBounds(306, 11, 70, 30);
        restore.setBounds(379, 11, 79, 30);
    } else {
        undo.setBounds(164, 205, 74, 30);
        redo.setBounds(241, 205, 74, 30);
        clear.setBounds(330, 205, 76, 30);
        restore.setBounds(409, 205, 84, 30);
    }
}

void TrackControls::paint(Graphics& g) {
    ui::label(g, "Length", 533, 11, 70, 32, 15, ui::dim);
}

void TrackControls::setTrack(int track, bool kit) {
    currentTrack = track;
    kitMode = kit;
    resized();
    sampleButton.setVisible(kit);
    length.setValue(engine.tracks[size_t(track)].steps(), dontSendNotification);
    clear.setTooltip(kit ? "Clear the selected drum row." : "Clear voice one. Use the piano roll to edit the other voices.");
    restore.setTooltip(kit ? "Restore the starter rhythm for this drum." : "Restore this starter bassline.");
}

void TrackControls::updateHistory() {
    if (!actions.activeEditor) return;
    auto& ed = actions.activeEditor();
    undo.setEnabled(ed.canUndo());
    redo.setEnabled(ed.canRedo());
}

void TrackControls::setLengthValue(int value) {
    length.setValue(value, dontSendNotification);
}

void TrackControls::setChipActive(bool active) {
    chipButton.setToggleState(active, dontSendNotification);
}

void TrackControls::floatChipAbove(Component& parent, int x, int y) {
    parent.addAndMakeVisible(chipButton);
    chipButton.setBounds(x, y, 63, 33);
    chipButton.toFront(false);
}

void TrackControls::dockChip() {
    if (chipButton.getParentComponent() == this) return;
    addAndMakeVisible(chipButton);
    chipButton.setBounds(462, 10, 63, 33);
}
}
