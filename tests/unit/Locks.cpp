#include "project/Project.h"
#include "sequencer/Harmony.h"
#include "sequencer/NoteBank.h"
#include "sequencer/PatternEditor.h"
#include "sequencer/Roll.h"
#include <doctest/doctest.h>
#include <memory>

using namespace fb;

TEST_CASE("packing preserves every lock and leaves the main word independent of the new locks") {
    constexpr int values[]{-1, 0, 50, 100};
    Step base{48, 100, 60, true, false, false, 77, 3, 12, 34, 5, true};
    for (int a : values)
        for (int b : values)
            for (int c : values)
                for (int d : values)
                    for (int e : values) {
                        base.lockA = a;
                        base.lockB = b;
                        base.lockC = c;
                        base.lockD = d;
                        base.lockE = e;
                        const auto packed = Pattern::pack(base);
                        CHECK(Pattern::unpack(packed) == base);
                        Step plain = base;
                        plain.lockC = plain.lockD = plain.lockE = -1;
                        CHECK(Pattern::pack(plain).word == packed.word);
                    }
    Step cleared{48, 100, 60, true};
    CHECK_FALSE(cleared.customized());
    for (int which = 0; which < 3; ++which) {
        auto step = cleared;
        if (which == 0) step.lockC = 0;
        if (which == 1) step.lockD = 0;
        if (which == 2) step.lockE = 0;
        CHECK(step.customized());
        CHECK(Pattern::unpack(Pattern::pack(step)) == step);
    }
}

TEST_CASE("pattern history and voice copies keep all locks through undo, redo, copy and paste") {
    Pattern data;
    PatternEditor editor(data);
    Step locked{55, 112, 73, true, true, false, 81, 2, 20, 30, -4, true, 40, 50, 60};
    editor.edit(7, locked);
    editor.edit(7, {});
    editor.undo();
    CHECK(data.get(7) == locked);
    editor.redo();
    CHECK(data.get(7) == Step{});
    editor.undo();
    const auto copied = editor.copy();
    CHECK(copied[7] == locked);
    editor.clear();
    CHECK(data.get(7) == Step{});
    editor.paste(copied);
    CHECK(data.get(7) == locked);

    editor.beginDrag();
    for (int value : {10, 20, 30}) {
        auto step = data.get(7);
        step.lockD = value;
        editor.edit(7, step);
    }
    editor.endDrag();
    editor.undo();
    CHECK(data.get(7).lockD == 50);
    CHECK(data.get(7).lockC == 40);
}

TEST_CASE("roll edits, harmony and NoteBank copies keep new locks") {
    Roll roll;
    roll.length = 64;
    REQUIRE(roll.draw(0, 48));
    Step locked = roll.steps[0];
    locked.lockC = 15;
    locked.lockD = 55;
    locked.lockE = 95;
    locked.shift = -6;
    locked.protect = true;
    locked.slide = true;
    roll.steps[0] = locked;
    REQUIRE(roll.resize(0, 3, 50));
    for (int i = 0; i <= 3; ++i) {
        CHECK(roll.steps[i].lockC == 15);
        CHECK(roll.steps[i].lockD == 55);
        CHECK(roll.steps[i].lockE == 95);
    }
    REQUIRE(roll.move(4, -2));
    for (int i = 4; i <= 7; ++i) {
        CHECK(roll.steps[i].lockC == 15);
        CHECK(roll.steps[i].lockD == 55);
        CHECK(roll.steps[i].lockE == 95);
    }
    Roll target;
    target.length = 64;
    REQUIRE(target.paste(roll, 20));
    for (int i = 20; i <= 23; ++i) {
        CHECK(target.steps[i].lockC == 15);
        CHECK(target.steps[i].lockD == 55);
        CHECK(target.steps[i].lockE == 95);
    }

    Poly::Parts parts{};
    Roll phrase;
    phrase.length = 4;
    Step chord{48, 100, 60, true};
    chord.lockC = 22;
    chord.lockD = 33;
    chord.lockE = 44;
    phrase.steps[0] = chord;
    phrase.selected[0] = true;
    REQUIRE(Harmony::build(parts, phrase, 0, 0, 0) == Harmony::ok);
    CHECK(parts[1][0].lockC == 22);
    CHECK(parts[1][0].lockD == 33);
    CHECK(parts[1][0].lockE == 44);
    CHECK(parts[2][0].lockC == 22);
    CHECK(parts[2][0].lockD == 33);
    CHECK(parts[2][0].lockE == 44);

    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].pattern.set(2, locked);
    NoteBank history(engine);
    const auto before = history.snapshot(0, 0);
    CHECK(before.lanes[0][2] == locked);
    auto after = before;
    after.lanes[0][3] = locked;
    after.lanes[0][3].note = 60;
    REQUIRE(history.replace(0, after, false));
    CHECK(engine.bass[0].pattern.get(3) == after.lanes[0][3]);
    REQUIRE(history.move(false) == 0);
    CHECK(engine.bass[0].pattern.get(3) == before.lanes[0][3]);
    REQUIRE(history.move(true) == 0);
    CHECK(engine.bass[0].pattern.get(3) == after.lanes[0][3]);
}

