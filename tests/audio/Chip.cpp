#include "audio/Engine.h"
#include "instruments/acid/Chip.h"
#include "midi/SequenceFile.h"
#include "project/Project.h"
#include "sequencer/NoteBank.h"
#include "sequencer/Session.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <random>
#include <set>
#include <vector>

using namespace fb;

namespace {
acid::Patch cleanPatch() {
    auto patch = acid::Controls{}.read();
    patch[acid::tune] = 0;
    patch[acid::cutoff] = 10000;
    patch[acid::resonance] = 0;
    patch[acid::depth] = 0;
    patch[acid::accent] = 0;
    patch[acid::decay] = 1200;
    patch[acid::lfoDepth] = 0;
    patch[acid::sub] = 0;
    patch[acid::layer] = 0;
    patch[acid::drive] = 0;
    return patch;
}

chip::Settings chipSettings(int wave, int clock = 0, int volume = 0, int filter = 0) {
    chip::Settings settings;
    settings.values[chip::on] = 1;
    settings.values[chip::wave] = wave;
    settings.values[chip::clock] = clock;
    settings.values[chip::volume] = volume;
    settings.values[chip::filter] = filter;
    return settings;
}

double wantedFrequency(double note) {
    return 440.0 * std::exp2((note - 69.0) / 12.0);
}

double expectedFrequency(int wave, int clock, double wanted) {
    if (wave <= 2) {
        if (clock == 0) {
            const double n = std::clamp(std::round(125000.0 / wanted), 1.0, 4095.0);
            return 125000.0 / n;
        }
        const double coarse = std::round(31960.0 / wanted);
        if (coarse <= 256.0) return 31960.0 / std::clamp(coarse, 1.0, 256.0);
        return 7850.0 / std::clamp(std::round(7850.0 / wanted), 1.0, 256.0);
    }
    if (wave <= 4) {
        const double length = wave == 3 ? 15.0 : 31.0;
        const double base = clock ? 63920.0 : 1789773.0;
        const double n = std::max(1.0, std::round(base / (length * wanted)));
        return base / n / length;
    }
    if (wave == 5) {
        const double base = clock ? 63920.0 : 1789773.0;
        const double n = std::max(1.0, std::round(base / (16.0 * wanted)));
        return base / n / 16.0;
    }
    if (wave == 6)
        return 7812.5 / std::max(1.0, std::round(7812.5 / wanted));
    return 7812.5 / std::max(1.0, std::round(7812.5 / (2.0 * wanted))) * 0.5;
}

double ratioError(double a, double b) {
    if (a == b) return 0.0;
    return std::abs(a - b) / std::max(std::abs(a), std::abs(b));
}

double measureSquareCycles(acid::Voice& voice, double expected, int rate) {
    // Measure rising zero crossings with linear interpolation.
    const int limit = int(rate * 4.0 / std::max(20.0, expected) + rate * 0.05);
    float previous = voice.next();
    std::vector<double> crossings;
    for (int i = 1; i < limit && crossings.size() < 6; ++i) {
        const float current = voice.next();
        if (previous <= 0.f && current > 0.f) {
            const double fraction = double(-previous) / double(current - previous);
            crossings.push_back(double(i - 1) + fraction);
        }
        previous = current;
    }
    REQUIRE(crossings.size() >= 3);
    return double(crossings.back() - crossings.front()) / double(crossings.size() - 1);
}

std::vector<float> renderFrames(Engine& engine, int frames, int block = 256) {
    std::vector<float> samples(static_cast<size_t>(frames), 0.f);
    int done = 0;
    while (done < frames) {
        const int count = std::min(block, frames - done);
        float* output[]{samples.data() + done};
        engine.render(output, 1, count);
        done += count;
    }
    return samples;
}

Engine& makeEngine(std::unique_ptr<Engine>& storage, int rate) {
    storage = std::make_unique<Engine>();
    storage->prepare(rate);
    storage->setGain(-12);
    for (int i = 1; i < 4; ++i) storage->tracks[i].muted.store(1);
    return *storage;
}

void configureChip(Engine& engine, int track, int wave, int arp = 0, int speed = 1,
                   int volume = 0, int filter = 0, int fade = 0) {
    auto& chip = engine.bass[track].chip;
    chip.set(chip::on, 1);
    chip.set(chip::wave, wave);
    chip.set(chip::clock, 0);
    chip.set(chip::volume, volume);
    chip.set(chip::fade, fade);
    chip.set(chip::arp, arp);
    chip.set(chip::speed, speed);
    chip.set(chip::filter, filter);
}
}

TEST_CASE("chip divider formulas match every wave, clock, note and rate") {
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        for (int wave = 0; wave < 8; ++wave)
            for (int clock = 0; clock < 2; ++clock)
                for (int note = 24; note <= 84; ++note) {
                    CAPTURE(wave);
                    CAPTURE(clock);
                    CAPTURE(note);
                    acid::Voice voice;
                    const auto patch = cleanPatch();
                    const auto settings = chipSettings(wave, clock);
                    voice.prepare(rate, patch, settings);
                    voice.trigger({note, 127, 100, true});
                    (void)voice.next();
                    const double expected = expectedFrequency(wave, clock, wantedFrequency(note));
                    CHECK(ratioError(voice.chipFrequency(), expected) < 1e-12);
                }
    }
    // Wrong high notes are deliberately left snapped.
    acid::Voice voice;
    voice.prepare(48000, cleanPatch(), chipSettings(0, 1));
    voice.trigger({84, 127, 100, true});
    (void)voice.next();
    const double snapped = voice.chipFrequency();
    const double wanted = wantedFrequency(84);
    CHECK(snapped != wanted);
    CHECK(ratioError(snapped, expectedFrequency(0, 1, wanted)) < 1e-12);
}

TEST_CASE("chip square and pulse audible periods match their dividers") {
    for (int rate : {44100, 48000, 96000}) {
        for (int wave = 0; wave < 3; ++wave)
            for (int clock = 0; clock < 2; ++clock)
                for (int note = 24; note <= 84; ++note) {
                    CAPTURE(rate);
                    CAPTURE(wave);
                    CAPTURE(clock);
                    CAPTURE(note);
                    acid::Voice voice;
                    voice.prepare(rate, cleanPatch(), chipSettings(wave, clock));
                    voice.trigger({note, 127, 100, true});
                    const double expected = expectedFrequency(wave, clock, wantedFrequency(note));
                    const double measured = measureSquareCycles(voice, expected, rate);
                    CHECK(ratioError(voice.chipFrequency(), expected) < 1e-12);
                    const double period = double(rate) / expected;
                    CHECK(ratioError(measured, period) < 0.01);
                }
    }
}

