#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <functional>

namespace fb {
struct Project;
class TransportPanel final : public ui::Group {
public:
    TransportPanel(Engine& engine, std::function<void()> onPlay, std::function<void()> onStop,
                   std::function<void()> onKeys, std::function<void(bool)> onMonitor);
    void paint(juce::Graphics&) override;
    void resized() override;
    void poll(bool ready);
    void sync(const Project& project);
    void syncFromEngine();
    void setMonitor(bool on);
    void setMonitorEnabled(bool enabled);
    void setKeysActive(bool active);
    void resetMeter() { meter = 0; }
    float meterValue() const { return meter; }
    bool monitorOn() const { return monitor.getToggleState(); }
    void triggerMute() {
        mute.setToggleState(!mute.getToggleState(), juce::dontSendNotification);
        if (mute.onClick) mute.onClick();
        if (mute.onStateChange) mute.onStateChange();
    }
    juce::Component& anchor();
    ui::Button& keysOpener() { return keys; }
private:
    void setCompactText(bool compact);
    ui::Style style;
    Engine& engine;
    std::function<void()> playCallback, stopCallback, keysCallback;
    std::function<void(bool)> monitorCallback;
    ui::Button play{"Play"}, stop{"Stop"}, monitor{"440 Hz"}, keys{"Keys   R"}, mute{"Mute"};
    ui::Slider tempo, gain;
    float meter = 0;
    unsigned meterBars = 0;
    bool compact = false, narrow = false;
    int boxX = 2, boxY = 2, boxW = 920, boxH = 82;
    int bpmX = 392, bpmY = 24, bpmW = 48, bpmH = 38;
    float bpmSize = 14.f;
    int meterX = 568, meterY = 21, meterW = 240, meterH = 9;
    int meterCount = 30;
    float meterPitch = 8.f, meterBarW = 6.f, meterStepDb = 2.1f;
};
}
