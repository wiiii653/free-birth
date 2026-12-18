#pragma once
#include "audio/Engine.h"
#include "project/Project.h"
#include <algorithm>
#include <array>
#include <vector>

namespace fb {
namespace probe {
constexpr int maxRows = static_cast<int>(drums::rows);

struct SlotState {
    int length = Clock::steps;
    int rows = 4;
    std::array<Pattern::Steps, maxRows> lanes{};
    bool operator==(const SlotState&) const = default;
};

inline int rowCount(const Engine& engine, int track) {
    return track < 2 ? Poly::count : engine.kits[track - 2].size();
}

inline SlotState capture(const Engine& engine, int track, int slot) {
    SlotState state;
    state.length = engine.tracks[track].lengths[slot].load();
    state.rows = rowCount(engine, track);
    for (int row = 0; row < state.rows; ++row) {
        const auto& pattern = track < 2 ? engine.bass[track].lane(row)
                                        : engine.kits[track - 2].lanes[row].pattern;
        for (int step = 0; step < Pattern::capacity; ++step)
            state.lanes[row][step] = pattern.get(step, slot);
    }
    return state;
}

inline bool matches(const Engine& engine, int track, int slot, const SlotState& state) {
    if (engine.audibleLength(track, slot) != state.length)
        return false;
    const int rows = rowCount(engine, track);
    if (rows != state.rows)
        return false;
    for (int row = 0; row < rows; ++row)
        for (int step = 0; step < Pattern::capacity; ++step)
            if (engine.audibleStep(track, slot, row, step) != state.lanes[row][step])
                return false;
    return true;
}

inline bool matchesAny(const Engine& engine, int track, int slot,
                       const std::vector<SlotState>& states, int* which = nullptr) {
    for (int i = 0; i < int(states.size()); ++i)
        if (matches(engine, track, slot, states[i])) {
            if (which) *which = i;
            return true;
        }
    return false;
}

inline void write(Engine& engine, int track, int slot, const SlotState& state) {
    auto& target = engine.tracks[track];
    target.beginEdit(slot);
    target.lengths[slot].store(state.length);
    for (int row = 0; row < state.rows; ++row) {
        auto& pattern = track < 2 ? engine.bass[track].lane(row)
                                  : engine.kits[track - 2].lanes[row].pattern;
        for (int step = 0; step < Pattern::capacity; ++step)
            pattern.write(step, state.lanes[row][step], slot);
    }
    target.endEdit(slot);
}

inline Step canonicalStep(int track, int row, int step, int version) {
    Step s;
    s.note = Pattern::minNote + (version * 11 + track * 2 + row * 5 + step * 3) % 61;
    s.velocity = 20 + version * 35 + (row * 7 + step * 3) % 25;
    s.gate = 15 + (version * 9 + row * 5 + step * 7) % 86;
    s.enabled = (step + row * 2 + version) % 5 != 0;
    s.accent = (step * 3 + row + version) % 4 == 0;
    s.slide = (step + row * 3 + version * 2) % 7 == 0;
    s.probability = 35 + (version * 13 + row * 17 + step * 7) % 66;
    s.ratchets = 1 + (version + row + step) % 4;
    s.lockA = (version + row + step) % 3 == 0 ? (version * 23 + row * 7 + step * 5) % 101 : -1;
    s.lockB = (version * 2 + row + step) % 3 == 0 ? (version * 17 + row * 11 + step * 3) % 101 : -1;
    s.lockC = (version * 3 + row + step) % 3 == 0 ? (version * 19 + row * 5 + step * 7) % 101 : -1;
    s.lockD = (version + row * 2 + step) % 4 == 0 ? (version * 29 + row * 3 + step * 11) % 101 : -1;
    s.lockE = (version * 2 + row * 2 + step) % 4 == 0 ? (version * 31 + row * 13 + step) % 101 : -1;
    s.shift = (version * 5 + row + step) % 25 - 12;
    s.protect = (version + row + step) % 6 == 0;
    return s;
}

inline int canonicalLength(int version) {
    constexpr int lengths[]{16, 23, 7, 41};
    return lengths[version % 4];
}

inline SlotState canonicalState(int track, int version) {
    SlotState state;
    state.rows = track < 2 ? Poly::count : (track == 2 ? 13 : 11);
    state.length = canonicalLength(version);
    for (int row = 0; row < state.rows; ++row)
        for (int step = 0; step < Pattern::capacity; ++step)
            state.lanes[row][step] = canonicalStep(track, row, step, version);
    return state;
}

inline Bank canonicalBank(int track, int version) {
    Bank bank;
    bank.length = canonicalLength(version);
    const int rows = track < 2 ? Poly::count : (track == 2 ? 13 : 11);
    bank.lanes.resize(rows);
    for (int row = 0; row < rows; ++row)
        for (int step = 0; step < Pattern::capacity; ++step)
            bank.lanes[row][step] = canonicalStep(track, row, step, version);
    return bank;
}

struct ObservedRead {
    int track = -1, slot = -1, column = -1, length = 0, rows = 0;
    std::array<Pattern::Packed, maxRows> lanes{};
};

struct PlaybackCapture {
    static constexpr int capacity = 64;
    std::array<ObservedRead, capacity> reads{};
    int count = 0;
    bool overflow = false;
    void clear() noexcept {
        count = 0;
        overflow = false;
    }
};

inline void captureRead(void* context, int track, int slot, int column, int length,
                        const Pattern::Packed* lanes, int rows) noexcept {
    auto* out = static_cast<PlaybackCapture*>(context);
    if (!out) return;
    if (out->count >= PlaybackCapture::capacity) {
        out->overflow = true;
        return;
    }
    auto& read = out->reads[out->count++];
    read.track = track;
    read.slot = slot;
    read.column = column;
    read.length = length;
    read.rows = std::clamp(rows, 0, maxRows);
    for (int row = 0; row < read.rows; ++row)
        read.lanes[row] = lanes[row];
}

inline bool matchesRead(const ObservedRead& read, int track, int slot, const SlotState& state) {
    if (read.track != track || read.slot != slot || read.length != state.length) return false;
    if (read.column < 0 || read.column >= state.length || read.column >= Pattern::capacity)
        return false;
    if (read.rows != state.rows) return false;
    for (int row = 0; row < state.rows; ++row)
        if (Pattern::unpack(read.lanes[row]) != state.lanes[row][read.column]) return false;
    return true;
}

struct FinalHeard {
    int track = -1, slot = -1;
    const SlotState* state = nullptr;
    std::uint64_t seen = 0;
    bool failed = false;
};

inline void finalRead(void* context, int track, int slot, int column, int length,
                      const Pattern::Packed* lanes, int rows) noexcept {
    auto* out = static_cast<FinalHeard*>(context);
    if (!out || track != out->track || slot != out->slot) return;
    if (!out->state || length != out->state->length || rows != out->state->rows
        || column < 0 || column >= out->state->length || column >= Pattern::capacity) {
        out->failed = true;
        return;
    }
    for (int row = 0; row < rows; ++row)
        if (Pattern::unpack(lanes[row]) != out->state->lanes[row][column]) {
            out->failed = true;
            return;
        }
    out->seen |= std::uint64_t(1) << column;
}

inline bool heardFinal(Engine& engine, int track, int slot, const SlotState& state) {
    const int oldTempo = engine.bpm();
    engine.setTempo(Clock::maxBpm);
    engine.stop();
    engine.play();
    FinalHeard heard;
    heard.track = track;
    heard.slot = slot;
    heard.state = &state;
    const std::uint64_t all = state.length >= 64
        ? ~std::uint64_t(0) : ((std::uint64_t(1) << state.length) - 1);
    engine.observePlayback(&finalRead, &heard);
    std::array<float, 512> left{}, right{};
    float* outputs[]{left.data(), right.data()};
    const int limit = (state.length * 2 + 4) * 3000;
    int frames = 0;
    while ((heard.seen & all) != all && !heard.failed && frames < limit) {
        engine.render(outputs, 2, 512);
        frames += 512;
    }
    engine.observePlayback(nullptr, nullptr);
    engine.setTempo(oldTempo);
    return !heard.failed && (heard.seen & all) == all;
}

}
}