TEST_CASE("shift registers run through their full periods without the zero state") {
    for (int width : {4, 5, 17}) {
        CAPTURE(width);
        chip::ShiftRegister reg;
        reg.reset(width);
        const unsigned seed = reg.value();
        REQUIRE(seed != 0);
        const unsigned period = width == 4 ? 15u : width == 5 ? 31u : 131071u;
        CHECK(reg.period() == period);
        bool zero = false;
        unsigned steps = 0;
        do {
            reg.step();
            ++steps;
            zero = zero || reg.value() == 0;
        } while (steps <= period + 1 && reg.value() != seed);
        CHECK(steps == period);
        CHECK_FALSE(zero);
    }
}

TEST_CASE("chip stepped volume uses the documented levels and 20 ms frames") {
    CHECK(chip::frameFrames(44100) == 882);
    CHECK(chip::frameFrames(48000) == 960);
    CHECK(chip::frameFrames(96000) == 1920);
    CHECK(chip::frameFrames(8000) == 160);
    CHECK(chip::frameFrames(768000) == 15360);
    CHECK(chip::frameFrames(44101) == 882);
    CHECK(chip::frameFrames(44125) == 883);

    std::set<double> expected;
    expected.insert(0.0);
    for (int k = 0; k < chip::volumeLevels; ++k) expected.insert(chip::volumeGain(k));
    CHECK(expected.size() == 16);
    std::set<double> found;
    found.insert(chip::snapVolume(0.0));
    for (int k = 0; k < chip::volumeLevels; ++k) {
        found.insert(chip::snapVolume(chip::volumeGain(k)));
        if (k + 1 < chip::volumeLevels) {
            const double threshold = std::sqrt(chip::volumeGain(k) * chip::volumeGain(k + 1));
            CHECK(ratioError(chip::snapVolume(threshold), chip::volumeGain(k)) < 1e-12);
            CHECK(ratioError(chip::snapVolume(threshold * 0.999),
                             chip::volumeGain(k + 1)) < 1e-12);
        }
    }
    for (int i = 0; i <= 100000; ++i)
        found.insert(chip::snapVolume(double(i) / 100000.0));
    REQUIRE(found.size() == expected.size());
    for (double value : found)
        CHECK(expected.count(value) == 1);

    const int rate = 48000;
    const int frame = chip::frameFrames(rate);
    auto patch = cleanPatch();
    patch[acid::decay] = 100;
    auto steppedSettings = chipSettings(0, 0, 1);
    steppedSettings.values[chip::fade] = 100;
    acid::Voice voice;
    voice.prepare(rate, patch, steppedSettings);
    voice.trigger({69, 127, 100, true});
    std::vector<float> output(static_cast<size_t>(rate), 0.f);
    for (float& x : output) x = voice.next();
    double scale = 0.8 * 0.85;
    std::set<double> frameLevels;
    for (int f = 0; f < rate / frame; ++f) {
        std::vector<float> positive;
        for (int i = 0; i < frame; ++i) {
            const float x = output[size_t(f * frame + i)];
            if (x > 0.f) positive.push_back(x);
        }
        double normalized = 0.0;
        if (!positive.empty()) {
            std::sort(positive.begin(), positive.end());
            normalized = double(positive[positive.size() / 2]) / scale;
        }
        bool matched = false;
        for (double level : expected)
            matched = matched || ratioError(normalized, level) < 1e-5;
        CHECK(matched);
        frameLevels.insert(normalized);
    }
    CHECK(frameLevels.size() >= 3);

    // Smooth mode changes within a frame; stepped mode holds each frame.
    acid::Voice stepped, smooth;
    stepped.prepare(rate, patch, steppedSettings);
    smooth.prepare(rate, patch, chipSettings(0, 0, 0));
    stepped.trigger({69, 127, 100, true});
    smooth.trigger({69, 127, 100, true});
    for (int i = 0; i < 4 * frame; ++i) {
        (void)stepped.next();
        (void)smooth.next();
    }
    std::vector<float> steppedTail(2 * frame);
    for (float& x : steppedTail) x = stepped.next();
    std::vector<float> positive;
    for (int i = 0; i < frame; ++i)
        if (steppedTail[size_t(i)] > 0.f) positive.push_back(steppedTail[size_t(i)]);
    REQUIRE(positive.size() > 100);
    std::sort(positive.begin(), positive.end());
    const float plateau = positive[positive.size() / 2];
    size_t plateauCount = 0;
    for (float x : positive) plateauCount += std::abs(x - plateau) < 1e-6f;
    CHECK(plateauCount * 2 > positive.size());
    // Frame boundaries are counted from the trigger, not from engine start.
    acid::Voice offset;
    auto slow = cleanPatch();
    slow[acid::decay] = 20;
    auto decaying = steppedSettings;
    offset.prepare(rate, slow, decaying);
    for (int i = 0; i < frame / 2; ++i) CHECK(offset.next() == 0.f);
    offset.trigger({69, 127, 100, true});
    std::vector<float> shifted(static_cast<size_t>(6 * frame), 0.f);
    for (float& x : shifted) x = offset.next();
    std::set<double> shiftedLevels;
    for (int f = 0; f < 6; ++f) {
        std::vector<float> shiftedPositive;
        for (int i = 0; i < frame; ++i)
            if (shifted[size_t(f * frame + i)] > 0.f)
                shiftedPositive.push_back(shifted[size_t(f * frame + i)]);
        if (shiftedPositive.empty()) continue;
        std::sort(shiftedPositive.begin(), shiftedPositive.end());
        const float median = shiftedPositive[shiftedPositive.size() / 2];
        size_t same = 0;
        for (float x : shiftedPositive) same += std::abs(x - median) < 1e-6f;
        CHECK(same * 5 > shiftedPositive.size() * 4);
        const double normalized = double(median) / scale;
        bool matched = false;
        for (double level : expected)
            matched = matched || ratioError(normalized, level) < 1e-5;
        CHECK(matched);
        shiftedLevels.insert(normalized);
    }
    CHECK(shiftedLevels.size() >= 2);
    offset.release();
    for (int i = 0; i < 3 * frame; ++i) {
        const float x = offset.next();
        if (i >= 2 * frame) CHECK(x == 0.f);
    }
    stepped.release();
    bool endedZero = false;
    for (int i = 0; i < 4 * frame; ++i) {
        const float x = stepped.next();
        if (i >= 2 * frame) CHECK(x == 0.f);
        else if (x == 0.f) endedZero = true;
    }
    CHECK(endedZero);
}

