#include "audio/Engine.h"
#include "sequencer/PatternEditor.h"
#include "project/Project.h"
#include <doctest/doctest.h>
#include <memory>
#include <vector>

using namespace fb;

TEST_CASE("queued banks latch on the chosen boundary, coalesce and cancel") {
    for (int q : {1, 4, 16, 64}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(8000);
        e.play();
        e.render(nullptr, 0, 57);
        e.selectSlot(0, 3, q);
        e.selectSlot(0, 2, q);
        e.selectSlot(1, 3, q);
        e.selectSlot(1, 0, q);
        e.render(nullptr, 0, 1000 * q - 57);
        CHECK(e.tracks[0].sounding.load() == 0);
        e.render(nullptr, 0, 1);
        CHECK(e.tracks[0].sounding.load() == 2);
        CHECK(e.tracks[0].position.load() == 0);
        CHECK(e.tracks[1].sounding.load() == 0);
        CHECK(e.tracks[1].position.load() == q % 16);
        e.render(nullptr, 0, 1000);
        CHECK(e.tracks[0].position.load() == 1);
    }
}

TEST_CASE("pattern launch quantization and lengths work above slot three") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    e.play();
    e.render(nullptr, 0, 57);
    e.selectSlot(0, 5, 16);
    e.selectSlot(1, 15, 4);
    e.render(nullptr, 0, 1000 * 16 - 57);
    CHECK(e.tracks[0].sounding.load() == 0);
    CHECK(e.tracks[1].sounding.load() == 15);
    e.render(nullptr, 0, 1);
    CHECK(e.tracks[0].sounding.load() == 5);
    CHECK(e.tracks[0].selected() == 5);
    CHECK(e.tracks[0].position.load() == 0);
    e.render(nullptr, 0, 1000);
    CHECK(e.tracks[0].position.load() == 1);
    e.selectSlot(0, 5);
    e.tracks[0].setLength(15);
    e.selectSlot(0, 6);
    CHECK(e.tracks[0].steps() == 16);
    e.selectSlot(0, 5);
    CHECK(e.tracks[0].steps() == 15);
}

TEST_CASE("a recorded take stores pattern launches above slot three") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    e.selectSlot(0, 12);
    e.selectSlot(2, 15);
    REQUIRE(e.record());
    e.render(nullptr, 0, 1000);
    e.selectSlot(0, 14, 4);
    e.selectSlot(2, 8, 4);
    e.render(nullptr, 0, 3000);
    e.render(nullptr, 0, 1000);
    e.stop();
    const auto song = e.take.read();
    REQUIRE(song.length == 2);
    CHECK(song.scenes[0].clips == std::array<int, 4>{12, 0, 15, 0});
    CHECK(song.scenes[0].steps() == 4);
    CHECK(song.scenes[1].clips == std::array<int, 4>{14, 0, 8, 0});
    CHECK(song.scenes[1].steps() == 1);
    CHECK(song.scenes[1].carry);
}

TEST_CASE("four resolutions retain phase at uneven block boundaries and independent loop lengths") {
    for (int rate : {44100, 48000, 96000}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(rate);
        e.setTempo(197);
        for (int i = 0; i < 4; ++i) {
            e.tracks[i].resolution.store(i);
            e.tracks[i].setLength(13 + i);
        }
        e.play();
        int frames = 0;
        for (int block = 0; block < 1600; ++block) {
            const int n = (block * 167 % 703) + 1;
            e.render(nullptr, 0, n);
            frames += n;
            for (int i = 0; i < 4; ++i) {
                const auto ticks = (frames - 1) * 197LL * Clock::ticks / (15LL * rate);
                REQUIRE(e.tracks[i].position.load() == int(ticks / Groove::period(i)) % (13 + i));
            }
        }
    }
}

TEST_CASE("signed offsets place drum hits at exact frames and clamp the first early hit") {
    for (int shift : {-12, 0, 12}) {
        for (int index : {0, 1}) {
            auto eStorage = std::make_unique<Engine>();
            Engine& e = *eStorage;
            e.prepare(48000);
            auto& kit = e.kits[0];
            Step hit{36, 90, 60, true};
            hit.shift = shift;
            kit.lanes[drums::claves].pattern.set(index, hit);
            e.play();
            const int onset = std::max(0, index * 6000 + shift * 60);
            if (onset) e.render(nullptr, 0, onset);
            CHECK_FALSE(kit.active(drums::claves));
            e.render(nullptr, 0, 1);
            CHECK(kit.active(drums::claves));
        }
    }
}

TEST_CASE("a launch take replays every sample including carried triplets and seeded ratchets") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.tracks[1].resolution.store(2);
    e.tracks[1].setLength(11);
    e.tracks[3].resolution.store(3);
    e.bass[1].pattern.set(2, {48, 96, 65, true, true, false, 70, 4, 70, 50, -9});
    e.bass[0].pattern.set(0, {31, 127, 90, true}, 2);
    REQUIRE(e.record());
    std::vector<float> audio(21 * 6000), replay(audio.size());
    auto render = [&](int start, int count) {
        float* p = audio.data() + start * 6000;
        e.render(&p, 1, count * 6000);
    };
    render(0, 1);
    e.selectSlot(0, 2, 4);
    render(1, 6);
    e.selectSlot(2, 1, 16);
    render(7, 14);
    e.stop();
    auto song = e.take.read();
    REQUIRE(song.length == 3);
    CHECK(song.scenes[0].steps() == 4);
    CHECK(song.scenes[1].steps() == 12);
    CHECK(song.scenes[2].steps() == 5);
    CHECK(song.scenes[1].carry);
    e.timeline.apply(song);
    auto p = Project::capture(e);
    auto offlineStorage = std::make_unique<Engine>();
    Engine& offline = *offlineStorage;
    p.apply(offline);
    offline.prepare(48000);
    offline.play();
    for (int pos = 0; pos < int(audio.size()); pos += 239) {
        float* out = replay.data() + pos;
        offline.render(&out, 1, std::min(239, int(audio.size()) - pos));
    }
    CHECK(std::equal(audio.begin(), audio.end(), replay.begin()));
}

