#include "audio/Engine.h"
#include "export/Wave.h"
#include "project/Project.h"
#include "sequencer/Session.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <random>
#include <set>
#include <string>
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

void renderInto(Engine& engine, Rendered& out, int block, int stem = -1) {
    for (int at = 0; at < out.size();) {
        const int count = std::min(block, out.size() - at);
        float* planes[]{out.left.data() + at, out.right.data() + at};
        engine.render(planes, 2, count, stem);
        at += count;
    }
}

Rendered renderUneven(Engine& engine, int frames, int stem = -1) {
    const int blocks[]{37, 511, 128, 1024, 97, 239, 64, 333};
    Rendered out(frames);
    int at = 0;
    size_t index = 0;
    while (at < frames) {
        const int count = std::min({blocks[index++ % std::size(blocks)], 1024, frames - at});
        float* planes[]{out.left.data() + at, out.right.data() + at};
        engine.render(planes, 2, count, stem);
        at += count;
    }
    return out;
}

fx::Crunch::Settings settings(int level, int rate, int push, int low, int high,
                              int filter, int mix) {
    fx::Crunch::Settings s;
    s.values = {level, rate, push, low, high, filter, mix};
    return s;
}

std::vector<float> runCrunch(const fx::Crunch::Settings& config, int rate,
                             const std::vector<float>& input) {
    fx::Crunch crunch;
    crunch.prepare(rate);
    crunch.block(config);
    std::vector<float> output;
    output.reserve(input.size());
    for (float x : input) output.push_back(crunch.process(x));
    return output;
}

float quantise8(float value) {
    value = std::clamp(value, -1.f, 1.f);
    const int level = std::clamp(int(std::lround(value * 127.f)), -127, 127);
    return level == 0 ? 0.f : float(level) / 127.f;
}

float quantise4(float value) {
    value = std::clamp(value, -1.f, 1.f);
    const int level = std::clamp(int(std::lround(value * 7.f)), -7, 7);
    return level == 0 ? 0.f : float(level) / 7.f;
}

float quantiseStepped(float value) {
    value = std::clamp(value, -1.f, 1.f);
    const float magnitude = std::abs(value);
    if (magnitude == 0.f) return 0.f;
    const double ratio = std::pow(10.0, -3.0 / 20.0);
    const double bottom = std::pow(ratio, 14.0);
    if (double(magnitude) < 0.5 * bottom) return 0.f;
    const float sign = value < 0.f ? -1.f : 1.f;
    for (int k = 0; k < 14; ++k) {
        const double threshold = std::pow(ratio, k + 0.5);
        if (double(magnitude) >= threshold)
            return sign * float(std::pow(ratio, k));
    }
    return sign * float(bottom);
}

std::vector<float> steppedLevels() {
    std::vector<float> result;
    result.push_back(0.f);
    double magnitude = 1.0;
    const double ratio = std::pow(10.0, -3.0 / 20.0);
    for (int k = 0; k < 15; ++k) {
        result.push_back(float(magnitude));
        result.push_back(-float(magnitude));
        magnitude *= ratio;
    }
    return result;
}

void clearPatterns(Engine& engine) {
    for (auto& synth : engine.bass)
        for (int row = 0; row < Poly::count; ++row)
            synth.lane(row).loadStarter({});
    for (auto& kit : engine.kits)
        for (auto& row : kit.lanes) row.pattern.loadStarter({});
}

