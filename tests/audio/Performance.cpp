#include "audio/Engine.h"
#include <memory>
#include "sequencer/PatternEditor.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>

using namespace fb;

TEST_CASE("swung ratchets fall on absolute rational offsets and return to the straight pair") {
    for (int rate : {8000, 44100, 48000, 96000}) {
        for (int bpm : {137, 300}) {
            Clock clock;
            clock.prepare(rate);
            clock.setSwing(69);
            clock.setTempo(bpm);
            clock.play();
            int pulses = 0;
            constexpr int offsets[]{0, 3, 4, 6, 8, 9};
            for (int frame = 0; pulses < 6 * 128; ++frame) {
                const bool edge = clock.tick();
                if (clock.slice() < 0) continue;
                const int step = pulses / 6;
                const int offset = offsets[pulses % 6];
                const auto ticks = (100 * (step / 2) + (step % 2 ? 69 : 0)) * 12
                                 + offset * (step % 2 ? 31 : 69);
                const auto expected = (ticks * 15LL * rate + bpm * 600 - 1) / (bpm * 600);
                REQUIRE(frame == expected);
                REQUIRE(clock.slice() == offset);
                REQUIRE(edge == (offset == 0));
                ++pulses;
            }
        }
    }
}

TEST_CASE("swing changes latch on pairs and gate progress follows tempo within a ratchet") {
    Clock c;
    c.prepare(48000);
    c.setTempo(120);
    c.setSwing(60);
    c.play();
    REQUIRE(c.tick());
    c.setSwing(75);
    for (int i = 1; i <= 21000; ++i) {
        const bool edge = c.tick();
        if (i == 1799) CHECK_FALSE(c.pastGate(50, 0, 2));
        if (i == 1800) CHECK(c.pastGate(50, 0, 2));
        if (i == 5399) CHECK_FALSE(c.pastGate(50, 1, 2));
        if (i == 5400) CHECK(c.pastGate(50, 1, 2));
        if (edge || i == 7200 || i == 12000 || i == 21000)
            REQUIRE(edge == (i == 7200 || i == 12000 || i == 21000));
    }
    c.stop();
    c.play();
    for (int i = 0; i < 1000; ++i) c.tick();
    c.setTempo(240);
    for (int i = 0; i < 625; ++i) c.tick();
    CHECK_FALSE(c.pastGate(50, 0, 2));
    c.tick();
    CHECK(c.pastGate(50, 0, 2));
}

TEST_CASE("packed step fields survive undo and seeded choices are stable per lane") {
    Pattern pattern;
    PatternEditor edit(pattern);
    Step note{84, 127, 100, true, true, true, 42, 4, 0, 100};
    edit.edit(63, note);
    edit.clear();
    edit.undo();
    CHECK(pattern.get(63) == note);
    int hits = 0, different = 0;
    for (int i = 0; i < 2048; ++i) {
        auto first = note.decide(123, i, 3, 1);
        hits += first.enabled;
        different += first.enabled != note.decide(123, i, 3, 2).enabled;
        REQUIRE(first == note.decide(123, i, 3, 1));
    }
    CHECK(hits > 730);
    CHECK(hits < 970);
    CHECK(different > 800);
    note.probability = 0;
    CHECK_FALSE(note.decide(7, 0, 1, 0).enabled);
    note.probability = 100;
    for (int n = 1; n <= 4; ++n) {
        note.ratchets = n;
        int count = 0;
        for (int s : {0, 3, 4, 6, 8, 9})
            count += note.decide(1, 7, 2, 0).fires(s);
        CHECK(count == n);
    }
}

