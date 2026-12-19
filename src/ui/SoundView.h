#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class SoundView final : public ui::Group {
public:
    explicit SoundView(Panel&);
    void paint(juce::Graphics&) override;
    void sync();
    void poll();
    void focusEditor() { ui::focus(voices[0]); }
    static juce::StringArray presets();
private:
    Panel& panel;
    Engine& engine;
    std::array<ui::Button, 2> voices, waves;
    ui::Button bypass{"Bypass FX"}, undo{"Undo"}, redo{"Redo"};
    juce::ComboBox patches, mode, character;
    std::array<ui::Slider, acid::count - acid::sub> layer;
    std::array<ui::Slider, fx::bus::shape> bus;
    juce::Label reduction;
    float meter = 0;
};
}
