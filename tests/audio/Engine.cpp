#include "audio/Engine.h"
#include <memory>
#include <doctest/doctest.h>
#include <array>
#include <algorithm>
#include <cmath>

using fb::Engine;

TEST_CASE("stereo smoke: 440 Hz, bounded level, variable blocks and no DC") {
    for (int rate : {44100, 48000, 96000}) {
        auto engineStorage = std::make_unique<Engine>();
        Engine& engine = *engineStorage;
        engine.monitor(true);
        engine.prepare(rate);
        engine.setGain(-20);
        engine.play();
        std::array<float, 1024> left{}, right{};
        float* planes[]{left.data(), nullptr, right.data()};
        engine.render(planes, 3, 1024);
        int crossings = 0;
        double sum = 0, power = 0;
        float previous = left.back();
        bool valid = true;
        for (int offset = 0; offset < rate;) {
            const int count = std::min(rate - offset, offset % 385 ? 128 : 257);
            engine.render(planes, 3, count);
            for (int i = 0; i < count; ++i) {
                const float x = left[i];
                valid &= x == right[i] && std::abs(x) <= 0.10001f;
                sum += x;
                power += x * x;
                crossings += previous < 0 && x >= 0;
                previous = x;
            }
            offset += count;
        }
        CHECK(valid);
        CHECK(crossings == 440);
        CHECK(std::abs(sum / rate) < 1e-6);
        CHECK(power / rate == doctest::Approx(0.005));
        CHECK(engine.step() == 8);
    }
}

TEST_CASE("mute advances time, fast restart rewinds and stop fades to exact silence") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.monitor(true);
    float samples[6500];
    float* plane[]{samples};
    engine.prepare(48000);
    engine.render(plane, 1, 128);
    CHECK(engine.takePeak() == 0);
    engine.setGain(80);
    engine.play();
    engine.render(plane, 1, 1000);
    CHECK(engine.takePeak() == doctest::Approx(std::pow(10.f, -12.f / 20.f)));
    engine.mute(true);
    engine.render(plane, 1, 6000);
    CHECK(samples[10] != 0);
    CHECK(std::all_of(samples + 239, samples + 6000, [](float x) { return x == 0; }));
    CHECK(engine.step() == 1);
    engine.stop();
    engine.play();
    engine.mute(false);
    engine.render(plane, 1, 128);
    CHECK(engine.step() == 0);
    CHECK(engine.takePeak() > 0);
    engine.stop();
    engine.render(plane, 1, 240);
    CHECK(engine.takePeak() > 0);
    engine.render(plane, 1, 512);
    CHECK(engine.takePeak() == 0);
    CHECK(engine.step() == 0);
    engine.play();
    engine.prepare(96000);
    CHECK_FALSE(engine.playing());
    engine.render(plane, 1, 512);
    CHECK(engine.takePeak() == 0);
}

TEST_CASE("block changes preserve a partial sixteenth and select the correct sample") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.monitor(true);
    engine.prepare(48000);
    engine.play();
    float samples[3000];
    float* plane[]{samples};
    engine.render(plane, 1, 3000);
    engine.setTempo(240);
    engine.render(plane, 1, 1500);
    CHECK(engine.step() == 0);
    engine.render(plane, 1, 1);
    CHECK(engine.step() == 1);
    engine.stop();
    engine.render(plane, 1, 1);
    CHECK(engine.step() == 0);
}

TEST_CASE("peak survives a silent block until read and gain clamps at the low end") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.monitor(true);
    engine.prepare(48000);
    engine.setGain(-100);
    engine.play();
    engine.render(nullptr, 0, 1200);
    engine.mute(true);
    float* inactive[]{nullptr, nullptr};
    engine.render(inactive, 2, 1024);
    engine.render(inactive, 2, 128);
    CHECK(engine.takePeak() == doctest::Approx(0.001));
    CHECK(engine.takePeak() == 0);
}

TEST_CASE("tempo bounds, repeated commands, empty buffers and wrap through the engine") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.monitor(true);
    engine.prepare(48000);
    engine.play();
    engine.setTempo(1000);
    engine.render(nullptr, 0, 2400 * 16);
    CHECK(engine.step() == 15);
    engine.play();
    engine.render(nullptr, 0, 0);
    CHECK(engine.step() == 15);
    engine.render(nullptr, 0, 1);
    CHECK(engine.step() == 0);
    engine.render(nullptr, 0, 2400);
    CHECK(engine.step() == 1);
    engine.stop();
    engine.stop();
    engine.play();
    engine.setTempo(0);
    engine.render(nullptr, 0, 18000);
    CHECK(engine.step() == 0);
    engine.render(nullptr, 0, 1);
    CHECK(engine.step() == 1);
}
