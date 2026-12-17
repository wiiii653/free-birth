#include "audio/Engine.h"
#include <doctest/doctest.h>
#include <complex>
#include <memory>
#include <numbers>
#include <vector>

using namespace fb;

namespace {
double energy(acid::Voice& voice, int frames) {
    double sum = 0;
    for (int i = 0; i < frames; ++i) {
        const double x = voice.next();
        sum += x * x;
    }
    return sum / frames;
}

std::vector<float> render(Engine& engine, int frames, int block = 128) {
    std::vector<float> samples(frames);
    for (int i = 0; i < frames; i += block) {
        float* output[]{samples.data() + i};
        engine.render(output, 1, std::min(frames - i, block));
    }
    return samples;
}
}

TEST_CASE("PolyBLEP reduces the first folded harmonic of saw and square") {
    // At 10 kHz / 48 kHz, the third harmonic folds onto 18 kHz.
    for (int square : {0, 1}) {
        acid::Oscillator osc;
        std::complex<double> naive{}, corrected{};
        for (int i = 0; i < 4800; ++i) {
            double phase = (i * 10 % 48) / 48.0;
            const auto basis = std::polar(1.0, i * std::numbers::pi * 0.75);
            naive += basis * (square ? (phase < 0.5 ? 1.0 : -1.0) : 2 * phase - 1);
            corrected += basis * osc.next(10.0 / 48, square);
        }
        CHECK(std::abs(corrected) < 0.35 * std::abs(naive));
    }
}

TEST_CASE("voice pitch and tuning at supported rates") {
    for (int rate : {44100, 48000, 96000}) {
        for (int cents : {-100, 0, 100}) {
            auto patch = acid::Controls{}.read();
            patch[acid::tune] = cents;
            patch[acid::cutoff] = 10000;
            patch[acid::resonance] = 0;
            patch[acid::depth] = 0;
            acid::Voice voice;
            voice.prepare(rate, patch);
            voice.trigger({69, 110, 100, true});
            energy(voice, 1024);
            int edges = 0;
            double sum = 0;
            float previous = voice.next();
            for (int i = 0; i < rate; ++i) {
                const auto x = voice.next();
                edges += previous <= 0 && x > 0;
                previous = x;
                sum += x;
            }
            CHECK(std::abs(edges - 440 * std::exp2(cents / 1200.0)) <= 1);
            CHECK(std::abs(sum / rate) < 0.003);
        }
    }
}

TEST_CASE("decay, accent, velocity and release") {
    acid::Voice voice;
    auto patch = acid::Controls{}.read();
    patch[acid::decay] = 100;
    auto measure = [&](int velocity, bool accent) {
        voice.prepare(48000, patch);
        voice.trigger({36, velocity, 60, true, accent});
        return energy(voice, 4800);
    };
    const double normal = measure(100, false);
    CHECK(voice.envelope() == doctest::Approx(std::exp(-1.0)));
    CHECK(normal > 0.001);
    CHECK(measure(50, false) < 0.3 * normal);
    CHECK(measure(100, true) > 1.2 * normal);
    voice.release();
    CHECK(energy(voice, 3000) > 0);
    CHECK(energy(voice, 128) == 0);
}

TEST_CASE("legato preserves the envelope and retargets from the current pitch") {
    acid::Voice voice;
    auto patch = acid::Controls{}.read();
    patch[acid::slideTime] = 100;
    voice.prepare(48000, patch);
    voice.trigger({36, 100, 5, true, false, true});
    energy(voice, 1000);
    const auto env = voice.envelope();
    voice.trigger({48, 100, 5, true, false, true});
    CHECK(voice.envelope() == env);
    CHECK(voice.pitch() == 36);
    energy(voice, 2400);
    CHECK(voice.pitch() == doctest::Approx(42));
    voice.trigger({30, 100, 5, true, false, true});
    CHECK(voice.pitch() == doctest::Approx(42));
    energy(voice, 4800);
    CHECK(voice.pitch() == 30);
    voice.trigger({});
    voice.trigger({60, 100, 100, true});
    CHECK(voice.pitch() == 60);
    CHECK(voice.envelope() == 1);
}

TEST_CASE("resonant filter and voice remain finite at extremes") {
    for (int rate : {8000, 44100, 48000, 96000}) {
        acid::LowPass filter;
        acid::Voice voice;
        acid::Controls controls;
        voice.prepare(rate, controls.read());
        bool stable = true;
        for (int i = 0; i < rate; ++i) {
            if (i % 997 == 0) {
                for (int p = 0; p < acid::count; ++p)
                    controls.set(acid::Param(p), i % 2 ? 99999 : -99999);
                controls.set(acid::resonance, 100);
                voice.setPatch(controls.read());
                voice.trigger({i % 2 ? 24 : 84, 127, 100, true, true});
            }
            const double raw = filter.process(std::sin(i * 0.05), i % 2 ? 0.42 : 40.0 / rate, 0.12);
            stable &= std::abs(raw) < 30 && std::abs(voice.next()) <= 1;
        }
        CHECK(stable);
    }
}

