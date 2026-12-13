#include "Clock.h"
#include <algorithm>

namespace fb {
void Clock::prepare(int rate) noexcept {
    threshold = 15 * std::clamp(rate, 8000, 768000);
    stop();
}

void Clock::setTempo(int bpm) noexcept {
    tempo = std::clamp(bpm, minBpm, maxBpm);
}

void Clock::stop() noexcept {
    running = false;
    position = 0;
    phase = index = 0;
}

bool Clock::tick() noexcept {
    if (!running)
        return false;
    bool edge = position == 0;
    if (phase >= threshold) {
        phase -= threshold;
        index = (index + 1) % steps;
        edge = true;
    }
    phase += tempo;
    ++position;
    return edge;
}
}
