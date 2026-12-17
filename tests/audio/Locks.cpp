#include "audio/Engine.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include <memory>
#include <numbers>
#include <vector>

using namespace fb;

namespace {
std::vector<float> render(Engine& engine, int frames, int block) {
    std::vector<float> result(frames, 0.f);
    engine.play();
    for (int i = 0; i < frames; i += block) {
        float* output[]{result.data() + i};
        engine.render(output, 1, std::min(block, frames - i));
    }
    return result;
}

void clearSynth(Engine& engine, int track) {
    for (int i = 0; i < Pattern::capacity; ++i) {
        engine.bass[track].pattern.set(i, {});
        for (int row = 1; row < Poly::count; ++row)
            engine.bass[track].lane(row).set(i, {});
    }
}

void clearKit(Engine& engine, int kit) {
    for (auto& lane : engine.kits[kit].lanes)
        for (int i = 0; i < Pattern::capacity; ++i)
            lane.pattern.set(i, {});
}

void clearMachine(drums::Machine& kit) {
    for (auto& lane : kit.lanes)
        for (int i = 0; i < Pattern::capacity; ++i)
            lane.pattern.set(i, {});
}

std::vector<float> machineHit(drums::Machine& kit, int row, Step step, int frames = 4096) {
    clearMachine(kit);
    kit.lanes[row].pattern.set(0, step);
    kit.prepare(48000);
    kit.trigger(0);
    std::vector<float> out(frames);
    for (auto& x : out) x = kit.next();
    return out;
}

bool differsIn(const std::vector<float>& a, const std::vector<float>& b, int start, int length) {
    return !std::equal(a.begin() + start, a.begin() + start + length, b.begin() + start);
}

bool silent(const std::vector<float>& a) {
    return std::all_of(a.begin(), a.end(), [](float x) { return x == 0.f; });
}
}

TEST_CASE("acid decay, env mod and accent locks change one step and restore manual values") {
    for (int lock = 0; lock < 3; ++lock) {
        auto baseStorage = std::make_unique<Engine>();
        auto lockedStorage = std::make_unique<Engine>();
        Engine& base = *baseStorage;
        Engine& locked = *lockedStorage;
        for (auto* engine : {&base, &locked}) {
            engine->tracks[0].solo.store(1);
            engine->setGain(-12);
            clearSynth(*engine, 0);
            Step step{48, 110, 50, true, true};
            engine->bass[0].pattern.set(0, step);
            engine->bass[0].pattern.set(8, {55, 100, 50, true});
            engine->prepare(48000);
        }
        auto step = locked.bass[0].pattern.get(0);
        if (lock == 0) step.lockC = 100;
        if (lock == 1) step.lockD = 100;
        if (lock == 2) step.lockE = 100;
        locked.bass[0].pattern.set(0, step);
        const auto manual = locked.bass[0].synth.read();
        const auto reference = render(base, 60000, 101);
        const auto altered = render(locked, 60000, 101);
        CHECK(differsIn(reference, altered, 0, 6000));
        CHECK(std::equal(reference.begin() + 48000, reference.end(),
                         altered.begin() + 48000));
        CHECK(locked.bass[0].synth.read() == manual);
        CHECK(base.bass[0].synth.read() == manual);
    }
}

TEST_CASE("accent lock does nothing on a step without accent") {
    auto baseStorage = std::make_unique<Engine>();
    auto lockedStorage = std::make_unique<Engine>();
    Engine& base = *baseStorage;
    Engine& locked = *lockedStorage;
    for (auto* engine : {&base, &locked}) {
        engine->tracks[0].solo.store(1);
        engine->setGain(-12);
        clearSynth(*engine, 0);
        engine->bass[0].pattern.set(0, {48, 110, 50, true});
        engine->prepare(48000);
    }
    for (int value : {0, 100}) {
        auto step = locked.bass[0].pattern.get(0);
        step.lockE = value;
        locked.bass[0].pattern.set(0, step);
        const auto expected = render(base, 12000, 97);
        const auto actual = render(locked, 12000, 97);
        CHECK(actual == expected);
    }
}