Project baseProject() {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    clearPatterns(engine);
    engine.tracks[0].gain.store(-18);
    engine.tracks[1].gain.store(-20);
    engine.tracks[2].gain.store(-18);
    engine.tracks[3].gain.store(-20);
    engine.tracks[0].pan.store(-25);
    engine.tracks[1].pan.store(20);
    engine.tracks[2].pan.store(10);
    engine.tracks[3].pan.store(-10);
    engine.bass[0].pattern.set(0, {48, 118, 70, true});
    engine.bass[0].pattern.set(4, {55, 104, 45, true, false, true});
    engine.bass[0].pattern.set(8, {60, 110, 60, true});
    engine.bass[1].pattern.set(2, {43, 100, 50, true});
    engine.bass[1].pattern.set(6, {50, 112, 80, true});
    engine.kits[0].lanes[drums::kick].pattern.set(0, {36, 112, 60, true});
    engine.kits[0].lanes[drums::snare].pattern.set(4, {36, 100, 60, true});
    engine.kits[1].lanes[drums::closed].pattern.set(2, {36, 96, 60, true});
    engine.kits[1].lanes[drums::clap].pattern.set(8, {36, 104, 60, true});
    engine.setTempo(126);
    engine.setGain(-12);
    engine.effects.bypass.store(1);
    engine.effects.values[fx::delay].store(0);
    engine.effects.values[fx::reverb].store(0);
    return Project::capture(engine);
}

Project wetProject() {
    auto project = baseProject();
    project.tracks[0].crunch = settings(2, 2, 12, 6, -4, 1, 80);
    project.tracks[1].crunch = settings(1, 4, 6, -5, 8, 1, 65);
    project.tracks[2].crunch = settings(0, 5, 18, 4, 4, 0, 75);
    project.tracks[3].crunch = settings(2, 1, 4, -7, 9, 1, 55);
    return project;
}

std::unique_ptr<Engine> prepared(const Project& project, int rate) {
    auto engine = std::make_unique<Engine>();
    project.apply(*engine);
    engine->prepare(rate);
    engine->play();
    return engine;
}

Rendered renderProjectMix(const Project& project, int rate, int frames, bool uneven) {
    auto engine = prepared(project, rate);
    if (uneven) return renderUneven(*engine, frames);
    Rendered out(frames);
    renderInto(*engine, out, 512);
    return out;
}

Rendered renderProjectStem(const Project& project, int rate, int frames, int stem, bool uneven) {
    auto engine = prepared(project, rate);
    if (uneven) return renderUneven(*engine, frames, stem);
    Rendered out(frames);
    renderInto(*engine, out, 512, stem);
    return out;
}

bool fileBytesEqual(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::ifstream first(a, std::ios::binary), second(b, std::ios::binary);
    return std::vector<char>(std::istreambuf_iterator<char>(first), {})
           == std::vector<char>(std::istreambuf_iterator<char>(second), {});
}

std::string readBytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

std::complex<double> onePoleResponse(double corner, double freq, double rate) {
    const double cut = std::min(corner, rate * 0.45);
    const double a = 1.0 - std::exp(-2.0 * std::numbers::pi_v<double> * cut / rate);
    const std::complex<double> z = std::exp(std::complex<double>(0.0, -2.0 * std::numbers::pi_v<double> * freq / rate));
    return a / (1.0 - (1.0 - a) * z);
}

double expectedGain(const fx::Crunch::Settings& config, int rate, double freq) {
    std::complex<double> response(1.0, 0.0);
    if (config.values[size_t(fx::Crunch::filter)] != 0)
        response *= onePoleResponse(7000.0, freq, rate);
    const double lowGain = std::pow(10.0, double(config.values[size_t(fx::Crunch::low)]) / 20.0);
    const double highGain = std::pow(10.0, double(config.values[size_t(fx::Crunch::high)]) / 20.0);
    if (lowGain != 1.0 || highGain != 1.0) {
        const auto low = onePoleResponse(240.0, freq, rate);
        const auto high = onePoleResponse(2700.0, freq, rate);
        response *= 1.0 + (lowGain - 1.0) * low + (highGain - 1.0) * (1.0 - high);
    }
    return std::abs(response);
}

