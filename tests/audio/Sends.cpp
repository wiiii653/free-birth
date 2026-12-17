#include "audio/Engine.h"
#include "project/Project.h"
#include "sequencer/Session.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <doctest/doctest.h>

using namespace fb;

namespace {
struct Rendered {
    std::vector<float> left, right;
    Rendered() = default;
    explicit Rendered(int frames) : left(size_t(frames)), right(size_t(frames)) {}
    int size() const { return int(left.size()); }
    bool operator==(const Rendered& other) const { return left == other.left && right == other.right; }
    bool operator!=(const Rendered& other) const { return !(*this == other); }
};

void renderInto(Engine& e, Rendered& out, int block) {
    for (int at = 0; at < out.size();) {
        const int count = std::min(block, out.size() - at);
        float* planes[]{out.left.data() + at, out.right.data() + at};
        e.render(planes, 2, count);
        at += count;
    }
}

Rendered capture(Engine& e, int frames, int block) {
    Rendered result(frames);
    e.play();
    renderInto(e, result, block);
    return result;
}

void clearPatterns(Engine& e) {
    for (auto& synth : e.bass)
        for (int row = 0; row < Poly::count; ++row)
            synth.lane(row).loadStarter({});
    for (auto& kit : e.kits)
        for (auto& row : kit.lanes) row.pattern.loadStarter({});
}

std::unique_ptr<Engine> noteEngine(int rate, int delaySend, int reverbSend, float gainDb = 0.f) {
    auto e = std::make_unique<Engine>();
    clearPatterns(*e);
    e->tracks[0].solo.store(1);
    e->tracks[0].gain.store(int(gainDb));
    e->tracks[0].delaySend.store(delaySend);
    e->tracks[0].reverbSend.store(reverbSend);
    e->bass[0].pattern.set(0, {48, 120, 10, true});
    e->setTempo(300);
    e->effects.division.store(1);
    e->effects.values[fx::feedback].store(0);
    e->effects.values[fx::reverb].store(0);
    e->effects.values[fx::decay].store(100);
    e->setGain(-12);
    e->prepare(rate);
    return e;
}

std::unique_ptr<Engine> melodyEngine(int delaySend, int reverbSend) {
    auto e = std::make_unique<Engine>();
    clearPatterns(*e);
    e->tracks[0].solo.store(1);
    e->bass[0].pattern.set(0, {48, 120, 60, true});
    e->bass[0].pattern.set(4, {55, 100, 40, true});
    e->setTempo(137);
    e->tracks[0].delaySend.store(delaySend);
    e->tracks[0].reverbSend.store(reverbSend);
    e->prepare(48000);
    return e;
}

float differencePeak(const Rendered& a, const Rendered& b, int from, int to) {
    float result = 0;
    for (int i = from; i < to; ++i)
        result = std::max({result, std::abs(a.left[size_t(i)] - b.left[size_t(i)]),
                           std::abs(a.right[size_t(i)] - b.right[size_t(i)])});
    return result;
}

float peak(const Rendered& r, int from, int to, int side) {
    const auto& channel = side ? r.right : r.left;
    float result = 0;
    for (int i = from; i < to; ++i) result = std::max(result, std::abs(channel[size_t(i)]));
    return result;
}
}

TEST_CASE("sends inactive at zero and return to zero audio after a restart") {
    fx::Controls controls;
    fx::Sends sends;
    sends.prepare(48000);
    std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
    sends.block(controls, delayLevels, reverbLevels, 120);
    sends.edge(controls, 0, true);
    std::array<fx::Stereo, fx::Sends::tracks> post{};
    post[0] = {0.5f, -0.25f};
    fx::Stereo output{};
    CHECK_FALSE(sends.process(post, output));
    CHECK(output == fx::Stereo{});

    auto eStorage = melodyEngine(0, 0);
    Engine& e = *eStorage;
    e.play();
    Rendered baseline(96000);
    renderInto(e, baseline, 511);
    e.stop();
    e.render(nullptr, 0, 1000);
    e.play();
    Rendered again(96000);
    renderInto(e, again, 127);
    CHECK(again == baseline);

    e.tracks[0].delaySend.store(100);
    e.tracks[0].reverbSend.store(100);
    e.stop();
    e.render(nullptr, 0, 1000);
    e.play();
    Rendered wet(96000);
    renderInto(e, wet, 257);
    CHECK(wet != baseline);

    e.tracks[0].delaySend.store(0);
    e.tracks[0].reverbSend.store(0);
    e.stop();
    e.render(nullptr, 0, 1000);
    e.play();
    Rendered reset(96000);
    renderInto(e, reset, 333);
    CHECK(reset == baseline);

    e.tracks[0].delaySend.store(100);
    e.tracks[0].reverbSend.store(100);
    e.stop();
    e.render(nullptr, 0, 1000);
    e.play();
    Rendered first(12000);
    renderInto(e, first, 256);
    auto fresh = melodyEngine(100, 100);
    auto freshRender = capture(*fresh, 12000, 256);
    CHECK(first == freshRender);
}

