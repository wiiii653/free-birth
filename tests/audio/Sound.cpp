#include "project/Project.h"
#include <algorithm>
#include <array>
#include <memory>
#include <vector>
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

namespace {
constexpr acid::Patch presetPatches[]{
    {380,72,62,185,65,75,0,30,85,0, 0,0,8,50,20,0},
    {750,72,62,96,65,75,0,30,52,1, 0,0,8,50,20,0},
    {160,48,36,380,42,150,-5,50,82,1, 0,0,8,50,20,0},
    {1200,88,78,130,80,40,7,66,68,0, 0,0,8,50,20,0},
    {230,45,46,325,72,89,0,23,82,1, 78,18,-6,39,7,18},
    {880,68,45,256,51,124,3,18,65,0, 21,90,13,50,18,37},
    {450,83,75,117,86,38,0,60,74,1, 24,27,-21,23,42,23},
    {1200,47,19,400,43,145,0,22,55,1, 8,72,7,68,4,74},
    {3200,35,30,260,60,90,0,25,85,0, 0,0,8,50,18,0},
    {4800,45,40,200,65,60,0,20,88,0, 0,0,8,50,20,0},
    {2200,50,55,300,60,80,0,30,88,0, 0,0,8,50,15,20},
    {160,55,55,180,70,60,0,55,78,0, 0,0,8,50,16,0},
    {220,60,50,220,65,70,3,40,96,0, 0,0,8,50,17,10},
    {1500,75,85,260,50,125,0,60,75,0, 0,0,8,50,12,0}
};
constexpr chip::Settings presetChips[]{
    {{1, 0, 0, 0, 15, 0, 1, 0}},
    {{1, 2, 0, 0, 25, 1, 1, 0}},
    {{1, 1, 0, 0, 35, 6, 2, 1}},
    {{1, 4, 1, 1, 35, 0, 1, 1}},
    {{1, 6, 0, 1, 60, 0, 1, 1}},
    {{1, 5, 0, 1, 80, 0, 1, 1}}
};
std::vector<float> presetFrames(Engine& engine, int frames, int block) {
    std::vector<float> out(size_t(frames), 0.f);
    int done = 0;
    while (done < frames) {
        const int count = std::min(block, frames - done);
        float* planes[]{out.data() + done};
        engine.render(planes, 1, count);
        done += count;
    }
    return out;
}
double energyRms(const std::vector<float>& samples, int begin, int count) {
    double sum = 0;
    for (int i = begin; i < begin + count; ++i)
        sum += double(samples[size_t(i)]) * double(samples[size_t(i)]);
    return std::sqrt(sum / count);
}
struct PresetLevel { double rms; double peak; double mean; };
PresetLevel measurePresetLevel(int index) {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    engine.setGain(-12);
    for (int t = 1; t < 4; ++t) engine.tracks[t].muted.store(1);
    for (int i = 0; i < Clock::steps; ++i)
        engine.bass[0].pattern.set(i, Step{48, 100, 100, true});
    engine.effects.bypass.store(true);
    preset(engine, 0, index);
    engine.play();
    const int frames = 192000;
    std::vector<float> left(size_t(frames), 0.f), right(size_t(frames), 0.f);
    int done = 0;
    while (done < frames) {
        const int count = std::min(512, frames - done);
        float* planes[]{left.data() + done, right.data() + done};
        engine.render(planes, 2, count);
        done += count;
    }
    // Loudness without any constant offset, which nobody hears.
    double sum = 0, mean = 0;
    double peak = 0;
    for (float x : left) mean += double(x) / frames;
    for (float x : left) {
        sum += (double(x) - mean) * (double(x) - mean);
        peak = std::max(peak, double(std::abs(x)));
    }
    return {std::sqrt(sum / frames), peak, mean};
}
}

