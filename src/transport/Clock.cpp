#include "Clock.h"
#include <algorithm>

namespace fb {
void Clock::prepare(int rate) noexcept {
    unit = 15 * std::clamp(rate, 8000, 768000);
    stop();
}

void Clock::setTempo(int bpm) noexcept {
    increment = 50 * std::clamp(bpm, minBpm, maxBpm);
}

void Clock::setSwing(int percent) noexcept {
    swing = std::clamp(percent, 50, 75);
}

void Clock::stop() noexcept {
    running = false;
    position = 0;
    phase = index = nextSlice = 0;
    onset = -1;
}

bool Clock::tick(int externalUnits) noexcept {
    onset = -1;
    if (!running) return false;
    if (externalUnits >= 0) increment = externalUnits;
    const bool edge = position == 0 || phase >= duration;
    if (edge) {
        if (position != 0) {
            phase -= duration;
            index = (index + 1) % steps;
        }
        if (index % 2 == 0) pair = swing;
        duration = unit * (index % 2 == 0 ? pair : 100 - pair);
        nextSlice = 0;
    }
    constexpr int offsets[]{0, 3, 4, 6, 8, 9};
    if (nextSlice < 6 && phase * 12 >= duration * offsets[nextSlice])
        onset = offsets[nextSlice++];
    phase += increment;
    ++position;
    return edge;
}
}