TEST_CASE("the send delay follows tempo-synced time, alternates sides and keeps the dry signal") {
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        fx::Controls controls;
        controls.division.store(2);
        controls.values[fx::feedback].store(50);
        fx::Sends sends;
        sends.prepare(rate);
        std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
        delayLevels[0] = 100;
        sends.block(controls, delayLevels, reverbLevels, 120);
        sends.edge(controls, 0, true);
        const int interval = rate / 4; // 15 * 2 / 120 seconds
        std::array<fx::Stereo, fx::Sends::tracks> post{};
        post[0] = {0.8f, 0.f};
        fx::Stereo output{};
        REQUIRE(sends.process(post, output));
        CHECK(output == fx::Stereo{});
        post[0] = {};
        bool before = true, between = true;
        for (int i = 1; i < interval; ++i) {
            before &= sends.process(post, output);
            before &= output == fx::Stereo{};
        }
        REQUIRE(before);
        REQUIRE(sends.process(post, output));
        CHECK(output[0] == 0.f);
        CHECK(output[1] == std::tanh(0.8f));
        for (int i = 1; i < interval; ++i) {
            between &= sends.process(post, output);
            between &= output == fx::Stereo{};
        }
        REQUIRE(between);
        REQUIRE(sends.process(post, output));
        CHECK(output[0] == std::tanh(0.5f * std::tanh(0.8f)));
        CHECK(output[1] == 0.f);
    }

    auto dry = noteEngine(48000, 0, 0);
    auto wet = noteEngine(48000, 100, 0);
    dry->tracks[0].delaySend.store(0);
    wet->tracks[0].delaySend.store(100);
    const int interval = 2400;
    auto dryRender = capture(*dry, interval * 3, 256);
    auto wetRender = capture(*wet, interval * 3, 256);
    for (int i = 0; i < interval; ++i) {
        CHECK(wetRender.left[size_t(i)] == dryRender.left[size_t(i)]);
        CHECK(wetRender.right[size_t(i)] == dryRender.right[size_t(i)]);
    }
    CHECK(wetRender != dryRender);
}

TEST_CASE("only a track with a reverb send excites the send reverb") {
    fx::Controls controls;
    controls.values[fx::decay].store(100);
    fx::Sends sends;
    sends.prepare(48000);
    std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
    reverbLevels[0] = 100;
    sends.block(controls, delayLevels, reverbLevels, 120);
    sends.edge(controls, 0, true);
    std::array<fx::Stereo, fx::Sends::tracks> post{};
    fx::Stereo output{};
    post[0] = {0.5f, -0.5f};
    REQUIRE(sends.process(post, output));
    CHECK(output == fx::Stereo{});
    post[0] = {};
    float peakValue = 0;
    bool finite = true;
    for (int i = 1; i < 24000; ++i) {
        const bool active = sends.process(post, output);
        finite &= active;
        for (float sample : output) {
            finite &= std::isfinite(sample);
            peakValue = std::max(peakValue, std::abs(sample));
        }
    }
    CHECK(finite);
    CHECK(peakValue > 0.001f);

    fx::Sends muted;
    muted.prepare(48000);
    muted.block(controls, delayLevels, reverbLevels, 120);
    muted.edge(controls, 0, true);
    post[1] = {0.5f, -0.5f};
    bool silent = true;
    for (int i = 0; i < 24000; ++i) {
        silent &= muted.process(post, output);
        silent &= output == fx::Stereo{};
    }
    CHECK(silent);
}

