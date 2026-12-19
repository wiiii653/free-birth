#pragma once
#include "UiStyle.h"
#include "sequencer/Pattern.h"
#include <functional>

namespace fb {
class FooterPanel final : public juce::Component {
public:
    struct Actions {
        std::function<bool()> isKit;
        std::function<Step()> getStep;
        std::function<void(Step)> editStep;
        std::function<void()> beginDrag, endDrag;
        std::function<void()> onSound, onSong, onEffects, onHelp;
    };
    explicit FooterPanel(Actions actions);
    void paint(juce::Graphics&) override;
    void resized() override;
    void syncTools();
    void setStatus(const juce::String& text, bool ready);
    void setHint(const juce::String& text);
    void setToolsVisible(bool visible);
    void setSoundActive(bool active);
    void setEffectsActive(bool active);
    void setSongOpen(bool open);
    void setSongEnabled(bool enabled);
    void focusSong() { ui::focus(showSong); }
private:
    void showLockMenu(int selector);
    void selectLock(int selector, int choice);
    void setCompactText(bool compact);
    void setToolTextBoxWidth(int width);
    ui::Style style;
    Actions actions;
    std::array<juce::Slider, 4> tools;
    std::array<juce::TextButton, 2> lockButtons;
    std::array<int, 2> synthLockChoice{0, 1}, drumLockChoice{0, 1};
    juce::TextButton soundButton{"Sound"}, showSong{"Song"}, showRack{"FX + Swing"};
    juce::TextButton help{"Help  F1"}, license{"License"};
    juce::String statusText, hintText;
    bool readyState = false;
    bool narrowLayout = false, shortLayout = false;
    int row1Y = 4, row2Y = 37;
    int compactSliderWidth = 52;
};
}
