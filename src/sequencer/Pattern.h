#pragma once
#include "transport/Clock.h"
#include <algorithm>
#include <array>
#include <atomic>

namespace fb {
struct Step {
    int note = 36, velocity = 100, gate = 60;
    bool enabled = false, accent = false, slide = false;
    bool operator==(const Step&) const = default;
};

class Pattern {
public:
    static constexpr int minNote = 24, maxNote = 84;
    static constexpr int capacity = 64, slots = 4;
    using Steps = std::array<Step, capacity>;
    int editing = 0; // Message thread only. Rendering always supplies an explicit slot.
    Pattern() noexcept {
        constexpr std::array<int, Clock::steps> notes{
            36, 36, 48, 36, 39, 43, 36, 46, 36, 48, 43, 34, 36, 39, 43, 34
        };
        for (int i = 0; i < Clock::steps; ++i)
            initial[i] = {notes[i], i % 4 == 0 ? 116 : 98, i % 2 ? 46 : 68,
                    i != 1 && i != 6 && i != 11, i % 4 == 0 || i == 7,
                    i == 2 || i == 4 || i == 9 || i == 15};
        for (int slot = 1; slot < slots; ++slot)
            for (int i = 0; i < capacity; ++i)
                set(i, {}, slot);
        loadStarter(initial);
    }

    // Only during track construction, before publishing to the audio thread.
    void loadStarter(const Steps& steps) noexcept {
        initial = steps;
        for (int i = 0; i < capacity; ++i)
            set(i, steps[i], 0);
    }

    const Steps& starter() const noexcept { return initial; }

    void set(int i, Step s) noexcept { set(i, s, editing); }
    void set(int i, Step s, int slot) noexcept {
        if (i < 0 || i >= capacity || slot < 0 || slot >= slots)
            return;
        data[slot][i].store(pack(s), std::memory_order_relaxed);
    }

    static unsigned pack(Step s) noexcept {
        return std::clamp(s.note, minNote, maxNote)
            | (std::clamp(s.velocity, 1, 127) << 8) | (std::clamp(s.gate, 1, 100) << 16)
            | (s.enabled << 24) | (s.accent << 25) | (s.slide << 26);
    }

    Step get(int i) const noexcept { return get(i, editing); }
    Step get(int i, int slot) const noexcept {
        if (i < 0 || i >= capacity || slot < 0 || slot >= slots)
            return {};
        return unpack(data[slot][i].load(std::memory_order_relaxed));
    }

    static Step unpack(unsigned w) noexcept {
        return {int(w & 255), int(w >> 8 & 255), int(w >> 16 & 255),
                bool(w & (1u << 24)), bool(w & (1u << 25)), bool(w & (1u << 26))};
    }

private:
    Steps initial{};
    static_assert(std::atomic<unsigned>::is_always_lock_free && sizeof(unsigned) == 4);
    std::array<std::array<std::atomic<unsigned>, capacity>, slots> data{};
};
}