TEST_CASE("chip buzz ramps hold the documented 32 levels and stay finite") {
    std::set<double> expected;
    expected.insert(0.0);
    for (int k = 0; k < 32; ++k) expected.insert(chip::buzzGain(k));
    CHECK(expected.size() == 32);
    for (int wave : {6, 7}) {
        CAPTURE(wave);
        acid::Voice voice;
        voice.prepare(48000, cleanPatch(), chipSettings(wave, 0, 0));
        voice.trigger({36, 127, 100, true});
        const int frames = 48000 / 2;
        std::vector<float> output(static_cast<size_t>(frames), 0.f);
        for (float& x : output) x = voice.next();
        std::set<double> plateaus;
        double peak = 0;
        for (int i = 1; i + 1 < frames; ++i)
            peak = std::max(peak, double(std::abs(output[size_t(i)])));
        REQUIRE(peak > 0.001);
        for (int i = 1; i + 1 < frames; ++i)
            if (output[size_t(i)] == output[size_t(i - 1)]
                && output[size_t(i)] == output[size_t(i + 1)])
                plateaus.insert(double(output[size_t(i)]) / peak * (1 - chip::buzzMean) + chip::buzzMean);
        // Every plateau belongs to the documented level set.
        int matchedLevels = 0;
        std::vector<bool> seen(expected.size(), false);
        for (double value : plateaus) {
            bool match = false;
            size_t index = 0;
            for (double level : expected) {
                if (std::abs(value - level) < 2e-4) {
                    seen[index] = true;
                    match = true;
                    break;
                }
                ++index;
            }
            CHECK(match);
        }
        for (bool marked : seen) matchedLevels += marked ? 1 : 0;
        CHECK(matchedLevels >= 28);
        // The ramps sound around their mean level, so nothing but a rest of one
        // period is left as DC.
        double sum = 0;
        for (float x : output) sum += x;
        CHECK(std::abs(sum / frames) / peak < 0.01);
    }
    double mean = 0;
    for (int k = 0; k < 32; ++k) mean += chip::buzzGain(k) / 32;
    CHECK(std::abs(mean - chip::buzzMean) < 1e-12);
}

TEST_CASE("chip arpeggio offsets change on exact frame boundaries for every mode and speed") {
    const int rate = 48000;
    const int framesPerNote = chip::frameFrames(rate);
    static constexpr int sequences[6][4]{{0, 0, 0, 0}, {0, 12, 0, 12}, {0, 3, 7, 0},
                                         {0, 4, 7, 0}, {0, 5, 12, 0}, {0, 4, 7, 10}};
    static constexpr int lengths[6]{1, 2, 3, 3, 3, 4};
    const double baseNote = 60;
    for (int mode = 1; mode <= 5; ++mode)
        for (int speed = 1; speed <= 6; ++speed) {
            CAPTURE(mode);
            CAPTURE(speed);
            auto settings = chipSettings(0, 0, 0);
            settings.values[chip::arp] = mode;
            settings.values[chip::speed] = speed;
            acid::Voice voice;
            voice.prepare(rate, cleanPatch(), settings);
            voice.trigger({int(baseNote), 127, 100, true});
            const std::int64_t span = std::int64_t(speed) * framesPerNote;
            const int total = int(span * lengths[mode]) + 4;
            bool matches = true;
            for (int n = 0; n < total; ++n) {
                (void)voice.next();
                const int slot = int((n / span) % lengths[mode]);
                const double wanted = wantedFrequency(baseNote + sequences[mode][slot]);
                const double expected = expectedFrequency(0, 0, wanted);
                if (ratioError(voice.chipFrequency(), expected) >= 1e-12) matches = false;
            }
            CHECK(matches);
        }
    for (int clockRate : {44100, 48000, 96000}) {
        CAPTURE(clockRate);
        auto settings = chipSettings(0, 0, 0);
        settings.values[chip::arp] = 3;
        settings.values[chip::speed] = 2;
        acid::Voice voice;
        voice.prepare(clockRate, cleanPatch(), settings);
        voice.trigger({60, 127, 100, true});
        const std::int64_t span = std::int64_t(2) * chip::frameFrames(clockRate);
        bool boundary = true;
        for (std::int64_t n = 0; n < span * 3 + 2; ++n) {
            (void)voice.next();
            const int slot = int((n / span) % 3);
            const double wanted = wantedFrequency(baseNote + sequences[3][slot]);
            if (ratioError(voice.chipFrequency(), expectedFrequency(0, 0, wanted)) >= 1e-12)
                boundary = false;
        }
        CHECK(boundary);
    }
    // Mode 6 is off in Mono, and matches mode 0 sample for sample.
    auto chord = chipSettings(0, 0, 0), off = chipSettings(0, 0, 0);
    chord.values[chip::arp] = 6;
    acid::Voice a, b;
    a.prepare(rate, cleanPatch(), chord);
    b.prepare(rate, cleanPatch(), off);
    a.trigger({60, 110, 100, true});
    b.trigger({60, 110, 100, true});
    bool identical = true;
    for (int n = 0; n < 4 * framesPerNote; ++n)
        identical = identical && a.next() == b.next();
    CHECK(identical);
}

TEST_CASE("chip arpeggio changes are immediate and glides stay on divider steps") {
    auto settings = chipSettings(0, 0, 0);
    settings.values[chip::arp] = 1;
    settings.values[chip::speed] = 1;
    acid::Voice voice;
    voice.prepare(48000, cleanPatch(), settings);
    voice.trigger({60, 127, 100, true});
    std::vector<double> frequencies;
    for (int n = 0; n < 2 * chip::frameFrames(48000); ++n) {
        (void)voice.next();
        frequencies.push_back(voice.chipFrequency());
    }
    const double low = expectedFrequency(0, 0, wantedFrequency(60));
    const double high = expectedFrequency(0, 0, wantedFrequency(72));
    CHECK(ratioError(frequencies[size_t(chip::frameFrames(48000) - 1)], low) < 1e-12);
    CHECK(ratioError(frequencies[size_t(chip::frameFrames(48000))], high) < 1e-12);

    auto patch = cleanPatch();
    patch[acid::slideTime] = 100;
    acid::Voice slider;
    slider.prepare(48000, patch, chipSettings(0, 0, 0));
    slider.trigger({36, 127, 100, true, false, true});
    for (int i = 0; i < 2000; ++i) (void)slider.next();
    slider.trigger({60, 127, 100, true});
    std::set<double> dividerSteps;
    bool matches = true;
    for (int i = 0; i < 6000; ++i) {
        (void)slider.next();
        const double expected = expectedFrequency(0, 0, wantedFrequency(slider.pitch()));
        matches = matches && ratioError(slider.chipFrequency(), expected) < 1e-12;
        dividerSteps.insert(slider.chipFrequency());
    }
    CHECK(matches);
    CHECK(dividerSteps.size() > 5);
}

