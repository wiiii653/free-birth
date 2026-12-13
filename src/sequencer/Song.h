#pragma once
#include <array>
#include <atomic>
#include <algorithm>

namespace fb {
struct Scene {
    static constexpr int rest = 4;
    std::array<int, 4> clips{};
    int bars = 1;
    bool operator==(const Scene&) const = default;
    unsigned pack() const noexcept {
        unsigned word = unsigned(std::clamp(bars, 1, 8));
        for (auto clip : clips) word = (word << 3) | unsigned(std::clamp(clip, 0, rest));
        return word;
    }
    static Scene unpack(unsigned word) noexcept {
        Scene s;
        for (int i = 3; i >= 0; --i, word >>= 3) s.clips[i] = int(word & 7);
        s.bars = int(word);
        return s;
    }
};

struct Song {
    static constexpr int capacity = 16;
    std::array<Scene, capacity> scenes{};
    int length = 4;
    bool enabled = false;
    bool operator==(const Song&) const = default;
    int bars() const noexcept {
        int n = 0;
        for (int i = 0; i < std::clamp(length, 1, capacity); ++i) n += scenes[i].bars;
        return n;
    }
};

class Timeline {
public:
    Timeline() { apply({}); }
    void apply(const Song& s) noexcept {
        for (int i = 0; i < Song::capacity; ++i) slots[i].store(s.scenes[i].pack());
        length.store(std::clamp(s.length, 1, Song::capacity));
        enabled.store(s.enabled);
    }
    Song read() const noexcept {
        Song s;
        s.enabled = enabled.load();
        s.length = length.load();
        for (int i = 0; i < Song::capacity; ++i) s.scenes[i] = Scene::unpack(slots[i].load());
        return s;
    }
    std::atomic<int> position{-1}, bar{0};
    // Audio thread only, once per downbeat. True resets all track cursors.
    bool advance(bool first) noexcept {
        if (first) index = -1;
        const int before = index;
        if (!enabled.load()) index = -1;
        else if (index < 0 || ++elapsed >= current.bars) {
            index = index + 1 >= length.load() ? 0 : index + 1;
            current = Scene::unpack(slots[index].load());
            elapsed = 0;
            position.store(index);
            bar.store(0);
            return true;
        }
        position.store(index);
        bar.store(index < 0 ? 0 : elapsed);
        return before != index;
    }
    int clip(int track, int fallback) const noexcept {
        return index < 0 ? fallback : current.clips[track];
    }
private:
    std::array<std::atomic<unsigned>, Song::capacity> slots{};
    std::atomic<int> length{4}, enabled{0};
    int index = -1, elapsed = 0;
    Scene current;
};
}
