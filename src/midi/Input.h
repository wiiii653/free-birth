#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace fb::midi {
struct Mapping {
    static constexpr int targets = 16;
    std::array<int, targets> keys{};
    Mapping() { keys.fill(-1); }
    void bind(int target, int key) noexcept {
        if (target < 0 || target >= targets || key < -1 || key >= 2048) return;
        for (auto& k : keys) if (k == key) k = -1;
        keys[target] = key;
    }
    bool operator==(const Mapping&) const = default;
};

class Input {
    using Word = std::uint64_t;
    static constexpr Word armed = Word(1) << 63, running = Word(1) << 62,
                          generation = Word(1) << 40, mask = generation - 1;
    std::atomic<Word> transport{0};
    std::array<std::atomic<int>, 2048> values{};
    std::atomic<int> learn{-1};
public:
    static_assert(std::atomic<Word>::is_always_lock_free);
    Input() { clear(); }
    void clear() noexcept {
        arm(false);
        learn.store(-1);
        for (auto& v : values) v.store(-1);
    }
    void arm(bool enable) noexcept { transport.store(enable ? armed : 0); }
    bool external() const noexcept { return (transport.load() & armed) != 0; }
    void receive(int status, int a = 0, int b = 0) noexcept {
        if ((status & 0xf0) == 0xb0 && a >= 0 && a < 128 && b >= 0 && b < 128) {
            const int key = (status & 15) * 128 + a;
            values[key].store(b);
            learn.store(key);
            return;
        }
        auto old = transport.load();
        // One MIDI producer. The audio timeout can clear running once between
        // load and publish. Retry Start/Continue in that case, never across disarm.
        for (int attempt = 0; attempt < 2 && (old & armed); ++attempt) {
            auto next = old;
            if (status == 0xfa) next = armed | running | ((old + generation) & ~(mask | armed | running));
            else if (status == 0xfc) next &= ~running;
            else if (status == 0xfb) next |= running;
            else if (status == 0xf8 && (old & running)) next = (old & ~mask) | ((old + 1) & mask);
            else return;
            if (transport.compare_exchange_strong(old, next)) return;
            if (status != 0xfa && status != 0xfb) return;
        }
    }
    int lastKey() noexcept { return learn.exchange(-1); }
    int take(int key) noexcept { return key < 0 || key >= 2048 ? -1 : values[key].exchange(-1); }
    struct State {
        bool enabled, playing;
        Word serial, pulses;
    };
    State read() const noexcept {
        const auto w = transport.load();
        return {bool(w & armed), bool(w & running), (w & ~(armed | running)) >> 40, w & mask};
    }
    bool timeout(State s) noexcept {
        auto word = armed | running | (s.serial << 40) | s.pulses;
        return transport.compare_exchange_strong(word, word & ~running);
    }
};
}
