#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <array>
#include <functional>

namespace fb {
class SynthVoicePanel final : public juce::Component {
public:
    SynthVoicePanel(Engine& engine, std::function<void()> onRoll, std::function<void()> onTogglePoly);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track, bool kit);
    void sync();
    void syncPoly();
    void setMonitor(bool on);
    void refreshChipNotice();
private:
    ui::Style style;
    Engine& engine;
    std::function<void()> rollCallback, togglePoly;
    int currentTrack = 0;
    bool kitMode = false, monitorOn = false;
    juce::TextButton saw{"Saw"}, square{"Square"}, roll{"Piano roll   P"}, poly{"Mono"};
    std::array<juce::Slider, acid::square> knobs;
};
}