TEST_CASE("sends are post-fader with gain, pan, mute and solo and muted tails ring out") {
    const int interval = 2400;
    // Gain scales the send input.
    auto quiet = noteEngine(48000, 100, 0, -36.f);
    auto loud = noteEngine(48000, 100, 0, -16.f);
    auto quietOut = capture(*quiet, interval * 2, 256);
    auto loudOut = capture(*loud, interval * 2, 256);
    const float quietPeak = peak(quietOut, 700, interval * 2, 0);
    const float loudPeak = peak(loudOut, 700, interval * 2, 0);
    REQUIRE(quietPeak > 0);
    CHECK(loudPeak / quietPeak == doctest::Approx(10.f).epsilon(0.08));

    // Pan places the dry note on one side and the first cross-feedback echo on the other.
    auto left = noteEngine(48000, 100, 0);
    auto right = noteEngine(48000, 100, 0);
    left->prepare(48000);
    right->prepare(48000);
    left->tracks[0].pan.store(-100);
    right->tracks[0].pan.store(100);
    auto leftOut = capture(*left, interval + 1000, 256);
    auto rightOut = capture(*right, interval + 1000, 256);
    CHECK(peak(leftOut, 600, interval, 1) == 0.f);
    CHECK(peak(rightOut, 600, interval, 0) == 0.f);
    CHECK(peak(leftOut, interval, interval + 1000, 1) > 0.f);
    CHECK(peak(rightOut, interval, interval + 1000, 0) > 0.f);
    CHECK(peak(leftOut, interval, interval + 1000, 0) == 0.f);
    CHECK(peak(rightOut, interval, interval + 1000, 1) == 0.f);

    // Muting a track stops its feed, and the already-recorded echo still rings out.
    auto muted = noteEngine(48000, 100, 0);
    auto silent = noteEngine(48000, 0, 0);
    muted->prepare(48000);
    silent->prepare(48000);
    muted->tracks[0].muted.store(1);
    auto mutedOut = capture(*muted, interval * 2, 256);
    CHECK(peak(mutedOut, 0, interval * 2, 0) < 1.e-7f);
    CHECK(peak(mutedOut, 0, interval * 2, 1) < 1.e-7f);
    silent->tracks[0].muted.store(1);
    auto silentOut = capture(*silent, interval * 2, 256);
    CHECK(peak(silentOut, 0, interval * 2, 0) < 1.e-7f);
    auto tail = noteEngine(48000, 100, 0);
    tail->prepare(48000);
    tail->play();
    Rendered pre(600);
    renderInto(*tail, pre, 128);
    tail->tracks[0].muted.store(1);
    Rendered after(interval * 2);
    renderInto(*tail, after, 256);
    CHECK(peak(after, 400, interval + 1000, 0) > 1.e-4f);
    CHECK(peak(after, 400, interval + 1000, 1) > 1.e-4f);

    // Solo excludes the track from both the mix and the sends.
    auto sendSolo = noteEngine(48000, 100, 0);
    auto cleanSolo = noteEngine(48000, 0, 0);
    sendSolo->prepare(48000);
    cleanSolo->prepare(48000);
    sendSolo->tracks[0].solo.store(0);
    cleanSolo->tracks[0].solo.store(0);
    sendSolo->tracks[2].solo.store(1);
    cleanSolo->tracks[2].solo.store(1);
    CHECK(capture(*sendSolo, 10000, 256) == capture(*cleanSolo, 10000, 256));
}

