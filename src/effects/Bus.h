#pragma once
#include <array>
#include <atomic>
#include <memory>

namespace fb::fx {
using Stereo = std::array<float, 2>;

namespace bus {
enum Param { gain, tone, dirt, rate, depth, chorus, threshold, ratio, attack, release, makeup, mix, shape, count };
struct Spec {
    const char* name;
    int low, high, initial;
    const char* unit;
};
inline constexpr std::array<Spec, count> specs{{
    {"Dirt gain", 0, 30, 9, " dB"}, {"Dirt tone", 0, 100, 65, "%"}, {"Dirt mix", 0, 100, 0, "%"},
    {"Chorus Hz", 1, 50, 6, " Hz"}, {"Chorus depth", 0, 100, 45, "%"}, {"Chorus mix", 0, 100, 0, "%"},
    {"Threshold", -48, 0, -18, " dB"}, {"Ratio", 1, 20, 4, ":1"}, {"Attack", 1, 100, 10, " ms"},
    {"Release", 10, 800, 140, " ms"}, {"Makeup", 0, 12, 0, " dB"}, {"Comp mix", 0, 100, 0, "%"},
    {"Curve", 0, 2, 0, ""}
}};
using Patch = std::array<int, count>;
inline constexpr Patch defaults = [] {
    Patch p{};
    for (int i = 0; i < count; ++i) p[i] = specs[i].initial;
    return p;
}();

class Controls {
    std::array<std::atomic<int>, count> values{};
public:
    Controls() noexcept { apply(defaults); }
    void set(Param, int) noexcept;
    void apply(const Patch&) noexcept;
    Patch read() const noexcept;
};

class Processor {
public:
    void prepare(int sampleRate) noexcept;
    void block(const Patch&) noexcept;
    void restart() noexcept;
    Stereo colour(Stereo) noexcept;
    Stereo compress(Stereo) noexcept;
    float reduction() const noexcept { return gainDb; }
private:
    // The chorus spans 5 to 19 ms at rates up to 768 kHz.
    static constexpr int size = 16384;
    std::unique_ptr<Stereo[]> line = std::make_unique_for_overwrite<Stereo[]>(size);
    int write = 0, valid = 0;
    float hz = 48000, smoothing = 0, gainDb = 0;
    double phase = 0;
    Stereo low{}, previous{};
    std::array<float, count> current{}, target{};
};
}
}