TEST_CASE("factory voice presets keep the old eight and add six chip presets") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    const chip::Settings defaults;
    for (int track = 0; track < 2; ++track) {
        for (int index = 0; index < 14; ++index) {
            CAPTURE(track);
            CAPTURE(index);
            preset(engine, track, index);
            CHECK(engine.bass[track].synth.read() == presetPatches[index]);
            if (index < 8)
                CHECK(engine.bass[track].chip.read() == defaults);
            else
                CHECK(engine.bass[track].chip.read() == presetChips[index - 8]);
            const auto patch = engine.bass[track].synth.read();
            for (int k = 0; k < acid::count; ++k) {
                CHECK(patch[size_t(k)] >= acid::ranges[size_t(k)].low);
                CHECK(patch[size_t(k)] <= acid::ranges[size_t(k)].high);
            }
            const auto settings = engine.bass[track].chip.read();
            for (int k = 0; k < chip::count; ++k) {
                CHECK(settings.values[size_t(k)] >= chip::ranges[size_t(k)].low);
                CHECK(settings.values[size_t(k)] <= chip::ranges[size_t(k)].high);
            }
        }
    }
    // Old presets reset the chip settings on that synth only.
    engine.bass[0].chip.apply({{1, 5, 1, 1, 77, 4, 3, 1}});
    engine.bass[1].chip.apply({{1, 3, 0, 0, 22, 2, 2, 1}});
    preset(engine, 0, 2);
    CHECK(engine.bass[0].chip.read() == defaults);
    CHECK(engine.bass[1].chip.read().values[chip::wave] == 3);
    CHECK(engine.bass[1].chip.read().values[chip::fade] == 22);
    preset(engine, 1, 7);
    CHECK(engine.bass[1].chip.read() == defaults);
    // An out-of-range index leaves the synth and chip settings untouched.
    preset(engine, 0, 9);
    const auto before = engine.bass[0].chip.read();
    preset(engine, 0, 14);
    preset(engine, 0, -1);
    CHECK(engine.bass[0].chip.read() == before);
    CHECK(engine.bass[0].synth.read() == presetPatches[9]);

    // A preset does not change Mono/Poly or Crunch.
    engine.bass[0].mode.store(Poly::poly);
    engine.bass[1].mode.store(Poly::mono);
    fx::Crunch::Settings crunch;
    crunch.values = {2, 4, 17, -9, 11, 0, 63};
    engine.tracks[0].crunch.apply(crunch);
    fx::Crunch::Settings otherCrunch;
    otherCrunch.values = {1, 5, 24, 12, -12, 1, 50};
    engine.tracks[1].crunch.apply(otherCrunch);
    const auto secondCrunch = engine.tracks[1].crunch.read();
    for (int index = 8; index < 14; ++index) {
        preset(engine, 0, index);
        CHECK(engine.bass[0].mode.load() == Poly::poly);
        CHECK(engine.bass[1].mode.load() == Poly::mono);
        CHECK(engine.tracks[0].crunch.read() == crunch);
        CHECK(engine.tracks[1].crunch.read() == secondCrunch);
    }
}

TEST_CASE("a chip preset sets the synth and chip in one undo step") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    engine.bass[0].mode.store(Poly::poly);
    fx::Crunch::Settings crunch;
    crunch.values = {2, 4, 17, -9, 11, 0, 63};
    engine.tracks[0].crunch.apply(crunch);
    SessionHistory history;
    history.reset(engine);
    const auto before = Session::read(engine);
    preset(engine, 0, 9);
    history.record(engine);
    const auto after = Session::read(engine);
    CHECK(after != before);
    CHECK(after.synths[0] != before.synths[0]);
    CHECK(after.chips[0] != before.chips[0]);
    CHECK(engine.bass[0].mode.load() == Poly::poly);
    CHECK(engine.tracks[0].crunch.read() == crunch);
    history.move(engine, false);
    CHECK(Session::read(engine) == before);
    CHECK(engine.bass[0].chip.read() == chip::Settings{});
    CHECK_FALSE(history.canUndo());
    history.move(engine, true);
    CHECK(Session::read(engine) == after);
    CHECK(engine.bass[0].chip.read() == chip::Settings{{1, 2, 0, 0, 25, 1, 1, 0}});
}

TEST_CASE("chip presets are close in loudness to the old eight") {
    std::array<double, 14> rms{};
    std::array<double, 14> peak{};
    for (int index = 0; index < 14; ++index) {
        CAPTURE(index);
        const auto level = measurePresetLevel(index);
        rms[size_t(index)] = level.rms;
        peak[size_t(index)] = level.peak;
        CHECK(level.rms > 0.02);
        CHECK(level.peak > 0.04);
        CHECK(level.peak < 0.2);
        CHECK(std::abs(level.mean) / level.rms < 0.65);
    }
    double oldMin = rms[0], oldMax = rms[0];
    for (int index = 1; index < 8; ++index) {
        oldMin = std::min(oldMin, rms[size_t(index)]);
        oldMax = std::max(oldMax, rms[size_t(index)]);
    }
    CHECK(oldMin > 0.02);
    CHECK(oldMax < 0.12);
    for (int index = 8; index < 14; ++index) {
        CAPTURE(index);
        CAPTURE(rms[size_t(index)]);
        CAPTURE(oldMin);
        CAPTURE(oldMax);
        CHECK(rms[size_t(index)] / oldMin > 0.8);
        CHECK(rms[size_t(index)] / oldMax < 1.25);
    }
}

