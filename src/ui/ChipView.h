#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class ChipView final : public ui::Group {
public:
    explicit ChipView(Panel&);
    void paint(juce::Graphics&) override;
    void sync();
    void poll();
    void focusEditor() { ui::focus(levelSteps[0]); }
private:
    Panel& panel;
    Engine& engine;
    std::array<juce::ComboBox, 4> levelSteps, rate;
    std::array<ui::Slider, 4> push, low, high, mix;
    std::array<ui::Button, 4> filter;
    std::array<ui::Button, 2> chipOn, chipFilter;
    std::array<juce::ComboBox, 2> chipWave, chipClock, chipVolume, chipArp;
    std::array<ui::Slider, 2> chipFade, chipSpeed;
    ui::Button back{"Back"};
    void readTrack(int track, bool force);
    void readChip(int synth, bool force);
};
}
