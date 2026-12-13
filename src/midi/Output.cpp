#include "Output.h"
#include <algorithm>

namespace fb::midi {
void Output::send(Message message) noexcept {
    if (!routes) return;
    const auto index = write.load(std::memory_order_relaxed);
    if (index - read.load(std::memory_order_acquire) >= capacity) {
        routes = 0;
        fault.store(true);
        cancel();
        return;
    }
    queue[index % capacity] = {stamp + (Time(sample)*1000000 + rate/2)/rate, session, message, lead};
    write.store(index+1,std::memory_order_release);
}

bool Output::peek(unsigned ahead, Event& e) noexcept {
    const auto index = read.load(std::memory_order_relaxed);
    if (ahead >= write.load(std::memory_order_acquire)-index) return false;
    e = queue[(index+ahead) % capacity];
    return true;
}

bool Output::pop(Time now, Event& e) noexcept {
    if (!peek(0,e) || (e.generation == epoch() && e.micros > now)) return false;
    retire(1);
    return true;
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
    const unsigned word = internal && !fault.load() ? settings.load() : 0;
    routes = word & (all | clockBit);
    if (!routes) return;
    sample = 0;
    rate = sampleRate;
    if (session != id) routing.unpack(word);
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
}