TEST_CASE("chip presets start promptly, survive full gates, slides, live changes and block sizes") {
    for (int index = 8; index < 14; ++index) {
        CAPTURE(index);
        auto storage = std::make_unique<Engine>();
        Engine& setup = *storage;
        setup.prepare(48000);
        preset(setup, 0, index);
        acid::Voice voice;
        voice.prepare(48000, setup.bass[0].synth.read(), setup.bass[0].chip.read());
        voice.trigger({48, 110, 100, true});
        double firstFrame = 0, firstTwenty = 0;
        for (int i = 0; i < 960; ++i) {
            const double x = voice.next();
            firstTwenty += x * x;
            if (i < 96) firstFrame += x * x;
        }
        CHECK(std::sqrt(firstFrame / 96) > 0.001);
        CHECK(std::sqrt(firstTwenty / 960) > 0.005);
    }

    // Full gates and slides render identically at several block sizes.
    constexpr int stepFrames = 6000;
    constexpr int frames = 4 * stepFrames;
    for (int index = 8; index < 14; ++index) {
        CAPTURE(index);
        auto render = [&](int block) {
            auto storage = std::make_unique<Engine>();
            Engine& engine = *storage;
            engine.prepare(48000);
            engine.setGain(-12);
            for (int t = 1; t < 4; ++t) engine.tracks[t].muted.store(1);
            engine.effects.bypass.store(true);
            const int notes[]{48, 48, 55, 55};
            for (int step = 0; step < Clock::steps; ++step) {
                const int phase = step % 4;
                engine.bass[0].pattern.set(step, Step{notes[phase], 110, 100, true, false,
                                                      phase == 1 || phase == 3});
            }
            preset(engine, 0, index);
            engine.play();
            return presetFrames(engine, frames, block);
        };
        const auto fixed = render(512);
        const auto odd = render(97);
        CHECK(fixed == odd);
        const auto small = render(64);
        CHECK(fixed == small);
        bool finite = true;
        for (float x : fixed) finite = finite && std::isfinite(x);
        CHECK(finite);
        CHECK(energyRms(fixed, 0, frames) > 0.002);
    }

    // Settings changed while playing still sound and stop cleanly.
    {
        auto storage = std::make_unique<Engine>();
        Engine& engine = *storage;
        engine.prepare(48000);
        engine.setGain(-12);
        for (int t = 1; t < 4; ++t) engine.tracks[t].muted.store(1);
        engine.effects.bypass.store(true);
        for (int step = 0; step < Clock::steps; ++step)
            engine.bass[0].pattern.set(step, Step{step % 2 ? 55 : 48, 110, 100, true});
        preset(engine, 0, 8);
        engine.play();
        const auto first = presetFrames(engine, 4800, 256);
        CHECK(energyRms(first, 0, 4800) > 0.001);
        preset(engine, 0, 13);
        const auto second = presetFrames(engine, 4800, 256);
        CHECK(energyRms(second, 4800 - 2400, 2400) > 0.001);
        preset(engine, 0, 2);
        const auto third = presetFrames(engine, 4800, 256);
        CHECK(energyRms(third, 4800 - 2400, 2400) > 0.001);
        bool finite = true;
        for (float x : second) finite = finite && std::isfinite(x);
        for (float x : third) finite = finite && std::isfinite(x);
        CHECK(finite);
        engine.stop();
        const auto stopped = presetFrames(engine, 4800, 257);
        bool silent = true;
        for (int i = 2400; i < 4800; ++i) silent = silent && stopped[size_t(i)] == 0.f;
        CHECK(silent);
    }

    // The chord ladder preset releases when a rest scene or track change ends it.
    {
        auto storage = std::make_unique<Engine>();
        Engine& engine = *storage;
        engine.prepare(48000);
        engine.setGain(-12);
        for (int t = 1; t < 4; ++t) engine.tracks[t].muted.store(1);
        engine.effects.bypass.store(true);
        engine.bass[0].toggle();
        for (int row = 0; row < Poly::count; ++row) engine.bass[0].lane(row).loadStarter({});
        for (int row = 0; row < 3; ++row)
            engine.bass[0].lane(row).set(15, {48 + 7 * row, 110, 100, true, false, true});
        preset(engine, 0, 10);
        Song song;
        song.enabled = true;
        song.length = 2;
        song.scenes[0].bars = 1;
        song.scenes[0].clips = {0, 0, 0, 0};
        song.scenes[1].bars = 4;
        song.scenes[1].clips = {Scene::rest, Scene::rest, Scene::rest, Scene::rest};
        engine.timeline.apply(song);
        engine.play();
        const auto firstBar = presetFrames(engine, 16 * stepFrames, 512);
        CHECK(energyRms(firstBar, 15 * stepFrames, stepFrames) > 0.001);
        (void)presetFrames(engine, 9600, 512);
        const auto tail = presetFrames(engine, 9600, 512);
        bool silent = true;
        for (float x : tail) silent = silent && x == 0.f;
        CHECK(silent);
    }
    {
        auto storage = std::make_unique<Engine>();
        Engine& engine = *storage;
        engine.prepare(48000);
        engine.setGain(-12);
        for (int t = 1; t < 4; ++t) engine.tracks[t].muted.store(1);
        engine.effects.bypass.store(true);
        engine.bass[0].toggle();
        for (int row = 0; row < Poly::count; ++row) engine.bass[0].lane(row).loadStarter({});
        preset(engine, 0, 10);
        engine.play();
        engine.player.select(0);
        for (int note : {48, 55, 64}) engine.player.post(note, 100, 0, 1);
        const auto held = presetFrames(engine, stepFrames + 480, 512);
        CHECK(energyRms(held, stepFrames, 480) > 0.001);
        engine.player.select(1);
        (void)presetFrames(engine, 2400, 512);
        const auto released = presetFrames(engine, 2400, 512);
        bool silent = true;
        for (float x : released) silent = silent && x == 0.f;
        CHECK(silent);
    }
}