TEST_CASE("chip filter off skips tone stages and filter on uses them") {
    auto base = cleanPatch();
    base[acid::cutoff] = 380;
    base[acid::resonance] = 72;
    base[acid::depth] = 62;
    base[acid::drive] = 30;
    base[acid::sub] = 80;
    base[acid::layer] = 70;
    base[acid::lfoDepth] = 50;
    auto altered = base;
    altered[acid::cutoff] = 10000;
    altered[acid::resonance] = 0;
    altered[acid::depth] = 0;
    altered[acid::drive] = 100;
    altered[acid::sub] = 0;
    altered[acid::layer] = 0;
    altered[acid::lfoDepth] = 0;

    for (int wave = 0; wave < 8; ++wave) {
        acid::Voice a, b;
        a.prepare(48000, base, chipSettings(wave, 0, 0));
        b.prepare(48000, altered, chipSettings(wave, 0, 0));
        a.trigger({60, 110, 100, true});
        b.trigger({60, 110, 100, true});
        bool exact = true;
        for (int i = 0; i < 2400; ++i)
            exact = exact && a.next() == b.next();
        CHECK(exact);
    }
    acid::Voice filteredA, filteredB;
    filteredA.prepare(48000, base, chipSettings(0, 0, 0, 1));
    filteredB.prepare(48000, altered, chipSettings(0, 0, 0, 1));
    filteredA.trigger({60, 110, 100, true});
    filteredB.trigger({60, 110, 100, true});
    bool same = true, finite = true;
    for (int i = 0; i < 4800; ++i) {
        const float x = filteredA.next();
        const float y = filteredB.next();
        same = same && x == y;
        finite = finite && std::isfinite(x) && std::isfinite(y) && std::abs(x) <= 1.f && std::abs(y) <= 1.f;
    }
    CHECK_FALSE(same);
    CHECK(finite);
}

TEST_CASE("chip velocity, accent, tune and fade follow the voice controls") {
    const int rate = 48000;
    auto measure = [&](double velocity, bool accent, int tune, int fade, int decay, int clock = 0) {
        auto patch = cleanPatch();
        patch[acid::accent] = 80;
        patch[acid::decay] = decay;
        patch[acid::tune] = tune;
        auto settings = chipSettings(0, clock, 0);
        settings.values[chip::fade] = fade;
        acid::Voice voice;
        voice.prepare(rate, patch, settings);
        voice.trigger({60, int(velocity), 100, true, accent});
        double power = 0;
        for (int i = 0; i < 4800; ++i) {
            const float x = voice.next();
            power += double(x) * x;
        }
        return power / 4800;
    };
    const double loud = measure(110, false, 0, 0, 300);
    const double soft = measure(55, false, 0, 0, 300);
    const double accented = measure(110, true, 0, 0, 300);
    CHECK(loud > 0.001);
    CHECK(ratioError(std::sqrt(soft / loud), 0.5) < 0.08);
    CHECK(std::sqrt(accented / loud) > 1.1);

    auto patch = cleanPatch();
    patch[acid::decay] = 80;
    auto fade = chipSettings(0, 0, 0);
    fade.values[chip::fade] = 100;
    acid::Voice fading, stable;
    fading.prepare(rate, patch, fade);
    stable.prepare(rate, patch, chipSettings(0, 0, 0));
    fading.trigger({60, 127, 100, true});
    stable.trigger({60, 127, 100, true});
    double early = 0, late = 0, lateStable = 0;
    for (int i = 0; i < 24000; ++i) {
        const float a = fading.next();
        const float b = stable.next();
        if (i < 2400) early += double(a) * a;
        if (i >= 19200) {
            late += double(a) * a;
            lateStable += double(b) * b;
        }
    }
    CHECK(lateStable > 0.001);
    CHECK(late < early * 0.25);
    CHECK(late < lateStable * 0.25);

    auto tunedPatch = cleanPatch();
    tunedPatch[acid::tune] = 100;
    acid::Voice tuned;
    tuned.prepare(rate, tunedPatch, chipSettings(0, 0, 0));
    tuned.trigger({69, 127, 100, true});
    (void)tuned.next();
    const double expected = expectedFrequency(0, 0, wantedFrequency(69) * std::exp2(100.0 / 1200.0));
    CHECK(ratioError(tuned.chipFrequency(), expected) < 1e-12);
}

TEST_CASE("chip loudness with defaults is near the acid voice") {
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        auto patch = acid::Controls{}.read();
        acid::Voice acidVoice;
        acidVoice.prepare(rate, patch, chip::Settings{});
        acidVoice.trigger({48, 100, 100, true});
        double acidPower = 0;
        for (int i = 0; i < rate / 2; ++i) {
            const float x = acidVoice.next();
            acidPower += double(x) * x;
        }
        auto settings = chipSettings(0, 0, 0);
        settings.values[chip::volume] = 1;
        acid::Voice chipVoice;
        chipVoice.prepare(rate, patch, settings);
        chipVoice.trigger({48, 100, 100, true});
        double chipPower = 0;
        for (int i = 0; i < rate / 2; ++i) {
            const float x = chipVoice.next();
            chipPower += double(x) * x;
        }
        const double ratio = std::sqrt(chipPower / acidPower);
        CHECK(std::abs(ratio - 1.0) < 0.05);
    }
}

TEST_CASE("chip square alias error stays below the documented bound at 44.1 and 48 kHz") {
    // RMS error against the ideal band-limited square (all odd harmonics below
    // Nyquist) relative to the ideal RMS is below 0.065 (about -24 dB).
    for (int rate : {44100, 48000}) {
        for (int note : {24, 48, 60, 69, 84}) {
            CAPTURE(rate);
            CAPTURE(note);
            const double wanted = wantedFrequency(note);
            const double hz = expectedFrequency(0, 0, wanted);
            const double increment = hz / rate;
            chip::Oscillator oscillator;
            oscillator.reset();
            const int count = 4096;
            double errorPower = 0, idealPower = 0;
            for (int n = 0; n < count; ++n) {
                const double actual = oscillator.next(0, increment);
                const double phase = std::fmod(n * increment, 1.0);
                double ideal = 0;
                for (int k = 1; k * hz < rate / 2.0; k += 2)
                    ideal += (4.0 / std::numbers::pi) * std::sin(2 * std::numbers::pi * k * phase) / k;
                if (n > 400) {
                    errorPower += (actual - ideal) * (actual - ideal);
                    idealPower += ideal * ideal;
                }
            }
            const double ratio = std::sqrt(errorPower / idealPower);
            CHECK(ratio <= 0.065);
        }
    }
}

