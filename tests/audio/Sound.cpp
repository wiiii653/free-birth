#include "project/Project.h"
#include <memory>
#include "sequencer/Session.h"
#include <doctest/doctest.h>
#include <cmath>
#include <numbers>

using namespace fb;
namespace bus = fb::fx::bus;

TEST_CASE("the linked compressor tracks its time constants and preserves stereo balance") {
    auto patch = bus::defaults;
    patch[bus::mix] = 100;
    patch[bus::release] = 100;
    for (int rate : {8000, 44100, 48000, 96000, 768000}) {
        CAPTURE(rate);
        bus::Processor processor;
        processor.prepare(rate);
        processor.block(patch);
        processor.restart();
        const double target = (18 - 20 * std::log10(2.)) * 0.75;
        const fx::Stereo input{-0.25f, 0.5f};
        for (int i = 0; i < rate / 100; ++i) processor.compress(input);
        CHECK(std::abs(processor.reduction() - target * (1 - std::exp(-1.))) < 0.002);
        for (int i = 0; i < rate / 10; ++i) processor.compress(input);
        auto result = processor.compress(input);
        CHECK(std::abs(processor.reduction() - target) < 0.005);
        CHECK(result[1] == -2 * result[0]);
        CHECK(std::abs(result[1] - 0.5 * std::pow(10., -target / 20)) < 0.001);
        for (int i = 0; i < rate / 10; ++i) processor.compress({});
        CHECK(std::abs(processor.reduction() - target * std::exp(-1.)) < 0.005);
        processor.restart();
        CHECK(processor.reduction() == 0);
    }
}

TEST_CASE("dry path is exact, distortion curves differ and chorus restart masks old samples") {
    bus::Processor processor;
    processor.prepare(48000);
    const fx::Stereo input{0.5f, -0.5f};
    CHECK(processor.compress(processor.colour(input)) == input);
    auto patch = bus::defaults;
    patch[bus::dirt] = 100;
    patch[bus::gain] = 12;
    float output[3]{};
    for (int i = 0; i < 3; ++i) {
        patch[bus::shape] = i;
        processor.block(patch);
        processor.restart();
        for (int n = 0; n < 100; ++n) output[i] = processor.colour(input)[0];
    }
    CHECK(output[0] == doctest::Approx(std::tanh(0.5 * std::pow(10., 0.6))));
    CHECK(output[1] == doctest::Approx(1));
    CHECK(std::abs(output[2]) < 0.01);
    patch = bus::defaults;
    patch[bus::chorus] = 100;
    patch[bus::depth] = 0;
    processor.block(patch);
    processor.restart();
    const fx::Stereo half{0.25f, -0.25f};
    CHECK(processor.colour(input) == half);
    for (int i = 1; i < 576; ++i) REQUIRE(processor.colour({}) == fx::Stereo{});
    CHECK(processor.colour({}) == half);
    processor.colour(input);
    processor.restart();
    for (int i = 0; i < 600; ++i) REQUIRE(processor.colour({}) == fx::Stereo{});
}

TEST_CASE("extreme live changes remain finite, chorus widens mono, rack bypass is dry") {
    for (int rate : {8000, 48000, 768000}) {
        fx::Controls controls;
        fx::Rack rack;
        rack.prepare(rate);
        bus::Patch high{}, low{};
        for (int i = 0; i < bus::count; ++i) {
            high[i] = bus::specs[i].high;
            low[i] = bus::specs[i].low;
        }
        high[bus::threshold] = -48;
        controls.sound.apply(high);
        rack.block(controls, 120);
        rack.edge(controls, 0, true);
        bool wide = false, stable = true;
        for (int n = 0; n < 65536; ++n) {
            if (n > 18000 && n % 997 == 0) {
                controls.sound.apply(n % 2 ? high : low);
                rack.block(controls, 120);
            }
            const float s = std::sin(n * 0.057f);
            auto out = rack.process({s, s});
            wide |= out[0] != out[1];
            for (float v : out) stable &= std::isfinite(v) && std::abs(v) <= 4;
        }
        CHECK(stable);
        CHECK(wide);
        controls.bypass.store(true);
        rack.block(controls, 120);
        rack.edge(controls, 0, true);
        const fx::Stereo input{0.375f, -0.625f};
        CHECK(rack.process(input) == input);
        CHECK(rack.reduction() == 0);
    }
}

TEST_CASE("pulse is DC corrected and sub adds the lower octave") {
    for (double width : {0.15, 0.5, 0.85}) {
        acid::Oscillator oscillator;
        double dc = 0;
        for (int i = 0; i < 48000; ++i) dc += oscillator.next(440. / 48000, 1, width);
        CHECK(std::abs(dc / 48000) < 0.00001);
    }
    auto patch = acid::Controls{}.read();
    patch[acid::cutoff] = 9000;
    patch[acid::drive] = patch[acid::depth] = patch[acid::resonance] = 0;
    auto magnitude = [&] {
        acid::Voice voice;
        voice.prepare(48000, patch);
        voice.trigger({69, 127, 100, true});
        double sine = 0, cosine = 0;
        for (int i = 0; i < 28800; ++i) {
            float s = voice.next();
            if (i < 4800) continue;
            const double phase = i * 2 * std::numbers::pi * 220 / 48000;
            sine += s * std::sin(phase);
            cosine += s * std::cos(phase);
        }
        return std::hypot(sine, cosine) / 12000;
    };
    CHECK(magnitude() < 0.001);
    patch[acid::sub] = 100;
    CHECK(magnitude() > 0.15);
}

TEST_CASE("voice and bus edits share history without touching patterns") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    SessionHistory history;
    history.reset(engine);
    auto original = Project::capture(engine);
    preset(engine, 0, 4);
    preset(engine, 1, 7);
    engine.effects.sound.set(bus::dirt, 68);
    history.record(engine);
    auto edited = Project::capture(engine);
    CHECK(edited.synths[0][acid::sub] == 78);
    CHECK(edited.synths[1][acid::lfoDepth] == 74);
    CHECK(original.tracks == edited.tracks);
    history.move(engine, false);
    CHECK(Project::capture(engine) == original);
    history.move(engine, true);
    CHECK(Project::capture(engine) == edited);
}
