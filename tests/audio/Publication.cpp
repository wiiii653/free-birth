#include "PatternRace.h"
#include "sequencer/BankEdit.h"
#include "sequencer/NoteBank.h"
#include "sequencer/PatternEditor.h"
#include "sequencer/Roll.h"
#include "project/Project.h"
#include <doctest/doctest.h>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>

using namespace fb;
using namespace fb::probe;

namespace {
Poly::Parts toParts(const SlotState& state) {
    Poly::Parts parts;
    for (int row = 0; row < Poly::count; ++row)
        parts[row] = state.lanes[row];
    return parts;
}


Bank toBank(const SlotState& state) {
    Bank bank;
    bank.length = state.length;
    bank.lanes.resize(state.rows);
    for (int row = 0; row < state.rows; ++row)
        bank.lanes[row] = state.lanes[row];
    return bank;
}
}

TEST_CASE("whole-pattern publication never mixes a synth or kit block") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.selectSlot(2, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    std::vector<SlotState> synth{canonicalState(0, 0), canonicalState(0, 1), canonicalState(0, 2)};
    std::vector<SlotState> kit{canonicalState(2, 0), canonicalState(2, 1), canonicalState(2, 2)};
    std::array<Bank, 3> synthBanks{canonicalBank(0, 0), canonicalBank(0, 1), canonicalBank(0, 2)};
    std::array<Bank, 3> kitBanks{canonicalBank(2, 0), canonicalBank(2, 1), canonicalBank(2, 2)};
    write(engine, 0, 0, synth[0]);
    write(engine, 2, 0, kit[0]);
    PatternEditor synthEditor(engine.bass[0]);
    std::vector<std::unique_ptr<PatternEditor>> kitEditors;
    for (int row = 0; row < engine.kits[0].size(); ++row)
        kitEditors.push_back(std::make_unique<PatternEditor>(engine.kits[0].lanes[row].pattern));
    const auto synthAt = [&](int) -> PatternEditor& { return synthEditor; };
    const auto kitAt = [&](int row) -> PatternEditor& { return *kitEditors[row]; };
    struct BlockRead {
        signed char synthVersion = -1;
        signed char kitVersion = -1;
    };
    constexpr unsigned maxBlocks = 200000;
    std::vector<BlockRead> log(maxBlocks);
    std::array<std::atomic<unsigned>, 3> synthSeen{}, kitSeen{};
    for (auto& count : synthSeen) count.store(0);
    for (auto& count : kitSeen) count.store(0);
    std::atomic<bool> stop{false}, failed{false}, started{false};
    std::atomic<unsigned> blocks{0};
    std::thread audio([&] {
        constexpr int sizes[]{64, 97, 128, 257, 37, 511, 83, 301};
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        PlaybackCapture capture;
        engine.observePlayback(&captureRead, &capture);
        unsigned block = 0;
        std::uint64_t frames = 0;
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            const int count = sizes[block % std::size(sizes)];
            capture.clear();
            engine.render(outputs, 2, count, -1, frames * 1000000u / 48000u);
            frames += std::uint64_t(count);
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < count; ++i)
                    if (!std::isfinite(outputs[side][i])) failed.store(true, std::memory_order_relaxed);
            int whichSynth = -1, whichKit = -1;
            if (capture.overflow
                || !matchesAny(engine, 0, 0, synth, &whichSynth)
                || !matchesAny(engine, 2, 0, kit, &whichKit)) {
                failed.store(true, std::memory_order_relaxed);
                break;
            }
            for (int i = 0; i < capture.count; ++i) {
                const auto& read = capture.reads[i];
                if (read.track == 0 && read.slot == 0
                    && !matchesRead(read, 0, 0, synth[whichSynth]))
                    failed.store(true, std::memory_order_relaxed);
                if (read.track == 2 && read.slot == 0
                    && !matchesRead(read, 2, 0, kit[whichKit]))
                    failed.store(true, std::memory_order_relaxed);
            }
            synthSeen[whichSynth].fetch_add(1, std::memory_order_relaxed);
            kitSeen[whichKit].fetch_add(1, std::memory_order_relaxed);
            if (block < maxBlocks)
                log[block] = {static_cast<signed char>(whichSynth), static_cast<signed char>(whichKit)};
            ++block;
        }
        engine.observePlayback(nullptr, nullptr);
        blocks.store(std::min(block, maxBlocks), std::memory_order_relaxed);
    });
    while (!started.load(std::memory_order_acquire))
        std::this_thread::yield();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    unsigned operations = 0, version = 0;
    while (!failed.load(std::memory_order_relaxed)
           && std::chrono::steady_clock::now() < deadline) {
        pasteBank(engine, 0, synthBanks[version], false, synthAt);
        pasteBank(engine, 2, kitBanks[(version + 1) % 3], false, kitAt);
        version = (version + 1) % 3;
        ++operations;
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    CHECK_FALSE(failed.load());
    CHECK(operations > 0);
    CHECK(blocks.load() > 0);
    const unsigned recorded = blocks.load();
    for (unsigned b = 0; b < recorded; ++b) {
        CHECK(log[b].synthVersion >= 0);
        CHECK(log[b].kitVersion >= 0);
    }
    int distinctSynth = 0, distinctKit = 0;
    for (int v = 0; v < 3; ++v) {
        distinctSynth += synthSeen[v].load() > 0;
        distinctKit += kitSeen[v].load() > 0;
    }
    CHECK(distinctSynth >= 2);
    CHECK(distinctKit >= 2);
    pasteBank(engine, 0, synthBanks[2], false, synthAt);
    pasteBank(engine, 2, kitBanks[1], false, kitAt);
    CHECK(heardFinal(engine, 0, 0, synth[2]));
    CHECK(heardFinal(engine, 2, 0, kit[1]));
}

