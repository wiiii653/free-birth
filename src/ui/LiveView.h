#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class LiveView final : public ui::Group {
public:
    explicit LiveView(Panel&);
    void paint(juce::Graphics&) override;
    void poll();
    void finish();
    bool inTake() const { return recording; }
    void visibilityChanged() override;
    void focusEditor() { ui::focus(pads[0][0]); }
    bool shortcut(const juce::KeyPress&);
    void sync();
private:
    void launch(int, int);
    void move(int);
    void change(bool);
    void recordTake();
    int selected() const;
    Panel& panel;
    Engine& engine;
    std::array<std::array<ui::Button, 4>, 4> pads;
    std::array<std::array<int, 4>, 4> padAppearance;
    std::array<ui::Button, 4> names, holds;
    std::array<juce::ComboBox, 4> rates;
    juce::ComboBox grid;
    ui::Button record{"Record song"}, mode{"Pattern"}, protect{"Protect"}, mutate{"Mutate"}, undo{"Undo"};
    ui::Slider nudge, amount;
    std::array<ui::Button, 16> steps;
    ui::Button prev{"<"}, next{">"};
    juce::Label otherPages;
    bool recording = false;
    unsigned variation = 0;
    juce::Label report;
    juce::String status;
    int lastPos = -1;
};
}
