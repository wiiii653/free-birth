#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include "sequencer/PatternEditor.h"
#include <functional>

namespace fb {
class TrackControls final : public ui::Group {
public:
    struct Actions {
        std::function<PatternEditor&()> activeEditor;
        std::function<void()> onLengthChanged, onEditorChanged;
        std::function<void(bool)> onHistory;
        std::function<void()> onSample, onChip;
    };
    TrackControls(Engine& engine, Actions actions);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track, bool kit);
    void updateHistory();
    void setLengthValue(int value);
    void setChipActive(bool active);
    // Top of the synth pattern part, measured from the top of this component.
    void setPatternTop(int top);
    void floatChipAbove(juce::Component& parent, int x, int y);
    void dockChip();
    ui::Button& chip() { return chipButton; }
    ui::Button& sampleOpener() { return sampleButton; }
private:
    ui::Style style;
    Engine& engine;
    Actions actions;
    int currentTrack = 0, patternTop = 192;
    bool kitMode = false;
    ui::Button sampleButton{"Sampler   B"}, chipButton{"Chip"};
    ui::Button undo{"Undo"}, redo{"Redo"}, clear{"Clear"}, restore{"Starter"};
    ui::Slider length;
};
}