TEST_CASE("pattern edits are coherent, bounded and latched at step edges") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    for (int i = 1; i < 4; ++i) engine.tracks[i].muted.store(1);
    auto& pattern = engine.bass[0].pattern;
    pattern.set(1, {200, -2, 101, true, true, true});
    const Step bounded{84, 1, 100, true, true, true};
    CHECK(pattern.get(1) == bounded);
    for (int i = 0; i < Clock::steps; ++i)
        pattern.set(i, {});
    engine.prepare(48000);
    engine.play();
    render(engine, 1);
    pattern.set(0, {48, 127, 100, true});
    pattern.set(1, {36, 127, 1, true});
    render(engine, 5999);
    CHECK(engine.takePeak() == 0);
    render(engine, 500);
    CHECK(engine.takePeak() > 0);
    render(engine, 3000);
    engine.takePeak();
    render(engine, 2500);
    CHECK(engine.takePeak() == 0);
    render(engine, 84000);
    CHECK(engine.takePeak() == 0);
    render(engine, 500);
    CHECK(engine.takePeak() > 0);
}

TEST_CASE("gate thresholds follow clock phase through tempo edits") {
    Clock c;
    c.prepare(48000);
    c.play();
    for (int i = 0; i < 1500; ++i)
        c.tick();
    c.setTempo(240);
    for (int i = 0; i < 750; ++i)
        c.tick();
    CHECK_FALSE(c.pastGate(50));
    c.tick();
    CHECK(c.pastGate(50));
}

TEST_CASE("pattern is block invariant and monitor-independent with exact stop silence") {
    auto firstStorage = std::make_unique<Engine>(), secondStorage = std::make_unique<Engine>();
    Engine& a = *firstStorage;
    Engine& b = *secondStorage;
    for (auto* engine : {&a, &b}) {
        engine->prepare(44100);
        engine->setTempo(137);
        engine->play();
    }
    const auto reference = render(a, 165000, 127);
    CHECK(reference == render(b, 165000, 1024));
    CHECK(a.takePeak() > 0.005f);
    a.stop();
    render(a, 221);
    CHECK(render(a, 512) == std::vector<float>(512));
    a.play();
    CHECK(render(a, 165000, 213) == reference);
}

TEST_CASE("live edits change timbre and mute preserves the sequence") {
    auto firstStorage = std::make_unique<Engine>(), secondStorage = std::make_unique<Engine>();
    Engine& a = *firstStorage;
    Engine& b = *secondStorage;
    for (auto* engine : {&a, &b}) {
        engine->prepare(48000);
        engine->play();
        render(*engine, 1000);
    }
    a.mute(true);
    render(a, 240);
    CHECK(render(a, 12000) == std::vector<float>(12000));
    a.mute(false);
    render(a, 240);
    render(b, 12480);
    CHECK(render(a, 2000) == render(b, 2000));
    a.bass[0].synth.set(acid::square, 1);
    a.bass[0].synth.set(acid::cutoff, 60);
    CHECK(render(a, 8000) != render(b, 8000));
}

TEST_CASE("default rest round trips and fractional gate times retain the remainder") {
    Pattern pattern;
    pattern.set(3, {});
    CHECK(pattern.get(3) == Step{});
    Clock clock;
    clock.prepare(44100);
    clock.setTempo(137);
    clock.play();
    int index = -1;
    bool closed = false;
    for (int frame = 0; frame < 44100; ++frame) {
        if (clock.tick()) {
            ++index;
            closed = false;
        }
        if (!closed && clock.pastGate(63)) {
            const auto deadline = (index * 100LL + 63) * 44100 * 15;
            CHECK(frame == (deadline + 13699) / 13700);
            closed = true;
        }
    }
    CHECK(index == 9);
}

TEST_CASE("slide holds across the last step and rests break the tie") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    for (int i = 1; i < 4; ++i) engine.tracks[i].muted.store(1);
    engine.prepare(48000);
    for (int i = 0; i < Clock::steps; ++i)
        engine.bass[0].pattern.set(i, {});
    engine.bass[0].pattern.set(15, {36, 127, 1, true, true, true});
    engine.bass[0].pattern.set(0, {48, 127, 100, true});
    engine.play();
    render(engine, 95000);
    engine.takePeak();
    render(engine, 1000);
    CHECK(engine.takePeak() > 0.003);
    render(engine, 6000);
    CHECK(engine.takePeak() > 0.003);
    render(engine, 3000);
    engine.takePeak();
    render(engine, 3000);
    CHECK(engine.takePeak() == 0);
}

TEST_CASE("silent voice clears accent before a subsequent unaccented note") {
    acid::Voice a, b;
    for (auto* v : {&a, &b}) {
        v->prepare(48000, acid::Controls{}.read());
        v->trigger({36, 110, 30, true, v == &a});
        energy(*v, 1200);
        v->release();
        energy(*v, 4800);
        v->trigger({38, 110, 30, true});
    }
    CHECK(energy(a, 1024) == doctest::Approx(energy(b, 1024)).epsilon(0.001));
}
