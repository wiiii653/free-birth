#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <functional>

namespace fb {
struct Project;
class MixerPanel final : public juce::Component {
public:
    MixerPanel(Engine& engine, std::function<void(int, bool)> onMuteChanged);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track) { currentTrack = track; }
    void applyView();
    void refreshButton();
    void sync(const Project& project);
    void syncFromEngine();
    void poll();
    float peakValue(int track) const { return peaks[size_t(std::clamp(track, 0, 3))]; }
    void focusGain(int track) { ui::focus(channelGain[size_t(std::clamp(track, 0, 3))]); }
private:
    ui::Style style;
    Engine& engine;
    std::function<void(int, bool)> muteChanged;
    int currentTrack = 0;
    bool sendView = false;
    int buttonState = -1;
    std::array<float, 4> peaks{};
    std::array<unsigned, 4> litBars{};
    juce::TextButton mixerButton{"Mixer"};
    std::array<juce::TextButton, 4> channelMute, solo;
    std::array<juce::Slider, 4> channelGain, pan, sendDelay, sendReverb;
};
}
