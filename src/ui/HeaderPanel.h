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
                std::function<void()> onLive, std::function<void()> onAudioSetup);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track);
    void setLiveActive(bool active);
    void setMuted(int track, bool muted);
    void syncMutes(const Project& project);
    void syncMutesFromEngine(const Engine& engine);
    void setStatus(const juce::String& status);
private:
    ui::Style style;
    Engine& engine;
    std::function<void(int)> selectTrack;
    std::array<juce::TextButton, 4> tabs, mutes;
    juce::TextButton live{"Live"}, audio{"Audio"};
};
}
