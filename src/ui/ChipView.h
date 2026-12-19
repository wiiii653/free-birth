#pragma once
#include "audio/Engine.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class ChipView final : public juce::Component {
public:
    explicit ChipView(Panel&);
    void paint(juce::Graphics&) override;
    void sync();
    void poll();
    void focusEditor() { levelSteps[0].grabKeyboardFocus(); }
private:
    Panel& panel;
    Engine& engine;
    std::array<juce::ComboBox, 4> levelSteps, rate;
    std::array<juce::Slider, 4> push, low, high, mix;
    std::array<juce::TextButton, 4> filter;
    juce::TextButton back{"Back"};
    void readTrack(int track, bool force);
};
}