double measuredGain(const fx::Crunch::Settings& config, int rate, double freq) {
    fx::Crunch crunch;
    crunch.prepare(rate);
    crunch.block(config);
    const int warm = 4096;
    const int span = rate;
    const float amplitude = 0.5f;
    double inPhase = 0, quadrature = 0;
    for (int n = 0; n < warm + span; ++n) {
        const double angle = 2.0 * std::numbers::pi_v<double> * freq * double(n) / double(rate);
        const float y = crunch.process(float(double(amplitude) * std::sin(angle)));
        if (n >= warm) {
            inPhase += double(y) * std::sin(angle);
            quadrature += double(y) * std::cos(angle);
        }
    }
    const double outputAmplitude = 2.0 * std::sqrt(inPhase * inPhase + quadrature * quadrature) / double(span);
    return outputAmplitude / double(amplitude);
}
}

TEST_CASE("Crunch level steps hit the documented level sets and exact silence") {
    std::set<float> expected[3];
    for (int j = -127; j <= 127; ++j) expected[0].insert(float(j) / 127.f);
    for (int j = -7; j <= 7; ++j) expected[1].insert(float(j) / 7.f);
    for (float level : steppedLevels()) expected[2].insert(level);

    std::vector<float> ramp;
    ramp.reserve(20000);
    for (int i = 0; i < 20000; ++i)
        ramp.push_back(float(-1.0 + 2.0 * double(i) / 19999.0));
    for (int mode = 0; mode < 3; ++mode) {
        CAPTURE(mode);
        const auto output = runCrunch(settings(mode, 0, 0, 0, 0, 0, 100), 48000, ramp);
        std::set<float> seen;
        for (float y : output) {
            const auto it = std::min_element(expected[mode].begin(), expected[mode].end(),
                                             [y](float a, float b) {
                                                 return std::abs(a - y) < std::abs(b - y);
                                             });
            REQUIRE(std::abs(*it - y) < 1e-5f);
            seen.insert(*it);
        }
        CHECK(seen == expected[mode]);
    }

    // 15 magnitudes 3 dB apart and geometric decision thresholds, plus the
    // documented half-bottom-magnitude zero threshold.
    const fx::Crunch::Settings stepped = settings(2, 0, 0, 0, 0, 0, 100);
    const double ratio = std::pow(10.0, -3.0 / 20.0);
    const double bottom = std::pow(ratio, 14.0);
    const auto quantiseStepped = [&](float value) {
        return runCrunch(stepped, 48000, {value}).front();
    };
    CHECK(std::abs(quantiseStepped(float(bottom * 0.49))) == 0.f);
    CHECK(std::abs(quantiseStepped(float(bottom * 0.51))) == doctest::Approx(float(bottom)).epsilon(1e-5));
    for (int k = 0; k < 14; ++k) {
        const double high = std::pow(ratio, k);
        const double low = std::pow(ratio, k + 1);
        const double threshold = std::sqrt(high * low);
        CHECK(quantiseStepped(float(threshold * 0.99)) == doctest::Approx(float(low)).epsilon(1e-5));
        CHECK(quantiseStepped(float(threshold * 1.01)) == doctest::Approx(float(high)).epsilon(1e-5));
        CHECK(quantiseStepped(float(-threshold * 0.99)) == doctest::Approx(-float(low)).epsilon(1e-5));
        CHECK(quantiseStepped(float(-threshold * 1.01)) == doctest::Approx(-float(high)).epsilon(1e-5));
    }
    for (int mode = 0; mode < 3; ++mode) {
        for (int rateIndex : {0, 2, 5}) {
            for (int filter : {0, 1}) {
                std::vector<float> silence(4096, 0.f);
                const auto output = runCrunch(settings(mode, rateIndex, 24, 12, 12, filter, 100),
                                              48000, silence);
                bool exact = true;
                for (float y : output) exact &= y == 0.f;
                CHECK(exact);
            }
        }
    }
}

