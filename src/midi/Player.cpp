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
    if (reset || old != writing) for (auto& f : fingers) f.recording = false;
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

void Player::refreshHeld() noexcept {
    held = -1;
    Time newest = 0;
    for (int i = 0; i < Poly::count; ++i) {
        const auto& f = fingers[i];
        heldNotes[i].store(f.note);
        if (f.note >= 0 && f.order > newest) {
            newest = f.order;
            held = f.note;
        }
    }
    heldNote.store(held);
}

int Player::process(Event e, int cursor, int length, int period, Groove::Time now,
                    Groove::Time nominal, int limit) noexcept {
    int row = rowFor(track,e.note);
    if (row < 0) return -1;
    if (track < 2) {
        // Retrigger the same key first, otherwise use a free lane or the oldest held key.
        int matching = -1, freeRow = -1, oldest = 0;
        limit = std::clamp(limit,1,Poly::count);
        for (int i = 0; i < (e.velocity ? limit : Poly::count); ++i) {
            const auto& f = fingers[i];
            if (f.note == e.note && f.source == e.source) matching = i;
            if (f.note < 0 && freeRow < 0) freeRow = i;
            if (f.order < fingers[oldest].order) oldest = i;
        }
        if (!e.velocity && matching < 0) return -1;
        row = matching >= 0 ? matching : freeRow >= 0 ? freeRow : oldest;
        extend(row,now,true);
        auto& f = fingers[row];
        f = {};
        if (e.velocity) {
            f.note = e.note;
            f.source = e.source;
            f.order = ++order;
        }
        refreshHeld();
        if (!e.velocity) {
            preview = rate;
            return row;
        }
    } else if (!e.velocity) return -1;
    activity.store((e.source << 16) | (e.velocity << 8) | e.note);
    preview = std::max(preview, rate * 3);
    if (!writing || cursor < 0 || counting.load()) return row;
    const auto pos = Placement::nearest(now - (nominal - period), period, quantize.load());
    const int column = (cursor + pos.index) % length;
    Step active{track < 2 ? e.note : 36, e.velocity, 60, true};
    active.shift = pos.shift;
    if (track < 2) {
        auto& f = fingers[row];
        f.column = column;
        f.steps = length;
        f.span = period;
        f.active = active;
        f.onset = now;
        f.recording = true;
    }
    publish(row,column,active);
    return row;
}

void Player::sustain(Groove::Time now, bool end) noexcept {
    for (int row = 0; row < Poly::count; ++row) extend(row,now,end);
}

void Player::extend(int row, Groove::Time now, bool end) noexcept {
    auto& f = fingers[row];
    if (!f.recording || now < f.onset) return;
    if (now - f.onset > f.span && f.ties + 1 < f.steps) {
        f.active.slide = true;
        f.active.gate = 100;
        publish(row,f.column,f.active);
        f.column = (f.column + 1) % f.steps;
        ++f.ties;
        f.active.slide = false;
        f.onset += f.span;
    }
    f.active.gate = std::clamp(int((std::min<Groove::Time>(now - f.onset,f.span) * 100
                                  + f.span / 2) / f.span),1,100);
    publish(row,f.column,f.active);
    if (end || (f.active.gate == 100 && f.ties + 1 == f.steps)) f.recording = false;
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
