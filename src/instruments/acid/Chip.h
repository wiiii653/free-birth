#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace fb::chip {
enum Param { on, wave, clock, volume, fade, arp, speed, filter, count };
struct Range {
    const char* name;
    int low, high, initial;
    const char* unit;
};
inline constexpr std::array<Range, count> ranges{{
    {"On", 0, 1, 0, ""}, {"Wave", 0, 7, 0, ""}, {"Clock", 0, 1, 0, ""},
    {"Volume", 0, 1, 1, ""}, {"Fade", 0, 100, 0, "%"}, {"Arp", 0, 6, 0, ""},
    {"Speed", 1, 6, 1, " frames"}, {"Filter", 0, 1, 0, ""}
}};

struct Settings {
    std::array<int, count> values{{0, 0, 0, 1, 0, 0, 1, 0}};
    bool operator==(const Settings&) const = default;
};

class Controls {
public:
    Controls() noexcept {
        for (int i = 0; i < count; ++i)
            values[i].store(ranges[i].initial, std::memory_order_relaxed);
    }
    void set(Param p, int value) noexcept {
        if (unsigned(p) < count)
            values[p].store(std::clamp(value, ranges[p].low, ranges[p].high), std::memory_order_relaxed);
    }
    Settings read() const noexcept {
        Settings settings;
        for (int i = 0; i < count; ++i)
            settings.values[i] = values[i].load(std::memory_order_relaxed);
        return settings;
    }
    void apply(const Settings& settings) noexcept {
        for (int i = 0; i < count; ++i)
            set(Param(i), settings.values[i]);
    }
private:
    std::array<std::atomic<int>, count> values{};
};

inline constexpr int volumeLevels = 15;
inline constexpr int maxEventsPerFrame = 64;

// One 20 ms frame, rounded to the nearest whole device frame.
inline int frameFrames(int rate) noexcept {
    return std::max(1, (std::clamp(rate, 8000, 768000) + 25) / 50);
}

// Stepped volume magnitudes: 15 levels 3 dB apart, from 0 dB down to -42 dB.
inline double volumeGain(int level) noexcept {
    return std::pow(10.0, -3.0 * std::clamp(level, 0, volumeLevels - 1) / 20.0);
}

// Snap a positive gain to zero or one of the 15 levels. Adjacent levels use
// their geometric mean as the threshold; zero starts below half the bottom level.
inline double snapVolume(double value) noexcept {
    if (!(value > 0.0)) return 0.0;
    value = std::min(value, 1.0);
    if (value < 0.5 * volumeGain(volumeLevels - 1)) return 0.0;
    for (int k = 0; k + 1 < volumeLevels; ++k) {
        const double threshold = std::sqrt(volumeGain(k) * volumeGain(k + 1));
        if (value >= threshold) return volumeGain(k);
    }
    return volumeGain(volumeLevels - 1);
}

// Buzz ramp levels: 0 dB down in 1.5 dB steps for 31 nonzero steps, then zero.
inline double buzzGain(int step) noexcept {
    return step >= 31 ? 0.0 : std::pow(10.0, -1.5 * std::clamp(step, 0, 31) / 20.0);
}

// Mean of the 32 ramp levels. The ramps sound around it, so they carry no DC.
inline constexpr double buzzMean = 0.1960982819454238;
inline double buzzLevel(int step) noexcept { return buzzGain(step) - buzzMean; }

// Maximal-length Fibonacci shift register, tapped at bit 3:
// x^4 + x^3 + 1 (15 steps), x^5 + x^3 + 1 (31 steps) and
// x^17 + x^3 + 1 (131071 steps). Seed all ones; the all-zero state is unreachable.
class ShiftRegister {
public:
    void reset(int width) noexcept {
        bits = std::clamp(width, 4, 17);
        state = (1u << bits) - 1u;
    }
    int width() const noexcept { return bits; }
    unsigned value() const noexcept { return state; }
    unsigned period() const noexcept { return (1u << bits) - 1u; }
    bool bit() const noexcept { return (state & 1u) != 0; }
    void step() noexcept {
        const unsigned feedback = ((state >> 0) ^ (state >> 3)) & 1u;
        state = (state >> 1) | (feedback << (bits - 1));
        if (state == 0) state = 1u;
    }
    void advanceStride(unsigned steps) noexcept {
        if (bits <= 0) return;
        const unsigned dec = steps % period();
        for (unsigned i = 0; i < dec; ++i) step();
    }
private:
    int bits = 4;
    unsigned state = 15u;
};

// Band-limited divider waveform generator. All edges are placed at their exact
// fractional time inside the device frame with a two-point polyBLEP residual.
class Oscillator {
public:
    void reset() noexcept {
        kind = -1;
        phase = level = pending = 0.0;
        rising = false;
        reg.reset(4);
    }
    double next(int wave, double increment) noexcept;
    void clearPending() noexcept { pending = 0.0; }
    void coast(int wave, double increment) noexcept {
        pending = 0.0;
        (void)next(wave, increment);
        pending = 0.0;
    }
    unsigned registerValue() const noexcept { return reg.value(); }
    const ShiftRegister& shiftRegister() const noexcept { return reg; }
private:
    void select(int wave) noexcept;
    int kind = -1;
    double phase = 0.0, level = 0.0, pending = 0.0;
    bool rising = false;
    ShiftRegister reg;
};
}