TEST_CASE("drum group latches across edits, applies locks, and resolves hat conflicts per pulse") {
    drums::Machine kit(drums::Kit::round);
    for (auto& row : kit.lanes) row.pattern.set(0, {});
    kit.prepare(48000);
    Step note{36, 100, 60, true, false, false, 100, 4, 100, 0};
    kit.lanes[drums::open].pattern.set(0, note);
    note.ratchets = 2;
    kit.lanes[drums::closed].pattern.set(0, note);
    kit.trigger(0);
    CHECK_FALSE(kit.active(drums::open));
    CHECK(kit.active(drums::closed));
    kit.lanes[drums::open].pattern.set(0, {});
    kit.repeat(3);
    CHECK(kit.active(drums::open));
    CHECK_FALSE(kit.active(drums::closed));
    kit.repeat(6);
    CHECK_FALSE(kit.active(drums::open));
    CHECK(kit.active(drums::closed));
    CHECK(kit.lanes[drums::closed].tone().pitch == 0);
    for (int i = 0; i < 3000; ++i) kit.next();
    CHECK_FALSE(kit.active(drums::closed));
}

namespace {
std::vector<float> capture(Engine& e, int frames, int block) {
    std::vector<float> result(frames * 2);
    e.play();
    for (int i = 0; i < frames; i += block) {
        float* output[]{result.data() + i, result.data() + frames + i};
        e.render(output, 2, std::min(frames - i, block));
    }
    return result;
}
}

TEST_CASE("ratchet onsets occur in actual drum output at exact swung triplet frames") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.tracks[2].solo.store(1);
    e.selectSlot(2, 1);
    auto& rim = e.kits[0].lanes[drums::rim];
    rim.pattern.set(0, {36, 127, 60, true, false, false, 100, 3, 50, 0});
    e.swing.store(60);
    e.prepare(48000);
    const auto audio = capture(e, 8000, 187);
    for (int start : {0, 2400, 4800}) {
        CHECK(audio[start] == 0);
        CHECK(audio[start + 1] != 0);
        CHECK(audio[start + 2100] == 0);
    }
    CHECK(audio[7201] == 0);
}

TEST_CASE("acid locks are audible for one step and never change the manual patch") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.tracks[0].solo.store(1);
    auto& pattern = e.bass[0].pattern;
    auto note = pattern.get(0);
    const auto patch = e.bass[0].synth.read();
    e.prepare(44100);
    auto original = capture(e, 4096, 37);
    note.lockA = 100;
    note.lockB = 0;
    pattern.set(0, note);
    e.prepare(44100);
    auto altered = capture(e, 4096, 83);
    CHECK(original != altered);
    CHECK(e.bass[0].synth.read() == patch);
    note.probability = 0;
    pattern.set(0, note);
    e.prepare(44100);
    auto skipped = capture(e, 4096, 83);
    CHECK(std::all_of(skipped.begin(), skipped.end(), [](float x) { return x == 0; }));
}

TEST_CASE("automated full mix repeats across block sizes and stop clears effect history") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.swing.store(71);
    e.setTempo(239);
    e.tracks[1].setLength(13);
    for (int i = 0; i < 16; ++i) {
        e.bass[0].pattern.set(i, {36 + i, 100, 60, true, false, i % 2 == 0, 51, 4, 6 * i, 90});
        e.kits[1].lanes[drums::open].pattern.set(i, {36, 110, 60, true, true, false, 61, 3, i, 45});
        for (int j = 0; j < fx::count; ++j)
            e.effects.lanes[j][i].store(i % 2 ? fx::ranges[j].high : fx::manual);
    }
    e.effects.values[fx::delay].store(93);
    e.effects.values[fx::reverb].store(65);
    e.setGain(-12);
    for (int rate : {44100, 48000, 96000}) {
        e.prepare(rate);
        const auto first = capture(e, rate * 2, 127);
        CHECK(std::all_of(first.begin(), first.end(), [](float x) { return std::abs(x) < 0.252f; }));
        e.stop();
        e.render(nullptr, 0, rate / 100);
        CHECK(first == capture(e, rate * 2, 512));
        e.stop();
        e.render(nullptr, 0, rate / 100);
        e.seed.store(777);
        CHECK(first != capture(e, rate * 2, 511));
        e.seed.store(338);
    }
}

