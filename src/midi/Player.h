#pragma once
#include "instruments/drums/Drums.h"
#include "sequencer/Live.h"
#include "sequencer/Poly.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>

namespace fb::midi {
inline constexpr int notes[]{36, 38, 39, 42, 46, 41, 45, 50, 37, 56, 49, 75, 70};
inline constexpr int channels[]{1, 2, 10, 11};

inline int rowFor(int track, int note) noexcept {
    if (track < 0 || track >= 4) return -1;
    if (track < 2) return note >= Pattern::minNote && note <= Pattern::maxNote ? 0 : -1;
    const int size = drums::Machine::laneCount(track == 2 ? drums::Kit::round : drums::Kit::punch);
    for (int i = 0; i < size; ++i) if (notes[i] == note) return i;
    return -1;
}

struct Placement {
    int index, shift;
    static Placement nearest(Groove::Time offset, int span, int quantize) noexcept {
        const auto n = (offset + span / 2) / span;
        const double residual = double(offset - n * span) / span;
        return {int(n), std::clamp(int(std::round(residual * (100 - quantize))), -12, 12)};
    }
};

// One producer per queue. The consumer snapshots the write positions once per block.
class Player {
public:
    using Time = std::uint64_t;
    static_assert(std::atomic<Time>::is_always_lock_free);
    struct Event {
        Time micros{};
        unsigned generation{};
        int note{}, velocity{}, source{};
    };
    void select(int track) noexcept {
        target.store(track >= 0 && track < 4 ? track : -1);
        cancel();
    }
    void cancel() noexcept { generation.fetch_add(1); }
    void disarm() noexcept { armed.store(0); }
    void arm(bool count) noexcept {
        if (++pass == 0) ++pass;
        armed.store((Time(pass) << 1) | unsigned(count));
    }
    bool recording() const noexcept { return armed.load() != 0; }
    bool wantsCount() const noexcept { return (armed.load() & 1) != 0; }
    void post(int note, int velocity, Time stamp, int channel = 0) noexcept {
        const auto id = generation.load();
        if (channel < 0 || channel > 16 || velocity < 0 || velocity > 127) return;
        const int filter = inputChannel.load();
        if (channel && filter && filter != channel) return;
        if (rowFor(target.load(), note) < 0) return;
        auto& q = queues[channel != 0];
        const unsigned pos = q.write.load(std::memory_order_relaxed);
        if (pos - q.read.load(std::memory_order_acquire) >= capacity) {
            overflow.store(true);
            cancel();
            return;
        }
        q.events[pos % capacity] = {stamp, id, note, velocity, channel};
        q.write.store(pos + 1, std::memory_order_release);
    }

    // Audio thread. Timestamps from the last callback interval map to this block.
    void prepare(int sampleRate) noexcept {
        rate = sampleRate;
        boundary = 0;
        release();
        clickLeft = preview = 0;
        counting.store(0);
    }
    bool block(Time micros, int frames) noexcept;
    void pop(int source) noexcept;
    int process(Event, int cursor, int length, int span, Groove::Time now, Groove::Time nominal, int limit = 1) noexcept;
    void sustain(Groove::Time now, bool end) noexcept;
    void beat(int quarter, bool preroll) noexcept;
    float click() noexcept;
    void release() noexcept {
        fingers = {};
        refreshHeld();
        preview = 0;
    }
    bool read(int row, int column, Step& step) const noexcept;
    std::atomic<int> inputChannel{0}, quantize{100}, clickMode{1}, volume{45}, counting{0};
    bool holding(int row) const noexcept { return fingers[row].note >= 0; }
    std::array<std::atomic<int>, Poly::count> heldNotes{};
    std::atomic<int> heldNote{-1}, activity{0};
    std::atomic<bool> overflow{false};
    int track = -1, held = -1, preview = 0;
    int due[2]{};
    Event next[2]{};
private:
    static constexpr unsigned capacity = 128;
    struct Queue {
        std::atomic<unsigned> write{0}, read{0};
        std::array<Event, capacity> events{};
        unsigned limit = 0;
    };
    Queue queues[2];
    std::atomic<unsigned> generation{0};
    std::atomic<int> target{-1};
    std::atomic<Time> armed{0};
    std::array<std::array<std::atomic<Time>, Pattern::capacity>, drums::rows> cells{};
    unsigned pass = 0; // message thread
    unsigned epoch = 0, writing = 0;
    Time boundary = 0, previous = 0;
    int rate = 48000, blockSize = 0, clickLeft = 0;
    struct Finger {
        int note = -1, source = 0, column = 0, steps = 1, span = 1, ties = 0;
        Time order = 0;
        Groove::Time onset = 0;
        Step active;
        bool recording = false;
    };
    Time order = 0;
    std::array<Finger, Poly::count> fingers{};
    void refreshHeld() noexcept;
    void extend(int row, Groove::Time now, bool end) noexcept;
    float clickLevel = 0;
    double clickPhase = 0, clickDelta = 0;
    void publish(int row, int i, Step step) noexcept;
};
}
