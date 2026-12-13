#pragma once
#include "instruments/acid/Acid.h"
#include "instruments/drums/Drums.h"
#include <atomic>

namespace fb {
static_assert(std::atomic<unsigned>::is_always_lock_free);
static_assert(std::atomic<int>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);

class Engine {
public:
    static constexpr int defaultGain = -30, minGain = -60, maxGain = -12;
    static constexpr int defaultTempo = 120;
    Engine();
    void play() noexcept { command.fetch_or(1u); }
    void stop() noexcept;
    bool playing() const noexcept { return (command.load() & 1u) != 0; }
    void setTempo(int bpm) noexcept;
    void setGain(int db) noexcept;
    void mute(bool value) noexcept { muted.store(value); }
    struct Bass {
        Pattern pattern;
        acid::Controls synth;
    };
    struct Track {
        void setLength(int n) noexcept { length.store(std::clamp(n, 1, Clock::steps)); }
        int steps() const noexcept { return length.load(); }
        std::atomic<int> muted{0}, position{0};
    private:
        std::atomic<int> length{Clock::steps};
    };
    std::array<Bass, 2> bass;
    std::array<drums::Machine, 2> kits{drums::Machine(drums::Kit::round),
                                        drums::Machine(drums::Kit::punch)};
    std::array<Track, 4> tracks;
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
    std::array<acid::Voice, 2> voices;
    std::array<Step, 2> active{};
    std::array<int, 4> cursor{};
    std::array<float, 4> gains{};
    void resetTracks() noexcept;
    void advanceTracks() noexcept;
    std::atomic<int> testTone{0};
    int rate = 48000;
    float blend = 0, lastSample = 0, restartTail = 0;
    int tailFrames = 0;
    double phase = 0, increment = 0;
    int rampLength = 1, remaining = 0;
    float amplitude = 0, target = 0, delta = 0;
};
}
