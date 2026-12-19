#include "Acid.h"
#include <numbers>

namespace fb::acid {
namespace {
// Fixed trim so the default chip square through the direct path has about the
// same RMS as the default acid voice at the same Level.
constexpr double chipTrim = 0.80;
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

double Oscillator::next(double dt, double mix, double duty) noexcept {
    const double edge = blep(phase, dt);
    const double saw = 2 * phase - 1 - edge;
    const double pulse = (phase < duty ? 1 : -1) + edge
                         - blep(phase < duty ? phase + (1 - duty) : phase - duty, dt)
                         + (1 - 2 * duty);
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

void Voice::prepare(int sampleRate, const Patch& patch, const chip::Settings& chipPatch) noexcept {
    rate = sampleRate;
    smooth = 1 - std::exp(-200 / rate);
    attack = 1 - std::exp(-1000 / rate);
    fall = 1 - std::exp(-1000 / (3 * rate));
    reset(patch, chipPatch);
}

void Voice::reset(const Patch& patch, const chip::Settings& chipPatch) noexcept {
    osc = second = {};
    chipOsc.reset();
    targetChip = chipPatch;
    chipActive = false;
    chipHz = lastChipIncrement = 0;
    lastChipWave = 0;
    noteAge = 0;
    volumeFrame = -1;
    heldVolume = 1;
    subPhase = lfoPhase = secondIncrement = 0;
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
    // The source changes on the first note that is not slid into, also when
    // full gates never let the voice close between steps.
    const bool chipOn = targetChip.values[chip::on] != 0;
    if (!gated || (!tie && chipActive != chipOn)) {
        chipActive = chipOn;
        if (chipActive) {
            chipOsc.reset();
            chipHz = lastChipIncrement = 0;
            lastChipWave = 0;
        }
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
    noteAge = 0;
    volumeFrame = -1;
}

void Voice::chordChange(Step step) noexcept {
    if (!step.enabled) {
        release();
        return;
    }
    destination = step.note;
    note = step.note;
    glide = 0;
    noteDelta = 0;
    velocity = step.velocity / 127.0;
    accented = step.accent;
    tie = false;
    gated = true;
}

void Voice::idle() noexcept {
    osc.advance(lastIncrement);
    second.advance(secondIncrement);
    subPhase += 0.5 * lastIncrement;
    if (subPhase >= 1) subPhase -= 1;
    if (chipActive && lastChipIncrement > 0)
        chipOsc.coast(lastChipWave, lastChipIncrement);
}

double Voice::arpOffset() const noexcept {
    const int mode = targetChip.values[chip::arp];
    if (mode <= 0 || mode >= 6) return 0;
    static constexpr int octave[]{0, 12};
    static constexpr int minor[]{0, 3, 7};
    static constexpr int major[]{0, 4, 7};
    static constexpr int fourth[]{0, 5, 12};
    static constexpr int seventh[]{0, 4, 7, 10};
    const int* notes = mode == 1 ? octave : mode == 2 ? minor : mode == 3 ? major
                    : mode == 4 ? fourth : seventh;
    const int count = mode == 1 ? 2 : mode == 5 ? 4 : 3;
    const int speed = std::clamp(targetChip.values[chip::speed], 1, 6);
    const std::int64_t span = std::int64_t(speed) * chip::frameFrames(int(rate));
    const std::int64_t slot = noteAge / std::max<std::int64_t>(1, span);
    return notes[int(slot % count)];
}

float Voice::nextChip() noexcept {
    const int wave = std::clamp(targetChip.values[chip::wave], 0, 7);
    const int clock = targetChip.values[chip::clock] != 0 ? 1 : 0;
    const double offset = arpOffset();
    const double wanted = 440.0 * std::exp2((note + params[tune] * 0.01 + offset - 69) / 12.0);
    const double safeWanted = std::clamp(wanted, 1.0, 100000.0);
    double actual = safeWanted, stepRate = 0.0;
    if (wave <= 2) {
        if (clock == 0) {
            const double n = std::clamp(std::round(125000.0 / safeWanted), 1.0, 4095.0);
            actual = 125000.0 / n;
        } else {
            const double coarse = std::round(31960.0 / safeWanted);
            if (coarse <= 256.0) {
                const double n = std::clamp(coarse, 1.0, 256.0);
                actual = 31960.0 / n;
            } else {
                const double n = std::clamp(std::round(7850.0 / safeWanted), 1.0, 256.0);
                actual = 7850.0 / n;
            }
        }
        stepRate = actual;
    } else if (wave <= 4) {
        const double length = wave == 3 ? 15.0 : 31.0;
        const double base = clock ? 63920.0 : 1789773.0;
        const double n = std::max(1.0, std::round(base / (length * safeWanted)));
        stepRate = base / n;
        actual = stepRate / length;
    } else if (wave == 5) {
        const double base = clock ? 63920.0 : 1789773.0;
        const double n = std::max(1.0, std::round(base / (16.0 * safeWanted)));
        stepRate = base / n;
        actual = stepRate / 16.0;
    } else if (wave == 6) {
        const double n = std::max(1.0, std::round(7812.5 / safeWanted));
        stepRate = 7812.5 / n;
        actual = stepRate;
    } else {
        const double n = std::max(1.0, std::round(7812.5 / (2.0 * safeWanted)));
        stepRate = 7812.5 / n;
        actual = stepRate * 0.5;
    }
    chipHz = actual;
    lastChipWave = wave;
    lastChipIncrement = stepRate / rate;
    const double raw = chipOsc.next(wave, lastChipIncrement);
    const double fadeAmount = std::clamp(targetChip.values[chip::fade], 0, 100) * 0.01;
    const double fade = std::clamp(1.0 - fadeAmount * (1.0 - env), 0.0, 1.0);
    const double desired = amp * fade;
    double gain = desired;
    if (targetChip.values[chip::volume] != 0) {
        const int frames = chip::frameFrames(int(rate));
        const std::int64_t frame = std::max<std::int64_t>(0, noteAge) / frames;
        if (frame != volumeFrame) {
            volumeFrame = frame;
            // While gated, snap the level the note is heading for. Sampling the
            // 1 ms attack here would keep the whole first frame nearly silent.
            const double aim = gated
                ? velocity * (0.65 + 0.35 * (accented ? params[accent] * 0.01 : 0)) : amp;
            heldVolume = chip::snapVolume(aim * fade);
        }
        gain = heldVolume;
    }
    ++noteAge;
    const double scaled = raw * chipTrim * gain * params[level] * 0.01;
    if (targetChip.values[chip::filter] == 0)
        return float(scaled);
    const double input = std::tanh(raw * chipTrim * (1 + 0.06 * params[drive]));
    const double lfo = params[lfoDepth] > 0
        ? 0.02 * params[lfoDepth] * std::sin(2 * std::numbers::pi * lfoPhase) : 0;
    const double fc = params[cutoff] * std::exp2(0.05 * params[depth] * env + emphasis + lfo);
    const double filtered = filter.process(input, fc / rate, 1.8 - params[resonance] * 0.0168);
    return float(std::tanh(filtered * 1.4) * gain * params[level] * 0.01);
}

float Voice::next() noexcept {
    lfoPhase += params[lfoRate] / (10 * rate);
    if (lfoPhase >= 1) lfoPhase -= 1;
    if (!gated && amp == 0) {
        params = target;
        idle();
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
        noteAge = 0;
        volumeFrame = -1;
        heldVolume = 1;
        chipOsc.clearPending();
        idle();
        return 0;
    }
    if (chipActive)
        return nextChip();
    const double hz = 440 * std::exp2((note + params[tune] * 0.01 - 69) / 12);
    lastIncrement = std::min(0.45, hz / rate);
    double sample = osc.next(lastIncrement, params[square], params[width] * 0.01);
    secondIncrement = std::min(0.45, lastIncrement * std::exp2(params[detune] / 1200));
    const double extra = second.next(secondIncrement, 0);
    const double blend = params[layer] * 0.005;
    sample += blend * (extra - sample);
    if (params[sub] > 0) {
        const double sine = std::sin(2 * std::numbers::pi * subPhase);
        sample += params[sub] * 0.006 * (sine - sample);
    }
    subPhase += 0.5 * lastIncrement;
    if (subPhase >= 1) subPhase -= 1;
    const double input = std::tanh(sample * (1 + 0.06 * params[drive]));
    const double lfo = params[lfoDepth] > 0
        ? 0.02 * params[lfoDepth] * std::sin(2 * std::numbers::pi * lfoPhase) : 0;
    const double fc = params[cutoff] * std::exp2(0.05 * params[depth] * env + emphasis + lfo);
    const double filtered = filter.process(input, fc / rate, 1.8 - params[resonance] * 0.0168);
    return float(std::tanh(filtered * 1.4) * amp * params[level] * 0.01);
}
}
