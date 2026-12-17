#pragma once
#include "transport/Clock.h"
#include "Bus.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>

namespace fb::fx {
enum Param { drive, bass, mid, treble, delay, feedback, reverb, decay, count };
struct Range {
    const char* name;
    int low, high, initial;
};
inline constexpr std::array<Range, count> ranges{{
    {"Drive", 0, 100, 0}, {"Low", -12, 12, 0}, {"Mid", -12, 12, 0}, {"High", -12, 12, 0},
    {"Delay", 0, 100, 0}, {"Feedback", 0, 85, 38}, {"Reverb", 0, 100, 0}, {"Decay", 0, 100, 55}
}};
inline constexpr int manual = -99;
using Lane = std::array<int, Clock::steps>;
struct Settings {
    Settings() {
        for (int i = 0; i < count; ++i) {
            values[i] = ranges[i].initial;
            lanes[i].fill(manual);
        }
    }
    bus::Patch sound = bus::defaults;
    std::array<int, count> values{};
    std::array<Lane, count> lanes{};
    int division = 3;
    bool bypass = false;
    bool operator==(const Settings&) const = default;
};

struct Controls {
    Controls() { apply(Settings{}); }
    bus::Controls sound;
    std::array<std::atomic<int>, count> values{};
    std::array<std::array<std::atomic<int>, Clock::steps>, count> lanes{};
    std::atomic<int> division{3}, bypass{0};
    Settings read() const noexcept;
    void apply(const Settings&) noexcept;
};

// Reserve for the largest supported device. Unwritten cells are masked by valid.
template <int channels, int size> struct History {
    using Frame = std::array<float, channels>;
    std::unique_ptr<Frame[]> data = std::make_unique_for_overwrite<Frame[]>(size);
    int write = 0, valid = 0;
    void reset() noexcept { write = valid = 0; }
    float tap(int index, int lag) const noexcept {
        if (lag > valid) return 0;
        const int pos = write - lag;
        return data[pos < 0 ? pos + size : pos][index];
    }
    void push(Frame frame) noexcept {
        data[write] = frame;
        if (++write == size) write = 0;
        if (valid < size) ++valid;
    }
};

inline float clean(float value) noexcept {
    return std::abs(value) < 1.e-20f ? 0.f : value;
}

class Delay {
public:
    void setInterval(float frames) noexcept { interval = frames; }
    void restart() noexcept { distance = interval; echoes.reset(); }
    Stereo process(Stereo input, float feedback, bool active) noexcept;
private:
    History<2, 1152002> echoes;
    float distance = 1, interval = 1;
};

class Reverb {
public:
    void prepare(int rate) noexcept;
    void reset() noexcept { room.reset(); damping = {}; }
    Stereo process(Stereo input, float decay, bool active) noexcept;
private:
    History<4, 38401> room;
    std::array<int, 4> taps{};
    std::array<float, 4> damping{};
};

class Rack {
public:
    void prepare(int sampleRate) noexcept;
    void block(const Controls&, int bpm, bool echo = false, bool space = false) noexcept;
    void edge(const Controls&, int step, bool first) noexcept;
    Stereo process(Stereo) noexcept;
    float reduction() const noexcept { return enabled ? processor.reduction() : 0.f; }
private:
    bus::Processor processor;
    bool echoHeld = false, spaceHeld = false;
    void update() noexcept;
    Delay delayEffect;
    Reverb reverbEffect;
    Stereo low{}, wide{};
    int rate = 48000;
    float lowCoeff = 0, highCoeff = 0, speed = 0;
    float wet = 1, enabled = 1;
    std::array<int, count> knobs{}, points{};
    std::array<float, count> current{}, target{};
};
}
