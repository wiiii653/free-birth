#pragma once
#include "Output.h"

namespace fb::midi {
// Session-only choices. A track goes to one device even if its channel changes.
struct Split {
    unsigned second = 12; // both drum kits
    unsigned clock = 1;   // destination mask, gated by the main Clock switch
    bool valid() const noexcept { return second <= Output::all && clock >= 1 && clock <= 3; }
};

// Immutable for one sender lifetime, including the final Stop and note-offs.
// Only sequencer notes and real-time transport reach this worker (ADR 020).
class PortMap {
public:
    PortMap() = default;
    PortMap(const Routing& routing, Split split) : clock(split.clock) {
        for (int i = 0; i < 4; ++i)
            if (split.second & (1u << i))
                secondChannels |= 1u << (routing.channel(i)-1);
    }
    unsigned destinations(Output::Message m) const noexcept {
        if (m.status >= 0xf0) return clock;
        return (secondChannels & (1u << (m.status & 15))) ? 2u : 1u;
    }
    bool operator==(const PortMap&) const = default;
private:
    unsigned secondChannels{}, clock{1};
};
}