TEST_CASE("Crunch rate stairs match the table at every device rate") {
    const std::array<int, 6> rates{{0, 50066, 25033, 15700, 12517, 6258}};
    for (int deviceRate : {44100, 48000, 96000, 8000, 768000}) {
        CAPTURE(deviceRate);
        for (int rateIndex = 0; rateIndex < 6; ++rateIndex) {
            CAPTURE(rateIndex);
            const int chosen = rates[size_t(rateIndex)];
            const int effective = rateIndex == 0 || chosen >= deviceRate ? deviceRate : chosen;
            const double step = double(deviceRate) / double(effective);
            const int warm = 4096;
            const int total = warm + deviceRate;
            fx::Crunch crunch;
            crunch.prepare(deviceRate);
            crunch.block(settings(0, rateIndex, 0, 0, 0, 0, 100));
            std::vector<int> eventFrames;
            int previousBucket = 0;
            bool started = false;
            for (int n = 0; n < total; ++n) {
                const double cycles = double(n) * double(effective) / double(deviceRate) / 508.0;
                const double phase = cycles - std::floor(cycles);
                const double linear = phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
                const double input = std::clamp(-1.0 + 2.0 * linear + 0.001, -1.0, 1.0);
                const float y = crunch.process(float(input));
                const double scaled = std::clamp(double(y), -1.0, 1.0) * 127.0;
                const int bucket = int(std::floor(scaled + 0.5));
                if (started && n >= warm && bucket != previousBucket) eventFrames.push_back(n);
                previousBucket = bucket;
                started = true;
            }
            REQUIRE(eventFrames.size() >= 4);
            const int count = int(eventFrames.size()) - 1;
            double totalSpacing = 0;
            for (size_t i = 1; i < eventFrames.size(); ++i)
                totalSpacing += double(eventFrames[i] - eventFrames[i - 1]);
            const double meanSpacing = totalSpacing / double(count);
            const double expectedCount = double(effective) * double(deviceRate - 1) / double(deviceRate);
            CHECK(std::abs(double(count) - expectedCount) <= std::max(8.0, expectedCount * 0.02));
            CHECK(meanSpacing == doctest::Approx(step).epsilon(0.03));
        }
    }
}

TEST_CASE("Crunch latches at fractional times with time-weighted change frames") {
    const int rate = 48000;
    const double step = double(rate) / 25033.0;
    std::vector<float> input(512);
    for (int n = 0; n < int(input.size()); ++n)
        input[size_t(n)] = float(0.9 * std::sin(n * 0.031) + 0.09 * std::sin(n * 0.17));
    const auto output = runCrunch(settings(0, 2, 0, 0, 0, 0, 100), rate, input);
    std::vector<float> expected(input.size());
    float previous = std::clamp(input[0], -1.f, 1.f);
    float held = quantise8(previous);
    double remaining = step;
    expected[0] = held;
    for (size_t n = 1; n < input.size(); ++n) {
        const float driven = std::clamp(input[n], -1.f, 1.f);
        if (remaining > 1.0 + 1.e-12) {
            expected[n] = held;
            remaining -= 1.0;
        } else {
            const double fraction = std::min(remaining, 1.0);
            const float atLatch = std::lerp(previous, driven, float(fraction));
            const float next = quantise8(atLatch);
            expected[n] = fraction >= 1.0 - 1.e-12
                              ? held
                              : float(fraction) * held + (1.f - float(fraction)) * next;
            held = next;
            remaining = step - 1.0 + fraction;
        }
        previous = driven;
    }
    for (size_t n = 0; n < output.size(); ++n)
        CHECK(output[n] == doctest::Approx(expected[n]).epsilon(1e-6));
    // Frame two is the first fractional latch: step 1.917..., so the latch
    // time inside frame two is 0.917... and the frame averages old and new.
    const double fraction = step - 1.0;
    CHECK(std::abs(output[2] - expected[2]) < 1e-6f);
    CHECK(std::abs(output[2] - expected[1]) > 1e-6f);
    CHECK(fraction > 0.5);
    CHECK(fraction < 1.0);
}