TEST_CASE("paste publishes all steps as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState before = canonicalState(0, 0);
    SlotState after = before;
    for (int step = 0; step < Pattern::capacity; ++step)
        after.lanes[0][step] = canonicalStep(0, 0, step, 1);
    write(engine, 0, 0, before);
    PatternEditor editor(engine.bass[0]);
    bool second = false;
    auto stats = raceStates(engine, 0, 0, {before, after}, [&] {
        editor.paste(second ? before.lanes[0] : after.lanes[0]);
        second = !second;
    });
    CHECK_FALSE(stats.mixed);
    CHECK_FALSE(stats.nonFinite);
    CHECK(stats.operations > 0);
    CHECK(stats.blocks > 0);
    CHECK((stats.seen[0] > 0 || stats.seen[1] > 0));
    editor.paste(after.lanes[0]);
    CHECK(heardFinal(engine, 0, 0, after));
}

TEST_CASE("clear and restore publish whole rows as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState original = canonicalState(0, 0);
    SlotState cleared = original;
    cleared.lanes[0] = {};
    SlotState starter = original;
    starter.lanes[0] = engine.bass[0].pattern.starter();
    write(engine, 0, 0, original);
    PatternEditor editor(engine.bass[0]);
    auto clearStats = raceStates(engine, 0, 0, {original, cleared}, [&] {
        editor.paste(original.lanes[0]);
        editor.clear();
    });
    CHECK_FALSE(clearStats.mixed);
    CHECK(clearStats.operations > 0);
    editor.paste(original.lanes[0]);
    editor.clear();
    CHECK(heardFinal(engine, 0, 0, cleared));
    editor.paste(original.lanes[0]);
    auto restoreStats = raceStates(engine, 0, 0, {original, starter}, [&] {
        editor.paste(original.lanes[0]);
        editor.restore();
    });
    CHECK_FALSE(restoreStats.mixed);
    CHECK(restoreStats.operations > 0);
    editor.paste(original.lanes[0]);
    editor.restore();
    CHECK(heardFinal(engine, 0, 0, starter));
}

