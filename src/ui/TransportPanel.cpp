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

void TransportPanel::resized() {
    play.setBounds(18, 19, 106, 48);
    stop.setBounds(129, 19, 100, 48);
    monitor.setBounds(452, 13, 85, 29);
    keys.setBounds(452, 44, 85, 32);
    mute.setBounds(828, 24, 78, 38);
    tempo.setBounds(244, 23, 144, 40);
    gain.setBounds(560, 37, 250, 32);
}

void TransportPanel::paint(Graphics& g) {
    ui::box(g, {2, 2, 920, 82}, ui::surface, ui::rim);
    ui::label(g, "BPM", 392, 24, 48, 38, 14, ui::dim);
    const float db = Decibels::gainToDecibels(meter);
    for (int i = 0; i < 30; ++i) {
        g.setColour(db >= -65 + i * 2.1f ? ui::mint : ui::ink);
        g.fillRoundedRectangle(568 + i * 8.f, 21, 6, 9, 1);
    }
}

void TransportPanel::poll(bool ready) {
    play.setEnabled(ready && !engine.midiIn.external());
    tempo.setEnabled(!engine.midiIn.external());
    meter = ready ? jmax(engine.takePeak(), meter * 0.85f) : 0.f;
    if (meter < 0.00001f) meter = 0;
    const float db = Decibels::gainToDecibels(meter);
    unsigned mask = 0;
    for (int i = 0; i < 30; ++i)
        if (!(db < -65.f + i * 2.1f)) mask |= 1u << unsigned(i);
    const unsigned changed = mask ^ meterBars;
    if (changed != 0) {
        for (int i = 0; i < 30; ++i)
            if ((changed & (1u << unsigned(i))) != 0)
                repaint(568 + 8 * i, 20, 7, 11);
        meterBars = mask;
    }
}

void TransportPanel::sync(const Project& project) {
    mute.setToggleState(project.mute, dontSendNotification);
    gain.setValue(project.master, dontSendNotification);
    tempo.setValue(project.tempo, dontSendNotification);
    monitor.setToggleState(false, dontSendNotification);
    engine.monitor(false);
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
