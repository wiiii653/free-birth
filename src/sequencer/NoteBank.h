#pragma once
#include "project/Project.h"
#include <deque>

namespace fb {
// Message thread only. Snapshot the whole bank so a multi-row take is one action.
class NoteBank {
    struct Edit {
        int track, slot;
        Bank before, after;
    };
    Engine& engine;
    std::deque<Edit> past, future;
    Edit take{};
    bool overdub = true, started = false, capturing = false;
    Pattern& lane(int t, int row) const {
        return t < 2 ? engine.bass[t].lane(row) : engine.kits[t - 2].lanes[row].pattern;
    }
    void apply(int track, int slot, const Bank& bank) {
        auto& target = engine.tracks[track];
        target.beginEdit(slot);
        for (int r = 0; r < int(bank.lanes.size()); ++r)
            for (int i = 0; i < bank.length && i < Pattern::capacity; ++i)
                lane(track, r).write(i, bank.lanes[r][i], slot);
        target.endEdit(slot);
    }
    void remember(Edit change) {
        if (change.before == change.after) return;
        if (past.size() == 32) past.pop_front();
        past.push_back(std::move(change));
        future.clear();
    }
public:
    explicit NoteBank(Engine& e) : engine(e) {}
    void reset() { past.clear(); future.clear(); capturing = false; }
    bool recording() const { return capturing; }
    Bank snapshot(int track, int slot, int voices = 0) const {
        Bank bank;
        bank.length = engine.tracks[track].lengths[slot].load();
        if (track < 2) {
            if (voices != 1 && voices != Poly::count) voices = engine.bass[track].voices();
            bank.lanes.resize(voices);
        } else bank.lanes.resize(engine.kits[track-2].size());
        for (int r = 0; r < int(bank.lanes.size()); ++r)
            for (int i = 0; i < bank.length; ++i)
                bank.lanes[r][i] = lane(track, r).get(i, slot);
        return bank;
    }
    bool begin(int track, bool layer, bool count) {
        if (capturing) return false;
        int slot = engine.tracks[track].selected();
        take = {track, slot, snapshot(track, slot), {}};
        take.after = take.before;
        started = false;
        overdub = layer;
        capturing = engine.recordNotes(count);
        return capturing;
    }
    void poll() {
        if (!capturing) return;
        auto& b = take.after;
        for (int r = 0; r < int(b.lanes.size()); ++r) {
            for (int i = 0; i < b.length; ++i) {
                Step s;
                if (!engine.player.read(r, i, s)) continue;
                if (!started && !overdub) {
                    for (auto& row : b.lanes) row = {};
                    apply(take.track, take.slot, b);
                }
                started = true;
                if (b.lanes[r][i] == s) continue;
                b.lanes[r][i] = s;
                lane(take.track, r).set(i, s, take.slot);
            }
        }
    }
    void finish() {
        if (!capturing) return;
        engine.player.disarm();
        poll();
        capturing = false;
        remember(std::move(take));
    }
    bool replace(int track, const Bank& part, bool layer) {
        finish();
        const int slot = engine.tracks[track].selected();
        Edit edit{track, slot, snapshot(track, slot), part};
        if (part.length != edit.before.length || part.lanes.size() != edit.before.lanes.size()) return false;
        if (layer)
            for (int r = 0; r < int(part.lanes.size()); ++r)
                for (int i = 0; i < part.length; ++i)
                    if (!part.lanes[r][i].enabled) edit.after.lanes[r][i] = edit.before.lanes[r][i];
        apply(track, slot, edit.after);
        remember(std::move(edit));
        return true;
    }
    bool available(bool redo) const { return !(redo ? future : past).empty(); }
    int move(bool redo) {
        finish();
        auto& from = redo ? future : past;
        auto& to = redo ? past : future;
        if (from.empty()) return -1;
        auto& change = from.back();
        const auto& expected = redo ? change.before : change.after;
        if (snapshot(change.track,change.slot,int(expected.lanes.size())) != expected) return -2;
        const int track = change.track;
        apply(track, change.slot, redo ? change.after : change.before);
        to.push_back(std::move(change));
        from.pop_back();
        return track;
    }
};
}
