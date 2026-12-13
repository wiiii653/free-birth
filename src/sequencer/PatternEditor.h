#pragma once
#include "Pattern.h"
#include <deque>

namespace fb {
// Message thread only. History is local to the 16-step editor.
class PatternEditor {
public:
    explicit PatternEditor(Pattern& data) : pattern(data) {}
    void beginDrag() { dragging = true; grouped = false; }
    void endDrag() { dragging = grouped = false; }
    void edit(int index, Step step) {
        if (index < 0 || index >= Clock::steps || pattern.get(index) == step)
            return;
        if (!grouped || dragIndex != index) {
            remember();
            grouped = dragging;
            dragIndex = index;
        }
        pattern.set(index, step);
    }
    void clear() { replace({}); }
    void restore() { replace(snapshot(Pattern{})); }
    bool canUndo() const { return !past.empty(); }
    bool canRedo() const { return !future.empty(); }
    void undo() { move(past, future); }
    void redo() { move(future, past); }

private:
    using Snapshot = std::array<Step, Clock::steps>;
    using History = std::deque<Snapshot>;
    Pattern& pattern;
    History past, future;
    bool dragging = false, grouped = false;
    int dragIndex = -1;

    static Snapshot snapshot(const Pattern& data) {
        Snapshot result;
        for (int i = 0; i < Clock::steps; ++i)
            result[i] = data.get(i);
        return result;
    }
    void apply(const Snapshot& data) {
        for (int i = 0; i < Clock::steps; ++i)
            pattern.set(i, data[i]);
    }
    void remember() {
        if (past.size() == 128)
            past.pop_front();
        past.push_back(snapshot(pattern));
        future.clear();
    }
    void replace(const Snapshot& data) {
        endDrag();
        if (snapshot(pattern) == data)
            return;
        remember();
        apply(data);
    }
    void move(History& from, History& to) {
        grouped = false; // A physical drag may continue after a keyboard undo.
        if (from.empty())
            return;
        to.push_back(snapshot(pattern));
        apply(from.back());
        from.pop_back();
    }
};
}