TEST_CASE("master bypass keeps sends, gestures ignore them and feedback and decay automation apply") {
    const int interval = 2400;
    auto bypassed = noteEngine(48000, 100, 0);
    auto bypassedDry = noteEngine(48000, 0, 0);
    auto open = noteEngine(48000, 100, 0);
    bypassed->prepare(48000);
    bypassedDry->prepare(48000);
    open->prepare(48000);
    bypassed->effects.bypass.store(1);
    bypassedDry->effects.bypass.store(1);
    auto bypassOut = capture(*bypassed, interval * 2, 256);
    auto bypassDryOut = capture(*bypassedDry, interval * 2, 256);
    CHECK(peak(bypassOut, 700, interval + 1000, 0) > 1.e-4f);
    CHECK(differencePeak(bypassOut, bypassDryOut, interval, interval + 1000) > 1.e-4f);
    CHECK(bypassOut != bypassDryOut);
    open->effects.sound.apply({24, 81, 70, 31, 95, 80, -24, 8, 3, 240, 6, 90, 2});
    open->effects.values[fx::drive].store(100);
    auto openOut = capture(*open, interval * 2, 256);
    CHECK(openOut != bypassOut);

    auto plain = noteEngine(48000, 100, 100);
    auto gest = noteEngine(48000, 100, 100);
    for (auto* engine : {plain.get(), gest.get()}) {
        engine->effects.bypass.store(1);
        engine->effects.division.store(2);
        engine->prepare(48000);
    }
    gest->gestures.store(Engine::echo | Engine::space);
    CHECK(capture(*plain, 20000, 256) == capture(*gest, 20000, 256));

    // Feedback automation controls the repeats.
    fx::Controls lowControls, highControls;
    lowControls.division.store(2);
    highControls.division.store(2);
    lowControls.lanes[fx::feedback][0].store(0);
    highControls.lanes[fx::feedback][0].store(85);
    fx::Sends low, high;
    low.prepare(48000);
    high.prepare(48000);
    std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
    delayLevels[0] = 100;
    low.block(lowControls, delayLevels, reverbLevels, 120);
    high.block(highControls, delayLevels, reverbLevels, 120);
    low.edge(lowControls, 0, true);
    high.edge(highControls, 0, true);
    std::array<fx::Stereo, fx::Sends::tracks> post{};
    post[0] = {0.8f, 0.f};
    fx::Stereo lowOut{}, highOut{};
    const int span = 48000 / 4;
    bool echoesActive = true;
    for (int i = 0; i < span * 2 + 2; ++i) {
        if (i == 1) post[0] = {};
        echoesActive &= low.process(post, lowOut);
        echoesActive &= high.process(post, highOut);
        if (i == span * 2) {
            CHECK(std::abs(lowOut[0]) < 1.e-7f);
            CHECK(std::abs(highOut[0]) > 0.01f);
        }
    }
    CHECK(echoesActive);

    // Decay automation controls the reverb tail length.
    fx::Controls shortDecay, longDecay;
    shortDecay.lanes[fx::decay][0].store(0);
    longDecay.lanes[fx::decay][0].store(100);
    fx::Sends shortRoom, longRoom;
    shortRoom.prepare(48000);
    longRoom.prepare(48000);
    std::array<int, fx::Sends::tracks> noDelay{}, reverbOn{};
    reverbOn[0] = 100;
    shortRoom.block(shortDecay, noDelay, reverbOn, 120);
    longRoom.block(longDecay, noDelay, reverbOn, 120);
    shortRoom.edge(shortDecay, 0, true);
    longRoom.edge(longDecay, 0, true);
    post[0] = {0.5f, 0.f};
    float shortEnergy = 0, longEnergy = 0;
    bool roomsActive = true;
    for (int i = 0; i < 48000; ++i) {
        if (i == 1) post[0] = {};
        roomsActive &= shortRoom.process(post, lowOut);
        roomsActive &= longRoom.process(post, highOut);
        for (int side = 0; side < 2; ++side) {
            shortEnergy += std::abs(lowOut[side]);
            longEnergy += std::abs(highOut[side]);
        }
    }
    CHECK(roomsActive);
    CHECK(longEnergy > shortEnergy * 2);
}