TEST_CASE("arming mid-play waits for a bar, stop cancels arming and full takes never overwrite") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    e.play();
    e.render(nullptr, 0, 321);
    REQUIRE(e.record());
    e.render(nullptr, 0, 15679);
    CHECK(e.take.read().length == 0);
    for (int n = 0; n <= Song::capacity; ++n) {
        e.selectSlot(0, n % 4);
        e.render(nullptr, 0, 1000);
    }
    CHECK(e.take.complete());
    auto song = e.take.read();
    REQUIRE(song.length == Song::capacity);
    CHECK(song.steps() == Song::capacity);
    CHECK(song.scenes.back().clips[0] == 3);
    e.stop();
    REQUIRE(e.record());
    e.stop();
    e.play();
    e.render(nullptr, 0, 1000);
    CHECK(e.take.read().length == 0);
    e.stop();
    REQUIRE(e.record());
    e.render(nullptr, 0, 129000);
    CHECK(e.take.read().length == 2);
    CHECK(e.take.read().steps() == 129);
    e.stop();
    e.timeline.apply(song);
    CHECK_FALSE(e.record());
}

TEST_CASE("a shorter take after a full take never exposes older scenes") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    REQUIRE(e.record());
    for (int n = 0; n <= Song::capacity; ++n) {
        e.selectSlot(0, n % 4);
        e.render(nullptr, 0, 1000);
    }
    CHECK(e.take.complete());
    REQUIRE(e.take.read().length == Song::capacity);
    e.stop();
    e.selectSlot(0, 2);
    REQUIRE(e.record());
    e.render(nullptr, 0, 1000);
    e.selectSlot(0, 1);
    e.render(nullptr, 0, 1000);
    e.stop();
    const auto shorter = e.take.read();
    REQUIRE(shorter.length == 2);
    CHECK(shorter.scenes[0].clips[0] == 2);
    CHECK(shorter.scenes[1].clips[0] == 1);
    CHECK(shorter.scenes[2] == Scene{});
    CHECK_FALSE(e.take.complete());
}

TEST_CASE("mutation is repeatable and leaves protected steps and hidden pages intact") {
    Pattern p;
    PatternEditor ed(p);
    auto step = p.get(0);
    step.protect = true;
    step.shift = -11;
    ed.edit(0, step);
    auto before = ed.copy();
    ed.mutate(13, 144, 100, false);
    auto after = ed.copy();
    CHECK(before != after);
    CHECK(after[0] == step);
    CHECK(std::equal(before.begin()+13, before.end(), after.begin()+13));
    ed.undo();
    CHECK(ed.copy() == before);
    ed.mutate(13, 144, 100, false);
    CHECK(ed.copy() == after);
    ed.undo();
    ed.mutate(13, 144, 0, true);
    CHECK(ed.copy() == before);
}

TEST_CASE("hold gestures do not edit the project and stop clears all overrides") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    auto state = Project::capture(e);
    e.play();
    e.gestures.store(15);
    e.render(nullptr, 0, 2);
    CHECK(e.kits[0].active(drums::snare));
    CHECK(e.kits[1].active(drums::highTom));
    CHECK(Project::capture(e) == state);
    e.stop();
    CHECK(e.gestures.load() == 0);
}

TEST_CASE("all sixteen startup pads play and preserve the original A banks") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    const auto original = Project::capture(e);
    loadLaunchBanks(e);
    const auto banks = Project::capture(e);
    for (int i = 0; i < 4; ++i) {
        const auto& t = banks.tracks[i];
        CHECK(t.banks[0] == original.tracks[i].banks[0]);
        for (int b = 0; b < Pattern::pageSize; ++b) {
            bool enabled = false;
            for (auto& row : t.banks[b].lanes)
                for (int n = 0; n < t.banks[b].length; ++n) enabled |= row[n].enabled;
            CHECK(enabled);
        }
        for (int b = Pattern::pageSize; b < Pattern::slots; ++b) {
            CHECK(t.banks[b].length == 16);
            for (const auto& row : t.banks[b].lanes)
                for (const auto& step : row) CHECK(step == Step{});
        }
    }
}

TEST_CASE("a full gate on the penultimate ratchet cannot cut off the final slide") {
    Groove::Lane lane;
    const int span = Groove::period(2);
    lane.schedule({36, 105, 100, true, false, true, 100, 4}, 0, span, true);
    for (int i = 0; i < 4; ++i) {
        const auto now = i * span / 4;
        REQUIRE(lane.fire(now, span, true));
        CHECK_FALSE(lane.fire(now + 1, span, true));
    }
    CHECK(lane.next() == Groove::never);
}
