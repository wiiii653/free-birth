#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <functional>

namespace fb {
class PatternBankPanel final : public ui::Group {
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
    void syncWorkspace(bool kit, const juce::StringArray& synthPresets, bool pasteEnabled, int page,
                       int stepPage);
    void setPatternPage(int page, int selectedSlot);
    void syncPages(int stepPage, int steps);
    void setPasteEnabled(bool enabled) { paste.setEnabled(enabled); }
    void poll();
    const juce::String& statusText() const { return status; }
    juce::Component& anchor(int slot) { return bankButtons[size_t(std::max(slot, 0) % 4)]; }
private:
    ui::Style style;
    Engine& engine;
    Actions actions;
    int currentTrack = 0, patternPage = 0;
    juce::ComboBox patches;
    ui::Button prev{"<"}, next{">"}, copy{"Copy"}, paste{"Paste"}, twice{"Double"};
    juce::Label pageLabel;
    std::array<ui::Button, 4> bankButtons, pages;
    int statusSlot = -2;
    juce::String status;
    bool statusInSong = false;
};
}
