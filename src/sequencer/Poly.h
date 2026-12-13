#pragma once
#include "Pattern.h"

namespace fb {
// A mono project stays one lane until the first switch to polyphony.
// Solo keeps the other three lanes on disk, but only plays the first.
struct Poly {
    static constexpr int count = 4;
    enum Mode { mono, poly, solo };
    using Parts = std::array<Pattern::Steps,count>;
    Pattern pattern;
    std::array<Pattern,count-1> harmony;
    std::atomic<int> mode{mono};
    Poly() noexcept {
        for (auto& lane : harmony) lane.loadStarter({});
    }
    int voices() const noexcept { return mode.load() == poly ? count : 1; }
    Pattern& lane(int row) noexcept { return row ? harmony[row-1] : pattern; }
    const Pattern& lane(int row) const noexcept { return row ? harmony[row-1] : pattern; }
    void toggle() noexcept { mode.store(mode.load() == poly ? solo : poly); }
};
}
