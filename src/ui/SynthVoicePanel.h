#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <array>
#include <functional>

namespace fb {
class SynthVoicePanel final : public ui::Group {
public:
    SynthVoicePanel(Engine& engine, std::function<void()> onRoll, std::function<void()> onTogglePoly);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track, bool kit);
    void sync();
    void syncPoly();
    void setMonitor(bool on);
    void refreshChipNotice();
    ui::Button& rollOpener() { return roll; }
private:
    ui::Style style;
    Engine& engine;
    std::function<void()> rollCallback, togglePoly;
    int currentTrack = 0;
    bool kitMode = false, monitorOn = false;
    ui::Button saw{"Saw"}, square{"Square"}, roll{"Piano roll   P"}, poly{"Mono"};
    std::array<ui::Slider, acid::square> knobs;
};
}