TEST_CASE("mutate publishes its whole result as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState before = canonicalState(0, 0);
    write(engine, 0, 0, before);
    PatternEditor editor(engine.bass[0]);
    editor.mutate(64, 0x51a7u, 90, false);
    SlotState after = capture(engine, 0, 0);
    REQUIRE(after != before);
    editor.undo();
    CHECK(capture(engine, 0, 0) == before);
    auto stats = raceStates(engine, 0, 0, {before, after}, [&] {
        editor.mutate(64, 0x51a7u, 90, false);
        editor.undo();
    });
    CHECK_FALSE(stats.mixed);
    CHECK(stats.operations > 0);
    write(engine, 0, 0, before);
    editor.mutate(64, 0x51a7u, 90, false);
    CHECK(heardFinal(engine, 0, 0, after));
}

TEST_CASE("undo and redo publish every row as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState before = canonicalState(0, 0);
    SlotState after = before;
    for (int row = 0; row < Poly::count; ++row)
        for (int step = 0; step < Pattern::capacity; ++step)
            after.lanes[row][step] = canonicalStep(0, row, step, 1);
    write(engine, 0, 0, before);
    PatternEditor editor(engine.bass[0]);
    auto parts = toParts(after);
    editor.pasteParts(parts);
    CHECK(capture(engine, 0, 0) == after);
    auto stats = raceStates(engine, 0, 0, {before, after}, [&] {
        editor.undo();
        editor.redo();
    });
    CHECK_FALSE(stats.mixed);
    CHECK(stats.operations > 0);
    editor.undo();
    CHECK(heardFinal(engine, 0, 0, before));
    editor.redo();
    CHECK(heardFinal(engine, 0, 0, after));
}

TEST_CASE("kit paste and duplicate publish all rows and length as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.selectSlot(2, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    std::array<SlotState, 2> states{canonicalState(2, 0), canonicalState(2, 1)};
    std::array<Bank, 2> banks{canonicalBank(2, 0), canonicalBank(2, 1)};
    write(engine, 2, 0, states[0]);
    std::vector<std::unique_ptr<PatternEditor>> kitEditors;
    for (int row = 0; row < engine.kits[0].size(); ++row)
        kitEditors.push_back(std::make_unique<PatternEditor>(engine.kits[0].lanes[row].pattern));
    const auto kitAt = [&](int row) -> PatternEditor& { return *kitEditors[row]; };
    bool second = false;
    auto pasteStats = raceStates(engine, 2, 0, {states[0], states[1]}, [&] {
        pasteBank(engine, 2, banks[second ? 1 : 0], false, kitAt);
        second = !second;
    });
    CHECK_FALSE(pasteStats.mixed);
    CHECK(pasteStats.operations > 0);
    CHECK((pasteStats.seen[0] > 0 || pasteStats.seen[1] > 0));
    pasteBank(engine, 2, banks[1], false, kitAt);
    CHECK(heardFinal(engine, 2, 0, states[1]));

    SlotState base = canonicalState(2, 2);
    base.length = 8;
    SlotState doubled = base;
    doubled.length = 16;
    for (int row = 0; row < base.rows; ++row)
        for (int step = 0; step < 8; ++step)
            doubled.lanes[row][step + 8] = base.lanes[row][step];
    Bank baseBank = toBank(base);
    write(engine, 2, 0, base);
    auto duplicateStats = raceStates(engine, 2, 0, {base, doubled}, [&] {
        pasteBank(engine, 2, baseBank, false, kitAt);
        REQUIRE(pasteBank(engine, 2, baseBank, true, kitAt));
    });
    CHECK_FALSE(duplicateStats.mixed);
    CHECK(duplicateStats.operations > 0);
    write(engine, 2, 0, base);
    pasteBank(engine, 2, baseBank, false, kitAt);
    REQUIRE(pasteBank(engine, 2, baseBank, true, kitAt));
    CHECK(heardFinal(engine, 2, 0, doubled));
}

