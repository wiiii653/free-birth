#pragma once
#include <algorithm>
#include <array>
#include <atomic>

namespace fb::fx {
// Per-track stepped-rate mono insert effect. Controls are lock-free atomics
// like the track sends and are clamped on every write.
class Crunch {
public:
    enum Param { levelSteps, rate, push, low, high, filter, mix, count };
    struct Range {
        const char* name;
        int low, high, initial;
        const char* unit;
    };
    inline static constexpr std::array<Range, count> ranges{{
        {"Level steps", 0, 2, 0, ""},
        {"Rate", 0, 5, 2, ""},
        {"Push", 0, 24, 0, " dB"},
        {"Low", -12, 12, 0, " dB"},
        {"High", -12, 12, 0, " dB"},
        {"Filter", 0, 1, 1, ""},
        {"Mix", 0, 100, 0, "%"},
    }};
    // 0 is full rate. Effective rate is min(rateTable[index], deviceRate).
    inline static constexpr std::array<int, 6> rateTable{{0, 50066, 25033, 15700, 12517, 6258}};
    inline static constexpr float outputFilterCorner = 7000.f;
    inline static constexpr float lowShelfCorner = 240.f;
    inline static constexpr float highShelfCorner = 2700.f;
    inline static constexpr float smoothingMs = 5.f;

    struct Settings {
        std::array<int, count> values{};
        constexpr Settings() noexcept {
            for (int i = 0; i < count; ++i) values[size_t(i)] = ranges[size_t(i)].initial;
        }
        bool operator==(const Settings&) const = default;
    };

    class Controls {
    public:
        Controls() noexcept { apply(Settings{}); }
        void set(Param p, int value) noexcept {
            if (unsigned(p) < unsigned(count))
                values[size_t(p)].store(std::clamp(value, ranges[size_t(p)].low, ranges[size_t(p)].high),
                                        std::memory_order_relaxed);
        }
        void apply(const Settings& settings) noexcept {
            for (int i = 0; i < count; ++i) set(Param(i), settings.values[size_t(i)]);
        }
        Settings read() const noexcept {
            Settings settings;
            for (int i = 0; i < count; ++i)
                settings.values[size_t(i)] = values[size_t(i)].load(std::memory_order_relaxed);
            return settings;
        }
    private:
        std::array<std::atomic<int>, count> values{};
    };

    void prepare(int sampleRate) noexcept;
    void block(const Settings& settings) noexcept;
    void reset() noexcept;
    float process(float source) noexcept;
    bool active() const noexcept { return targetMix > 0.f || currentMix > 0.f; }

private:
    int deviceRate = 48000;
    float speed = 0, filterCoeff = 0, lowCoeff = 0, highCoeff = 0;
    int targetLevelSteps = 0, targetRateIndex = 2;
    float targetPush = 1, targetLow = 1, targetHigh = 1, targetFilter = 1;
    float targetMix = 0, currentPush = 1, currentLow = 1, currentHigh = 1;
    float currentFilter = 1, currentMix = 0;
    bool resetPending = true, modeFull = true, primed = false;
    double remaining = 1;
    float previous = 0, held = 0, lowpass = 0, lowShelf = 0, highShelf = 0;
    double stepFor(int rateIndex) const noexcept;
    void clearSignal() noexcept;
    void clearIdle() noexcept;
};
}
