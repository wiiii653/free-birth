#pragma once
#include "Poly.h"
#include <array>
#include <vector>
#include <deque>

namespace fb {
// Message thread only. History is local to the active slot.
class PatternEditor {
public:
    explicit PatternEditor(Pattern& data) : pattern(data) {}
    explicit PatternEditor(Poly& data) : pattern(data.pattern), synth(&data) {}
    Pattern::Steps copyVoice(int row) const {
        if (row == 0) return copy();
        if (!synth || row < 0 || row >= Poly::count) return {};
        return snapshot(synth->lane(row));
    }
    Poly::Parts parts() const {
        Poly::Parts result;
        for (int i = 0; i < Poly::count; ++i) result[i] = copyVoice(i);
        return result;
    }
    void pasteVoice(int row, const Pattern::Steps& steps) {
        if (row < 0 || !synth || row >= synth->voices() || steps == copyVoice(row)) return;
        endDrag();
        remember();
        beginBatch();
        apply(synth->lane(row),steps);
        endBatch();
    }
    void pasteParts(const Poly::Parts& steps) {
        if (!synth || steps == parts()) return;
        endDrag();
        remember();
        beginBatch();
        for (int i = 0; i < Poly::count; ++i) apply(synth->lane(i),steps[i]);
        endBatch();
    }
    void beginDrag() { dragging = true; grouped = false; }
    void endDrag() { dragging = grouped = false; }
    void edit(int index, Step step) {
        if (index < 0 || index >= Pattern::capacity || pattern.get(index) == step)
            return;
        if (!grouped || dragIndex != index || dragSlot != pattern.editing) {
            remember();
            grouped = dragging;
            dragIndex = index;
            dragSlot = pattern.editing;
        }
        pattern.set(index, step);
    }
    void mutate(int length, unsigned seed, int amount, bool drum) {
        auto steps = copy();
        auto draw = [&seed](unsigned limit) {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) % limit;
        };
        for (int i = 0; i < std::clamp(length, 0, Pattern::capacity); ++i) {
            auto& step = steps[i];
            if (step.protect || int(draw(100)) >= amount) continue;
            if (!step.enabled || draw(4) == 0) step.enabled = !step.enabled;
            step.velocity = 74 + int(draw(50));
            step.accent = draw(4) == 0;
            if (!drum) {
                constexpr int intervals[]{-12, -5, 0, 7, 12};
                step.note = std::clamp(step.note + intervals[draw(5)], Pattern::minNote, Pattern::maxNote);
            }
        }
        replace(steps);
    }
    void reset() {
        endDrag();
        for (auto& h : undoStack) h.clear();
        for (auto& h : redoStack) h.clear();
    }
    void paste(const Pattern::Steps& steps) { replace(steps); }
    Pattern::Steps copy() const { return snapshot(pattern); }
    void clear() { replace({}); }
    void restore() { replace(pattern.starter()); }
    bool canUndo() { return !past().empty(); }
    bool canRedo() { return !future().empty(); }
    void undo() { move(past(), future()); }
    void redo() { move(future(), past()); }

private:
    using Snapshot = std::array<Step, Pattern::capacity>;
    using Packed = std::array<Pattern::Packed, Pattern::capacity>;
    using History = std::deque<std::vector<Packed>>;
    Pattern& pattern;
    Poly* synth = nullptr;
    std::array<History, Pattern::slots> undoStack, redoStack;
    History& past() { return undoStack[pattern.editing]; }
    History& future() { return redoStack[pattern.editing]; }
    bool dragging = false, grouped = false;
    int dragIndex = -1, dragSlot = -1;

    static Snapshot snapshot(const Pattern& data) {
        Snapshot result;
        for (int i = 0; i < Pattern::capacity; ++i)
            result[i] = data.get(i);
        return result;
    }
    std::vector<Packed> packed() const {
        std::vector<Packed> result(synth ? Poly::count : 1);
        for (int r = 0; r < int(result.size()); ++r) {
            auto& lane = synth ? synth->lane(r) : pattern;
            for (int i = 0; i < Pattern::capacity; ++i)
                result[r][i] = Pattern::pack(lane.get(i));
        }
        return result;
    }
    void beginBatch() noexcept { pattern.beginWrite(pattern.editing); }
    void endBatch() noexcept { pattern.endWrite(pattern.editing); }
    static void apply(Pattern& lane, const Snapshot& data) {
        for (int i = 0; i < Pattern::capacity; ++i)
            lane.write(i, data[i], lane.editing);
    }
    void remember() {
        if (past().size() == 128)
            past().pop_front();
        past().push_back(packed());
        future().clear();
    }
    void replace(const Snapshot& data) {
        endDrag();
        if (snapshot(pattern) == data)
            return;
        remember();
        beginBatch();
        apply(pattern,data);
        endBatch();
    }
    void move(History& from, History& to) {
        grouped = false; // A physical drag may continue after a keyboard undo.
        if (from.empty())
            return;
        to.push_back(packed());
        beginBatch();
        for (int r = 0; r < int(from.back().size()); ++r) {
            auto& lane = synth ? synth->lane(r) : pattern;
            for (int i = 0; i < Pattern::capacity; ++i)
                lane.write(i, Pattern::unpack(from.back()[r][i]), lane.editing);
        }
        endBatch();
        from.pop_back();
    }
};
}