TEST_CASE("synth pasteParts publishes all four voices and length as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState a = canonicalState(0, 0);
    SlotState b = canonicalState(0, 1);
    auto partsA = toParts(a), partsB = toParts(b);
    write(engine, 0, 0, a);
    PatternEditor synthEditor(engine.bass[0]);
    bool second = false;
    auto& track = engine.tracks[0];
    auto stats = raceStates(engine, 0, 0, {a, b}, [&] {
        track.beginEdit(0);
        synthEditor.pasteParts(second ? partsA : partsB);
        track.setLength(second ? a.length : b.length);
        track.endEdit(0);
        second = !second;
    });
    CHECK_FALSE(stats.mixed);
    CHECK(stats.operations > 0);
    write(engine, 0, 0, a);
    track.beginEdit(0);
    synthEditor.pasteParts(partsB);
    track.setLength(b.length);
    track.endEdit(0);
    CHECK(heardFinal(engine, 0, 0, b));
}

TEST_CASE("synth bank paste and duplicate undo through the caller editor") {
    const auto run = [](bool duplicate) {
        CAPTURE(duplicate);
        auto engineStorage = std::make_unique<Engine>();
        Engine& engine = *engineStorage;
        engine.bass[0].mode.store(Poly::poly);
        engine.selectSlot(0, 0);
        engine.prepare(48000);
        engine.setGain(-30);
        engine.play();
        SlotState base = canonicalState(0, duplicate ? 2 : 0);
        base.length = duplicate ? 8 : 10;
        write(engine, 0, 0, base);
        PatternEditor editor(engine.bass[0]);
        SlotState expected;
        Bank clip;
        if (duplicate) {
            expected = base;
            expected.length = 16;
            for (int row = 0; row < base.rows; ++row)
                for (int step = 0; step < 8; ++step)
                    expected.lanes[row][step + 8] = base.lanes[row][step];
        } else {
            expected = canonicalState(0, 1);
            expected.length = 20;
            clip = toBank(expected);
        }
        const auto editorAt = [&](int) -> PatternEditor& { return editor; };
        REQUIRE(pasteBank(engine, 0, clip, duplicate, editorAt));
        CHECK(capture(engine, 0, 0) == expected);
        CHECK(heardFinal(engine, 0, 0, expected));
        REQUIRE(editor.canUndo());
        editor.undo();
        SlotState undone = base;
        undone.length = expected.length;
        CHECK(capture(engine, 0, 0) == undone);
        CHECK(heardFinal(engine, 0, 0, undone));
        CHECK_FALSE(editor.canUndo());
        REQUIRE(editor.canRedo());
        editor.redo();
        CHECK(capture(engine, 0, 0) == expected);
        CHECK(heardFinal(engine, 0, 0, expected));
        CHECK_FALSE(editor.canRedo());
        auto stats = raceStates(engine, 0, 0, {undone, expected}, [&] {
            editor.undo();
            editor.redo();
        });
        CHECK_FALSE(stats.mixed);
        CHECK(stats.operations > 0);
        CHECK(heardFinal(engine, 0, 0, expected));
    };
    run(false);
    run(true);
}

