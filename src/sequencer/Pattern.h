#pragma once
#include "transport/Clock.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <string>

namespace fb {
struct Step {
    int note = 36, velocity = 100, gate = 60;
    bool enabled = false, accent = false, slide = false;
    int probability = 100, ratchets = 1, lockA = -1, lockB = -1;
    int shift = 0; // signed percent of a local step
    bool protect = false;
    int lockC = -1, lockD = -1, lockE = -1;
    bool customized() const noexcept {
        return shift || protect || probability < 100 || ratchets > 1 || lockA >= 0 || lockB >= 0
            || lockC >= 0 || lockD >= 0 || lockE >= 0;
    }
    bool fires(int slice) const noexcept { return enabled && slice * ratchets % 12 == 0; }
    Step decide(unsigned seed, std::uint64_t edge, int track, int row) const noexcept {
        auto result = *this;
        if (!enabled || probability == 100) return result;
        // Stateless 32-bit avalanche. A change to one lane cannot perturb another.
        unsigned x = seed + unsigned(edge) * 0x9e3779b9u + unsigned(edge >> 32) * 0x632be5abu
                     + unsigned(16 * track + row) * 0x85ebca6bu;
        x = (x ^ (x >> 16)) * 0x7feb352du;
        x = (x ^ (x >> 15)) * 0x846ca68bu;
        x ^= x >> 16;
        result.enabled = int((std::uint64_t(x) * 100) >> 32) < probability;
        return result;
    }
    bool operator==(const Step&) const = default;
};

class Pattern {
public:
    static constexpr int minNote = 24, maxNote = 84;
    static constexpr int capacity = 64, pageSize = 4, pages = 4, slots = pageSize * pages;
    using Steps = std::array<Step, capacity>;
    // Message-thread only. All lanes of a track share one publisher. Nested
    // edits announce once, so a whole slot is copied after the last write.
    struct Publisher {
        using Notify = void (*)(void*, int, int) noexcept;
        Notify notify = nullptr;
        void* context = nullptr;
        int track = 0;
        std::array<int, slots> depth{};
        void begin(int slot) noexcept {
            if (slot < 0 || slot >= slots)
                return;
            ++depth[slot];
        }
        void end(int slot) noexcept {
            if (slot < 0 || slot >= slots || depth[slot] <= 0)
                return;
            if (--depth[slot] == 0 && notify)
                notify(context, track, slot);
        }
    };
    void attach(Publisher* publisher) noexcept { source = publisher; }
    void beginWrite(int slot) noexcept { if (source) source->begin(slot); }
    void endWrite(int slot) noexcept { if (source) source->end(slot); }
    static std::string label(int slot) {
        if (slot < 0 || slot >= slots)
            return {};
        std::string text(1, char('A' + slot % pageSize));
        if (slot >= pageSize)
            text += char('1' + slot / pageSize);
        return text;
    }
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

    // Writes slot zero as one published version when a publisher is attached.
    void loadStarter(const Steps& steps) noexcept {
        initial = steps;
        beginWrite(0);
        for (int i = 0; i < capacity; ++i)
            write(i, steps[i], 0);
        endWrite(0);
    }

    const Steps& starter() const noexcept { return initial; }

    void set(int i, Step s) noexcept { set(i, s, editing); }
    void set(int i, Step s, int slot) noexcept {
        if (i < 0 || i >= capacity || slot < 0 || slot >= slots)
            return;
        beginWrite(slot);
        write(i, s, slot);
        endWrite(slot);
    }
    // Caller holds beginWrite/endWrite for the slot when a publisher is attached.
    void write(int i, Step s, int slot) noexcept {
        if (i < 0 || i >= capacity || slot < 0 || slot >= slots)
            return;
        const auto packed = pack(s);
        lockData[slot][i].store(packed.locks, std::memory_order_release);
        data[slot][i].store(packed.word, std::memory_order_release);
    }

    using Word = std::uint64_t;
    using LockWord = std::uint32_t;
    struct Packed {
        Word word = 0;
        LockWord locks = 0;
        bool operator==(const Packed&) const = default;
    };
    static Word packWord(Step s) noexcept {
        return std::clamp(s.note, minNote, maxNote)
            | (std::clamp(s.velocity, 1, 127) << 8) | (std::clamp(s.gate, 1, 100) << 16)
            | (s.enabled << 24) | (s.accent << 25) | (s.slide << 26)
            | (Word(std::clamp(s.probability, 0, 100)) << 27)
            | (Word(std::clamp(s.ratchets, 1, 4) - 1) << 34)
            | (Word(std::clamp(s.lockA, -1, 100) + 1) << 36)
            | (Word(std::clamp(s.lockB, -1, 100) + 1) << 43)
            | (Word(std::clamp(s.shift, -12, 12) + 12) << 50) | (Word(s.protect) << 55);
    }
    static LockWord packLocks(Step s) noexcept {
        return LockWord(std::clamp(s.lockC, -1, 100) + 1)
            | (LockWord(std::clamp(s.lockD, -1, 100) + 1) << 7)
            | (LockWord(std::clamp(s.lockE, -1, 100) + 1) << 14);
    }
    static Packed pack(Step s) noexcept { return {packWord(s), packLocks(s)}; }

    Step get(int i) const noexcept { return get(i, editing); }
    Step get(int i, int slot) const noexcept {
        if (i < 0 || i >= capacity || slot < 0 || slot >= slots)
            return {};
        const auto word = data[slot][i].load(std::memory_order_acquire);
        const auto locks = lockData[slot][i].load(std::memory_order_acquire);
        return unpack({word, locks});
    }
    void copySlot(int slot, Word* words, LockWord* locks) const noexcept {
        if (slot < 0 || slot >= slots)
            return;
        for (int i = 0; i < capacity; ++i) {
            words[i] = data[slot][i].load(std::memory_order_acquire);
            locks[i] = lockData[slot][i].load(std::memory_order_acquire);
        }
    }

    static Step unpack(Word w) noexcept {
        return {int(w & 255), int(w >> 8 & 255), int(w >> 16 & 255),
                bool(w & (1u << 24)), bool(w & (1u << 25)), bool(w & (1u << 26)),
                int(w >> 27 & 127), int(w >> 34 & 3) + 1, int(w >> 36 & 127) - 1,
                int(w >> 43 & 127) - 1, int(w >> 50 & 31) - 12, bool(w >> 55 & 1)};
    }
    static Step unpack(Packed p) noexcept {
        auto s = unpack(p.word);
        s.lockC = int(p.locks & 127) - 1;
        s.lockD = int(p.locks >> 7 & 127) - 1;
        s.lockE = int(p.locks >> 14 & 127) - 1;
        return s;
    }

private:
    Steps initial{};
    Publisher* source = nullptr;
    static_assert(std::atomic<Word>::is_always_lock_free
                  && std::atomic<LockWord>::is_always_lock_free && sizeof(unsigned) == 4);
    std::array<std::array<std::atomic<Word>, capacity>, slots> data{};
    std::array<std::array<std::atomic<LockWord>, capacity>, slots> lockData{};
};
}
