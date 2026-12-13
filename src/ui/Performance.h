#pragma once
#include "effects/Rack.h"
#include <deque>
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class Performance final : public juce::Component {
public:
    explicit Performance(Panel&);
    void paint(juce::Graphics&) override;
    void poll();
    void reset();
    void syncKnobs();
    void focusEditor() { swing.grabKeyboardFocus(); }
    void history(bool redo);
private:
    void sync();
    void choose(int);
    void setPoint(int, int);
    struct Edit { int lane; fx::Lane values; };
    Edit snapshot() const;
    void remember();
    Panel& panel;
    fx::Controls& effects;
    juce::Slider swing, seed;
    juce::TextButton bypass{"Bypass"}, clear{"Clear lane"}, undo{"Undo"}, redo{"Redo"};
    juce::ComboBox division;
    std::array<juce::Slider, fx::count> knobs;
    std::array<juce::TextButton, fx::count> lanes;
    std::array<juce::Slider, Clock::steps> points;
    std::array<juce::TextButton, Clock::steps> switches;
    int lane = fx::delay, position = -1;
    bool dragging = false, grouped = false;
    std::deque<Edit> past, future;
};
}
