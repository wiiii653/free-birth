#pragma once
#include "Output.h"
#include <optional>

namespace fb::midi {
// Session-only choices. A track goes to one device even if its channel changes.
struct Split {
    unsigned second = 12; // both drum kits
    unsigned clock = 1;   // destination mask, gated by the main Clock switch
    std::optional<int> offsetMs{}; // unset follows the primary offset
    bool valid() const noexcept {
        return second <= Output::all && clock >= 1 && clock <= 3 &&
               (!offsetMs || (*offsetMs >= Routing::earliest && *offsetMs <= Routing::latest));
    }
};

// Immutable for one sender lifetime, including the final Stop and note-offs.
// Only sequencer notes and real-time transport reach a worker (ADR 020).
class PortMap {
public:
    PortMap() = default;
    PortMap(const Routing& routing, Split split) : clock(split.clock) {
        if (split.offsetMs) {
            firstMs = routing.offsetMs();
            secondMs = *split.offsetMs;
        }
        for (int i = 0; i < 4; ++i)
            if (split.second & (1u << i))
                secondChannels |= 1u << (routing.channel(i)-1);
    }
    unsigned destinations(Output::Message m) const noexcept {
        if (m.status >= 0xf0) return clock;
        return (secondChannels & (1u << (m.status & 15))) ? 2u : 1u;
    }
    bool independent() const noexcept { return firstMs != secondMs; }
    Output::Destination destination(int routingOffsetMs) const noexcept {
        return {secondChannels,clock,independent() ? secondMs : routingOffsetMs};
    }
    bool operator==(const PortMap&) const = default;
private:
    unsigned secondChannels{}, clock{1};
    int firstMs{}, secondMs{};
};
} // namespace fb::midi
