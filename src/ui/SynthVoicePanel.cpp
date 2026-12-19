#include "SynthVoicePanel.h"

namespace fb {
using namespace juce;

SynthVoicePanel::SynthVoicePanel(Engine& e, std::function<void()> onRoll,
                                 std::function<void()> onTogglePoly)
    : engine(e), rollCallback(std::move(onRoll)), togglePoly(std::move(onTogglePoly)) {
    setComponentID("SynthVoice");
    setTitle("Synth voice");
    ui::addButton(style, *this, saw, {}, ui::mint);
    ui::addButton(style, *this, square, {}, ui::mint);
    saw.setToggleState(true, dontSendNotification);
    for (auto* b : {&saw, &square}) {
        b->setChoice();
        b->setTooltip("Select the oscillator waveform.");
        b->onClick = [this, b] {
            if (kitMode) return;
            const bool pulse = b == &square;
            saw.setToggleState(!pulse, dontSendNotification);
            square.setToggleState(pulse, dontSendNotification);
            engine.bass[size_t(currentTrack)].synth.set(acid::square, pulse);
        };
    }
    for (int i = 0; i < acid::square; ++i) {
        const auto& spec = acid::ranges[size_t(i)];
        auto& knob = knobs[size_t(i)];
        ui::addSlider(style, *this, knob, {}, spec.name, spec.low, spec.high, spec.initial,
                      spec.unit, true);
        if (i == acid::cutoff || i == acid::decay || i == acid::slideTime)
            knob.setSkewFactorFromMidPoint(spec.initial * 2);
        knob.onValueChange = [this, i] {
            if (kitMode) return;
            engine.bass[size_t(currentTrack)].synth.set(acid::Param(i), roundToInt(knobs[size_t(i)].getValue()));
        };
    }
    ui::addButton(style, *this, roll, {}, ui::mint);
    roll.setColour(TextButton::buttonColourId, Colour{0xff246457});
    roll.setTitle("Piano roll");
    roll.setTooltip("Edit notes in the piano roll (P)");
    roll.onClick = [this] { if (rollCallback) rollCallback(); };
    ui::addButton(style, *this, poly, {}, ui::lilac);
    poly.setToggleable(true);
    poly.setTitle("Synth polyphony");
    poly.setTooltip("Enable four independent voices. Mono keeps the other voices stored.");
    poly.onClick = [this] { if (togglePoly) togglePoly(); };
}

void SynthVoicePanel::resized() {
    saw.setBounds(138, 11, 74, 32);
    square.setBounds(215, 11, 84, 32);
    roll.setBounds(314, 10, 139, 33);
    poly.setBounds(460, 10, 127, 33);
    for (int i = 0; i < acid::square; ++i)
        knobs[size_t(i)].setBounds(16 + i * 100, 70, 92, 102);
}

void SynthVoicePanel::paint(Graphics& g) {
    ui::box(g, {2, 2, 920, 182}, ui::surface, ui::rim);
    ui::label(g, currentTrack == 0 ? "ACID   /   A" : "ACID   /   B", 22, 11, 106, 32, 18, ui::mint);
    if (monitorOn)
        ui::label(g, "440 Hz", 592, 12, 64, 30, 15, ui::amber, Justification::centred);
    for (int i = 0; i < acid::square; ++i)
        ui::label(g, acid::ranges[size_t(i)].name, 14 + 100 * i, 47, 96, 24, 15, ui::dim,
                  Justification::centred);
    const auto chipVoice = engine.bass[size_t(currentTrack)].chip.read().values;
    if (chipVoice[chip::on] != 0 && chipVoice[chip::filter] == 0) {
        g.setColour(ui::amber);
        g.setFont(FontOptions(12.f, Font::bold));
        ui::drawText(g, "Chip on, Filter off: Cutoff, Resonance, Env mod and Drive have no effect.",
                   16, 164, 880, 16, Justification::centredLeft);
    }
}

void SynthVoicePanel::setTrack(int track, bool kit) {
    currentTrack = track;
    kitMode = kit;
    setVisible(!kit);
    if (!kit) {
        const auto prefix = ui::trackName(track) + " ";
        saw.setTitle(prefix + " saw");
        square.setTitle(prefix + " square or pulse");
        poly.setTitle(prefix + " polyphony");
        for (auto& knob : knobs) knob.setTitle(prefix + knob.getName());
    }
    sync();
}

void SynthVoicePanel::sync() {
    if (kitMode) return;
    const auto patch = engine.bass[size_t(currentTrack)].synth.read();
    const auto chips = engine.bass[size_t(currentTrack)].chip.read().values;
    const bool chipIgnored = chips[chip::on] != 0 && chips[chip::filter] == 0;
    for (int j = 0; j < acid::square; ++j) {
        const auto& spec = acid::ranges[size_t(j)];
        const bool matters = j == acid::cutoff || j == acid::resonance || j == acid::depth
                             || j == acid::drive;
        knobs[size_t(j)].setTooltip(matters && chipIgnored
            ? String(spec.name) + " has no effect while the chip source is on with Filter off. "
              + String(spec.low) + " to " + String(spec.high) + spec.unit
              + ". Type a value or double-click to reset."
            : String(spec.name) + "   " + String(spec.low) + " to " + String(spec.high) + spec.unit
              + ". Type a value or double-click the control to reset.");
    }
    repaint(0, 160, 900, 20);
    for (int j = 0; j < acid::square; ++j)
        knobs[size_t(j)].setValue(patch[size_t(j)], dontSendNotification);
    saw.setToggleState(!patch[acid::square], dontSendNotification);
    square.setToggleState(patch[acid::square] != 0, dontSendNotification);
    square.setButtonText(patch[acid::width] == 50 ? "Square" : "Pulse");
    syncPoly();
}

void SynthVoicePanel::syncPoly() {
    poly.setVisible(!kitMode);
    if (kitMode) return;
    const bool expanded = engine.bass[size_t(currentTrack)].voices() > 1;
    poly.setToggleState(expanded, dontSendNotification);
    poly.setButtonText(expanded ? "Poly   /   4" : "Mono");
}

void SynthVoicePanel::setMonitor(bool on) {
    if (on == monitorOn) return;
    monitorOn = on;
    repaint(0, 0, 924, 44);
}

void SynthVoicePanel::refreshChipNotice() {
    repaint(0, 160, 900, 20);
}
}
