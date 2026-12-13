#include "Acid.h"
#include <numbers>

namespace fb::acid {
namespace {
double blep(double t, double dt) noexcept {
    if (t < dt) {
        const double x = t / dt - 1;
        return -x * x;
    }
    if (t > 1 - dt) {
        const double x = (t - 1) / dt + 1;
        return x * x;
    }
    return 0;
}
}

double Oscillator::next(double dt, double mix) noexcept {
    const double edge = blep(phase, dt);
    const double saw = 2 * phase - 1 - edge;
    const double pulse = (phase < 0.5 ? 1 : -1) + edge
                         - blep(phase < 0.5 ? phase + 0.5 : phase - 0.5, dt);
    advance(dt);
    return saw + (pulse - saw) * mix;
}

double LowPass::process(double input, double fc, double k) noexcept {
    const double g = std::tan(std::numbers::pi * std::clamp(fc, 0.00001, 0.42));
    const double band = (ic1 + g * (input - ic2)) / (1 + g * (g + k));
    const double low = ic2 + g * band;
    ic1 = 2 * band - ic1;
    ic2 = 2 * low - ic2;
    return low;
}

void Voice::prepare(int sampleRate, const Patch& patch) noexcept {
    rate = sampleRate;
    smooth = 1 - std::exp(-200 / rate);
    attack = 1 - std::exp(-1000 / rate);
    fall = 1 - std::exp(-1000 / (3 * rate));
    reset(patch);
}

void Voice::reset(const Patch& patch) noexcept {
    osc = {};
    filter = {};
    params = target = patch;
    lastIncrement = noteDelta = amp = env = velocity = emphasis = 0;
    note = destination = 36;
    glide = 0;
    release();
}

void Voice::trigger(Step step) noexcept {
    if (!step.enabled) {
        release();
        return;
    }
    destination = step.note;
    if (tie) {
        glide = std::max(1, int(std::round(params[slideTime] * rate * 0.001)));
        noteDelta = (destination - note) / glide;
    } else {
        glide = 0;
        note = destination;
        env = 1;
    }
    gated = true;
    tie = step.slide;
    accented = step.accent;
    velocity = step.velocity / 127.0;
}

float Voice::next() noexcept {
    if (!gated && amp == 0) {
        params = target;
        osc.advance(lastIncrement);
        return 0;
    }
    for (int i = 0; i < count; ++i) {
        const double difference = target[i] - params[i];
        params[i] = std::abs(difference) < 1e-10 ? target[i] : params[i] + smooth * difference;
    }
    if (glide > 0)
        note = --glide == 0 ? destination : note + noteDelta;
    emphasis += attack * ((accented ? params[accent] * 0.01 : 0) - emphasis);
    if (emphasis < 1e-10)
        emphasis = 0;
    // Reserve 35% of full scale for accent while retaining linear velocity response.
    const double goal = gated ? velocity * (0.65 + 0.35 * emphasis) : 0;
    amp += (gated ? attack : fall) * (goal - amp);
    if (env > 1e-10)
        env *= std::exp(-1000 / (rate * params[decay]));
    else
        env = 0;
    if (!gated && amp < 1e-6) {
        amp = env = emphasis = 0;
        filter = {};
        osc.advance(lastIncrement);
        return 0;
    }
    const double hz = 440 * std::exp2((note + params[tune] * 0.01 - 69) / 12);
    lastIncrement = std::min(0.45, hz / rate);
    const double sample = osc.next(lastIncrement, params[square]);
    const double input = std::tanh(sample * (1 + 0.06 * params[drive]));
    const double fc = params[cutoff] * std::exp2(0.05 * params[depth] * env + emphasis);
    const double filtered = filter.process(input, fc / rate, 1.8 - params[resonance] * 0.0168);
    return float(std::tanh(filtered * 1.4) * amp * params[level] * 0.01);
}
}