TEST_CASE("Crunch tone and output filter match measured gains and neutral settings") {
    const int rate = 48000;
    std::vector<float> arbitrary{-1.f, -0.7f, -0.13f, -0.001f, 0.f, 0.001f, 0.2f, 0.51f, 0.99f, 1.f};
    for (int i = 0; i < 300; ++i)
        arbitrary.push_back(float(std::sin(i * 0.37) * 0.83));
    for (int mode = 0; mode < 3; ++mode) {
        const auto out = runCrunch(settings(mode, 0, 0, 0, 0, 0, 100), rate, arbitrary);
        bool neutral = true;
        for (size_t i = 0; i < arbitrary.size(); ++i) {
            const float expected = mode == 0 ? quantise8(arbitrary[i])
                                 : mode == 1 ? quantise4(arbitrary[i])
                                             : quantiseStepped(arbitrary[i]);
            neutral &= out[i] == expected;
        }
        CHECK(neutral);
    }

    const fx::Crunch::Settings flat = settings(0, 0, 0, 0, 0, 0, 100);
    CHECK(measuredGain(flat, rate, 100.0) == doctest::Approx(1.0).epsilon(0.01));
    CHECK(measuredGain(flat, rate, 10000.0) == doctest::Approx(1.0).epsilon(0.01));

    const fx::Crunch::Settings lowBoost = settings(0, 0, 0, 12, 0, 0, 100);
    const fx::Crunch::Settings highBoost = settings(0, 0, 0, 0, 12, 0, 100);
    const fx::Crunch::Settings lowCut = settings(0, 0, 0, -12, 0, 0, 100);
    const fx::Crunch::Settings highCut = settings(0, 0, 0, 0, -12, 0, 100);
    const fx::Crunch::Settings filtered = settings(0, 0, 0, 0, 0, 1, 100);
    struct Case {
        const char* name;
        fx::Crunch::Settings config;
        double frequency;
    };
    const std::array<Case, 10> cases{{
        {"low boost 100", lowBoost, 100.0},
        {"low boost 1000", lowBoost, 1000.0},
        {"low boost 8000", lowBoost, 8000.0},
        {"high boost 100", highBoost, 100.0},
        {"high boost 5000", highBoost, 5000.0},
        {"high boost 12000", highBoost, 12000.0},
        {"low cut 100", lowCut, 100.0},
        {"high cut 8000", highCut, 8000.0},
        {"filter 1000", filtered, 1000.0},
        {"filter 7000", filtered, 7000.0},
    }};
    for (const auto& entry : cases) {
        CAPTURE(entry.name);
        const double measured = measuredGain(entry.config, rate, entry.frequency);
        const double expected = expectedGain(entry.config, rate, entry.frequency);
        CHECK(measured == doctest::Approx(expected).epsilon(0.04));
    }
    CHECK(measuredGain(lowBoost, rate, 100.0) > 3.0);
    CHECK(measuredGain(lowBoost, rate, 8000.0) == doctest::Approx(1.0).epsilon(0.06));
    CHECK(measuredGain(highBoost, rate, 100.0) == doctest::Approx(1.0).epsilon(0.06));
    CHECK(measuredGain(highBoost, rate, 12000.0) > 2.5);
    CHECK(measuredGain(lowCut, rate, 100.0) < 0.6);
    CHECK(measuredGain(highCut, rate, 8000.0) < 0.6);
    CHECK(measuredGain(filtered, rate, 7000.0) < 0.85);

    // The output filter corner is clamped below 0.45 of an 8 kHz device rate.
    const fx::Crunch::Settings lowRateFilter = settings(0, 0, 0, 0, 0, 1, 100);
    const double atCut = measuredGain(lowRateFilter, 8000, 2000.0);
    const double expectedCut = expectedGain(lowRateFilter, 8000, 2000.0);
    CHECK(atCut == doctest::Approx(expectedCut).epsilon(0.05));
    CHECK(measuredGain(lowRateFilter, 8000, 3800.0)
          == doctest::Approx(expectedGain(lowRateFilter, 8000, 3800.0)).epsilon(0.05));
}

