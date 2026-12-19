#include "TransportPanel.h"
#include "project/Project.h"

namespace fb {
using namespace juce;

TransportPanel::TransportPanel(Engine& e, std::function<void()> onPlay, std::function<void()> onStop,
                               std::function<void()> onKeys, std::function<void(bool)> onMonitor)
    : engine(e), playCallback(std::move(onPlay)), stopCallback(std::move(onStop)),
      keysCallback(std::move(onKeys)), monitorCallback(std::move(onMonitor)) {
    setComponentID("Transport");
    setTitle("Transport");
    ui::addButton(style, *this, play, {}, ui::mint, ui::mint);
    ui::addButton(style, *this, stop, {}, ui::mint);
    ui::addButton(style, *this, monitor, {}, ui::amber);
    ui::addButton(style, *this, keys, {}, ui::mint);
    keys.setColour(TextButton::buttonColourId, Colour{0xff246457});
    keys.setTitle("Keys");
    keys.setToggleable(true);
    monitor.setTitle("440 Hz monitor tone");
    mute.setTitle("Master mute");
    int order = 0;
    for (Component* control : std::array<Component*, 7>{&play, &stop, &tempo, &gain, &monitor, &keys, &mute})
        control->setExplicitFocusOrder(++order);
    keys.setTooltip("Play notes and record patterns (R)");
    keys.onClick = [this] { if (keysCallback) keysCallback(); };
    ui::addButton(style, *this, mute, {}, ui::amber);
    mute.setClickingTogglesState(true);
    monitor.setClickingTogglesState(true);
    play.onClick = [this] { if (playCallback) playCallback(); };
    stop.onClick = [this] { if (stopCallback) stopCallback(); };
    mute.onClick = [this] { engine.mute(mute.getToggleState()); };
    monitor.onClick = [this] {
        const bool on = monitor.getToggleState();
        engine.monitor(on);
        if (monitorCallback) monitorCallback(on);
        repaint();
    };
    ui::addSlider(style, *this, tempo, {}, "Tempo", Clock::minBpm, Clock::maxBpm,
                  Engine::defaultTempo, "");
    tempo.onValueChange = [this] { engine.setTempo(roundToInt(tempo.getValue())); };
    ui::addSlider(style, *this, gain, {}, "Master gain", Engine::minGain, Engine::maxGain,
                  Engine::defaultGain, " dB");
    gain.onValueChange = [this] { engine.setGain(roundToInt(gain.getValue())); };
    play.setTooltip("Start playback. Space toggles transport.");
    stop.setTooltip("Stop and rewind to step 01.");
    mute.setTooltip("Silence the output without stopping the clock (M).");
    monitor.setTooltip("Replace the mix with a 440 Hz reference tone. Press again to return.");
}

void TransportPanel::setCompactText(bool compactText) {
    for (auto* b : {&play, &stop, &monitor, &keys, &mute}) {
        b->getProperties().set("compactText", compactText);
        b->repaint();
    }
}

void TransportPanel::resized() {
    compact = getHeight() < 70;
    narrow = getWidth() < 700;
    boxX = 2;
    boxY = 2;
    boxW = getWidth() - 4;
    boxH = getHeight() - 4;
    if (!compact && !narrow) {
        play.setBounds(18, 19, 106, 48);
        stop.setBounds(129, 19, 100, 48);
        monitor.setBounds(452, 13, 85, 29);
        keys.setBounds(452, 44, 85, 32);
        mute.setBounds(828, 24, 78, 38);
        tempo.setBounds(244, 23, 144, 40);
        gain.setBounds(560, 37, 250, 32);
        bpmX = 392; bpmY = 24; bpmW = 48; bpmH = 38; bpmSize = 14.f;
        meterX = 568; meterY = 21; meterW = 240; meterH = 9;
        meterCount = 30; meterPitch = 8.f; meterBarW = 6.f; meterStepDb = 2.1f;
        setCompactText(false);
    } else if (!compact && narrow) {
        play.setBounds(12, 8, 76, 32);
        stop.setBounds(92, 8, 76, 32);
        tempo.setBounds(174, 8, 132, 32);
        gain.setBounds(174, 47, 240, 30);
        monitor.setBounds(422, 47, 64, 30);
        keys.setBounds(492, 47, 64, 30);
        mute.setBounds(562, 47, 54, 30);
        bpmX = 306; bpmY = 8; bpmW = 38; bpmH = 32; bpmSize = 14.f;
        meterX = 344; meterY = 18; meterW = 207; meterH = 9;
        meterCount = 30; meterPitch = 7.f; meterBarW = 4.f; meterStepDb = 2.1f;
        setCompactText(true);
    } else if (compact && !narrow) {
        play.setBounds(14, 6, 76, 32);
        stop.setBounds(94, 6, 76, 32);
        tempo.setBounds(176, 5, 130, 32);
        gain.setBounds(498, 5, 190, 32);
        monitor.setBounds(696, 6, 68, 30);
        keys.setBounds(768, 6, 70, 30);
        mute.setBounds(842, 6, 68, 30);
        bpmX = 310; bpmY = 5; bpmW = 32; bpmH = 32; bpmSize = 14.f;
        meterX = 344; meterY = 18; meterW = 148; meterH = 9;
        meterCount = 30; meterPitch = 5.f; meterBarW = 3.f; meterStepDb = 2.1f;
        setCompactText(false);
    } else {
        play.setBounds(14, 6, 56, 32);
        stop.setBounds(74, 6, 56, 32);
        tempo.setBounds(134, 5, 90, 32);
        gain.setBounds(328, 5, 116, 32);
        monitor.setBounds(446, 6, 46, 30);
        keys.setBounds(495, 6, 58, 30);
        mute.setBounds(556, 6, 42, 30);
        bpmX = 226; bpmY = 5; bpmW = 28; bpmH = 32; bpmSize = 12.f;
        meterX = 256; meterY = 18; meterW = 68; meterH = 9;
        meterCount = 20; meterPitch = 3.3f; meterBarW = 2.4f; meterStepDb = 63.f / 19.f;
        setCompactText(true);
    }
}

void TransportPanel::paint(Graphics& g) {
    ui::box(g, {float(boxX), float(boxY), float(boxW), float(boxH)}, ui::surface, ui::rim);
    ui::label(g, "BPM", bpmX, bpmY, bpmW, bpmH, bpmSize, ui::dim);
    const float db = Decibels::gainToDecibels(meter);
    for (int i = 0; i < meterCount; ++i) {
        g.setColour(db >= -65.f + i * meterStepDb ? ui::mint : ui::ink);
        g.fillRoundedRectangle(float(meterX) + i * meterPitch, float(meterY),
                               meterBarW, float(meterH), 1);
    }
}

void TransportPanel::poll(bool ready) {
    play.setEnabled(ready && !engine.midiIn.external());
    tempo.setEnabled(!engine.midiIn.external());
    meter = ready ? jmax(engine.takePeak(), meter * 0.85f) : 0.f;
    if (meter < 0.00001f) meter = 0;
    const float db = Decibels::gainToDecibels(meter);
    unsigned mask = 0;
    for (int i = 0; i < meterCount; ++i)
        if (!(db < -65.f + i * meterStepDb)) mask |= 1u << unsigned(i);
    const unsigned changed = mask ^ meterBars;
    if (changed != 0) {
        for (int i = 0; i < meterCount; ++i)
            if ((changed & (1u << unsigned(i))) != 0)
                repaint(roundToInt(meterX + i * meterPitch) - 1, meterY - 1,
                        roundToInt(meterBarW) + 2, meterH + 2);
        meterBars = mask;
    }
}

void TransportPanel::sync(const Project& project) {
    mute.setToggleState(project.mute, dontSendNotification);
    gain.setValue(project.master, dontSendNotification);
    tempo.setValue(project.tempo, dontSendNotification);
    setMonitor(false);
}

void TransportPanel::syncFromEngine() {
    gain.setValue(engine.gainDb(), dontSendNotification);
    tempo.setValue(engine.bpm(), dontSendNotification);
}

void TransportPanel::setMonitor(bool on) {
    monitor.setToggleState(on, dontSendNotification);
    engine.monitor(on);
    if (monitorCallback) monitorCallback(on);
    repaint();
}

void TransportPanel::setMonitorEnabled(bool enabled) { monitor.setEnabled(enabled); }

void TransportPanel::setKeysActive(bool active) {
    keys.setToggleState(active, dontSendNotification);
    keys.setButtonText(active ? "Back" : "Keys   R");
}

void TransportPanel::focusFirst() {
    if (tempo.isEnabled()) ui::focus(tempo);
    else ui::focus(stop);
}
}
