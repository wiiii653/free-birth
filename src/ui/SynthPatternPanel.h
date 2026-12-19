#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include "sequencer/PatternEditor.h"
#include <functional>

namespace fb {
class SynthPatternPanel final : public ui::Group {
public:
    SynthPatternPanel(Engine& engine, std::function<PatternEditor&()> activeEditor,
                      std::function<void(int)> onSelectStep, std::function<void()> onEdited);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track, bool kit);
    void setSelected(int index);
    void poll();
    juce::Component& anchor() { return columns[size_t(selected % Clock::steps)].pitch; }
    bool keyPressed(const juce::KeyPress&) override;
private:
    int focusedRow() const;
    struct Column { ui::Button pitch, on, accent, slide; };
    ui::Style style;
    Engine& engine;
    std::function<PatternEditor&()> editor;
    std::function<void(int)> selectStep;
    std::function<void()> edited;
    int currentTrack = 0, selected = 0;
    bool kitMode = false;
    int lastPlaying = -1, lastStep = -1, lastLength = -1, lastDivision = -1;
    std::array<Column, Clock::steps> columns;
    ui::Slider note, velocity, gate;
};
}