TEST_CASE("Crunch smoothing bounds mix and push moves and extremes stay bounded") {
    const int rate = 48000;
    const float speed = 1.f - std::exp(-200.f / float(rate));
    std::vector<float> mixInput(4096, 0.5f);
    fx::Crunch crunch;
    crunch.prepare(rate);
    crunch.block(settings(0, 0, 24, 0, 0, 0, 0));
    for (int i = 0; i < 512; ++i) (void)crunch.process(mixInput[size_t(i)]);
    crunch.block(settings(0, 0, 24, 0, 0, 0, 100));
    float previous = 0.5f;
    float maxMixJump = 0;
    for (int i = 512; i < int(mixInput.size()); ++i) {
        const float y = crunch.process(mixInput[size_t(i)]);
        maxMixJump = std::max(maxMixJump, std::abs(y - previous));
        previous = y;
    }
    const float mixBound = 0.5f * speed + 1.e-4f;
    CHECK(maxMixJump <= mixBound);

    fx::Crunch pushCrunch;
    pushCrunch.prepare(rate);
    pushCrunch.block(settings(0, 0, 0, 0, 0, 0, 100));
    std::vector<float> pushInput(4096, 0.1f);
    for (int i = 0; i < 512; ++i) (void)pushCrunch.process(pushInput[size_t(i)]);
    pushCrunch.block(settings(0, 0, 24, 0, 0, 0, 100));
    previous = 0.1f;
    float maxPushJump = 0;
    for (int i = 512; i < int(pushInput.size()); ++i) {
        const float y = pushCrunch.process(pushInput[size_t(i)]);
        maxPushJump = std::max(maxPushJump, std::abs(y - previous));
        previous = y;
    }
    const float pushBound = ((std::pow(10.f, 24.f / 20.f) - 1.f) * 0.1f) * speed + 1.f / 127.f + 1.e-4f;
    CHECK(maxPushJump <= pushBound);
    CHECK(maxPushJump < 0.05f);
    CHECK(previous > 0.99f);

    struct Extreme {
        const char* name;
        fx::Crunch::Settings config;
    };
    const std::array<Extreme, 3> extremes{{
        {"all low", settings(0, 0, 0, -12, -12, 0, 0)},
        {"low tone with mix", settings(0, 0, 0, -12, -12, 0, 100)},
        {"all high", settings(2, 5, 24, 12, 12, 1, 100)},
    }};
    for (int deviceRate : {44100, 48000, 96000}) {
        for (const auto& entry : extremes) {
            CAPTURE(deviceRate);
            CAPTURE(entry.name);
            fx::Crunch c;
            c.prepare(deviceRate);
            c.block(entry.config);
            const int frames = deviceRate * (deviceRate == 48000 ? 3 : 1);
            bool finite = true, bounded = true;
            for (int n = 0; n < frames; ++n) {
                const float x = float(4.0 * std::sin(n * 0.071) + ((n / 17) % 2 ? 1.5 : -1.5));
                const float y = c.process(x);
                finite &= std::isfinite(y);
                bounded &= std::abs(y) <= 8.f;
            }
            CHECK(finite);
            CHECK(bounded);
        }
    }
}

