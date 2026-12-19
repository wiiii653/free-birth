#pragma once
#include "audio/Engine.h"
#include <array>
#include <deque>

namespace fb {
// Message thread only. Pattern and automation editors own separate histories.
struct Session {
    Song song;
    midi::Mapping mapping;
    std::array<int, 4> gain{}, pan{}, mute{}, solo{}, delaySend{}, reverbSend{};
    std::array<fx::Crunch::Settings, 4> crunch{};
    std::array<int, fx::count> knobs{};
    std::array<acid::Patch, 2> synths{};
    std::array<chip::Settings, 2> chips{};
    fx::bus::Patch sound = fx::bus::defaults;
    int master{}, tempo{}, swing{}, seed{}, division{}, bypass{};
    bool operator==(const Session&) const = default;
    static Session read(const Engine& e) {
        Session s;
        s.song = e.timeline.read();
        s.mapping = e.mapping;
        s.sound = e.effects.sound.read();
        for (int i = 0; i < 2; ++i) {
            s.synths[i] = e.bass[i].synth.read();
            s.chips[i] = e.bass[i].chip.read();
        }
        for (int i = 0; i < 4; ++i) {
            s.gain[i] = e.tracks[i].gain.load();
            s.pan[i] = e.tracks[i].pan.load();
            s.mute[i] = e.tracks[i].muted.load();
            s.solo[i] = e.tracks[i].solo.load();
            s.delaySend[i] = e.tracks[i].delaySend.load();
            s.reverbSend[i] = e.tracks[i].reverbSend.load();
            s.crunch[i] = e.tracks[i].crunch.read();
        }
        for (int i = 0; i < fx::count; ++i) s.knobs[i] = e.effects.values[i].load();
        s.master = e.gainDb();
        s.tempo = e.bpm();
        s.swing = e.swing.load();
        s.seed = e.seed.load();
        s.division = e.effects.division.load();
        s.bypass = e.effects.bypass.load();
        return s;
    }
    void apply(Engine& e) const {
        e.timeline.apply(song);
        e.mapping = mapping;
        e.effects.sound.apply(sound);
        for (int i = 0; i < 2; ++i) {
            for (int j = 0; j < acid::count; ++j)
                e.bass[i].synth.set(acid::Param(j), int(synths[i][j]));
            e.bass[i].chip.apply(chips[i]);
        }
        for (int i = 0; i < 4; ++i) {
            e.tracks[i].gain.store(gain[i]);
            e.tracks[i].pan.store(pan[i]);
            e.tracks[i].muted.store(mute[i]);
            e.tracks[i].solo.store(solo[i]);
            e.tracks[i].delaySend.store(delaySend[i]);
            e.tracks[i].reverbSend.store(reverbSend[i]);
            e.tracks[i].crunch.apply(crunch[i]);
        }
        for (int i = 0; i < fx::count; ++i) e.effects.values[i].store(knobs[i]);
        e.setGain(master);
        e.setTempo(tempo);
        e.swing.store(swing);
        e.seed.store(seed);
        e.effects.division.store(division);
        e.effects.bypass.store(bypass);
    }
    static void control(Engine& e, int i, int value) {
        auto scale = [value](int lo, int hi) { return lo + ((hi - lo) * value + 63) / 127; };
        if (i < 0 || i >= midi::Mapping::targets || value < 0 || value > 127) return;
        if (i < 4) e.tracks[i].gain.store(scale(-60, 6));
        else if (i < 8) e.tracks[i - 4].pan.store(scale(-100, 100));
        else {
            auto r = fx::ranges[i - 8];
            e.effects.values[i - 8].store(scale(r.low, r.high));
        }
    }
};

class SessionHistory {
    Session current;
    std::deque<Session> past, future;
public:
    void reset(const Engine& e) {
        current = Session::read(e);
        past.clear();
        future.clear();
    }
    void record(const Engine& e) {
        auto next = Session::read(e);
        if (next == current) return;
        if (past.size() == 128) past.pop_front();
        past.push_back(current);
        current = next;
        future.clear();
    }
    bool canUndo() const { return !past.empty(); }
    bool canRedo() const { return !future.empty(); }
    void move(Engine& e, bool redo) {
        record(e);
        auto& from = redo ? future : past;
        auto& to = redo ? past : future;
        if (from.empty()) return;
        to.push_back(current);
        current = from.back();
        from.pop_back();
        current.apply(e);
    }
};
}
