#include "Output.h"
#include <algorithm>

namespace fb::midi {
namespace {
constexpr unsigned secondChannelsShift = 29;
constexpr unsigned clockShift = 45;
constexpr unsigned secondMsShift = 47;
constexpr unsigned long long channelMask = 0xffffull;
constexpr unsigned long long clockValueMask = 3ull;
constexpr unsigned long long offsetMask = 0xffull;
}

bool Output::PortQueue::peek(unsigned ahead, Event& event) noexcept {
    const auto index = read.load(std::memory_order_relaxed);
    if (ahead >= write.load(std::memory_order_acquire)-index) return false;
    event = queue[(index+ahead) % capacity];
    return true;
}

bool Output::PortQueue::pop(Time now, Event& event) noexcept {
    if (!peek(0,event)) return false;
    if (event.generation == epoch.load(std::memory_order_acquire) && event.micros > now) return false;
    retire(1);
    return true;
}

Output::Output() {
    for (unsigned p = 0; p < ports; ++p) {
        current[p] = std::make_shared<PortQueue>();
        active[p].store(current[p].get(),std::memory_order_release);
    }
}

Output::~Output() = default;

void Output::route(unsigned selection, const Routing& setup) noexcept {
    route(selection,setup,Destination{0,1,setup.offsetMs()});
}

void Output::route(unsigned selection, const Routing& setup, const Destination& destination) noexcept {
    const unsigned lower = setup.pack(selection);
    const unsigned secondChannelsWord = destination.secondChannels & unsigned(channelMask);
    const unsigned clockWord = (destination.clock >= 1 && destination.clock <= 3) ? destination.clock : 1u;
    const unsigned secondMsWord = unsigned(std::clamp(destination.secondMs,Routing::earliest,Routing::latest)
                                           - Routing::earliest);
    const std::uint64_t word = std::uint64_t(lower)
        | (std::uint64_t(secondChannelsWord) << secondChannelsShift)
        | (std::uint64_t(clockWord) << clockShift)
        | (std::uint64_t(secondMsWord) << secondMsShift);
    settings.store(word,std::memory_order_release);
    for (unsigned p = 0; p < ports; ++p)
        if (auto* q = active[p].load(std::memory_order_acquire)) q->fault.store(false,std::memory_order_release);
    cancel();
}

void Output::cancel() noexcept {
    for (unsigned p = 0; p < ports; ++p)
        if (auto* q = active[p].load(std::memory_order_acquire))
            q->epoch.fetch_add(1,std::memory_order_release);
}

bool Output::overloaded(unsigned port) const noexcept {
    if (port >= ports) return false;
    const auto* q = active[port].load(std::memory_order_acquire);
    return q && q->fault.load(std::memory_order_acquire);
}

unsigned Output::epoch(unsigned port) const noexcept {
    if (port >= ports) return 0;
    const auto* q = active[port].load(std::memory_order_acquire);
    return q ? q->epoch.load(std::memory_order_acquire) : 0;
}

std::shared_ptr<Output::PortQueue> Output::queue(unsigned port) const {
    if (port >= ports) return {};
    return current[port];
}

void Output::renewQueue(unsigned port) {
    if (port >= ports) return;
    const unsigned epoch = current[port] ? current[port]->epoch.load(std::memory_order_acquire) : 1;
    auto fresh = std::make_shared<PortQueue>();
    fresh->epoch.store(epoch,std::memory_order_relaxed);
    retired.push_back(current[port]);
    current[port] = std::move(fresh);
    active[port].store(current[port].get(),std::memory_order_release);
}

Output::Time Output::secondDeadline(Time first, int baseLead, int firstMs, int secondMs) noexcept {
    const int delta = std::max(1000,baseLead + 1000*secondMs)
                    - std::max(1000,baseLead + 1000*firstMs);
    if (delta >= 0) return first + Time(delta);
    return first - std::min(first,Time(-delta));
}

void Output::send(Message message) noexcept {
    if (!routes) return;
    unsigned destination = 0;
    if (message.status >= 0xf0) destination = clockMask;
    else destination = (secondChannels & (1u << (message.status & 15))) ? 2u : 1u;
    if (!destination) return;
    const Time micros = stamp + (Time(sample)*1000000 + rate/2)/rate;
    for (unsigned p = 0; p < ports; ++p) {
        if (!(destination & (1u << p))) continue;
        auto* q = active[p].load(std::memory_order_acquire);
        if (!q || q->fault.load(std::memory_order_relaxed)) continue;
        const auto index = q->write.load(std::memory_order_relaxed);
        if (index - q->read.load(std::memory_order_acquire) >= capacity) {
            q->fault.store(true,std::memory_order_release);
            q->epoch.fetch_add(1,std::memory_order_release);
            continue;
        }
        const Time deadline = p == 0 ? micros
            : secondDeadline(micros,lead,routing.offsetMs(),secondMs);
        q->queue[index % capacity] = {deadline,portEpoch[p],message,lead};
        q->write.store(index+1,std::memory_order_release);
    }
}

bool Output::pop(Time now, Event& event) noexcept {
    return pop(0,now,event);
}

bool Output::pop(unsigned port, Time now, Event& event) noexcept {
    if (port >= ports) return false;
    const auto* q = active[port].load(std::memory_order_acquire);
    return q && const_cast<PortQueue*>(q)->pop(now,event);
}

// Keep a sample-based timeline across callbacks. A short lookahead absorbs
// delivery jitter. Slowly correct drift against the driver's callback time.
void Output::schedule(Time micros, int frames, bool reset) noexcept {
    const Time span = Time(frames)*1000000;
    if (reset) {
        lead = Routing::baseLead(frames,rate);
        nextStamp = micros + lead;
        driftFraction = 0;
        remainder = 0;
    }
    const Time target = micros + lead;
    const Time drift = target > nextStamp ? target-nextStamp : nextStamp-target;
    // Carry fractional microseconds of the 0.5% drift budget so very
    // short callbacks still correct the clock. Never bank unused whole units.
    const Time budget = span + driftFraction;
    const Time divisor = Time(rate)*200;
    const Time limit = std::min<Time>(100,budget/divisor);
    driftFraction = unsigned(budget%divisor);
    const Time correction = std::min(limit,drift/128);
    if (nextStamp < micros) {
        // A stall consumed the lookahead. Re-anchor instead of bursting late events.
        stamp = target;
        remainder = 0;
    } else {
        const auto adjusted = target > nextStamp ? nextStamp+correction : nextStamp-correction;
        stamp = std::max(micros,adjusted);
    }
    nextStamp = stamp + (span+remainder)/rate;
    remainder = (span+remainder)%rate;
    // Shift only the outgoing deadlines. A delayed route must not hide a
    // stalled callback, and advancing the output must not reset clock phase.
    const int shift = routing.leadMicros(lead) - lead;
    if (shift >= 0) stamp += Time(shift);
    else stamp -= std::min(stamp,Time(-shift));
}

void Output::block(unsigned id, Time micros, int sampleRate, int frames, unsigned audible,
                   bool internal, const std::array<int,2>& parts) noexcept {
    // Stop normally invalidates before the next block. Also cover a direct
    // switch to external sync or rendering a stem on this same engine.
    if (sampleRate <= 0 || frames <= 0) internal = false;
    if (!internal && routes && session == id) cancel();
    const std::uint64_t word = internal ? settings.load(std::memory_order_acquire) : 0;
    const unsigned lower = unsigned(word);
    routes = lower & (all | clockBit);
    if (!routes) return;
    sample = 0;
    rate = sampleRate;
    if (session != id) {
        routing.unpack(lower);
        secondChannels = unsigned((word >> secondChannelsShift) & channelMask);
        clockMask = unsigned((word >> clockShift) & clockValueMask);
        if (!clockMask) clockMask = 1;
        secondMs = int((word >> secondMsShift) & offsetMask) + Routing::earliest;
        for (unsigned p = 0; p < ports; ++p)
            if (const auto* q = active[p].load(std::memory_order_acquire))
                portEpoch[p] = q->epoch.load(std::memory_order_acquire);
    }
    schedule(micros,frames,session != id);
    if (session != id) {
        session = id;
        started = false;
        phase = Time(125) * rate;
        position = nextOff = 0;
        held = {};
        legato = {};
        ends = {};
    }
    playing = routes & audible;
    for (int t = 0; t < 4; ++t) {
        int first = !(playing & (1u << t)) ? 0 : t < 2 ? parts[t] : drums::rows;
        for (int r = first; r < (t < 2 ? Poly::count : drums::rows); ++r) release(t,r);
    }
}

void Output::frame(int offset, int bpm, bool countIn) noexcept {
    sample = offset;
    const Time pulse = Time(125)*rate;
    const bool due = phase >= pulse;
    if (due) phase -= pulse;
    phase += bpm*50;
    if (countIn) return;
    if (routes & clockBit) {
        if (!started) send({0xfa});
        if (due) send({0xf8});
    }
    started = true;
    ++position;
    if (nextOff && position >= nextOff) {
        nextOff = 0;
        for (int t = 0; t < 2; ++t)
            for (int r = 0; r < drums::rows; ++r) {
                const auto end = ends[t][r];
                if (!end) continue;
                if (end <= position) release(t+2,r);
                else if (!nextOff || end < nextOff) nextOff = end;
            }
    }
}

void Output::release(int t, int r) noexcept {
    if (!routes) return;
    if (t >= 2) ends[t-2][r] = 0;
    else legato[t][r] = false;
    const auto note = held[t][r];
    if (!note) return;
    held[t][r] = 0;
    if (t < 2)
        for (int i = 0; i < Poly::count; ++i)
            if (held[t][i] == note) return;
    send({0x80 + routing.channel(t)-1,note});
}

void Output::press(int t, int r, int note, int velocity) noexcept {
    release(t,r);
    if (t < 2)
        for (int i = 0; i < Poly::count; ++i)
            if (held[t][i] == note) {
                send({0x80 + routing.channel(t)-1,note});
                break;
            }
    held[t][r] = note;
    send({0x90 + routing.channel(t)-1,note,velocity});
}

void Output::synth(int t, int r, Step s) noexcept {
    if (!routes || !(playing & (1u << t))) return;
    if (!s.enabled || s.note < Pattern::minNote || s.note > Pattern::maxNote || s.velocity <= 0)
        return release(t,r);
    if (!legato[t][r] || held[t][r] != s.note || s.ratchets > 1)
        press(t,r,s.note,s.velocity);
    legato[t][r] = s.slide;
}

void Output::drum(int t, int r, int velocity) noexcept {
    if (!routes || !(playing & (1u << t))) return;
    if (velocity <= 0) return release(t,r);
    if (r == drums::open || r == drums::closed)
        release(t,r == drums::open ? drums::closed : drums::open);
    press(t,r,notes[r],velocity);
    auto& end = ends[t-2][r];
    end = position + (rate*30+500)/1000;
    if (!nextOff || end < nextOff) nextOff = end;
}
} // namespace fb::midi