TEST_CASE("Crunch is before the fader, included in stems and independent per track") {
    const Project clean = baseProject();
    Project wet = clean;
    wet.tracks[0].crunch = settings(2, 2, 18, 8, -6, 1, 90);
    wet.tracks[0].crunch.values[size_t(fx::Crunch::mix)] = 90;
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        const int frames = rate / 2;
        auto cleanMix = renderProjectMix(clean, rate, frames, true);
        auto wetMix = renderProjectMix(wet, rate, frames, true);
        CHECK(cleanMix != wetMix);
        for (int stem = 0; stem < 4; ++stem) {
            CAPTURE(stem);
            const auto cleanStem = renderProjectStem(clean, rate, frames, stem, true);
            const auto wetStem = renderProjectStem(wet, rate, frames, stem, true);
            if (stem == 0) CHECK(cleanStem != wetStem);
            else CHECK(cleanStem == wetStem);
        }
    }

    // Crunch is before the fader: scaling the track gain scales the Crunch
    // output exactly, rather than changing the quantiser/sampler input level.
    Project g0 = clean;
    g0.tracks[0].gain = 0;
    g0.tracks[0].pan = 0;
    g0.tracks[0].crunch = settings(1, 0, 0, 0, 0, 0, 100);
    Project gQuiet = g0;
    gQuiet.tracks[0].gain = -12;
    const int placementFrames = 12000;
    const auto loudStem = renderProjectStem(g0, 48000, placementFrames, 0, true);
    const auto quietStem = renderProjectStem(gQuiet, 48000, placementFrames, 0, true);
    const float factor = std::pow(10.f, -12.f / 20.f);
    float maxPlacementError = 0, maxStem = 0;
    for (int i = 0; i < placementFrames; ++i) {
        maxStem = std::max(maxStem, std::abs(loudStem.left[size_t(i)]));
        maxPlacementError = std::max(maxPlacementError,
            std::abs(quietStem.left[size_t(i)] - loudStem.left[size_t(i)] * factor));
    }
    CHECK(maxStem > 0.01f);
    CHECK(maxPlacementError < 1.e-5f);

    // A track with defaults or a non-default setting but zero mix is skipped
    // completely, so stems and mix are bit-identical to the clean project.
    Project idle = clean;
    idle.tracks[0].crunch = settings(2, 5, 24, 12, -12, 0, 0);
    idle.tracks[1].crunch = settings(1, 3, 15, -8, 9, 1, 0);
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        const int frames = rate / 4;
        CHECK(renderProjectMix(idle, rate, frames, true) == renderProjectMix(clean, rate, frames, true));
        for (int stem = 0; stem < 4; ++stem)
            CHECK(renderProjectStem(idle, rate, frames, stem, true)
                  == renderProjectStem(clean, rate, frames, stem, true));
    }
}

TEST_CASE("Crunch renders deterministically across blocks, restart and export") {
    const Project wet = wetProject();
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        const int frames = rate / 2;
        auto fixed = renderProjectMix(wet, rate, frames, false);
        auto uneven = renderProjectMix(wet, rate, frames, true);
        CHECK(fixed == uneven);

        auto engine = std::make_unique<Engine>();
        wet.apply(*engine);
        engine->prepare(rate);
        engine->play();
        auto first = renderUneven(*engine, frames);
        engine->stop();
        engine->render(nullptr, 0, 1000);
        engine->play();
        auto restarted = renderUneven(*engine, frames);
        CHECK(first == fixed);
        CHECK(restarted == fixed);
        engine->prepare(rate);
        engine->play();
        auto preparedAgain = renderUneven(*engine, frames);
        CHECK(preparedAgain == fixed);
    }

    std::filesystem::path folder = std::filesystem::temp_directory_path()
        / ("freebirth-crunch-" + std::to_string(std::random_device{}()));
    REQUIRE(std::filesystem::create_directory(folder));
    struct Cleanup {
        std::filesystem::path dir;
        ~Cleanup() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    } cleanup{folder};
    const Project clean = baseProject();
    Wave format{48000, 24, 1};
    const auto wetA = folder / "wet-a.wav";
    const auto wetB = folder / "wet-b.wav";
    const auto cleanWav = folder / "clean.wav";
    REQUIRE(format.render(wet, wetA));
    REQUIRE(format.render(wet, wetB));
    REQUIRE(format.render(clean, cleanWav));
    CHECK(fileBytesEqual(wetA, wetB));
    CHECK(readBytes(wetA) != readBytes(cleanWav));
    const auto stemsA = folder / "wet-a.stems";
    const auto stemsB = folder / "wet-b.stems";
    REQUIRE(format.stems(wet, stemsA));
    REQUIRE(format.stems(wet, stemsB));
    for (const auto* name : {"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"})
        CHECK(fileBytesEqual(stemsA / name, stemsB / name));
    const auto cleanStems = folder / "clean.stems";
    REQUIRE(format.stems(clean, cleanStems));
    CHECK(readBytes(stemsA / "01-Acid-A.wav") != readBytes(cleanStems / "01-Acid-A.wav"));
}