TEST_CASE("double copies locks and recording a take still drops them as before") {
    Pattern data;
    PatternEditor editor(data);
    Step locked{52, 108, 70, true, true, false, 90, 2, 10, 20, 3, false, 30, 40, 50};
    editor.edit(2, locked);
    auto doubled = editor.copy();
    for (int i = 0; i < 8; ++i) doubled[i + 8] = doubled[i];
    editor.paste(doubled);
    CHECK(data.get(2) == locked);
    CHECK(data.get(10) == locked);

    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.prepare(48000);
    engine.player.select(0);
    for (int i = 0; i < Clock::steps; ++i) {
        auto step = engine.bass[0].pattern.get(i);
        step.lockC = 40;
        step.lockD = 50;
        step.lockE = 60;
        engine.bass[0].pattern.set(i, step);
    }
    NoteBank bank(engine);
    REQUIRE(bank.begin(0, false, false));
    engine.player.post(48, 100, 0, 1);
    std::array<float, 512> samples{};
    float* output[]{samples.data()};
    for (int block = 0; block < 12; ++block)
        engine.render(output, 1, 512, -1, std::uint64_t(block) * 512 * 1000000 / 48000);
    bank.poll();
    bank.finish();
    bool recorded = false;
    for (int i = 0; i < Clock::steps; ++i) {
        const auto step = engine.bass[0].pattern.get(i);
        if (!step.enabled) continue;
        recorded = true;
        CHECK(step.lockC == -1);
        CHECK(step.lockD == -1);
        CHECK(step.lockE == -1);
    }
    CHECK(recorded);
}

TEST_CASE("mutation and presets preserve locks on protected and unprotected steps") {
    Pattern pattern;
    PatternEditor editor(pattern);
    auto protectedStep = pattern.get(0);
    protectedStep.lockC = 11;
    protectedStep.lockD = 22;
    protectedStep.lockE = 33;
    protectedStep.protect = true;
    editor.edit(0, protectedStep);
    auto openStep = pattern.get(1);
    openStep.enabled = true;
    openStep.lockC = 44;
    openStep.lockD = 55;
    openStep.lockE = 66;
    editor.edit(1, openStep);
    editor.mutate(16, 144, 100, false);
    CHECK(pattern.get(0) == protectedStep);
    CHECK(pattern.get(1).lockC == 44);
    CHECK(pattern.get(1).lockD == 55);
    CHECK(pattern.get(1).lockE == 66);

    Pattern drumPattern;
    PatternEditor drumEditor(drumPattern);
    auto drumHit = drumPattern.get(0);
    drumHit.enabled = true;
    drumHit.lockA = 12;
    drumHit.lockB = 34;
    drumHit.lockC = 56;
    drumEditor.edit(0, drumHit);
    drumEditor.mutate(16, 99, 100, true);
    CHECK(drumPattern.get(0).lockA == 12);
    CHECK(drumPattern.get(0).lockB == 34);
    CHECK(drumPattern.get(0).lockC == 56);
    CHECK(drumPattern.get(0).lockD == -1);
    CHECK(drumPattern.get(0).lockE == -1);

    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    Step held = drumHit;
    engine.bass[0].pattern.set(1, held);
    preset(engine, 0, 3);
    CHECK(engine.bass[0].pattern.get(1) == held);
    engine.kits[0].lanes[drums::kick].pattern.set(1, drumHit);
    preset(engine, 2, 1);
    CHECK(engine.kits[0].lanes[drums::kick].pattern.get(1) == drumHit);
}