TEST_CASE("chip oscillator bounds events at extreme increments and rates") {
    for (int wave = 0; wave < 8; ++wave) {
        for (double increment : {0.0, 1e-6, 0.25, 1.0, 9.0, 250.0, 100000.0}) {
            chip::Oscillator oscillator;
            oscillator.reset();
            for (int n = 0; n < 24; ++n) {
                const double x = oscillator.next(wave, increment);
                CHECK(std::isfinite(x));
                CHECK(std::abs(x) <= 2.0);
            }
        }
    }
    for (int rate : {8000, 768000}) {
        CAPTURE(rate);
        for (int wave = 0; wave < 8; ++wave)
            for (int note : {24, 84})
                for (int tune : {-100, 100})
                    for (int filter : {0, 1}) {
                        auto patch = cleanPatch();
                        patch[acid::tune] = tune;
                        patch[acid::cutoff] = filter ? 10000 : 40;
                        patch[acid::resonance] = 100;
                        patch[acid::depth] = 100;
                        patch[acid::decay] = 20;
                        patch[acid::accent] = 100;
                        patch[acid::drive] = 100;
                        patch[acid::layer] = 100;
                        patch[acid::sub] = 100;
                        patch[acid::detune] = -50;
                        auto settings = chipSettings(wave, 1, 1);
                        settings.values[chip::fade] = 100;
                        settings.values[chip::arp] = 5;
                        settings.values[chip::speed] = 1;
                        settings.values[chip::clock] = 1;
                        settings.values[chip::filter] = filter;
                        acid::Voice voice;
                        voice.prepare(rate, patch, settings);
                        voice.trigger({note, 127, 100, true, true});
                        bool stable = true;
                        for (int i = 0; i < 2000; ++i) {
                            const float x = voice.next();
                            stable = stable && std::isfinite(x) && std::abs(x) <= 2.f;
                        }
                        CHECK(stable);
                    }
    }
}

TEST_CASE("chip chord mode plays gated notes in turn and ends in silence") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = makeEngine(storage, 48000);
    engine.bass[0].toggle();
    engine.bass[0].pattern.loadStarter({});
    for (int r = 1; r < Poly::count; ++r) engine.bass[0].lane(r).loadStarter({});
    configureChip(engine, 0, 0, 6, 1);
    engine.play();
    engine.player.select(0);
    for (int note : {60, 67, 72, 79}) engine.player.post(note, 110, 0, 1);
    const int rate = 48000;
    const int slotFrames = chip::frameFrames(rate);
    const int total = 4 * slotFrames;
    std::vector<float> output(static_cast<size_t>(total), 0.f);
    for (int done = 0; done < total; done += 128) {
        const int count = std::min(128, total - done);
        float* plane[]{output.data() + done};
        engine.render(plane, 1, count);
    }
    auto crossings = [&](int slot) {
        int count = 0;
        const int begin = slot * slotFrames;
        const int end = begin + slotFrames;
        for (int i = begin + 50; i < end; ++i)
            count += output[size_t(i - 1)] <= 0.f && output[size_t(i)] > 0.f;
        return count;
    };
    const int c0 = crossings(0), c1 = crossings(1), c2 = crossings(2), c3 = crossings(3);
    CHECK(c0 < c1);
    CHECK(c1 < c2);
    CHECK(c2 < c3);
    CHECK(c0 >= 4);
    CHECK(c3 <= 20);

    // Add and remove notes while held, then release all: no hanging voice.
    engine.player.post(64, 100, 0, 1);
    auto added = renderFrames(engine, 2 * slotFrames, 97);
    bool finite = true;
    for (float x : added) finite = finite && std::isfinite(x);
    CHECK(finite);
    engine.player.post(64, 0, 0, 1);
    for (int note : {60, 67, 72, 79}) engine.player.post(note, 0, 0, 1);
    auto tail = renderFrames(engine, rate / 2, 113);
    bool ended = true;
    for (size_t i = size_t(rate / 4); i < tail.size(); ++i)
        if (tail[i] != 0.f) ended = false;
    CHECK(ended);

    engine.bass[0].lane(0).set(0, {});
    for (int note : {60, 64, 67}) engine.player.post(note, 100, 0, 1);
    (void)renderFrames(engine, slotFrames, 64);
    engine.bass[0].toggle();
    engine.player.release();
    (void)renderFrames(engine, 2 * slotFrames, 64);
    auto afterMode = renderFrames(engine, rate / 2, 101);
    bool modeSilent = true;
    for (float x : afterMode) modeSilent = modeSilent && x == 0.f;
    CHECK(modeSilent);

    // Panic/Stop, mute and note-off all reach exact silence.
    engine.bass[0].toggle();
    for (int note : {60, 64, 67}) engine.player.post(note, 100, 0, 1);
    (void)renderFrames(engine, slotFrames, 64);
    engine.stop();
    (void)renderFrames(engine, 2000, 128);
    auto stopped = renderFrames(engine, 512, 128);
    bool stoppedSilent = true;
    for (float x : stopped) stoppedSilent = stoppedSilent && x == 0.f;
    CHECK(stoppedSilent);
}

TEST_CASE("chip chord mode handles Poly to Mono, mute and note-off while held") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = makeEngine(storage, 48000);
    engine.bass[0].toggle();
    engine.bass[0].pattern.loadStarter({});
    for (int r = 1; r < Poly::count; ++r) engine.bass[0].lane(r).loadStarter({});
    configureChip(engine, 0, 0, 6, 1);
    engine.play();
    engine.player.select(0);
    engine.player.post(48, 110, 0, 1);
    engine.player.post(55, 110, 0, 1);
    const int slot = chip::frameFrames(48000);
    (void)renderFrames(engine, 2 * slot, 128);
    engine.mute(true);
    auto muted = renderFrames(engine, 2 * slot, 128);
    bool muteSilent = true;
    for (size_t i = 500; i < muted.size(); ++i)
        if (muted[i] != 0.f) muteSilent = false;
    CHECK(muteSilent);
    engine.mute(false);
    engine.player.post(48, 0, 0, 1);
    engine.player.post(55, 0, 0, 1);
    auto released = renderFrames(engine, 48000 / 2, 128);
    bool releasedSilent = true;
    for (size_t i = size_t(48000 / 4); i < released.size(); ++i)
        if (released[i] != 0.f) releasedSilent = false;
    CHECK(releasedSilent);
}

TEST_CASE("chip decay lock changes fade and step locks keep working") {
    auto baseStorage = std::make_unique<Engine>();
    auto lockedStorage = std::make_unique<Engine>();
    Engine& base = makeEngine(baseStorage, 48000);
    Engine& locked = makeEngine(lockedStorage, 48000);
    for (Engine* engine : {&base, &locked}) {
        engine->bass[0].pattern.loadStarter({});
        engine->bass[0].pattern.set(0, {60, 110, 100, true});
        configureChip(*engine, 0, 0, 0, 1, 0, 0, 100);
        engine->play();
    }
    auto step = locked.bass[0].pattern.get(0);
    step.lockC = 0;
    locked.bass[0].pattern.set(0, step);
    const auto manual = locked.bass[0].synth.read();
    const auto reference = renderFrames(base, 24000, 97);
    const auto altered = renderFrames(locked, 24000, 131);
    CHECK(reference != altered);
    CHECK(locked.bass[0].synth.read() == manual);
}

