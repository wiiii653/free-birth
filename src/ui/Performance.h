#pragma once
#include "UiStyle.h"
#include "effects/Rack.h"
#include <deque>
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class Performance final : public ui::Group {
public:
    explicit Performance(Panel&);
    void paint(juce::Graphics&) override;
    void poll();
    void reset();
    void syncKnobs();
    juce::Component& anchor() { return lanes[size_t(lane)]; }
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
    ui::Slider swing, seed;
    ui::Button bypass{"Bypass"}, clear{"Clear lane"}, undo{"Undo"}, redo{"Redo"};
    juce::ComboBox division;
    std::array<ui::Slider, fx::count> knobs;
    std::array<ui::Button, fx::count> lanes;
    std::array<ui::Slider, Clock::steps> points;
    std::array<ui::Button, Clock::steps> switches;
    int lane = fx::delay, position = -1;
    bool dragging = false, grouped = false;
    std::deque<Edit> past, future;
};
}
