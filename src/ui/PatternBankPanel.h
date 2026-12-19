#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <functional>

namespace fb {
class PatternBankPanel final : public juce::Component {
public:
    struct Actions {
        std::function<void(int)> onBank;
        std::function<void(int)> onPage;
        std::function<void(int)> onTurnPage;
        std::function<void()> onCopy, onPaste, onDouble, onPreset;
    };
    PatternBankPanel(Engine& engine, Actions actions);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track) { currentTrack = track; }
    void syncWorkspace(bool kit, const juce::StringArray& synthPresets, bool pasteEnabled, int page);
    void setPatternPage(int page, int selectedSlot);
    void syncPages(int page, int steps);
    void setPasteEnabled(bool enabled) { paste.setEnabled(enabled); }
    void poll();
    void focusSlot(int slot) { ui::focus(bankButtons[size_t(std::clamp(slot, 0, 3))]); }
private:
    ui::Style style;
    Engine& engine;
    Actions actions;
    int currentTrack = 0, patternPage = 0;
    juce::ComboBox patches;
    juce::TextButton prev{"<"}, next{">"}, copy{"Copy"}, paste{"Paste"}, twice{"Double"};
    juce::Label pageLabel;
    std::array<juce::TextButton, 4> bankButtons, pages;
    int lastSounding = -2;
    bool lastPlaying = false;
    int lastSelected = -1;
    int lastPage = -1;
    int lastTrack = -1;
};
}
