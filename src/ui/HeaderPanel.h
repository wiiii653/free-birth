#pragma once
#include "UiStyle.h"
#include "audio/Engine.h"
#include <array>
#include <functional>

namespace fb {
struct Project;
class HeaderPanel final : public ui::Group {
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
    juce::Component& anchor(int track) { return tabs[size_t(std::clamp(track, 0, 3))]; }
    void focusSidePanel() { ui::focus(sidePanel); }
    ui::Button& liveOpener() { return live; }
private:
    std::array<int, 3> sideState{-1, -1, -1};
    void applyButtonMode();
    void applyAudioState();
    ui::Style style;
    Engine& engine;
    std::function<void(int)> selectTrack;
    std::array<ui::Button, 4> tabs, mutes;
    ui::Button live{"Live"}, audio{"Audio"};
    ui::Button sidePanel{"Panels"}, help{"Help"}, license{"License"};
    bool compactMode = false, narrowMode = false, shortMode = false;
    bool audioReady = true;
    juce::String statusText;
    int compactBarX = 26, compactLogoTextX = -1, compactLogoTextW = 0;
};
}
