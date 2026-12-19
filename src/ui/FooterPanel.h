#pragma once
#include "UiStyle.h"
#include "sequencer/Pattern.h"
#include <functional>

namespace fb {
class FooterPanel final : public ui::Group {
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
    ui::Button& soundOpener() { return soundButton; }
    ui::Button& songOpener() { return showSong; }
    ui::Button& effectsOpener() { return showRack; }
private:
    void showLockMenu(int selector);
    void selectLock(int selector, int choice);
    void setCompactText(bool compact);
    void setToolTextBoxWidth(int width);
    ui::Style style;
    Actions actions;
    std::array<ui::Slider, 4> tools;
    std::array<ui::Button, 2> lockButtons;
    std::array<int, 2> synthLockChoice{0, 1}, drumLockChoice{0, 1};
    ui::Button soundButton{"Sound"}, showSong{"Song"}, showRack{"FX + Swing"};
    ui::Button help{"Help  F1"}, license{"License"};
    juce::String statusText, hintText;
    bool readyState = false;
    bool narrowLayout = false, shortLayout = false;
    int row1Y = 4, row2Y = 37;
    int compactSliderWidth = 52;
};
}