TEST_CASE("chip slide, ratchets and filter locks render with the chip source") {
    auto render = [](bool slide, int ratchets, int lockA, int lockD) {
        auto storage = std::make_unique<Engine>();
        auto& engine = *storage;
        engine.prepare(48000);
        engine.setGain(-12);
        for (int i = 1; i < 4; ++i) engine.tracks[i].muted.store(1);
        configureChip(engine, 0, 0, 0, 1, 0, lockA >= 0 || lockD >= 0 ? 1 : 0);
        engine.bass[0].chip.set(chip::filter, lockA >= 0 || lockD >= 0 ? 1 : 0);
        engine.bass[0].pattern.loadStarter({});
        Step first{48, 110, 50, true};
        Step second{60, 110, 50, true};
        second.ratchets = ratchets;
        if (slide) second.slide = true;
        if (lockA >= 0) second.lockA = lockA;
        if (lockD >= 0) second.lockD = lockD;
        engine.bass[0].pattern.set(0, first);
        engine.bass[0].pattern.set(2, second);
        engine.play();
        return renderFrames(engine, 24000, 113);
    };
    auto plain = render(false, 1, -1, -1);
    auto slid = render(true, 1, -1, -1);
    auto ratcheted = render(false, 4, -1, -1);
    auto filtered = render(false, 1, 100, 100);
    CHECK(plain != slid);
    CHECK(plain != ratcheted);
    CHECK(plain != filtered);
    bool finite = true;
    for (auto* list : {&plain, &slid, &ratcheted, &filtered})
        for (float x : *list) finite = finite && std::isfinite(x) && std::abs(x) <= 1.f;
    CHECK(finite);
}

TEST_CASE("chip chord arpeggio is block invariant and releases one to four notes") {
    auto renderChord = [](int notes, int block, std::vector<float>& out) {
        auto storage = std::make_unique<Engine>();
        Engine& engine = makeEngine(storage, 48000);
        engine.bass[0].toggle();
        engine.bass[0].pattern.loadStarter({});
        for (int r = 1; r < Poly::count; ++r) engine.bass[0].lane(r).loadStarter({});
        configureChip(engine, 0, 0, 6, 1);
        engine.play();
        engine.player.select(0);
        for (int i = 0; i < notes; ++i) engine.player.post(60 + i * 4, 105, 0, 1);
        const int frames = 4 * chip::frameFrames(48000);
        out.assign(static_cast<size_t>(frames), 0.f);
        int done = 0;
        while (done < frames) {
            const int count = std::min(block, frames - done);
            float* plane[]{out.data() + done};
            engine.render(plane, 1, count);
            done += count;
        }
        for (int i = 0; i < notes; ++i) engine.player.post(60 + i * 4, 0, 0, 1);
        auto tail = renderFrames(engine, 48000 / 2, 113);
        bool ended = true;
        for (size_t i = size_t(48000 / 4); i < tail.size(); ++i)
            if (tail[i] != 0.f) ended = false;
        return ended;
    };
    for (int notes = 1; notes <= 4; ++notes) {
        CAPTURE(notes);
        std::vector<float> fixed, uneven, large;
        CHECK(renderChord(notes, 128, fixed));
        CHECK(renderChord(notes, 97, uneven));
        CHECK(renderChord(notes, 1024, large));
        CHECK(fixed == uneven);
        CHECK(fixed == large);
        double energy = 0;
        for (float x : fixed) energy += double(x) * x;
        CHECK(energy > 0.01);
    }
}

TEST_CASE("chip pattern renders are block invariant with uneven blocks") {
    auto make = [](const std::vector<int>& blocks) {
        auto storage = std::make_unique<Engine>();
        Engine& engine = makeEngine(storage, 48000);
        engine.bass[0].pattern.loadStarter({});
        engine.bass[0].pattern.set(0, {48, 110, 70, true});
        engine.bass[0].pattern.set(3, {55, 96, 45, true, true});
        engine.bass[0].pattern.set(5, {60, 120, 100, true, false, true});
        configureChip(engine, 0, 2, 3, 3, 1, 1, 65);
        engine.play();
        std::vector<float> output(48000, 0.f);
        int done = 0;
        size_t index = 0;
        while (done < 48000) {
            const int count = std::min({blocks[index++ % blocks.size()], 512, 48000 - done});
            float* plane[]{output.data() + done};
            engine.render(plane, 1, count);
            done += count;
        }
        return output;
    };
    const auto fixed = make({512});
    const auto uneven = make({37, 511, 128, 1024, 97, 239, 64, 333});
    CHECK(fixed == uneven);
    bool finite = true;
    for (float x : fixed) finite = finite && std::isfinite(x) && std::abs(x) <= 1.f;
    CHECK(finite);
}

TEST_CASE("chip arpeggio leaves patterns and MIDI exports unchanged") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() /
        ("natterjack-chip-midi-" + std::to_string(std::random_device{}()));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{dir};

    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    auto project = Project::capture(engine);
    project.chips = {chip::Settings{}, chip::Settings{}};
    for (auto& track : project.tracks)
        for (auto& bank : track.banks)
            for (auto& lane : bank.lanes) lane = {};
    project.tracks[0].banks[0].lanes[0][0] = {48, 100, 80, true};
    project.tracks[0].banks[0].lanes[0][4] = {55, 96, 80, true};
    const auto offFile = dir / "off.mid", onFile = dir / "on.mid";
    midi::exportSequence(offFile, project, 1);
    auto withChip = project;
    withChip.chips[0].values = {1, 2, 0, 0, 0, 3, 1, 1};
    auto engine2Storage = std::make_unique<Engine>();
    Engine& engine2 = *engine2Storage;
    withChip.apply(engine2);
    engine2.play();
    (void)renderFrames(engine2, 24000, 127);
    CHECK(Project::capture(engine2).tracks[0].banks[0].lanes[0][0] == project.tracks[0].banks[0].lanes[0][0]);
    CHECK(Project::capture(engine2).tracks[0].banks[0].lanes[0][4] == project.tracks[0].banks[0].lanes[0][4]);
    midi::exportSequence(onFile, withChip, 1);
    auto bytesOf = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    CHECK(bytesOf(offFile) == bytesOf(onFile));
}

