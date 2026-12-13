#include "Rack.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb::fx {
Settings Controls::read() const noexcept {
    Settings result;
    result.sound = sound.read();
    result.division = division.load();
    result.bypass = bypass.load();
    for (int i = 0; i < count; ++i) {
        result.values[i] = values[i].load();
        for (int j = 0; j < Clock::steps; ++j)
            result.lanes[i][j] = lanes[i][j].load();
    }
    return result;
}

void Controls::apply(const Settings& settings) noexcept {
    sound.apply(settings.sound);
    division.store(settings.division);
    bypass.store(settings.bypass);
    for (int i = 0; i < count; ++i) {
        values[i].store(settings.values[i]);
        for (int j = 0; j < Clock::steps; ++j)
            lanes[i][j].store(settings.lanes[i][j]);
    }
}

void Rack::prepare(int sampleRate) noexcept {
    rate = std::clamp(sampleRate, 8000, 768000);
    processor.prepare(rate);
    speed = 1 - std::exp(-200.f / rate);
    lowCoeff = 1 - std::exp(-2 * std::numbers::pi_v<float> * 240 / rate);
    highCoeff = 1 - std::exp(-2 * std::numbers::pi_v<float> * 2700 / rate);
    constexpr float seconds[]{0.0297f, 0.0341f, 0.0393f, 0.0437f};
    for (int i = 0; i < 4; ++i) taps[i] = int(seconds[i] * rate + 0.5f);
    points.fill(manual);
}

void Rack::block(const Controls& controls, int bpm, bool echo, bool space) noexcept {
    processor.block(controls.sound.read());
    echoHeld = echo;
    spaceHeld = space;
    for (int i = 0; i < count; ++i) knobs[i] = controls.values[i].load();
    interval = float(double(rate) * 15 * std::clamp(controls.division.load(), 1, 4)
                     / std::clamp(bpm, Clock::minBpm, Clock::maxBpm));
    enabled = controls.bypass.load() ? 0.f : 1.f;
    update();
}

void Rack::update() noexcept {
    for (int i = 0; i < count; ++i) {
        const auto& r = ranges[i];
        const int x = std::clamp(points[i] == manual ? knobs[i] : points[i], r.low, r.high);
        target[i] = i >= bass && i <= treble ? std::pow(10.f, x / 20.f) - 1.f : x * 0.01f;
    }
    if (echoHeld) { target[delay] = 0.72f; target[feedback] = 0.68f; }
    if (spaceHeld) { target[reverb] = 0.8f; target[decay] = 0.8f; }
}

void Rack::edge(const Controls& controls, int step, bool first) noexcept {
    for (int i = 0; i < count; ++i) points[i] = controls.lanes[i][step].load();
    update();
    if (first) {
        processor.restart();
        current = target;
        wet = enabled;
        distance = interval;
        echoes.reset();
        room.reset();
        low = wide = {};
        damping = {};
    }
}

static float clean(float value) noexcept {
    return std::abs(value) < 1.e-20f ? 0.f : value;
}

Stereo Rack::process(Stereo mix) noexcept {
    auto smooth = [this](float& x, float goal) {
        const float delta = goal - x;
        x = std::abs(delta) < 1.e-5f ? goal : x + speed * delta;
    };
    for (int i = 0; i < count; ++i) smooth(current[i], target[i]);
    smooth(wet, enabled);
    // Retiming slews the read head. Keep enough precision even at long tap lengths.
    distance += std::clamp(interval - distance, -0.5f, 0.5f);
    const auto dry = mix;
    for (int side = 0; side < 2; ++side) {
        const float input = mix[side];
        low[side] = clean(low[side] + lowCoeff * (input - low[side]));
        wide[side] = clean(wide[side] + highCoeff * (input - wide[side]));
        const float eq = input + low[side] * current[bass] + (wide[side] - low[side]) * current[mid]
                               + (input - wide[side]) * current[treble];
        mix[side] = current[drive] == 0 ? eq : std::lerp(eq, std::tanh(eq * 5), current[drive]);
    }
    mix = processor.colour(mix);
    if (current[delay] > 0) {
        const int offset = int(distance);
        Stereo record{};
        for (int side = 0; side < 2; ++side) {
            const float echo = std::lerp(echoes.tap(side, offset), echoes.tap(side, offset + 1),
                                         distance - offset);
            record[1 - side] = clean(std::tanh(mix[side] + current[feedback] * echo));
            mix[side] += current[delay] * echo;
        }
        echoes.push(record);
    } else echoes.reset();

    if (current[reverb] > 0) {
        float sum = 0;
        for (int i = 0; i < 4; ++i) {
            damping[i] = clean(0.65f * room.tap(i, taps[i]) + 0.35f * damping[i]);
            sum += damping[i];
        }
        std::array<float, 4> record{};
        const float feedbackGain = 0.32f + 0.63f * current[decay];
        for (int i = 0; i < 4; ++i) {
            const float reflected = 0.5f * sum - damping[i];
            record[i] = clean(std::tanh(0.45f * mix[i % 2] + feedbackGain * reflected));
        }
        room.push(record);
        for (int side = 0; side < 2; ++side)
            mix[side] += current[reverb] * (damping[side] + damping[side + 2]);
    } else {
        room.reset();
        damping = {};
    }
    mix = processor.compress(mix);
    for (int side = 0; side < 2; ++side)
        mix[side] = std::lerp(dry[side], mix[side], wet);
    return mix;
}
}
