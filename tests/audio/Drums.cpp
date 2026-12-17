#include "audio/Engine.h"
#include <memory>
#include <doctest/doctest.h>
#include <vector>

using namespace fb;
namespace {
void clear(drums::Machine& kit) {
    for (auto& lane : kit.lanes)
        for (int i = 0; i < Clock::steps; ++i)
            lane.pattern.set(i, {});
}
constexpr Step hit{36, 110, 50, true};
std::vector<float> capture(drums::Machine& kit, int count) {
    std::vector<float> audio(count);
    for (auto& x : audio)
        x = kit.next();
    return audio;
}
}

TEST_CASE("all original voices produce finite transients and reach silence") {
    for (auto style : {drums::Kit::round, drums::Kit::punch}) {
        drums::Machine kit(style);
        CHECK(kit.size() == (style == drums::Kit::round ? 13 : 11));
        clear(kit);
        for (int row = 0; row < kit.size(); ++row) {
            CAPTURE(row);
            kit.lanes[row].pattern.set(0, hit);
            for (int rate : {44100, 48000, 96000}) {
                kit.prepare(rate);
                kit.trigger(0);
                bool valid = true;
                float peak = 0;
                for (int i = 0; i < rate * 2; ++i) {
                    const float x = kit.next();
                    valid &= std::isfinite(x) && std::abs(x) < 2;
                    peak = std::max(peak, std::abs(x));
                }
                CHECK(valid);
                CHECK(peak > 0.02f);
                CHECK_FALSE(kit.active(row));
                CHECK(kit.next() == 0);
            }
            kit.lanes[row].pattern.set(0, {});
        }
    }
}

TEST_CASE("hat choke is reciprocal and closed wins simultaneous hits") {
    for (auto style : {drums::Kit::round, drums::Kit::punch}) {
        drums::Machine kit(style);
        clear(kit);
        kit.prepare(48000);
        auto& open = kit.lanes[drums::open].pattern;
        auto& closed = kit.lanes[drums::closed].pattern;
        open.set(0, hit);
        closed.set(1, hit);
        open.set(2, hit);
        closed.set(2, hit);
        kit.trigger(0);
        capture(kit, 500);
        CHECK(kit.active(drums::open));
        kit.trigger(1);
        CHECK_FALSE(kit.active(drums::open));
        CHECK(kit.active(drums::closed));
        capture(kit, 500);
        kit.trigger(0);
        CHECK_FALSE(kit.active(drums::closed));
        kit.trigger(2);
        CHECK(kit.active(drums::closed));
        CHECK_FALSE(kit.active(drums::open));
        capture(kit, 6000);
        CHECK(kit.next() == 0);
    }
}

TEST_CASE("retrigger resets phase and noise with a bounded de-click tail") {
    drums::Machine kit(drums::Kit::punch);
    clear(kit);
    kit.prepare(48000);
    for (int row = 0; row < kit.size(); ++row) {
        kit.lanes[row].pattern.set(0, hit);
        kit.trigger(0);
        const auto first = capture(kit, 1024);
        for (int i = 0; i < 100; ++i) {
            kit.trigger(0);
            capture(kit, 11);
        }
        kit.trigger(0);
        const auto second = capture(kit, 1024);
        CHECK(std::equal(first.begin() + 48, first.end(), second.begin() + 48));
        kit.lanes[row].pattern.set(0, {});
        kit.prepare(48000);
    }
}

TEST_CASE("Drum 09 PCM changes with trim and reverse, drum velocity and accent scale linearly") {
    drums::Machine kit(drums::Kit::punch);
    clear(kit);
    auto& lane = kit.lanes[drums::metal];
    auto sound = [&](drums::Tone tone, int velocity, bool accent) {
        kit.prepare(44100);
        lane.setTone(tone);
        lane.pattern.set(0, {60, velocity, 7, true, accent, true});
        kit.trigger(0);
        return capture(kit, 2048);
    };
    const auto normal = sound({}, 100, false);
    CHECK(sound({0, 100, 80, 80}, 100, false) != normal);
    CHECK(sound({0, 100, 80, 0, true}, 100, false) != normal);
    CHECK(sound({12, 100, 80}, 100, false) != normal);
    CHECK(sound({0, 100, 0}, 100, false) == std::vector<float>(2048));
    auto quiet = sound({}, 50, false);
    auto loud = sound({}, 100, true);
    for (int i = 100; i < 2048; i += 29) {
        CHECK(quiet[i] == doctest::Approx(normal[i] * 0.5f));
        CHECK(loud[i] == doctest::Approx(normal[i] * 1.25f));
    }
}