TEST_CASE("chip live keys, recording, external clock and offline tail") {
    // Recording still captures the base step; arpeggio notes are not recorded.
    auto storage = std::make_unique<Engine>();
    Engine& engine = makeEngine(storage, 48000);
    configureChip(engine, 0, 0, 1, 2);
    engine.bass[0].pattern.loadStarter({});
    engine.selectSlot(0, 0);
    NoteBank bank(engine);
    engine.player.select(0);
    REQUIRE(bank.begin(0, false, false));
    engine.play();
    engine.player.post(60, 100, 0, 1);
    (void)renderFrames(engine, 4000, 97);
    bank.poll();
    const auto take = bank.snapshot(0, 0);
    CHECK(take.lanes[0][0].enabled);
    CHECK(take.lanes[0][0].note == 60);
    CHECK(take.lanes[0][0].velocity == 100);
    bank.finish();
    engine.player.post(60, 0, 0, 1);

    // External clock runs the chip pattern and remains finite.
    auto extStorage = std::make_unique<Engine>();
    Engine& ext = makeEngine(extStorage, 48000);
    ext.bass[0].pattern.loadStarter({});
    ext.bass[0].pattern.set(0, {48, 110, 100, true});
    configureChip(ext, 0, 1, 2, 1, 1, 1, 80);
    ext.midiIn.arm(true);
    ext.midiIn.receive(0xfa);
    ext.midiIn.receive(0xf8);
    bool extFinite = true;
    double extEnergy = 0;
    for (int at = 0; at < 48000; at += 1000) {
        ext.midiIn.receive(0xf8);
        auto block = renderFrames(ext, 1000, 1000);
        for (float x : block) {
            extFinite = extFinite && std::isfinite(x) && std::abs(x) <= 1.f;
            extEnergy += double(x) * x;
        }
    }
    CHECK(extFinite);
    CHECK(extEnergy > 0.001);

    // Offline tail releases the chip voice to exact silence.
    auto tailStorage = std::make_unique<Engine>();
    Engine& tail = makeEngine(tailStorage, 48000);
    tail.effects.bypass.store(true);
    tail.bass[0].pattern.loadStarter({});
    tail.bass[0].pattern.set(0, {60, 110, 100, true});
    configureChip(tail, 0, 0, 0, 1, 0, 0, 80);
    tail.play();
    auto musical = renderFrames(tail, 6000, 101);
    double early = 0;
    for (float x : musical) early += double(x) * x;
    CHECK(early > 0.001);
    tail.ringOut();
    bool tailFinite = true;
    bool tailEnded = false;
    for (int block = 0; block < 200 && !tailEnded; ++block) {
        auto part = renderFrames(tail, 512, 512);
        bool allZero = true;
        for (float x : part) {
            tailFinite = tailFinite && std::isfinite(x) && std::abs(x) <= 1.f;
            allZero = allZero && x == 0.f;
        }
        if (block > 20 && allZero) tailEnded = true;
    }
    CHECK(tailFinite);
    CHECK(tailEnded);
}

TEST_CASE("chip controls are lock-free atomics and Session undo restores them") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    engine.bass[0].chip.set(chip::wave, 99);
    CHECK(engine.bass[0].chip.read().values[chip::wave] == 7);
    engine.bass[0].chip.set(chip::speed, -5);
    CHECK(engine.bass[0].chip.read().values[chip::speed] == 1);
    SessionHistory history;
    history.reset(engine);
    const auto initial = Session::read(engine);
    engine.bass[0].chip.set(chip::on, 1);
    engine.bass[0].chip.set(chip::arp, 3);
    engine.bass[1].chip.set(chip::volume, 1);
    engine.bass[1].chip.set(chip::fade, 77);
    history.record(engine);
    const auto edited = Session::read(engine);
    CHECK(edited.chips[0].values[chip::arp] == 3);
    CHECK(edited.chips[1].values[chip::fade] == 77);
    history.move(engine, false);
    CHECK(Session::read(engine) == initial);
    CHECK(engine.bass[0].chip.read().values[chip::on] == 0);
    history.move(engine, true);
    CHECK(Session::read(engine) == edited);
    CHECK(engine.bass[0].chip.read().values[chip::arp] == 3);
}

TEST_CASE("chip preset load resets the chip settings to defaults") {
    auto storage = std::make_unique<Engine>();
    Engine& engine = *storage;
    engine.prepare(48000);
    engine.bass[0].chip.set(chip::on, 1);
    engine.bass[0].chip.set(chip::wave, 5);
    engine.bass[0].chip.set(chip::arp, 4);
    engine.bass[1].chip.set(chip::on, 1);
    engine.bass[1].chip.set(chip::fade, 60);
    preset(engine, 0, 2);
    CHECK(engine.bass[0].chip.read() == chip::Settings{});
    CHECK(engine.bass[1].chip.read().values[chip::fade] == 60);
    preset(engine, 1, 7);
    CHECK(engine.bass[1].chip.read() == chip::Settings{});
}

namespace {
// Share of a window in which the signal stands still away from zero. The
// direct chip square holds its level between edges; the acid voice never does.
double heldShare(const std::vector<float>& samples, int begin, int frames) {
    int held = 0;
    for (int i = begin + 1; i < begin + frames; ++i)
        held += std::abs(samples[size_t(i)]) > 1e-3f
                && std::abs(samples[size_t(i)] - samples[size_t(i - 1)]) < 1e-5f;
    return double(held) / frames;
}

double windowRms(const std::vector<float>& samples, int begin, int frames) {
    double sum = 0;
    for (int i = begin; i < begin + frames; ++i) sum += double(samples[size_t(i)]) * samples[size_t(i)];
    return std::sqrt(sum / frames);
}

int risingEdges(const std::vector<float>& samples, int begin, int frames) {
    int count = 0;
    for (int i = begin + 1; i < begin + frames; ++i)
        count += samples[size_t(i - 1)] <= 0.f && samples[size_t(i)] > 0.f;
    return count;
}

// Three rows play a new chord on every step.
void chordPattern(Engine& engine, int gate) {
    for (int step = 0; step < 16; ++step)
        for (int row = 0; row < 3; ++row)
            engine.bass[0].lane(row).set(step, {60 + 7 * row, 110, gate, true});
}

Engine& makePoly(std::unique_ptr<Engine>& storage) {
    Engine& engine = makeEngine(storage, 48000);
    engine.bass[0].toggle();
    for (int row = 0; row < Poly::count; ++row) engine.bass[0].lane(row).loadStarter({});
    return engine;
}
constexpr int stepFrames = 6000; // one 1/16 at 120 BPM and 48 kHz
}

TEST_CASE("chip switches on and off at the next step of a full-gate pattern") {
    for (int gate : {60, 100}) {
        CAPTURE(gate);
        std::unique_ptr<Engine> storage;
        Engine& engine = makeEngine(storage, 48000);
        for (int step = 0; step < 16; ++step)
            engine.bass[0].pattern.set(step, {60, 100, gate, true});
        engine.play();
        (void)renderFrames(engine, stepFrames);
        CHECK(heldShare(renderFrames(engine, stepFrames), 600, 2400) < 0.1);
        configureChip(engine, 0, 0);
        CHECK(heldShare(renderFrames(engine, stepFrames), 600, 2400) > 0.7);
        engine.bass[0].chip.set(chip::on, 0);
        CHECK(heldShare(renderFrames(engine, stepFrames), 600, 2400) < 0.1);
    }
}

