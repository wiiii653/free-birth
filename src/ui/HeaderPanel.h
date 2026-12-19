#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <array>
#include <functional>

namespace fb {
struct Project;
class HeaderPanel final : public juce::Component {
public:
    HeaderPanel(Engine& engine, std::function<void(int)> onSelectTrack,
                std::function<void()> onLive, std::function<void()> onAudioSetup,
                std::function<void()> onSidePanel = {}, std::function<void()> onHelp = {},
                std::function<void()> onLicense = {});
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track);
    void setLiveActive(bool active);
    void setMuted(int track, bool muted);
    void syncMutes(const Project& project);
    void syncMutesFromEngine(const Engine& engine);
    void setStatus(const juce::String& status, bool ready = true);
    void setMode(bool compact, bool narrow, bool shortMode);
    void setSidePanelState(bool open, bool dirty, bool exporting, int progress);
    bool sidePanelVisible() const { return sidePanel.isVisible(); }
    void focusSidePanel() { ui::focus(sidePanel); }
private:
    void applyButtonMode();
    void applyAudioState();
    ui::Style style;
    Engine& engine;
    std::function<void(int)> selectTrack;
    std::array<juce::TextButton, 4> tabs, mutes;
    juce::TextButton live{"Live"}, audio{"Audio"};
    juce::TextButton sidePanel{"Panels"}, help{"Help"}, license{"License"};
    bool compactMode = false, narrowMode = false, shortMode = false;
    bool audioReady = true;
    juce::String statusText;
    int compactBarX = 26, compactLogoTextX = -1, compactLogoTextW = 0;
};
}
