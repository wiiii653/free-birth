#pragma once
#include "PatternProbe.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

namespace fb {
namespace probe {
struct RaceStats {
    bool mixed = false;
    bool nonFinite = false;
    unsigned blocks = 0;
    unsigned operations = 0;
    std::array<unsigned, 8> seen{};
};

template<class Check, class Op>
RaceStats raceCheck(Engine& engine, Check&& check, Op&& op, double seconds = 0.2) {
    RaceStats stats;
    std::atomic<bool> stop{false};
    std::atomic<bool> failed{false};
    std::atomic<bool> nonFinite{false};
    std::atomic<unsigned> blocks{0};
    std::atomic<bool> started{false};
    std::thread audio([&] {
        constexpr int sizes[]{64, 97, 128, 257, 37, 511, 83, 301};
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        PlaybackCapture capture;
        engine.observePlayback(&captureRead, &capture);
        unsigned block = 0;
        std::uint64_t frames = 0;
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            const int count = sizes[block % std::size(sizes)];
            capture.clear();
            engine.render(outputs, 2, count, -1, frames * 1000000u / 48000u);
            frames += std::uint64_t(count);
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < count; ++i)
                    if (!std::isfinite(outputs[side][i]))
                        nonFinite.store(true, std::memory_order_relaxed);
            if (capture.overflow || !check(engine, capture)) {
                failed.store(true, std::memory_order_relaxed);
                break;
            }
            ++block;
        }
        engine.observePlayback(nullptr, nullptr);
        blocks.store(block, std::memory_order_relaxed);
    });
    while (!started.load(std::memory_order_acquire))
        std::this_thread::yield();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    unsigned count = 0;
    while (!failed.load(std::memory_order_relaxed)
           && std::chrono::steady_clock::now() < deadline) {
        op();
        ++count;
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    stats.mixed = failed.load();
    stats.nonFinite = nonFinite.load();
    stats.blocks = blocks.load();
    stats.operations = count;
    return stats;
}

template<class Op>
RaceStats raceStates(Engine& engine, int track, int slot,
                     const std::vector<SlotState>& states, Op&& op, double seconds = 0.2) {
    std::array<std::atomic<unsigned>, 8> seen{};
    for (auto& count : seen) count.store(0, std::memory_order_relaxed);
    auto check = [&](Engine& current, const PlaybackCapture& capture) {
        int found = -1;
        if (!matchesAny(current, track, slot, states, &found))
            return false;
        for (int i = 0; i < capture.count; ++i) {
            const auto& read = capture.reads[i];
            if (read.track == track && read.slot == slot
                && !matchesRead(read, track, slot, states[found]))
                return false;
        }
        if (found >= 0 && found < int(seen.size()))
            seen[found].fetch_add(1, std::memory_order_relaxed);
        return true;
    };
    auto stats = raceCheck(engine, check, op, seconds);
    for (int i = 0; i < int(seen.size()) && i < 8; ++i)
        stats.seen[i] = seen[i].load();
    return stats;
}
}
}