TEST_CASE("four tracks share exact rational timing across independent loops") {
    for (int rate : {44100, 48000, 96000}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(rate);
        e.setTempo(271);
        const int lengths[]{16, 13, 7, 11};
        for (int j = 0; j < 4; ++j)
            e.tracks[j].setLength(lengths[j]);
        e.play();
        int elapsed = 0;
        for (int edge = 1; edge <= 512; ++edge) {
            const int deadline = int((edge * 15LL * rate + 270) / 271);
            e.render(nullptr, 0, deadline - elapsed);
            for (int j = 0; j < 4; ++j)
                REQUIRE(e.tracks[j].position.load() == (edge - 1) % lengths[j]);
            e.render(nullptr, 0, 1);
            for (int j = 0; j < 4; ++j)
                REQUIRE(e.tracks[j].position.load() == edge % lengths[j]);
            elapsed = deadline + 1;
        }
        e.stop();
        e.render(nullptr, 0, rate / 100);
        for (auto& t : e.tracks)
            CHECK(t.position.load() == 0);
    }
}

TEST_CASE("all four starter tracks contribute distinct audio, and editing B leaves A unchanged") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto stem = [&](int selected) {
        for (int i = 0; i < 4; ++i)
            engine.tracks[i].muted.store(selected != i);
        engine.prepare(48000);
        engine.play();
        std::vector<float> audio(96000);
        float* out[]{audio.data()};
        engine.render(out, 1, int(audio.size()));
        return audio;
    };
    std::array<std::vector<float>, 4> audio;
    for (int i = 0; i < 4; ++i) {
        audio[i] = stem(i);
        CHECK(engine.takePeak() > 0.001f);
        for (int j = 0; j < i; ++j)
            CHECK(audio[i] != audio[j]);
    }
    engine.bass[1].synth.set(acid::cutoff, 60);
    engine.bass[1].pattern.set(0, hit);
    CHECK(stem(0) == audio[0]);
    CHECK(stem(1) != audio[1]);
    CHECK(stem(-1) == std::vector<float>(96000));
}

TEST_CASE("trimmed cymbals fade at both sample boundaries and unused rows are silent") {
    drums::Machine kit(drums::Kit::punch);
    CHECK(kit.sound(drums::claves).level == 0);
    CHECK_FALSE(kit.lanes[drums::maracas].pattern.get(0).enabled);
    clear(kit);
    for (bool reverse : {false, true}) {
        auto& lane = kit.lanes[drums::cymbal];
        lane.setTone({0, 200, 100, 90, reverse});
        lane.pattern.set(0, hit);
        kit.prepare(48000);
        kit.trigger(0);
        const auto audio = capture(kit, 9700);
        CHECK(std::abs(audio[9599]) < 0.02);
        CHECK(audio[9600] == 0);
        CHECK_FALSE(kit.active(drums::cymbal));
    }
}

TEST_CASE("isolated drums sound only on their own fractional loop boundaries") {
    for (int k = 0; k < 2; ++k) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        auto& kit = e.kits[k];
        clear(kit);
        kit.lanes[drums::rim].pattern.set(0, hit);
        const int length = k ? 11 : 7;
        for (int i = 0; i < 4; ++i)
            e.tracks[i].muted.store(i != k + 2);
        e.tracks[k + 2].setLength(length);
        e.prepare(44100);
        e.setTempo(137);
        e.play();
        int elapsed = 0;
        for (int cycle = 0; cycle < 20; ++cycle) {
            const int start = int((cycle * length * 661500LL + 136) / 137);
            if (cycle > 0) {
                e.render(nullptr, 0, start - elapsed - 100);
                e.takePeak();
                e.render(nullptr, 0, 100);
                CHECK(e.takePeak() == 0);
            }
            float samples[128];
            float* output[]{samples};
            e.render(output, 1, 128);
            CHECK(samples[0] == 0);
            CHECK(samples[1] != 0);
            elapsed = start + 128;
        }
    }
}