TEST_CASE("kit bank paste and duplicate undo through the row editors") {
    const auto run = [](bool duplicate) {
        CAPTURE(duplicate);
        auto engineStorage = std::make_unique<Engine>();
        Engine& engine = *engineStorage;
        engine.selectSlot(2, 0);
        engine.prepare(48000);
        engine.setGain(-30);
        engine.play();
        SlotState base = canonicalState(2, duplicate ? 2 : 0);
        base.length = duplicate ? 8 : 10;
        write(engine, 2, 0, base);
        std::vector<std::unique_ptr<PatternEditor>> editors;
        for (int row = 0; row < engine.kits[0].size(); ++row)
            editors.push_back(std::make_unique<PatternEditor>(engine.kits[0].lanes[row].pattern));
        const auto kitAt = [&](int row) -> PatternEditor& { return *editors[row]; };
        SlotState expected;
        Bank clip;
        if (duplicate) {
            expected = base;
            expected.length = 16;
            for (int row = 0; row < base.rows; ++row)
                for (int step = 0; step < 8; ++step)
                    expected.lanes[row][step + 8] = base.lanes[row][step];
        } else {
            expected = canonicalState(2, 1);
            expected.length = 20;
            clip = toBank(expected);
        }
        REQUIRE(pasteBank(engine, 2, clip, duplicate, kitAt));
        CHECK(capture(engine, 2, 0) == expected);
        CHECK(heardFinal(engine, 2, 0, expected));
        for (int row = 0; row < expected.rows; ++row)
            REQUIRE(editors[row]->canUndo());
        SlotState oneUndone = expected;
        oneUndone.lanes[0] = base.lanes[0];
        auto stats = raceStates(engine, 2, 0, {oneUndone, expected}, [&] {
            editors[0]->undo();
            editors[0]->redo();
        });
        CHECK_FALSE(stats.mixed);
        CHECK(stats.operations > 0);
        for (int row = 0; row < expected.rows; ++row) {
            REQUIRE(editors[row]->canUndo());
            editors[row]->undo();
        }
        SlotState undone = base;
        undone.length = expected.length;
        CHECK(capture(engine, 2, 0) == undone);
        CHECK(heardFinal(engine, 2, 0, undone));
        for (int row = 0; row < expected.rows; ++row)
            CHECK_FALSE(editors[row]->canUndo());
        for (int row = 0; row < expected.rows; ++row) {
            REQUIRE(editors[row]->canRedo());
            editors[row]->redo();
        }
        CHECK(capture(engine, 2, 0) == expected);
        CHECK(heardFinal(engine, 2, 0, expected));
        for (int row = 0; row < expected.rows; ++row)
            CHECK_FALSE(editors[row]->canRedo());
    };
    run(false);
    run(true);
}

TEST_CASE("piano-roll paste and duplicate publish a whole voice version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState a = canonicalState(0, 0);
    a.lanes[0] = {};
    SlotState b = a, c = a;
    Roll clip;
    clip.length = 16;
    REQUIRE(clip.draw(0, 48));
    Roll pasted;
    pasted.length = Pattern::capacity;
    pasted.steps = a.lanes[0];
    REQUIRE(pasted.paste(clip, 13));
    b.lanes[0] = pasted.steps;
    Roll duplicated = pasted;
    duplicated.select(13);
    REQUIRE(duplicated.duplicate());
    c.lanes[0] = duplicated.steps;
    write(engine, 0, 0, a);
    PatternEditor editor(engine.bass[0]);
    int cycle = 0;
    auto stats = raceStates(engine, 0, 0, {a, b, c}, [&] {
        if (cycle == 0) {
            editor.pasteVoice(0, a.lanes[0]);
        } else if (cycle == 1) {
            editor.pasteVoice(0, b.lanes[0]);
        } else {
            editor.pasteVoice(0, c.lanes[0]);
        }
        cycle = (cycle + 1) % 3;
    });
    CHECK_FALSE(stats.mixed);
    CHECK(stats.operations > 0);
    editor.pasteVoice(0, c.lanes[0]);
    CHECK(heardFinal(engine, 0, 0, c));
}

