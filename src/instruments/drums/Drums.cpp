#include "Drums.h"
#include <cmath>
#include <numbers>

namespace fb::drums {
namespace {
constexpr Sound roundSounds[] {
    {"Kick", 51, 640, 94}, {"Snare", 180, 310, 80}, {"Clap", 820, 310, 75},
    {"Closed hat", 4100, 89, 49}, {"Open hat", 4100, 540, 46},
    {"Low tom", 107, 520, 80}, {"Mid tom", 149, 430, 80}, {"High tom", 199, 390, 80},
    {"Rim", 510, 90, 68}, {"Cowbell", 540, 380, 56}, {"Cymbal", 2900, 1200, 46},
    {"Claves", 2350, 120, 55}, {"Maracas", 3450, 138, 54}
};
constexpr Sound punchSounds[] {
    {"Kick", 58, 445, 92}, {"Snare", 217, 285, 84}, {"Clap", 990, 275, 73},
    {"Closed hat", 5600, 75, 58}, {"Open hat", 5100, 460, 55},
    {"Low tom", 125, 460, 76}, {"Mid tom", 167, 395, 76}, {"High tom", 224, 355, 76},
    {"Rim", 680, 112, 65}, {"Ride", 1650, 970, 48}, {"Crash", 3100, 1360, 54}
};
constexpr double tau = std::numbers::pi * 2;
constexpr int pcmRate = 48000;
double noise(std::uint32_t& seed) noexcept {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return double(seed) / 2147483648.0 - 1;
}
double partials(double p) noexcept {
    return 0.4 * std::sin(p) + 0.32 * std::sin(1.379 * p)
           + 0.18 * std::sin(1.831 * p) + 0.1 * std::sin(2.313 * p);
}

// Original short PCM recordings generated once on the constructing thread.
std::vector<float> makeMetal(int row, double hz) {
    std::vector<float> data(pcmRate * 2);
    std::uint32_t seed = 1234 + row;
    double previous = 0;
    for (size_t i = 0; i < data.size(); ++i) {
        const double n = noise(seed);
        const double p = tau * hz * double(i) / pcmRate;
        const double bell = partials(p + 0.4 * std::sin(0.23 * p));
        const double mix = row == metal ? 0.76 : row == cymbal ? 0.26 : 0.43;
        data[i] = float(mix * bell + (1 - mix) * (n - previous) * 0.64);
        previous = n;
    }
    return data;
}
}

void Lane::setTone(Tone t) noexcept {
    pitch.store(std::clamp(t.pitch, -12, 12));
    decay.store(std::clamp(t.decay, 20, 200));
    level.store(std::clamp(t.level, 0, 100));
    trim.store(std::clamp(t.trim, 0, 90));
    reverse.store(t.reverse);
}

Tone Lane::tone() const noexcept {
    return {pitch.load(), decay.load(), level.load(), trim.load(), reverse.load() != 0};
}

const Sound& Machine::sound(int i) const noexcept {
    static constexpr Sound unused{"Unused", 0, 0, 0};
    if (i < 0 || i >= size())
        return unused;
    return kit == Kit::round ? roundSounds[i] : punchSounds[i];
}

bool Machine::sampled(int i) const noexcept {
    return kit == Kit::punch && (i == closed || i == open || i == metal || i == cymbal);
}

Machine::Machine(Kit type) : kit(type) {
    constexpr unsigned roundMask[rows] = {0x1111, 0x1010, 0, 0x2222, 0, 0x4000, 0, 0, 0x0080};
    constexpr unsigned punchMask[rows] = {0x0400, 0, 0x1010, 0x4040, 0x0404, 0, 0, 0, 0, 0x0100};
    for (int i = size(); i < rows; ++i)
        lanes[i].pattern.loadStarter({});
    for (int i = 0; i < size(); ++i) {
        const unsigned mask = kit == Kit::round ? roundMask[i] : punchMask[i];
        Pattern::Steps initial{};
        for (int s = 0; s < Clock::steps; ++s)
            initial[s] = {36, (s % 4 == 0 ? 114 : 94), 60, (mask & (1u << s)) != 0,
                          i == kick && s == 0, false};
        lanes[i].pattern.loadStarter(initial);
        lanes[i].setTone({0, 100, sound(i).level});
        if (sampled(i))
            samples[i] = makeMetal(i, sound(i).pitch);
    }
}

void Machine::block() noexcept {
    if (!inbox.receive()) return;
    for (int i = 0; i < size(); ++i) {
        const auto& s = inbox.read()[i];
        if (voices[i].left && (voices[i].id != s.id || s.missing())) choke(i);
    }
}

void Machine::prepare(int sampleRate) noexcept {
    rate = std::clamp(sampleRate, 8000, 768000);
    fadeLength = rate / 1000;
    reset();
}

void Machine::choke(int row) noexcept {
    auto& v = voices[row];
    const float last = (v.left > 0 || v.fade > 0) ? v.previous : 0.f;
    v = {};
    v.tail = last;
    v.fade = fadeLength;
}

void Machine::hit(int row, Step step) noexcept {
    choke(row);
    auto& v = voices[row];
    auto t = lanes[row].tone();
    if (step.lockA >= 0) t.pitch = (step.lockA * 24 + 50) / 100 - 12;
    if (step.lockB >= 0) t.decay = 20 + (step.lockB * 180 + 50) / 100;
    if (step.lockC >= 0) t.level = step.lockC;
    const auto& spec = sound(row);
    const double pitch = std::exp2(t.pitch / 12.0);
    v.left = std::max(1, int(rate * 0.001 * spec.decay * (t.decay * 0.01)));
    v.fall = std::exp(std::log(0.001) / v.left);
    v.envelope = (step.velocity / 127.0) * t.level * 0.01 * (step.accent ? 1.25 : 1);
    const auto& s = inbox.read()[row];
    if (s.assigned()) {
        v.id = s.id;
        v.reader.start(s, t, rate);
        v.left = v.reader.length;
        v.fall = 1;
        return;
    }
    v.seed = 3187 + row * 173 + (kit == Kit::punch ? 313 : 0);
    v.increment = tau * std::min(0.2, spec.pitch * pitch / rate);
    v.sweep = row == kick ? (kit == Kit::round ? 2.4 : 3.8)
                          : row >= lowTom && row <= highTom ? 0.43 : 0;
    v.sweepFall = std::exp(-1.0 / (rate * (kit == Kit::round ? 0.018 : 0.009)));
    if (sampled(row)) {
        const double end = double(samples[row].size() - 1);
        v.cursor = end * (t.reverse ? 1 - t.trim * 0.01 : t.trim * 0.01);
        v.speed = pitch * pcmRate / rate * (t.reverse ? -1 : 1);
    }
}

void Machine::trigger(int step, int slot, unsigned seed, std::uint64_t edge) noexcept {
    for (int i = 0; i < size(); ++i)
        group[i] = lanes[i].pattern.get(step, slot).decide(seed, edge, kit == Kit::round ? 2 : 3, i);
    repeat(0);
}

void Machine::repeat(int slice) noexcept {
    unsigned mask = 0;
    for (int i = 0; i < size(); ++i)
        if (group[i].fires(slice)) mask |= 1u << i;
    playHits(group, mask);
}

void Machine::playHits(const std::array<Step, rows>& steps, unsigned mask) noexcept {
    for (int i = 0; i < size(); ++i) {
        const auto& data = steps[i];
        if (!(mask & (1u << i)) || (i == open && (mask & (1u << closed))))
            continue;
        if (i == closed || i == open)
            choke(i == closed ? open : closed);
        hit(i, data);
    }
}

double Machine::synth(int row, Voice& v) noexcept {
    if (v.id) return v.reader.next(*inbox.read()[row].audio);
    if (sampled(row)) {
        const auto& data = samples[row];
        if (v.cursor < 0 || v.cursor > double(data.size() - 1)) {
            v.left = 1;
            return 0;
        }
        const auto index = size_t(v.cursor);
        const double x = std::lerp(data[index], data[std::min(index + 1, data.size() - 1)],
                                   v.cursor - double(index));
        // Release over the final millisecond in either playback direction.
        const double distance = v.speed < 0 ? v.cursor : double(data.size() - 1) - v.cursor;
        const double fade = std::min(1.0, distance / (std::abs(v.speed) * fadeLength));
        v.cursor += v.speed;
        return x * fade;
    }
    const double n = noise(v.seed);
    const double high = (n - v.noiseState) * 0.5;
    v.noiseState = float(n);
    const double p = v.phase;
    v.phase += v.increment * (1 + v.sweep);
    v.sweep = v.sweep < 1e-20 ? 0 : v.sweep * v.sweepFall;
    const bool hard = kit == Kit::punch;
    switch (row) {
        case kick:
            return hard ? std::tanh(1.7 * std::sin(p) + 0.15 * high * v.sweep) : std::sin(p);
        case snare:
            return (hard ? 0.4 : 0.55) * std::sin(p) + (hard ? 0.8 : 0.57) * high;
        case clap: {
            const double ms = 1000.0 * v.age / rate;
            const double pulse = ms < 36 ? 1.5 * (1 - std::fmod(ms, 12) / 12) : 0.8;
            return pulse * (0.72 * high + 0.28 * std::sin(p) * n);
        }
        case closed: case open: case cymbal: return 0.54 * partials(p) + 0.66 * high;
        case rim: return 0.55 * std::sin(p) + 0.45 * std::sin(2.71 * p);
        case metal: return std::tanh(1.8 * (std::sin(p) + std::sin(1.48 * p)));
        case claves: return std::sin(p);
        case maracas: return high * (0.7 + 0.3 * std::sin(p));
        default: return 0.92 * std::sin(p) + 0.08 * n;
    }
}

float Machine::next() noexcept {
    float sum = 0;
    for (int i = 0; i < size(); ++i) {
        auto& v = voices[i];
        if (v.left == 0 && v.fade == 0)
            continue;
        float x = 0;
        if (v.left > 0) {
            x = float(synth(i, v) * v.envelope);
            v.envelope *= v.fall;
            ++v.age;
            --v.left;
        }
        if (v.fade > 0)
            x = std::lerp(x, v.tail, float(--v.fade) / fadeLength);
        v.previous = x;
        sum += x;
    }
    return sum;
}

// Two original banks of baked percussion. Synthesis never runs in the callback.
Samples factory(int style) {
    Samples result;
    const bool glass = style != 0;
    for (int r = 0; r < rows; ++r) {
        const auto& sound = roundSounds[r];
        const double seconds = std::max(0.09, sound.decay * (glass ? 0.0014 : 0.00094));
        std::vector<float> pcm(size_t(seconds * pcmRate));
        std::uint32_t seed = 46371 + 79 * r + glass;
        double previous = 0, low = 0;
        const double hz = sound.pitch * (glass ? 1.21 : 0.89);
        for (size_t i = 0; i < pcm.size(); ++i) {
            const double t = double(i) / pcmRate, n = noise(seed);
            low += 0.29 * (n - low);
            const double air = 0.62 * (n - previous);
            previous = n;
            const double bend = r == kick ? 0.065 : 0.008;
            const double phase = tau * hz * (t + bend * (1 - std::exp(-t * 52)));
            const double body = std::sin(phase + (glass ? 1.5 : 0.4) * std::sin(phase * 2.71) * std::exp(-t * 24));
            double x = body + n * 0.25 * std::exp(-t * 600);
            if (r == snare) x = 0.51 * body * std::exp(-t * 36) + (glass ? air : low * 1.9);
            else if (r == clap) x = (n - low) * (t < 0.04 ? 1.4 * std::exp(-std::fmod(t, 0.011) * 195) : 0.54);
            else if (r == open || r == closed || r == cymbal || r == maracas)
                x = (glass ? 0.47 : 0.18) * partials(phase) + air * (0.66 + 0.27 * std::sin(814 * t));
            else if (r == metal || r == rim || r == claves)
                x = body * 0.51 + 0.47 * std::sin(1.63 * phase);
            const double env = std::exp(-6.8 * t / seconds);
            pcm[i] = float(0.93 * std::tanh(x * env * (glass ? 1.25 : 2.15)));
        }
        result[r] = Sample::create(std::string(glass ? "Prism " : "Ember ") + sound.name + ".wav", pcmRate, std::move(pcm));
    }
    return result;
}
}