TEST_CASE("chip slide keeps its source until a note that is not slid into") {
    acid::Voice voice;
    const auto patch = cleanPatch();
    voice.prepare(48000, patch, chipSettings(0));
    voice.trigger({60, 100, 100, true, false, true});
    CHECK(voice.chipMode());
    voice.setChip({});
    voice.trigger({64, 100, 100, true});
    CHECK(voice.chipMode());
    voice.trigger({67, 100, 100, true});
    CHECK_FALSE(voice.chipMode());
}

TEST_CASE("chip stepped volume is audible from the first frame of a note") {
    for (int rate : {8000, 44100, 48000, 768000}) {
        CAPTURE(rate);
        acid::Voice voice;
        voice.prepare(rate, cleanPatch(), chipSettings(0, 0, 1));
        const int frame = chip::frameFrames(rate);
        voice.trigger({69, 127, 100, true});
        std::vector<float> samples(size_t(2 * frame));
        for (float& x : samples) x = voice.next();
        const double first = windowRms(samples, 0, frame), second = windowRms(samples, frame, frame);
        CHECK(first / second > 0.95);
        CHECK(first / second < 1.05);
    }
}

TEST_CASE("chip chord steps restart the fade with short and full gates") {
    for (int gate : {60, 100}) {
        CAPTURE(gate);
        std::unique_ptr<Engine> storage;
        Engine& engine = makePoly(storage);
        chordPattern(engine, gate);
        configureChip(engine, 0, 0, 6, 1, 0, 0, 100);
        engine.bass[0].synth.set(acid::decay, 60);
        engine.play();
        const auto samples = renderFrames(engine, 8 * stepFrames);
        const double first = windowRms(samples, stepFrames, 1500);
        CHECK(first > 0.001);
        for (int step = 2; step < 8; ++step) {
            CAPTURE(step);
            const double ratio = windowRms(samples, step * stepFrames, 1500) / first;
            CHECK(ratio > 0.9);
            CHECK(ratio < 1.1);
        }
    }
}

TEST_CASE("chip chord locks belong to the sounding note at every block size") {
    auto make = [](int block, bool locked) {
        std::unique_ptr<Engine> storage;
        Engine& engine = makePoly(storage);
        for (int row = 0; row < 3; ++row) {
            Step step{48 + 7 * row, 110, 70, true};
            if (locked && row) step.lockA = row == 1 ? 95 : 10;
            engine.bass[0].lane(row).set(0, step);
            engine.bass[0].lane(row).set(4, step);
        }
        configureChip(engine, 0, 0, 6, 1, 1, 1);
        engine.play();
        return renderFrames(engine, 6 * stepFrames, block);
    };
    const auto reference = make(32, true);
    for (int block : {97, 512, 2048}) {
        CAPTURE(block);
        CHECK(make(block, true) == reference);
    }
    CHECK(make(32, false) != reference);
}

TEST_CASE("chip chord mode gives the voices back when it is switched off") {
    // Switched off while nothing sounds: held keys play together again.
    std::unique_ptr<Engine> storage, freshStorage;
    Engine& engine = makePoly(storage);
    Engine& fresh = makePoly(freshStorage);
    configureChip(engine, 0, 0, 6);
    for (Engine* e : {&engine, &fresh}) {
        e->play();
        e->player.select(0);
        (void)renderFrames(*e, 4800);
    }
    for (Engine* e : {&engine, &fresh}) {
        e->bass[0].chip.apply({});
        for (int note : {48, 55, 64}) e->player.post(note, 100, 0, 1);
    }
    const auto played = renderFrames(engine, 9600), wanted = renderFrames(fresh, 9600);
    CHECK(played == wanted);
    CHECK(windowRms(wanted, 4800, 4800) > 0.001);

    // Switched off under a full-gate chord pattern: the next step is a chord.
    std::unique_ptr<Engine> patternStorage;
    Engine& pattern = makePoly(patternStorage);
    chordPattern(pattern, 100);
    configureChip(pattern, 0, 0, 6);
    pattern.play();
    (void)renderFrames(pattern, stepFrames);
    auto turns = renderFrames(pattern, stepFrames);
    CHECK(risingEdges(turns, 0, 960) < risingEdges(turns, 960, 960));
    CHECK(risingEdges(turns, 960, 960) < risingEdges(turns, 1920, 960));
    CHECK(heldShare(turns, 0, 960) > 0.7);
    pattern.bass[0].chip.set(chip::arp, 0);
    auto together = renderFrames(pattern, stepFrames);
    const double early = windowRms(together, 960, 960), late = windowRms(together, 2880, 960);
    CHECK(early / windowRms(turns, 960, 960) > 1.4); // three voices instead of one
    CHECK(late / windowRms(turns, 2880, 960) > 1.4);
}

TEST_CASE("chip chord notes never hang when their keys or scene go away") {
    {
        std::unique_ptr<Engine> storage;
        Engine& engine = makePoly(storage);
        configureChip(engine, 0, 0, 6);
        engine.play();
        engine.player.select(0);
        for (int note : {48, 55, 64}) engine.player.post(note, 100, 0, 1);
        // Stay inside one step: its empty rows would end a stray chord note.
        CHECK(windowRms(renderFrames(engine, stepFrames + 480), stepFrames, 480) > 0.001);
        engine.player.select(1); // the held keys belong to the other synth now
        (void)renderFrames(engine, 2400);
        bool silent = true;
        for (float x : renderFrames(engine, 2400)) silent = silent && x == 0.f;
        CHECK(silent);
    }
    {
        std::unique_ptr<Engine> storage;
        Engine& engine = makePoly(storage);
        for (int row = 0; row < 3; ++row) // slid, so no gate ends on its own
            engine.bass[0].lane(row).set(15, {48 + 7 * row, 110, 100, true, false, true});
        configureChip(engine, 0, 0, 6);
        Song song;
        song.enabled = true;
        song.length = 2;
        song.scenes[0].bars = 1;
        song.scenes[1].bars = 4;
        song.scenes[1].clips[0] = Scene::rest;
        engine.timeline.apply(song);
        engine.play();
        CHECK(windowRms(renderFrames(engine, 16 * stepFrames), 15 * stepFrames, stepFrames) > 0.001);
        (void)renderFrames(engine, 9600);
        bool silent = true;
        for (float x : renderFrames(engine, 9600)) silent = silent && x == 0.f;
        CHECK(silent);
    }
}
