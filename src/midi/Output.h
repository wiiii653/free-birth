#pragma once
#include "Player.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace fb::midi {
// A live channel belongs to exactly one track, even while that track is off.
// Keep file export independent of the connected rig. See ADR 016.
class Routing {
public:
    static constexpr int earliest = -40, latest = 100;
    int channel(int track) const noexcept { return map[track]; }
    void assign(int track, int number) noexcept {
        if (track < 0 || track >= 4 || number < 1 || number > 16) return;
        for (auto& other : map)
            if (other == number) {
                std::swap(other,map[track]);
                return;
            }
        map[track] = number;
    }
    void setOffset(int ms) noexcept { offset = std::clamp(ms,earliest,latest); }
    int offsetMs() const noexcept { return offset; }
    static int baseLead(int frames, int rate) noexcept {
        return int(std::clamp<std::int64_t>(std::int64_t(frames)*1000000/rate,4000,40000));
    }
    int leadMicros(int base) const noexcept { return std::max(1000,base + 1000*offset); }

private:
    friend class Output;
    std::array<int,4> map = std::to_array(channels);
    int offset{};
    // 5 route flags, four 4-bit channels, 8-bit biased offset.
    unsigned pack(unsigned flags) const noexcept {
        unsigned word = (flags & 31u) | (unsigned(offset-earliest) << 21);
        for (int i = 0; i < 4; ++i) word |= unsigned(map[i]-1) << (5+4*i);
        return word;
    }
    void unpack(unsigned word) noexcept {
        for (int i = 0; i < 4; ++i) map[i] = 1 + int((word >> (5+4*i)) & 15u);
        offset = int(word >> 21) + earliest;
    }
};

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
        int baseLead{}; // actual first-block lookahead for independent output timing
    };
    // Port owner only. Change routing while stopped.
    void route(unsigned selection, const Routing& setup) noexcept {
        settings.store(setup.pack(selection));
        fault.store(false);
        cancel();
    }
    void cancel() noexcept { generation.fetch_add(1); }
    bool overloaded() const noexcept { return fault.load(); }
    unsigned epoch() const noexcept { return generation.load(); }

    // Audio only. Pass epoch() captured before the transport request.
    // A concurrent Stop can invalidate that snapshot at any point.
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
    friend class SplitSender;
    // One consumer may inspect later entries, but only retire a common prefix.
    bool peek(unsigned ahead, Event& event) noexcept;
    void retire(unsigned count) noexcept {
        read.store(read.load(std::memory_order_relaxed)+count,std::memory_order_release);
    }
    std::array<Event,capacity> queue{};
    std::atomic<unsigned> write{}, read{}, generation{1}, settings{};
    Routing routing;
    std::atomic<bool> fault{};
    unsigned session{}, routes{}, playing{};
    int rate{}, sample{};
    bool started{};
    Time stamp{}, phase{}, position{}, nextOff{};
    Time nextStamp{}, remainder{};
    int lead{};
    unsigned driftFraction{};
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
        for (int ch = 0; ch < 16; ++ch)
            for (int n = 0; n < 128; ++n)
                if (active[ch][n]) {
                    send(Output::Message{0x80 + ch,n});
                    active[ch][n] = false;
                }
    }
    template<class Send> void pump(Output& output, Output::Time now, Send&& send) {
        pumpFrom(output,send,[&](Output::Event& e) { return output.pop(now,e); });
    }
private:
    friend class SplitSender;
    template<class Send> void check(Output& output, Send&& send) {
        const auto current = output.epoch();
        if (current != session) {
            flush(send);
            session = current;
        }
    }
    template<class Send,class Next> void pumpFrom(Output& output, Send&& send, Next&& next) {
        check(output,send);
        Output::Event e;
        for (unsigned i = 0; i < Output::capacity && next(e); ++i) {
            check(output,send);
            if (e.generation != session) continue;
            const auto m = e.data;
            send(m);
            if (m.status == 0xfa) clock = true;
            if (m.status < 0xf0)
                active[m.status & 15][m.note] = (m.status & 0xf0) == 0x90;
        }
        check(output,send); // Stop may have arrived while the driver was sending.
    }
    unsigned session{};
    bool clock{};
    std::array<std::array<bool,128>,16> active{};
};
}
