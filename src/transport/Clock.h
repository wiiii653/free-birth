#pragma once
#include <cstdint>

namespace fb {
class Clock {
public:
    static constexpr int minBpm = 40, maxBpm = 300, steps = 16;
    void prepare(int sampleRate) noexcept;
    void setTempo(int bpm) noexcept;
    void setSwing(int percent) noexcept;
    void play() noexcept { running = true; }
    void stop() noexcept;
    // Call once per frame. True marks the first sample of a new step.
    bool tick(int externalUnits = -1) noexcept;
    // After tick(), phase includes the increment for the next frame.
    bool pastGate(int percent, int repeat = 0, int count = 1) const noexcept {
        return (phase - increment) * count * 100 >= duration * (100 * repeat + percent);
    }
    // 28,800 ticks per swung sixteenth divides every local rate, nudge and ratchet.
    static constexpr int ticks = 28800;
    int offset() const noexcept { return int((phase - increment) * ticks / duration); }
    int slice() const noexcept { return onset; } // -1 or a twelfth of this step
    int step() const noexcept { return index; }
    std::uint64_t frame() const noexcept { return position; }

private:
    std::uint64_t position = 0;
    std::int64_t unit = 48000 * 15, duration = unit * 50, phase = 0;
    int increment = 120 * 50, index = 0, swing = 50, pair = 50;
    int onset = -1, nextSlice = 0;
    bool running = false;
};
}
