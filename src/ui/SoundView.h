#pragma once
#include "audio/Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class SoundView final : public juce::Component {
public:
    explicit SoundView(Panel&);
    void paint(juce::Graphics&) override;
    void sync();
    void poll();
    void focusEditor() { voices[0].grabKeyboardFocus(); }
    static juce::StringArray presets();
private:
    Panel& panel;
    Engine& engine;
    std::array<juce::TextButton, 2> voices, waves;
    juce::TextButton bypass{"Bypass FX"}, undo{"Undo"}, redo{"Redo"};
    juce::ComboBox patches, mode, character;
    std::array<juce::Slider, acid::count - acid::sub> layer;
    std::array<juce::Slider, fx::bus::shape> bus;
    juce::Label reduction;
    float meter = 0;
};
}
