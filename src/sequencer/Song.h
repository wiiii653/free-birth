#pragma once
#include <array>
#include <atomic>
#include <algorithm>

namespace fb {
struct Scene {
    static constexpr int rest = -1;
    std::array<int, 4> clips{};
    int bars = 1;
    int duration = 0; // non-zero overrides bars, in global sixteenths
    bool carry = false;
    int steps() const noexcept { return duration ? duration : bars * 16; }
    bool operator==(const Scene&) const = default;
    // 32 bits: four 5-bit clips (0-15, 16 is rest), 3-bit bars-1, 8-bit duration, carry.
    unsigned pack() const noexcept {
        unsigned word = 0;
        for (int i = 0; i < 4; ++i) {
            const int clip = clips[i];
            const unsigned code = clip == rest ? 16u : unsigned(std::clamp(clip, 0, 15));
            word |= code << (5 * i);
        }
        word |= unsigned(std::clamp(bars, 1, 8) - 1) << 20;
        word |= unsigned(std::clamp(duration, 0, 128)) << 23;
        word |= unsigned(carry) << 31;
        return word;
    }
    static Scene unpack(unsigned word) noexcept {
        Scene s;
        for (int i = 0; i < 4; ++i) {
            const unsigned code = (word >> (5 * i)) & 31u;
            s.clips[i] = code >= 16 ? rest : int(code);
        }
        s.bars = int((word >> 20) & 7u) + 1;
        s.duration = int((word >> 23) & 255u);
        s.carry = bool((word >> 31) & 1u);
        return s;
    }
};

struct Song {
    static constexpr int capacity = 64;
    std::array<Scene, capacity> scenes{};
    int length = 4;
    bool enabled = false;
    bool operator==(const Song&) const = default;
    int bars() const noexcept { return (steps() + 15) / 16; }
    int steps() const noexcept {
        int n = 0;
        for (int i = 0; i < std::clamp(length, 1, capacity); ++i) n += scenes[i].steps();
        return n;
    }
};

class Timeline {
public:
    Timeline() { apply({}); }
    void apply(const Song& s) noexcept {
        revision.fetch_add(1);
        for (int i = 0; i < Song::capacity; ++i) slots[i].store(std::uint64_t(s.scenes[i].pack()));
        length.store(std::clamp(s.length, 1, Song::capacity));
        enabled.store(s.enabled);
        revision.fetch_add(1);
    }
    Song read() const noexcept {
        Song s;
        s.enabled = enabled.load();
        s.length = length.load();
        for (int i = 0; i < Song::capacity; ++i) s.scenes[i] = Scene::unpack(unsigned(slots[i].load()));
        return s;
    }
    std::atomic<int> position{-1}, bar{0};
    // Once per sixteenth. Enter and leave song mode on a downbeat. True resets all track cursors.
    bool advance(bool first, bool downbeat = true) noexcept {
        // Single message-thread writer. Try once and keep the previous complete
        // arrangement if an edit overlaps this boundary. Never spin in render.
        const unsigned version = revision.load();
        if (version != seen && !(version & 1u)) {
            const auto next = read();
            if (version == revision.load()) {
                playback = next;
                seen = version;
            }
        }
        if (first) index = -1;
        const int before = index;
        if (downbeat && !playback.enabled) index = -1;
        else if (index < 0 && !downbeat) return false;
        else if (index < 0 || ++elapsed >= current.steps()) {
            index = index + 1 >= playback.length ? 0 : index + 1;
            current = playback.scenes[index];
            elapsed = 0;
            position.store(index);
            bar.store(0);
            return index == 0 || !current.carry;
        }
        position.store(index);
        bar.store(index < 0 ? 0 : elapsed / 16);
        return before != index;
    }
    int clip(int track, int fallback) const noexcept {
        return index < 0 ? fallback : current.clips[track];
    }
private:
    std::array<std::atomic<std::uint64_t>, Song::capacity> slots{};
    std::atomic<int> length{4}, enabled{0};
    std::atomic<unsigned> revision{0};
    unsigned seen = 0;
    Song playback;
    int index = -1, elapsed = 0;
    Scene current;
};
}