TEST_CASE("sends work through uneven blocks, rates, restart, tempo change and stopped paths") {
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        for (int block : {37, 512}) {
            auto e = std::make_unique<Engine>();
            clearPatterns(*e);
            for (int t = 0; t < 4; ++t) {
                e->tracks[t].delaySend.store(40 + t * 15);
                e->tracks[t].reverbSend.store(30 + t * 20);
            }
            e->bass[0].pattern.set(0, {48, 110, 60, true});
            e->bass[1].pattern.set(2, {55, 100, 50, true});
            e->kits[0].lanes[drums::kick].pattern.set(4, {36, 110, 60, true});
            e->kits[1].lanes[drums::snare].pattern.set(6, {36, 100, 60, true});
            e->effects.division.store(3);
            e->effects.values[fx::feedback].store(55);
            e->effects.values[fx::decay].store(70);
            e->effects.lanes[fx::feedback][1] = 80;
            e->effects.lanes[fx::decay][5] = 20;
            e->prepare(rate);
            auto first = capture(*e, rate / 2, block);
            bool finite = true;
            for (int i = 0; i < first.size(); ++i) {
                finite &= std::isfinite(first.left[size_t(i)]) && std::isfinite(first.right[size_t(i)]);
            }
            CHECK(finite);
            e->stop();
            e->render(nullptr, 0, rate / 20);
            e->prepare(rate);
            auto second = capture(*e, rate / 2, block == 37 ? 512 : 37);
            CHECK(first == second);
        }
    }

    // Tempo change retimes the send delay without breaking it.
    fx::Controls slow, fast;
    slow.division.store(1);
    fast.division.store(1);
    fx::Sends sends;
    sends.prepare(48000);
    std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
    delayLevels[0] = 100;
    sends.block(slow, delayLevels, reverbLevels, 120);
    sends.edge(slow, 0, true);
    std::array<fx::Stereo, fx::Sends::tracks> post{};
    post[0] = {0.4f, 0.1f};
    fx::Stereo out{};
    sends.process(post, out);
    post[0] = {};
    sends.block(fast, delayLevels, reverbLevels, 240);
    bool finite = true;
    bool silent = true;
    for (int i = 0; i < 12000; ++i) {
        REQUIRE(sends.process(post, out));
        for (float sample : out) {
            finite &= std::isfinite(sample);
            silent &= std::abs(sample) < 1.e-7f;
        }
    }
    CHECK(finite);
    CHECK_FALSE(silent);

    // Count-in delays track dispatch, so sends stay quiet until the music begins.
    auto countPlain = noteEngine(48000, 0, 0);
    auto countSend = noteEngine(48000, 100, 100);
    countPlain->prepare(48000);
    countSend->prepare(48000);
    REQUIRE(countPlain->recordNotes(true));
    REQUIRE(countSend->recordNotes(true));
    Rendered countA(30000), countB(30000);
    renderInto(*countPlain, countA, 257);
    renderInto(*countSend, countB, 257);
    CHECK(countA == countB);
    Rendered afterA(96000), afterB(96000);
    renderInto(*countPlain, afterA, 333);
    renderInto(*countSend, afterB, 333);
    CHECK(afterA != afterB);

    // Stopped preview keys reach the sends.
    auto previewPlain = noteEngine(48000, 0, 0);
    auto previewSend = noteEngine(48000, 100, 0);
    for (auto* engine : {previewPlain.get(), previewSend.get()}) {
        engine->prepare(48000);
        engine->player.select(0);
        engine->player.post(48, 110, 0);
    }
    Rendered previewA(9000), previewB(9000);
    renderInto(*previewPlain, previewA, 128);
    renderInto(*previewSend, previewB, 128);
    CHECK(previewA != previewB);
    CHECK(peak(previewA, 0, 9000, 0) > 1.e-5f);

    // External clock still drives the sends.
    // Render the external-clock comparison into stored buffers.
    auto extPlain = noteEngine(48000, 0, 0);
    auto extSend = noteEngine(48000, 100, 0);
    for (auto* engine : {extPlain.get(), extSend.get()}) {
        engine->prepare(48000);
        engine->midiIn.arm(true);
        engine->midiIn.receive(0xfa);
        engine->midiIn.receive(0xf8);
    }
    Rendered extA(60000), extB(60000);
    for (int at = 0; at < 60000; at += 1000) {
        float* planesA[]{extA.left.data() + at, extA.right.data() + at};
        float* planesB[]{extB.left.data() + at, extB.right.data() + at};
        extPlain->midiIn.receive(0xf8);
        extSend->midiIn.receive(0xf8);
        extPlain->render(planesA, 2, 1000);
        extSend->render(planesB, 2, 1000);
    }
    CHECK(extA != extB);
    CHECK(peak(extB, 0, 60000, 0) > 1.e-5f);

    // Monitor and master mute paths stay finite with sends.
    auto monitorEngine = noteEngine(48000, 100, 100);
    monitorEngine->prepare(48000);
    monitorEngine->monitor(true);
    auto monitored = capture(*monitorEngine, 6000, 256);
    bool finiteOutput = true;
    for (int i = 0; i < monitored.size(); ++i)
        finiteOutput &= std::isfinite(monitored.left[size_t(i)]) && std::isfinite(monitored.right[size_t(i)]);
    CHECK(finiteOutput);
    CHECK(peak(monitored, 0, 6000, 0) > 0.01f);
    monitorEngine->monitor(false);
    monitorEngine->mute(true);
    Rendered mutedOut(12000);
    renderInto(*monitorEngine, mutedOut, 256);
    CHECK(peak(mutedOut, 1000, 12000, 0) < 1.e-7f);
}