TEST_CASE("automated delay has a precise cross-channel tap, bypass and manual fallback") {
    fx::Controls knobs;
    fx::Rack rack;
    knobs.lanes[fx::delay][0].store(100);
    knobs.division.store(1);
    rack.prepare(48000);
    rack.block(knobs, 120);
    rack.edge(knobs, 0, true);
    const fx::Stereo impulse{0.5f, 0};
    CHECK(rack.process(impulse) == impulse);
    bool silent = true;
    for (int i = 1; i < 6000; ++i) silent &= rack.process({}) == fx::Stereo{};
    CHECK(silent);
    const auto tap = rack.process({});
    CHECK(tap[0] == 0);
    CHECK(tap[1] == doctest::Approx(std::tanh(0.5f)));
    rack.edge(knobs, 1, false);
    for (int i = 0; i < 6200; ++i) silent &= rack.process({}) == fx::Stereo{};
    CHECK(silent);
    knobs.bypass.store(1);
    knobs.values[fx::bass].store(12);
    rack.block(knobs, 120);
    rack.edge(knobs, 0, true);
    CHECK(rack.process(impulse) == impulse);
}

TEST_CASE("extreme effect settings, retiming and feedback remain finite and decay to silence") {
    fx::Controls knobs;
    fx::Rack rack;
    for (int j = 0; j < fx::count; ++j) knobs.values[j].store(fx::ranges[j].high);
    for (int rate : {8000, 48000, 96000, 768000}) {
        rack.prepare(rate);
        knobs.division.store(4);
        rack.block(knobs, 40);
        rack.edge(knobs, 0, true);
        float peak = 0;
        for (int i = 0; i < 2 * rate; ++i) {
            if (i == rate) {
                knobs.division.store(1);
                rack.block(knobs, 300);
            }
            const auto frame = rack.process({3.f, -2.f});
            for (float sample : frame) {
                if (!std::isfinite(sample)) FAIL("nonfinite effect state");
                peak = std::max(peak, std::abs(sample));
            }
        }
        CHECK(peak > 0);
        CHECK(peak < 5);
    }
    rack.prepare(8000);
    rack.block(knobs, 300);
    rack.edge(knobs, 0, true);
    rack.process({1, -1});
    float tail = 0, finalPeak = 0;
    for (int i = 0; i < 8000 * 20; ++i) {
        const auto x = rack.process({});
        if (i > 1000) tail = std::max(std::abs(x[0]), tail);
        if (i > 8000 * 19) finalPeak = std::max(std::abs(x[0]), finalPeak);
    }
    CHECK(tail > 0.001f);
    CHECK(finalPeak < 1.e-6f);
}

TEST_CASE("every effect lane overrides its knob at the edge and releases on the next step") {
    fx::Controls knobs;
    fx::Rack automated, reference;
    for (int i = 0; i < fx::count; ++i) {
        INFO("lane " << fx::ranges[i].name);
        fx::Settings settings;
        settings.values[fx::delay] = 50;
        settings.values[fx::reverb] = 50;
        settings.division = 1;
        settings.lanes[i][0] = fx::ranges[i].high;
        knobs.apply(settings);
        automated.prepare(8000);
        automated.block(knobs, 300);
        automated.edge(knobs, 0, true);
        const auto initial = settings.values[i];
        settings.lanes[i][0] = fx::manual;
        settings.values[i] = fx::ranges[i].high;
        knobs.apply(settings);
        reference.prepare(8000);
        reference.block(knobs, 300);
        reference.edge(knobs, 0, true);
        // A live knob change is masked until the first manual step.
        settings.values[i] = initial;
        knobs.apply(settings);
        automated.block(knobs, 300);
        bool identical = true;
        for (int frame = 0; frame < 2400; ++frame) {
            if (frame == 1200) {
                reference.block(knobs, 300);
                reference.edge(knobs, 1, false);
                automated.edge(knobs, 1, false);
            }
            fx::Stereo input{float(frame % 17) / 23, -0.5f};
            identical &= automated.process(input) == reference.process(input);
        }
        CHECK(identical);
    }
}
