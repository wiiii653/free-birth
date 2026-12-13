#pragma once
#include "instruments/acid/Acid.h"
#include <atomic>

namespace fb {
static_assert(std::atomic<unsigned>::is_always_lock_free);
static_assert(std::atomic<int>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);

class Engine {
public:
    static constexpr int defaultGain = -30, minGain = -60, maxGain = -12;
    static constexpr int defaultTempo = 120;
    Engine() noexcept { setGain(defaultGain); }
    void play() noexcept { command.fetch_or(1u); }
    void stop() noexcept;
    bool playing() const noexcept { return (command.load() & 1u) != 0; }
    void setTempo(int bpm) noexcept;
    void setGain(int db) noexcept;
    void mute(bool value) noexcept { muted.store(value); }
    Pattern pattern;
    acid::Controls synth;
    void monitor(bool value) noexcept { testTone.store(value); }
    int step() const noexcept { return currentStep.load(); }
    float takePeak() noexcept { return heldPeak.exchange(0); }

    // Only while the device is suspended.
    void prepare(int sampleRate) noexcept;
    void render(float* const* outputs, int channels, int frames) noexcept;

private:
    std::atomic<unsigned> command{0};
    std::atomic<int> tempo{defaultTempo}, muted{0}, currentStep{0};
    std::atomic<float> level{0}, heldPeak{0};
    unsigned generation = 0;
    Clock clock;
    acid::Voice voice;
    Step active;
    std::atomic<int> testTone{0};
    int rate = 48000;
    float blend = 0, lastSample = 0, restartTail = 0;
    int tailFrames = 0;
    double phase = 0, increment = 0;
    int rampLength = 1, remaining = 0;
    float amplitude = 0, target = 0, delta = 0;
};
}
