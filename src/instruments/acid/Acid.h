#pragma once
#include "sequencer/Pattern.h"
#include <cmath>

namespace fb::acid {
enum Param { cutoff, resonance, depth, decay, accent, slideTime, tune, drive, level, square, count };
struct Range {
    const char* name;
    int low, high, initial;
    const char* unit;
};
inline constexpr std::array<Range, count> ranges{{
    {"Cutoff", 40, 10000, 380, " Hz"}, {"Resonance", 0, 100, 72, "%"},
    {"Env mod", 0, 100, 62, "%"}, {"Decay", 20, 1200, 185, " ms"},
    {"Accent", 0, 100, 65, "%"}, {"Slide", 5, 400, 75, " ms"},
    {"Tune", -100, 100, 0, " ct"}, {"Drive", 0, 100, 30, "%"},
    {"Level", 0, 100, 85, "%"}, {"Square", 0, 1, 0, ""}
}};
using Patch = std::array<double, count>;

class Controls {
public:
    Controls() noexcept {
        for (int i = 0; i < count; ++i)
            values[i].store(ranges[i].initial);
    }
    void set(Param p, int value) noexcept {
        if (p < count)
            values[p].store(std::clamp(value, ranges[p].low, ranges[p].high), std::memory_order_relaxed);
    }
    Patch read() const noexcept {
        Patch patch;
        for (int i = 0; i < count; ++i)
            patch[i] = values[i].load(std::memory_order_relaxed);
        return patch;
    }
private:
    std::array<std::atomic<int>, count> values{};
};

class Oscillator {
public:
    double next(double increment, double squareMix) noexcept;
    void advance(double dt) noexcept {
        phase += dt;
        if (phase >= 1)
            phase -= 1;
    }
private:
    double phase = 0;
};

class LowPass {
public:
    double process(double input, double normalisedCutoff, double damping) noexcept;
private:
    double ic1 = 0, ic2 = 0;
};

class Voice {
public:
    void prepare(int sampleRate, const Patch&) noexcept;
    void reset(const Patch&) noexcept;
    void setPatch(const Patch& patch) noexcept { target = patch; }
    void trigger(Step step) noexcept;
    void release() noexcept { gated = tie = accented = false; }
    float next() noexcept;
    double pitch() const noexcept { return note; }
    double envelope() const noexcept { return env; }

private:
    Oscillator osc;
    LowPass filter;
    Patch target{}, params{};
    double rate = 48000, smooth = 0, attack = 0, fall = 0;
    double lastIncrement = 0;
    double note = 36, destination = 36, noteDelta = 0;
    double amp = 0, env = 0, velocity = 0, emphasis = 0;
    int glide = 0;
    bool gated = false, tie = false, accented = false;
};
}
