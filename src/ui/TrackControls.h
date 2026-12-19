#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include "sequencer/PatternEditor.h"
#include <functional>

namespace fb {
class TrackControls final : public juce::Component {
public:
    struct Actions {
        std::function<PatternEditor&()> activeEditor;
        std::function<void()> onLengthChanged, onEditorChanged;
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
    juce::TextButton& chip() { return chipButton; }
private:
    ui::Style style;
    Engine& engine;
    Actions actions;
    int currentTrack = 0, patternTop = 192;
    bool kitMode = false;
    juce::TextButton sampleButton{"Sampler   B"}, chipButton{"Chip"};
    juce::TextButton undo{"Undo"}, redo{"Redo"}, clear{"Clear"}, restore{"Starter"};
    juce::Slider length;
};
}
