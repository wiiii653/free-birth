#pragma once
#include "UiStyle.h"
#include "DrumGrid.h"
#include "audio/Engine.h"
#include <array>
#include <functional>
#include <memory>

namespace fb {
class DrumPanel final : public juce::Component {
public:
    DrumPanel(Engine& engine, std::function<void()> onChanged);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setTrack(int track);
    void reset();
    void poll();
    DrumGrid& grid(int kit) { return *grids[size_t(std::clamp(kit, 0, 1))]; }
    DrumGrid& activeGrid();
private:
    ui::Style style;
    Engine& engine;
    int currentTrack = 2;
    std::array<std::unique_ptr<DrumGrid>, 2> grids;
};
}
