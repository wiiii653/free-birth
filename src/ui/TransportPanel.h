#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <functional>

namespace fb {
struct Project;
class TransportPanel final : public juce::Component {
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
    void focusFirst();
private:
    ui::Style style;
    Engine& engine;
    std::function<void()> playCallback, stopCallback, keysCallback;
    std::function<void(bool)> monitorCallback;
    juce::TextButton play{"Play"}, stop{"Stop"}, monitor{"440 Hz"}, keys{"Keys   R"}, mute{"Mute"};
    juce::Slider tempo, gain;
    float meter = 0;
    unsigned meterBars = 0;
};
}