TEST_CASE("sum of Crunch stems still matches the dry mix before the master stage") {
    const int rate = 48000;
    const int frames = rate / 2;
    auto project = wetProject();
    project.master = -12;
    project.effects.bypass = true;
    project.effects.values[fx::delay] = 0;
    project.effects.values[fx::reverb] = 0;
    for (auto& track : project.tracks) {
        track.delaySend = 0;
        track.reverbSend = 0;
    }
    auto mix = renderProjectMix(project, rate, frames, true);
    std::array<Rendered, 4> stems;
    for (int stem = 0; stem < 4; ++stem)
        stems[size_t(stem)] = renderProjectStem(project, rate, frames, stem, true);
    const float amplitude = std::pow(10.f, float(project.master) / 20.f);
    const int skip = 1024;
    for (int i = skip; i < frames; ++i) {
        for (int side = 0; side < 2; ++side) {
            float sum = 0;
            for (const auto& stem : stems)
                sum += (side ? stem.right : stem.left)[size_t(i)];
            const float expected = amplitude * std::tanh(sum);
            const float actual = (side ? mix.right : mix.left)[size_t(i)];
            CHECK(actual == doctest::Approx(expected).epsilon(1e-5));
        }
    }
}

TEST_CASE("Crunch tail rendering keeps processing and Session undo restores Crunch") {
    const Project clean = baseProject();
    Project wet = clean;
    wet.tracks[0].crunch = settings(2, 2, 18, 8, -6, 1, 100);
    auto runTail = [&](const Project& project) {
        auto engine = prepared(project, 48000);
        Rendered head(2048), tail(4096);
        renderInto(*engine, head, 256);
        engine->ringOut();
        renderInto(*engine, tail, 256);
        return tail;
    };
    const auto cleanTail = runTail(clean);
    const auto wetTail = runTail(wet);
    CHECK(cleanTail != wetTail);
    bool finite = true;
    for (int i = 0; i < wetTail.size(); ++i)
        finite &= std::isfinite(wetTail.left[size_t(i)]) && std::isfinite(wetTail.right[size_t(i)]);
    CHECK(finite);

    auto engine = std::make_unique<Engine>();
    SessionHistory history;
    history.reset(*engine);
    const auto original = Project::capture(*engine);
    engine->tracks[0].crunch.set(fx::Crunch::mix, 55);
    engine->tracks[2].crunch.set(fx::Crunch::rate, 5);
    history.record(*engine);
    const auto changed = Project::capture(*engine);
    CHECK(changed.tracks[0].crunch.values[size_t(fx::Crunch::mix)] == 55);
    CHECK(changed.tracks[2].crunch.values[size_t(fx::Crunch::rate)] == 5);
    history.move(*engine, false);
    CHECK(Project::capture(*engine) == original);
    CHECK(engine->tracks[0].crunch.read() == fx::Crunch::Settings{});
    history.move(*engine, true);
    CHECK(Project::capture(*engine) == changed);
    CHECK(engine->tracks[2].crunch.read().values[size_t(fx::Crunch::rate)] == 5);
}
