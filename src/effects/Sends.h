#pragma once
#include "Rack.h"
#include <array>
#include <cstdint>

namespace fb::fx {
class Sends {
public:
    static constexpr int tracks = 4;
    void prepare(int sampleRate) noexcept;
    void block(const Controls&, const std::array<int, tracks>& delayLevels,
               const std::array<int, tracks>& reverbLevels, int bpm) noexcept;
    void edge(const Controls&, int step, bool first) noexcept;
    bool process(const std::array<Stereo, tracks>& post, Stereo& output) noexcept;
private:
    using Levels = std::array<float, tracks>;
    void update() noexcept;
    Delay delayEffect;
    Reverb reverbEffect;
    int rate = 48000;
    float speed = 0, interval = 1;
    int feedbackKnob = 38, decayKnob = 55;
    int feedbackPoint = manual, decayPoint = manual;
    float currentFeedback = 0, targetFeedback = 0;
    float currentDecay = 0, targetDecay = 0;
    Levels delayCurrent{}, delayTarget{}, reverbCurrent{}, reverbTarget{};
    bool delayActive = false, reverbActive = false;
    std::int64_t delayQuiet = 0, reverbQuiet = 0, quietLimit = 72000;
};
}
