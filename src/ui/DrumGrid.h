#pragma once
#include "instruments/drums/Drums.h"
#include "UiStyle.h"
#include "sequencer/PatternEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <memory>

namespace fb {
class DrumGrid final : public juce::Component {
public:
    explicit DrumGrid(drums::Machine&, int track = 2);
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    const char* rowName() const { return kit.sound(row).name; }
    int selectedRow() const { return row; }
    void selectRow(int i) { select(i, step); }
    int selectedStep() const { return step; }
    Step selectedHit() const { return kit.lanes[row].pattern.get(step); }
    void setPosition(int position, int length);
    void moveStep(int offset);
    void moveRow(int delta) { select((row + delta + kit.size()) % kit.size(), step); }
    juce::Component& anchor() { return hitCursor; }
    void focusHit() { ui::focus(hitCursor); }
    int page() const { return step / Clock::steps; }
    void setPage(int p) { select(row, p * Clock::steps + step % Clock::steps); }
    PatternEditor& lane(int i) { return *history[i]; }
    void reset();
    void toggle(bool accent);
    void refresh();
    PatternEditor& editor() { return *history[row]; }
    std::function<void()> changed;
private:
    struct HitCursor final : ui::CursorSurface {
        explicit HitCursor(DrumGrid& owner) : grid(owner) {}
        bool keyPressed(const juce::KeyPress&) override;
        juce::String cursorValue() const override;
        DrumGrid& grid;
    };
    void select(int lane, int column);
    void updateTone();
    drums::Machine& kit;
    const juce::String kitName;
    HitCursor hitCursor{*this};
    std::array<std::unique_ptr<PatternEditor>, drums::rows> history;
    std::array<ui::Button, drums::rows> names;
    std::array<std::array<ui::Button, Clock::steps>, drums::rows> cells;
    ui::Slider pitch, decay, level, velocity, trim;
    ui::Button reverse{"Reverse"}, accent{"Accent"};
    int row = 0, step = 0, cursor = -1, length = Clock::steps;
};
}
