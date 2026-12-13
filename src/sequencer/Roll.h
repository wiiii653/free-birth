#pragma once
#include "Pattern.h"
#include <bitset>

namespace fb {
// A message-thread working copy. A gesture publishes only the final valid phrase.
struct Roll {
    using Mask = std::bitset<Pattern::capacity>;
    enum class Field { velocity, gate, chance, shift, hits };
    enum class Scale { chromatic, major, minor, dorian, pentatonic };
    Pattern::Steps steps{};
    int length = 16;
    Mask selected;

    bool valid(int i) const { return i >= 0 && i < length && i < Pattern::capacity; }
    bool on(int i) const { return valid(i) && steps[i].enabled; }
    bool tied(int i) const {
        return on(i) && on(i + 1) && steps[i].slide && steps[i].note == steps[i + 1].note
            && steps[i + 1].ratchets == 1;
    }
    int head(int i) const {
        while (i > 0 && tied(i - 1)) --i;
        return i;
    }
    int tail(int i) const {
        while (tied(i)) ++i;
        return i;
    }
    int first() const {
        for (int i = 0; valid(i); ++i) if (selected[i]) return i;
        return -1;
    }
    int last() const {
        for (int i = std::min(length,Pattern::capacity) - 1; i >= 0; --i) if (selected[i]) return i;
        return -1;
    }
    void select(int i, bool add = false) {
        if (!add) selected.reset();
        if (!on(i)) return;
        const bool include = !add || !selected[i];
        const int end = tail(i);
        for (int j = head(i); j <= end; ++j) selected[j] = include;
    }
    void range(int a, int b) {
        selected.reset();
        if (b < a) std::swap(a, b);
        for (int i = std::max(0, a); i <= b && valid(i); ++i)
            if (on(i)) selected[i] = true;
        expandTies();
    }
    void expandTies() {
        for (int i = 0; valid(i); ++i) {
            if (!on(i)) selected[i] = false;
            if (!selected[i]) continue;
            const int end = tail(i);
            for (int j = head(i); j <= end; ++j) selected[j] = true;
            i = end;
        }
    }
    bool draw(int i, int note) {
        if (!valid(i) || on(i) || note < Pattern::minNote || note > Pattern::maxNote) return false;
        steps[i].enabled = true;
        steps[i].note = note;
        select(i);
        return true;
    }
    void erase() {
        for (int i = 0; valid(i); ++i) if (selected[i]) steps[i] = {};
        selected.reset();
    }
private:
    // Preserve unselected hits, including those in the gaps of a sparse selection.
    bool place(const Roll& source, int offset, int semitones, bool move) {
        if (source.selected.none()) return false;
        for (int i = 0; source.valid(i); ++i) {
            if (!source.selected[i]) continue;
            const int target = i + offset;
            const int pitch = source.steps[i].note + semitones;
            if (!valid(target) || pitch < Pattern::minNote || pitch > Pattern::maxNote
                || (on(target) && !(move && selected[target]))) return false;
        }
        if (move) erase();
        selected.reset();
        for (int i = 0; source.valid(i); ++i) {
            if (!source.selected[i]) continue;
            steps[i + offset] = source.steps[i];
            steps[i + offset].note += semitones;
            selected[i + offset] = true;
        }
        expandTies();
        return true;
    }
public:
    bool move(int delta, int pitch) {
        if (delta < -64 || delta > 64 || pitch < -60 || pitch > 60) return false;
        const auto source = *this;
        return place(source, delta, pitch, true);
    }
    bool paste(const Roll& source, int at) {
        if (!valid(at)) return false;
        const auto copy = source;
        return place(copy, at - copy.first(), 0, false);
    }
    bool duplicate() { return paste(*this, last() + 1); }

    // Resize a single note. Interior continuations must not re-trigger ratchets.
    bool resize(int i, int end, int gate) {
        if (!on(i) || !valid(end) || end < head(i)) return false;
        const int begin = head(i), old = tail(i);
        for (int j = old + 1; j <= end; ++j) if (on(j)) return false;
        const bool outgoing = steps[old].slide;
        for (int j = end + 1; j <= old; ++j) steps[j] = {};
        for (int j = old + 1; j <= end; ++j) {
            steps[j] = steps[old];
            steps[j].ratchets = 1;
        }
        for (int j = begin; j < end; ++j) {
            steps[j].gate = 100;
            steps[j].slide = true;
        }
        steps[end].gate = std::clamp(gate, 1, 100);
        steps[end].slide = outgoing;
        select(begin);
        return true;
    }
    void change(Field field, int value) {
        for (int i = 0; valid(i); ++i) {
            if (!selected[i]) continue;
            auto& s = steps[i];
            switch (field) {
                case Field::velocity: s.velocity = std::clamp(value, 1, 127); break;
                case Field::gate: if (!tied(i)) s.gate = std::clamp(value, 1, 100); break;
                case Field::chance: s.probability = std::clamp(value, 0, 100); break;
                case Field::shift: s.shift = std::clamp(value, -12, 12); break;
                case Field::hits: if (!tied(i - 1)) s.ratchets = std::clamp(value, 1, 4); break;
            }
        }
        expandTies();
    }
    void toggle(bool slide) {
        const int i = first();
        if (i < 0) return;
        const bool value = !(slide ? steps[tail(i)].slide : steps[i].accent);
        for (int j = i; valid(j); ++j) if (selected[j]) {
            if (!slide) steps[j].accent = value;
            else if (!tied(j)) steps[j].slide = value;
        }
        expandTies();
    }
    static bool inScale(int note, int root, Scale scale) {
        constexpr const char* intervals[]{"111111111111", "101011010101", "101101011010",
                                          "101101010110", "100101010010"};
        if (int(scale) < 0 || int(scale) >= 5 || root < 0 || root >= 12) return false;
        return intervals[int(scale)][(note % 12 - root + 24) % 12] == '1';
    }
    static int nearest(int note, int root, Scale scale) {
        for (int d = 0; d < 12; ++d)
            for (int n : {note - d, note + d})
                if (n >= Pattern::minNote && n <= Pattern::maxNote && inScale(n, root, scale)) return n;
        return note;
    }
    void tune(int root, Scale scale) {
        for (int i = 0; valid(i); ++i) if (selected[i]) steps[i].note = nearest(steps[i].note, root, scale);
        expandTies();
    }
};
}
