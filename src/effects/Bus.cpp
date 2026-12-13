#include "Bus.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb::fx::bus {
namespace {
float amp(float db) noexcept { return std::exp2(db / 6.020599913f); }
float clean(float value) noexcept { return std::abs(value) < 1.e-20f ? 0.f : value; }

float curve(float input, float mode) noexcept {
    const float clip = std::clamp(input, -1.f, 1.f);
    if (mode <= 1) return std::lerp(std::tanh(input), clip, mode);
    // Triangle reflection with unity small-signal slope.
    const float fold = 1.f - std::abs(std::remainder(input - 1.f, 4.f));
    return std::lerp(clip, fold, mode - 1);
}
}

void Controls::set(Param p, int value) noexcept {
    if (unsigned(p) < count)
        values[p].store(std::clamp(value, specs[p].low, specs[p].high), std::memory_order_relaxed);
}

void Controls::apply(const Patch& p) noexcept {
    for (int i = 0; i < count; ++i) set(Param(i), p[i]);
}

Patch Controls::read() const noexcept {
    Patch p;
    for (int i = 0; i < count; ++i) p[i] = values[i].load(std::memory_order_relaxed);
    return p;
}

void Processor::prepare(int sampleRate) noexcept {
    hz = float(std::clamp(sampleRate, 8000, 768000));
    smoothing = 1 - std::exp(-200.f / hz);
    block(defaults);
    restart();
}

void Processor::block(const Patch& p) noexcept {
    for (int i = 0; i < count; ++i)
        target[i] = float(std::clamp(p[i], specs[i].low, specs[i].high));
    target[gain] = amp(target[gain]);
    const float cutoff = std::min(hz * 0.43f, 450.f * std::exp2(target[tone] * 0.05f));
    target[tone] = 1 - std::exp(-2 * std::numbers::pi_v<float> * cutoff / hz);
    for (auto k : {dirt, depth, chorus, mix}) target[k] *= 0.01f;
    target[rate] /= 10 * hz;
    target[ratio] = 1 - 1 / target[ratio];
    target[makeup] = amp(target[makeup]);
    for (auto k : {attack, release})
        target[k] = -std::expm1(-1000.f / (target[k] * hz));
}

void Processor::restart() noexcept {
    current = target;
    valid = write = 0;
    low = previous = {};
    phase = gainDb = 0;
}

Stereo Processor::colour(Stereo in) noexcept {
    for (int i = 0; i < count; ++i) {
        const auto d = target[i] - current[i];
        const float next = current[i] + smoothing * d;
        current[i] = std::abs(d) < 1.e-9f || next == current[i] ? target[i] : next;
    }
    if (current[dirt] > 0) {
        for (int side = 0; side < 2; ++side) {
            const float x = in[side] * current[gain];
            const float middle = (previous[side] + x) * 0.5f;
            previous[side] = x;
            const float shaped = (curve(middle, current[shape]) + curve(x, current[shape])) * 0.5f;
            low[side] = clean(low[side] + current[tone] * (shaped - low[side]));
            in[side] = std::lerp(in[side], low[side], current[dirt]);
        }
    } else low = previous = {};

    if (current[chorus] > 0) {
        const double theta = 2 * std::numbers::pi * phase;
        const float motion = current[depth] * 0.007f * float(std::sin(theta));
        const auto dry = in;
        for (int side = 0; side < 2; ++side) {
            const float offset = hz * (0.012f + (side ? -motion : motion));
            const int a = int(offset);
            auto tap = [&](int n) {
                return n > valid ? 0.f : line[(write + size - n) % size][side];
            };
            const float delayed = std::lerp(tap(a), tap(a + 1), offset - a);
            in[side] = std::lerp(in[side], delayed, 0.5f * current[chorus]);
        }
        line[write] = dry;
        write = (write + 1) % size;
        valid = std::min(valid + 1, size);
        phase += current[rate];
        if (phase >= 1) phase -= 1;
    } else valid = 0;
    return in;
}

Stereo Processor::compress(Stereo in) noexcept {
    if (current[mix] == 0) {
        gainDb = 0;
        return in;
    }
    const float peak = std::max(std::abs(in[0]), std::abs(in[1]));
    const float over = 20 * std::log10(std::max(peak, 1.e-9f)) - current[threshold];
    const float knee = over < -3 ? 0 : over > 3 ? over : (over + 3) * (over + 3) / 12;
    const float wanted = knee * current[ratio];
    gainDb = clean(gainDb + current[wanted > gainDb ? attack : release] * (wanted - gainDb));
    const float factor = std::lerp(1.f, amp(-gainDb) * current[makeup], current[mix]);
    return {in[0] * factor, in[1] * factor};
}
}
