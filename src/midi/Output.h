#pragma once
#include "Player.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace fb::midi {
// One audio producer, one port worker. See ADR 015 for invalidation and overflow.
class Output {
public:
    using Time = std::uint64_t;
    static constexpr unsigned clockBit = 16, all = 15, capacity = 1024;
    struct Message {
        int status{}, note{}, velocity{};
        bool operator==(const Message&) const = default;
    };
    struct Event {
        Time micros{};
        unsigned generation{};
        Message data;
    };
    // Port owner only. Change routing while stopped.
    void route(unsigned selection) noexcept {
        mask.store(selection & (all | clockBit));
        fault.store(false);
        cancel();
    }
    void cancel() noexcept { generation.fetch_add(1); }
    bool overloaded() const noexcept { return fault.load(); }
    unsigned epoch() const noexcept { return generation.load(); }

    // Audio only. Capture the epoch before the transport request.
    void block(unsigned id, Time micros, int sampleRate, int frames, unsigned audible,
               bool internal, const std::array<int,2>& parts) noexcept;
    void frame(int offset, int bpm, bool countIn) noexcept;
    void synth(int track, int row, Step step) noexcept;
    void drum(int track, int row, int velocity) noexcept;
    void release(int track, int row) noexcept;
    bool enabled() const noexcept { return routes != 0; } // audio thread only

    // Port thread only. Stale events never wait for their old deadline.
    bool pop(Time now, Event& event) noexcept;

private:
    std::array<Event,capacity> queue{};
    std::atomic<unsigned> write{}, read{}, generation{1}, mask{};
    std::atomic<bool> fault{};
    unsigned session{}, routes{}, playing{};
    int rate{}, sample{};
    bool started{};
    Time stamp{}, phase{}, position{}, nextOff{};
    Time nextStamp{}, lead{}, remainder{};
    void schedule(Time micros, int frames, bool reset) noexcept;
    std::array<std::array<int,drums::rows>,4> held{};
    std::array<std::array<bool,Poly::count>,2> legato{};
    std::array<std::array<Time,drums::rows>,2> ends{};
    void send(Message) noexcept;
    void press(int track, int row, int note, int velocity) noexcept;
};

// Keep a separate ledger of notes actually delivered. Stop works even if no
// further audio callback arrives, or if the queue could not hold a release.
class Sender {
public:
    template<class Send> void flush(Send&& send) {
        if (clock) send(Output::Message{0xfc});
        clock = false;
        for (int t = 0; t < 4; ++t)
            for (int n = 0; n < 128; ++n)
                if (active[t][n]) {
                    send(Output::Message{0x80 + channels[t] - 1,n});
                    active[t][n] = false;
                }
    }
    template<class Send> void pump(Output& output, Output::Time now, Send&& send) {
        auto check = [&] {
            auto current = output.epoch();
            if (current != session) {
                flush(send);
                session = current;
            }
        };
        check();
        Output::Event e;
        for (unsigned i = 0; i < Output::capacity && output.pop(now,e); ++i) {
            check();
            if (e.generation != session) continue;
            const auto m = e.data;
            send(m);
            if (m.status == 0xfa) clock = true;
            if (m.status < 0xf0)
                for (int t = 0; t < 4; ++t)
                    if ((m.status & 15) == channels[t]-1)
                        active[t][m.note] = (m.status & 0xf0) == 0x90;
        }
        check(); // Stop may have arrived while the driver was sending.
    }
private:
    unsigned session{};
    bool clock{};
    std::array<std::array<bool,128>,4> active{};
};
}