TEST_CASE("extreme send settings stay finite, bounded and stop processing once quiet") {
    fx::Controls controls;
    for (int i = 0; i < fx::count; ++i) controls.values[i].store(fx::ranges[i].high);
    controls.division.store(4);
    fx::Sends sends;
    sends.prepare(48000);
    std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
    delayLevels.fill(100);
    reverbLevels.fill(100);
    sends.block(controls, delayLevels, reverbLevels, 40);
    sends.edge(controls, 0, true);
    std::array<fx::Stereo, fx::Sends::tracks> post{};
    fx::Stereo out{};
    float peakValue = 0;
    bool extremeActive = true, extremeFinite = true;
    for (int i = 0; i < 96000; ++i) {
        for (int t = 0; t < fx::Sends::tracks; ++t)
            post[t] = {std::sin(float(i) * 0.01f + t), std::cos(float(i) * 0.017f - t)};
        extremeActive &= sends.process(post, out);
        for (float sample : out) {
            extremeFinite &= std::isfinite(sample) && std::abs(sample) < 100.f;
            peakValue = std::max(peakValue, std::abs(sample));
        }
    }
    CHECK(extremeActive);
    CHECK(extremeFinite);
    CHECK(peakValue > 0.01f);
    CHECK(peakValue < 20.f);

    // Turning sends down lets the tail ring, then the effects deactivate after a quiet period.
    fx::Controls moderate;
    fx::Sends idle;
    idle.prepare(48000);
    idle.block(moderate, delayLevels, reverbLevels, 120);
    idle.edge(moderate, 0, true);
    post[0] = {0.5f, 0.f};
    REQUIRE(idle.process(post, out));
    post[0] = {};
    delayLevels.fill(0);
    reverbLevels.fill(0);
    idle.block(moderate, delayLevels, reverbLevels, 120);
    int activeFrames = 0;
    bool held = true, idleFinite = true;
    for (int i = 0; i < 300000; ++i) {
        const bool active = idle.process(post, out);
        if (!active) { held = false; break; }
        ++activeFrames;
        for (float sample : out) idleFinite &= std::isfinite(sample);
    }
    CHECK(idleFinite);
    CHECK_FALSE(held);
    CHECK(activeFrames > 72000);

    auto e = noteEngine(48000, 100, 100);
    e->tracks[0].gain.store(6);
    e->bass[0].synth.set(acid::level, 100);
    e->bass[0].synth.set(acid::drive, 100);
    e->bass[0].synth.set(acid::resonance, 100);
    e->effects.values[fx::feedback].store(85);
    e->effects.values[fx::decay].store(100);
    e->effects.lanes[fx::feedback][0] = 85;
    e->effects.lanes[fx::decay][0] = 100;
    e->prepare(48000);
    auto loud = capture(*e, 48000, 257);
    bool bounded = true;
    for (int i = 0; i < loud.size(); ++i) {
        bounded &= std::isfinite(loud.left[size_t(i)]) && std::isfinite(loud.right[size_t(i)])
                && std::abs(loud.left[size_t(i)]) <= 1.f && std::abs(loud.right[size_t(i)]) <= 1.f;
    }
    CHECK(bounded);
}

TEST_CASE("Session records and restores sends for undo and redo") {
    auto e = std::make_unique<Engine>();
    SessionHistory history;
    history.reset(*e);
    const auto original = Project::capture(*e);
    e->tracks[0].delaySend.store(35);
    e->tracks[1].reverbSend.store(70);
    history.record(*e);
    const auto changed = Project::capture(*e);
    CHECK(changed.tracks[0].delaySend == 35);
    CHECK(changed.tracks[1].reverbSend == 70);
    history.move(*e, false);
    CHECK(Project::capture(*e) == original);
    CHECK(e->tracks[0].delaySend.load() == 0);
    history.move(*e, true);
    CHECK(Project::capture(*e) == changed);
    CHECK(e->tracks[1].reverbSend.load() == 70);
}
