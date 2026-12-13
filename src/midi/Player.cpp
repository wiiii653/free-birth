#include "Player.h"
#include <numbers>

namespace fb::midi {
bool Player::block(Time micros, int frames) noexcept {
    const auto id = generation.load();
    const auto old = writing;
    writing = unsigned(armed.load() >> 1);
    const int selected = target.load();
    const bool reset = id != epoch || selected != track;
    if (reset) {
        release();
        clickLeft = 0;
        epoch = id;
    }
    if (reset || old != writing) stamp = 0;
    track = selected;
    previous = boundary;
    boundary = micros;
    blockSize = frames;
    for (int i = 0; i < 2; ++i) {
        queues[i].limit = queues[i].write.load(std::memory_order_acquire);
        pop(i);
    }
    return reset;
}

void Player::pop(int i) noexcept {
    auto& q = queues[i];
    due[i] = blockSize;
    unsigned pos = q.read.load(std::memory_order_relaxed);
    while (pos != q.limit) {
        const auto e = q.events[pos % capacity];
        if (e.generation == epoch && track >= 0) {
            if (boundary && e.micros > boundary) break;
            next[i] = e;
            const auto dt = previous && e.micros > previous ? e.micros - previous : 0;
            due[i] = int(std::min<Time>(blockSize - 1, (std::min<Time>(dt, 1000000) * rate + 500000) / 1000000));
            ++pos;
            break;
        }
        // A producer can publish a new generation after we snapshot the old one.
        if (e.generation != epoch && e.generation == generation.load()) break;
        ++pos;
    }
    q.read.store(pos, std::memory_order_release);
}

void Player::publish(int row, int i, Step s) noexcept {
    const auto data = unsigned(s.note | (s.velocity << 7) | (s.gate << 14) | ((s.shift + 12) << 21)
                             | (int(s.slide) << 26));
    cells[row][i].store((Time(writing) << 32) | data);
}

bool Player::read(int row, int i, Step& step) const noexcept {
    if (row < 0 || row >= drums::rows || i < 0 || i >= Pattern::capacity) return false;
    const auto w = cells[row][i].load();
    if (!pass || unsigned(w >> 32) != pass) return false;
    step = {int(w & 127), int(w >> 7 & 127), int(w >> 14 & 127), true, false, bool(w & (1u << 26))};
    step.shift = int(w >> 21 & 31) - 12;
    return true;
}

void Player::process(Event e, int cursor, int length, int period, Groove::Time now, Groove::Time nominal) noexcept {
    const int row = rowFor(track, e.note);
    if (row < 0) return;
    if (!e.velocity) {
        if (held == e.note && e.source == source) {
            sustain(now, true);
            held = -1;
            heldNote.store(-1);
            preview = rate;
        }
        return;
    }
    sustain(now, true);
    activity.store((e.source << 16) | (e.velocity << 8) | e.note);
    preview = std::max(preview, rate * 3);
    if (track < 2) {
        held = e.note;
        source = e.source;
        heldNote.store(held);
    }
    if (!writing || cursor < 0 || counting.load()) return;
    steps = length;
    span = period;
    const auto pos = Placement::nearest(now - (nominal - span), span, quantize.load());
    column = (cursor + pos.index) % length;
    active = {track < 2 ? e.note : 36, e.velocity, 60, true};
    active.shift = pos.shift;
    onset = now;
    ties = 0;
    stamp = track < 2 ? writing : 0;
    publish(row, column, active);
}

void Player::sustain(Groove::Time now, bool end) noexcept {
    if (!stamp || now < onset) return;
    // Called at least once per local step, so at most one continuation is due.
    if (now - onset > span && ties + 1 < steps) {
        active.slide = true;
        active.gate = 100;
        publish(0, column, active);
        column = (column + 1) % steps;
        ++ties;
        active.slide = false;
        onset += span;
    }
    active.gate = std::clamp(int((std::min<Groove::Time>(now - onset, span) * 100 + span / 2) / span), 1, 100);
    publish(0, column, active);
    if (end || (active.gate == 100 && ties + 1 == steps)) stamp = 0;
}

void Player::beat(int quarter, bool preroll) noexcept {
    const int mode = clickMode.load();
    if (!preroll && (mode == 0 || (mode == 1 && !writing))) return;
    clickLevel = float(volume.load()) * 0.003f;
    clickLeft = rate / 40;
    clickPhase = 0;
    clickDelta = 2 * std::numbers::pi * (quarter == 0 ? 1760 : 1100) / rate;
}

float Player::click() noexcept {
    if (!clickLeft) return 0;
    clickPhase += clickDelta;
    const float env = float(--clickLeft) / (rate / 40);
    return clickLevel * env * env * float(std::sin(clickPhase));
}
}
