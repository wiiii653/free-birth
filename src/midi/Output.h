#pragma once
#include "Player.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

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
        offset = int((word >> 21) & 255u) + earliest;
    }
};

// One audio producer, one queue and one consumer per output port. See ADR 031.
class Output {
public:
    using Time = std::uint64_t;
    static constexpr unsigned clockBit = 16, all = 15, capacity = 1024;
    static constexpr unsigned ports = 2;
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
    struct Destination {
        unsigned secondChannels{}; // wire channel bits routed to output 2
        unsigned clock{1};         // transport destination mask, 1..3
        int secondMs{};            // absolute offset for output 2
        bool operator==(const Destination&) const = default;
    };
    struct PortQueue {
        explicit PortQueue(std::shared_ptr<std::atomic<unsigned>> sharedGeneration)
            : generation(std::move(sharedGeneration)) {}
        std::array<Event,capacity> queue{};
        std::atomic<unsigned> write{}, read{};
        std::shared_ptr<std::atomic<unsigned>> generation;
        std::atomic<bool> fault{};
        bool pop(Time now, Event& event) noexcept;
        bool peek(unsigned ahead, Event& event) noexcept;
        void retire(unsigned count) noexcept {
            read.store(read.load(std::memory_order_relaxed)+count,std::memory_order_release);
        }
    };

    Output();
    ~Output();
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;

    // Port owner only. Change routing while stopped.
    void route(unsigned selection, const Routing& setup) noexcept;
    void route(unsigned selection, const Routing& setup, const Destination& destination) noexcept;
    void cancel() noexcept;
    bool overloaded() const noexcept { return overloaded(0) || overloaded(1); }
    bool overloaded(unsigned port) const noexcept;
    unsigned epoch() const noexcept;
    std::shared_ptr<PortQueue> queue(unsigned port) const;
    // Message thread only: replace a queue after its worker was abandoned.
    // Old queues stay alive for the engine lifetime so an in-flight audio send
    // can never touch freed memory; abandoned workers keep their own reference too.
    void renewQueue(unsigned port);

    // Audio only. Pass epoch() captured before the transport request.
    // A concurrent Stop can invalidate that snapshot at any point.
    void block(unsigned id, Time micros, int sampleRate, int frames, unsigned audible,
               bool internal, const std::array<int,2>& parts) noexcept;
    void frame(int offset, int bpm, bool countIn) noexcept;
    void synth(int track, int row, Step step) noexcept;
    void drum(int track, int row, int velocity) noexcept;
    void release(int track, int row) noexcept;
    bool enabled() const noexcept { return routes != 0; } // audio thread only

    // Single-output compatibility consumer (output 1). Port workers consume
    // their own queues through PortChannel.
    bool pop(Time now, Event& event) noexcept;
    bool pop(unsigned port, Time now, Event& event) noexcept;

private:
    std::shared_ptr<std::atomic<unsigned>> transportGeneration;
    std::array<std::shared_ptr<PortQueue>,ports> current;
    std::array<std::atomic<PortQueue*>,ports> active{};
    std::vector<std::shared_ptr<PortQueue>> retired;
    std::atomic<std::uint64_t> settings{};
    Routing routing;
    unsigned session{}, routes{}, playing{};
    unsigned secondChannels{}, clockMask{1};
    int secondMs{};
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
    static Time secondDeadline(Time first, int baseLead, int firstMs, int secondMs) noexcept;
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
    // Record a message only after the device call returned.
    void record(Output::Message m) noexcept {
        if (m.status == 0xfa) clock = true;
        if (m.status < 0xf0)
            active[m.status & 15][m.note] = (m.status & 0xf0) == 0x90;
    }
    template<class Send> void pump(Output& output, Output::Time now, Send&& send) {
        check(output,send);
        Output::Event e;
        for (unsigned i = 0; i < Output::capacity && output.pop(now,e); ++i) {
            const bool accepting = check(output,send);
            if (!accepting || e.generation != session) continue;
            const auto m = e.data;
            send(m);
            record(m);
        }
        check(output,send); // Stop may have arrived while the driver was sending.
    }
private:
    friend class PortChannel;
    template<class Send> bool check(Output& output, Send&& send) {
        const auto current = output.epoch();
        const bool failed = output.overloaded(0);
        if (failed) {
            if (!faulted) {
                flush(send);
                faulted = true;
                faultEpoch = current;
            }
            return false;
        }
        if (faulted) {
            flush(send);
            if (current == faultEpoch) return false;
            faulted = false;
            session = current;
        } else if (current != session) {
            flush(send);
            session = current;
        }
        return true;
    }
    unsigned session{};
    unsigned faultEpoch{};
    bool faulted{};
    bool clock{};
    std::array<std::array<bool,128>,16> active{};
};
} // namespace fb::midi