TEST_CASE("new acid locks hold across ratchets and probability zero skips them") {
    for (int lock = 0; lock < 3; ++lock) {
        auto baseStorage = std::make_unique<Engine>();
        auto lockedStorage = std::make_unique<Engine>();
        Engine& base = *baseStorage;
        Engine& locked = *lockedStorage;
        for (auto* engine : {&base, &locked}) {
            engine->tracks[0].solo.store(1);
            engine->setGain(-12);
            clearSynth(*engine, 0);
            Step step{48, 110, 50, true, true, false, 100, 3};
            engine->bass[0].pattern.set(0, step);
            engine->prepare(48000);
        }
        auto step = locked.bass[0].pattern.get(0);
        if (lock == 0) step.lockC = 100;
        if (lock == 1) step.lockD = 100;
        if (lock == 2) step.lockE = 100;
        locked.bass[0].pattern.set(0, step);
        const auto expected = render(base, 6000, 83);
        const auto actual = render(locked, 6000, 83);
        for (int onset : {0, 2000, 4000})
            CHECK(differsIn(expected, actual, onset, 600));

        auto silentStorage = std::make_unique<Engine>();
        Engine& skipped = *silentStorage;
        skipped.tracks[0].solo.store(1);
        skipped.setGain(-12);
        clearSynth(skipped, 0);
        auto quiet = locked.bass[0].pattern.get(0);
        quiet.probability = 0;
        skipped.bass[0].pattern.set(0, quiet);
        skipped.prepare(48000);
        CHECK(silent(render(skipped, 12000, 97)));
    }
}

TEST_CASE("poly voices apply locks independently and held keys stay on the manual patch") {
    auto baseStorage = std::make_unique<Engine>();
    auto lockedStorage = std::make_unique<Engine>();
    Engine& base = *baseStorage;
    Engine& locked = *lockedStorage;
    for (auto* engine : {&base, &locked}) {
        engine->tracks[0].solo.store(1);
        engine->setGain(-12);
        engine->bass[0].toggle();
        clearSynth(*engine, 0);
        engine->bass[0].lane(0).set(0, {36, 110, 50, true});
        engine->bass[0].lane(1).set(0, {48, 105, 50, true, true});
        engine->prepare(48000);
    }
    auto step = locked.bass[0].lane(1).get(0);
    step.lockC = 100;
    step.lockD = 100;
    step.lockE = 100;
    locked.bass[0].lane(1).set(0, step);
    const auto manual = locked.bass[0].synth.read();
    const auto expected = render(base, 24000, 97);
    const auto actual = render(locked, 24000, 97);
    CHECK(actual != expected);
    CHECK(locked.bass[0].synth.read() == manual);
    CHECK(locked.bass[0].lane(0).get(0) == base.bass[0].lane(0).get(0));

    auto heldBaseStorage = std::make_unique<Engine>();
    auto heldLockedStorage = std::make_unique<Engine>();
    Engine& heldBase = *heldBaseStorage;
    Engine& heldLocked = *heldLockedStorage;
    for (auto* engine : {&heldBase, &heldLocked}) {
        engine->tracks[0].solo.store(1);
        engine->setGain(-12);
        clearSynth(*engine, 0);
        engine->bass[0].pattern.set(0, {48, 110, 50, true});
        engine->prepare(48000);
    }
    auto heldStep = heldLocked.bass[0].pattern.get(0);
    heldStep.lockC = 0;
    heldStep.lockD = 100;
    heldStep.lockE = 100;
    heldLocked.bass[0].pattern.set(0, heldStep);
    auto captureHeld = [](Engine& engine) {
        engine.play();
        engine.player.select(0);
        engine.player.post(60, 105, 0, 1);
        std::vector<float> result(4096);
        for (int at = 0; at < 4096; at += 128) {
            float* output[]{result.data() + at};
            engine.render(output, 1, 128, -1,
                          std::uint64_t(at) * 1000000 / 48000);
        }
        return result;
    };
    CHECK(captureHeld(heldLocked) == captureHeld(heldBase));
}

