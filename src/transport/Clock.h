#pragma once
#include <cstdint>

namespace fb {
class Clock {
public:
    static constexpr int minBpm = 40, maxBpm = 300, steps = 16;
    void prepare(int sampleRate) noexcept;
    void setTempo(int bpm) noexcept;
    void play() noexcept { running = true; }
    void stop() noexcept;
    // Call once per frame. True marks the first sample of a new step.
    bool tick() noexcept;
    // After tick(), phase includes the increment for the next frame.
    bool pastGate(int percent) const noexcept {
        return (phase - tempo) * 100 >= threshold * percent;
    }
    int step() const noexcept { return index; }
    std::uint64_t frame() const noexcept { return position; }

private:
    std::uint64_t position = 0;
    int threshold = 48000 * 15, phase = 0, tempo = 120, index = 0;
    bool running = false;
};
}
