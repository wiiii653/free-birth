#pragma once
#include "Song.h"
#include "Pattern.h"
#include <limits>

namespace fb {
// One audio writer. Each published scene includes its take number, so
// a new recording never observes the unused tail of the previous performance.
class Take {
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(sizeof(unsigned) == 4);
    std::array<std::atomic<std::uint64_t>, Song::capacity> scenes{};
    std::atomic<unsigned> armed{0}, full{0};
    unsigned id = 0; // message thread
    unsigned writing = 0; // audio thread
    Scene current;
    int index = -1;
public:
    void arm() noexcept {
        unsigned next = id + 1;
        if (!next) {
            // Take ids are 32 bits. On wrap, clear old words on the message thread
            // before reusing id 1 so no older take can match the new one.
            for (auto& scene : scenes) scene.store(0);
            next = 1;
        }
        id = next;
        armed.store(id);
    }
    void end() noexcept { armed.store(0); }
    bool complete() const noexcept { return id && full.load() == id; }
    bool begin(bool downbeat) noexcept {
        const auto request = armed.load();
        if (!request) writing = 0;
        if (!downbeat || request == writing || !request) return false;
        writing = request;
        index = -1;
        return true;
    }
    Song read() const noexcept {
        Song s;
        s.length = 0;
        for (auto& scene : scenes) {
            const auto word = scene.load();
            if (!word || unsigned(word >> 32) != id) break;
            s.scenes[s.length++] = Scene::unpack(unsigned(word));
        }
        s.enabled = s.length > 0;
        return s;
    }
    void capture(const std::array<int, 4>& clips) noexcept {
        if (!writing || writing == full.load()) return;
        if (index < 0 || current.clips != clips || current.duration == 128) {
            if (index + 1 == Song::capacity) {
                full.store(writing);
                return;
            }
            ++index;
            current = {clips, 1, 0, index > 0};
        }
        ++current.duration;
        current.bars = (current.duration + 15) / 16;
        scenes[index].store((std::uint64_t(writing) << 32) | current.pack());
        if (index == Song::capacity - 1 && current.duration == 128) full.store(writing);
    }
};

// Absolute ticks in the swung transport. Local rates are 1/16, 1/8, 1/16T and 1/32.
struct Groove {
    using Time = std::int64_t;
    static constexpr Time never = std::numeric_limits<Time>::max();
    static constexpr int period(int resolution) noexcept {
        constexpr int rates[]{Clock::ticks, Clock::ticks * 2, Clock::ticks * 2 / 3, Clock::ticks / 2};
        return rates[std::clamp(resolution, 0, 3)];
    }
    struct Lane {
        Step pending{}, active{};
        Time onset = never, repeat = never, release = never;
        int spacing = 0, hits = 0;
        Time next() const noexcept { return std::min({onset, repeat, release}); }
        void schedule(Step step, Time start, int span, bool first) noexcept {
            pending = step;
            onset = start + span * (first ? std::max(0, step.shift) : step.shift) / 100;
        }
        bool fire(Time now, int span, bool bass) noexcept {
            const auto start = now >= onset ? onset : repeat;
            if (now >= onset) {
                active = pending;
                onset = never;
                spacing = span / std::clamp(active.ratchets, 1, 4);
                hits = 0;
                repeat = never;
            } else if (now < repeat) return false;
            release = never; // A coincident full gate must not release the new slide.
            ++hits;
            repeat = active.enabled && hits < active.ratchets ? start + spacing : never;
            if (bass && active.enabled && !(active.slide && hits == active.ratchets))
                release = start + (spacing * active.gate + 99) / 100;
            return true;
        }
    };
};
}