TEST_CASE("drum level lock is silent at zero and matches row level at 100 for every source") {
    for (int source = 0; source < 3; ++source) {
        CAPTURE(source);
        drums::Machine kit(source == 1 ? drums::Kit::punch : drums::Kit::round);
        const int row = source == 0 ? drums::kick : source == 1 ? drums::closed : drums::snare;
        if (source == 2) {
            auto samples = drums::factory(0);
            std::vector<float> pcm(4800);
            for (size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = float(0.5 * std::sin(2 * std::numbers::pi * 440 * double(i) / 48000));
            samples[row] = drums::Sample::create("Custom.wav", 48000, std::move(pcm));
            kit.assign(samples);
            kit.block();
        }
        auto hitWith = [&](int rowLevel, int lock) {
            kit.lanes[row].setTone({0, 100, rowLevel, 0, false});
            Step step{36, 110, 60, true};
            step.lockC = lock;
            return machineHit(kit, row, step);
        };
        CHECK(silent(hitWith(40, 0)));
        const auto locked = hitWith(40, 100);
        const auto rowFull = hitWith(100, -1);
        CHECK(locked == rowFull);
        CHECK(locked != hitWith(40, -1));
        CHECK(kit.lanes[row].tone().level == 40);
    }
}

TEST_CASE("drum level lock changes audio, preserves row tone and restores the next step") {
    auto baseStorage = std::make_unique<Engine>();
    auto lockedStorage = std::make_unique<Engine>();
    Engine& base = *baseStorage;
    Engine& locked = *lockedStorage;
    for (auto* engine : {&base, &locked}) {
        engine->tracks[2].solo.store(1);
        engine->setGain(-12);
        clearKit(*engine, 0);
        engine->kits[0].lanes[drums::claves].setTone({0, 100, 80, 0, false});
        engine->kits[0].lanes[drums::claves].pattern.set(0, {36, 110, 60, true});
        engine->kits[0].lanes[drums::claves].pattern.set(8, {36, 100, 60, true});
        engine->prepare(48000);
    }
    auto step = locked.kits[0].lanes[drums::claves].pattern.get(0);
    step.lockC = 20;
    locked.kits[0].lanes[drums::claves].pattern.set(0, step);
    const auto expected = render(base, 60000, 101);
    const auto actual = render(locked, 60000, 101);
    CHECK(differsIn(expected, actual, 0, 6000));
    CHECK(std::equal(expected.begin() + 48000, expected.end(), actual.begin() + 48000));
    CHECK(locked.kits[0].lanes[drums::claves].tone().level == 80);
}

TEST_CASE("drum level locks hold across ratchets and probability zero skips them") {
    auto baseStorage = std::make_unique<Engine>();
    auto lockedStorage = std::make_unique<Engine>();
    Engine& base = *baseStorage;
    Engine& locked = *lockedStorage;
    for (auto* engine : {&base, &locked}) {
        engine->tracks[2].solo.store(1);
        engine->setGain(-12);
        clearKit(*engine, 0);
        engine->kits[0].lanes[drums::claves].setTone({0, 100, 50, 0, false});
        engine->kits[0].lanes[drums::claves].pattern.set(0, {36, 110, 60, true, false, false, 100, 3});
        engine->prepare(48000);
    }
    auto step = locked.kits[0].lanes[drums::claves].pattern.get(0);
    step.lockC = 100;
    locked.kits[0].lanes[drums::claves].pattern.set(0, step);
    const auto expected = render(base, 6000, 83);
    const auto actual = render(locked, 6000, 83);
    for (int onset : {0, 2000, 4000})
        CHECK(differsIn(expected, actual, onset, 600));

    auto skippedStorage = std::make_unique<Engine>();
    Engine& skipped = *skippedStorage;
    skipped.tracks[2].solo.store(1);
    skipped.setGain(-12);
    clearKit(skipped, 0);
    auto quiet = locked.kits[0].lanes[drums::claves].pattern.get(0);
    quiet.probability = 0;
    skipped.kits[0].lanes[drums::claves].pattern.set(0, quiet);
    skipped.prepare(48000);
    CHECK(silent(render(skipped, 12000, 97)));
}