TEST_CASE("a continuous drag of single-step edits is heard in the next block") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState initial;
    initial.rows = Poly::count;
    initial.length = Clock::steps;
    write(engine, 0, 0, initial);
    std::atomic<bool> stop{false}, started{false}, failed{false};
    std::atomic<unsigned> startedBlocks{0};
    std::array<std::atomic<unsigned>, 128> firstSeen{};
    for (auto& seen : firstSeen) seen.store(0);
    std::thread audio([&] {
        constexpr int sizes[]{64, 97, 128, 257, 37, 511, 83, 301};
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        PlaybackCapture capture;
        engine.observePlayback(&captureRead, &capture);
        unsigned block = 0;
        std::uint64_t frames = 0;
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            const unsigned currentBlock = startedBlocks.fetch_add(1, std::memory_order_acq_rel) + 1;
            const int count = sizes[block % std::size(sizes)];
            capture.clear();
            engine.render(outputs, 2, count, -1, frames * 1000000u / 48000u);
            frames += std::uint64_t(count);
            const Step heard = engine.audibleStep(0, 0, 0, 0);
            if (heard.enabled && heard.note == 48 && heard.velocity > 0 && heard.velocity < 128) {
                unsigned expected = 0;
                firstSeen[heard.velocity].compare_exchange_strong(expected, currentBlock);
            }
            if (capture.overflow) failed.store(true, std::memory_order_relaxed);
            for (int i = 0; i < capture.count; ++i) {
                const auto& read = capture.reads[i];
                if (read.track != 0 || read.slot != 0) continue;
                if (read.column < 0 || read.column >= Pattern::capacity
                    || read.length != engine.audibleLength(0, 0))
                    failed.store(true, std::memory_order_relaxed);
                for (int row = 0; row < Poly::count; ++row)
                    if (read.column >= 0 && read.column < Pattern::capacity
                        && Pattern::unpack(read.lanes[row]) != engine.audibleStep(0, 0, row, read.column))
                        failed.store(true, std::memory_order_relaxed);
            }
            ++block;
        }
        engine.observePlayback(nullptr, nullptr);
    });
    while (!started.load(std::memory_order_acquire))
        std::this_thread::yield();
    PatternEditor editor(engine.bass[0]);
    editor.beginDrag();
    bool late = false;
    for (unsigned value = 1; value <= 100; ++value) {
        Step step = engine.bass[0].pattern.get(0);
        step.enabled = true;
        step.note = 48;
        step.velocity = int(value);
        editor.edit(0, step);
        const unsigned published = startedBlocks.load(std::memory_order_acquire);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (firstSeen[value].load(std::memory_order_acquire) == 0
               && std::chrono::steady_clock::now() < deadline)
            std::this_thread::yield();
        const unsigned heard = firstSeen[value].load(std::memory_order_acquire);
        if (heard == 0 || heard > published + 1)
            late = true;
    }
    editor.endDrag();
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    CHECK_FALSE(late);
    CHECK_FALSE(failed.load());
    CHECK(engine.audibleStep(0, 0, 0, 0).velocity == 100);
    const SlotState finalState = capture(engine, 0, 0);
    CHECK(heardFinal(engine, 0, 0, finalState));
}

TEST_CASE("overdub clear at the start of a recording publishes as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.selectSlot(2, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    SlotState old = canonicalState(2, 0);
    old.length = Pattern::capacity;
    write(engine, 2, 0, old);
    NoteBank bank(engine);
    std::atomic<bool> stop{false}, failed{false}, started{false};
    std::atomic<unsigned> blocks{0};
    const auto clearedStepAllowed = [](int row, const Step& s) {
        if (s == Step{}) return true;
        return row == drums::kick && s.enabled && s.note == 36
            && s.velocity == 110 && !s.accent
            && s.probability == 100 && s.ratchets == 1
            && s.lockA == -1 && s.lockB == -1 && s.lockC == -1
            && s.lockD == -1 && s.lockE == -1 && !s.protect;
    };
    auto allowed = [&](Engine& e) {
        if (matches(e, 2, 0, old))
            return true;
        if (e.audibleLength(2, 0) != old.length)
            return false;
        for (int row = 0; row < 13; ++row)
            for (int step = 0; step < Pattern::capacity; ++step)
                if (!clearedStepAllowed(row, e.audibleStep(2, 0, row, step)))
                    return false;
        return true;
    };
    std::thread audio([&] {
        constexpr int sizes[]{64, 97, 128, 257, 37, 511, 83, 301};
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        PlaybackCapture capture;
        engine.observePlayback(&captureRead, &capture);
        unsigned block = 0;
        std::uint64_t frames = 0;
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            const int count = sizes[block % std::size(sizes)];
            capture.clear();
            engine.render(outputs, 2, count, -1, frames * 1000000u / 48000u);
            frames += std::uint64_t(count);
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < count; ++i)
                    if (!std::isfinite(outputs[side][i]))
                        failed.store(true, std::memory_order_relaxed);
            if (capture.overflow || !allowed(engine)) {
                failed.store(true, std::memory_order_relaxed);
                break;
            }
            for (int i = 0; i < capture.count; ++i) {
                const auto& read = capture.reads[i];
                if (read.track != 2 || read.slot != 0) continue;
                if (read.length != old.length || read.column < 0
                    || read.column >= Pattern::capacity) {
                    failed.store(true, std::memory_order_relaxed);
                    break;
                }
                bool oldColumn = true;
                for (int row = 0; row < 13; ++row)
                    if (Pattern::unpack(read.lanes[row]) != old.lanes[row][read.column])
                        oldColumn = false;
                if (!oldColumn) {
                    bool clearedColumn = true;
                    for (int row = 0; row < 13; ++row)
                        if (!clearedStepAllowed(row, Pattern::unpack(read.lanes[row])))
                            clearedColumn = false;
                    if (!clearedColumn) {
                        failed.store(true, std::memory_order_relaxed);
                        break;
                    }
                }
            }
            ++block;
        }
        engine.observePlayback(nullptr, nullptr);
        blocks.store(block, std::memory_order_relaxed);
    });
    while (!started.load(std::memory_order_acquire))
        std::this_thread::yield();
    unsigned cycles = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    while (!failed.load(std::memory_order_relaxed)
           && std::chrono::steady_clock::now() < deadline) {
        engine.stop();
        write(engine, 2, 0, old);
        engine.player.select(2);
        if (!bank.begin(2, false, false)) break;
        engine.player.post(36, 110, 0, 1);
        const unsigned before = blocks.load(std::memory_order_relaxed);
        const auto wait = std::chrono::steady_clock::now() + std::chrono::milliseconds(5);
        while (blocks.load(std::memory_order_relaxed) < before + 3
               && std::chrono::steady_clock::now() < wait)
            std::this_thread::yield();
        bank.poll();
        bank.finish();
        const auto after = capture(engine, 2, 0);
        if (after == old) continue;
        ++cycles;
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    CHECK_FALSE(failed.load());
    CHECK(cycles > 0);
    engine.stop();
    write(engine, 2, 0, old);
    engine.player.select(2);
    REQUIRE(bank.begin(2, false, false));
    engine.player.post(36, 110, 0, 1);
    std::array<float, 512> left{}, right{};
    float* outputs[]{left.data(), right.data()};
    for (int block = 0; block < 12; ++block)
        engine.render(outputs, 2, 512, -1, std::uint64_t(block) * 512 * 1000000u / 48000u);
    bank.poll();
    bank.finish();
    const SlotState clearedState = capture(engine, 2, 0);
    REQUIRE(clearedState != old);
    CHECK(heardFinal(engine, 2, 0, clearedState));
}

TEST_CASE("take replace and undo/redo publish all rows and steps as one version") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.selectSlot(2, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    SlotState before = canonicalState(2, 0);
    before.length = Pattern::capacity;
    write(engine, 2, 0, before);
    NoteBank bank(engine);
    SlotState after = canonicalState(2, 1);
    after.length = before.length;
    auto afterBank = toBank(after);
    REQUIRE(bank.replace(2, afterBank, false));
    CHECK(capture(engine, 2, 0) == after);
    bool moveFailed = false;
    auto stats = raceStates(engine, 2, 0, {before, after}, [&] {
        if (bank.move(false) != 2 || bank.move(true) != 2) moveFailed = true;
    });
    CHECK_FALSE(moveFailed);
    CHECK_FALSE(stats.mixed);
    CHECK(stats.operations > 0);
    REQUIRE(bank.move(false) == 2);
    CHECK(heardFinal(engine, 2, 0, before));
    REQUIRE(bank.move(true) == 2);
    CHECK(heardFinal(engine, 2, 0, after));
}
