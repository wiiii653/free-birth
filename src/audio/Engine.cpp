#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb {
Engine::Engine() {
    setGain(defaultGain);
    auto& lead = bass[1];
    lead.synth.set(acid::square, 1);
    lead.synth.set(acid::cutoff, 750);
    lead.synth.set(acid::decay, 96);
    lead.synth.set(acid::level, 52);
    Pattern::Steps notes{};
    notes[1] = {55, 96, 46, true};
    notes[3] = {58, 99, 50, true, true, true};
    notes[4] = {60, 110, 42, true};
    notes[6] = {55, 94, 38, true};
    notes[10] = {51, 102, 65, true};
    notes[11] = {55, 94, 50, true, false, true};
    notes[12] = {58, 98, 36, true};
    notes[14] = {53, 105, 50, true, true};
    lead.pattern.loadStarter(notes);
}

void Engine::resetTracks() noexcept {
    cursor.fill(-1);
    for (size_t i = 0; i < tracks.size(); ++i) {
        tracks[i].position.store(0);
        gains[i] = tracks[i].muted.load() ? 0.f : 1.f;
    }
    for (size_t i = 0; i < voices.size(); ++i) {
        voices[i].reset(bass[i].synth.read());
        kits[i].reset();
    }
    active = {};
}

void Engine::advanceTracks() noexcept {
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (++cursor[i] >= tracks[i].steps())
            cursor[i] = 0;
        tracks[i].position.store(cursor[i]);
    }
    for (size_t i = 0; i < voices.size(); ++i) {
        active[i] = bass[i].pattern.get(cursor[i]);
        voices[i].trigger(active[i]);
        kits[i].trigger(cursor[i + 2]);
    }
}

void Engine::stop() noexcept {
    // Writers only. Invalidate the previous run even if Play follows immediately.
    auto old = command.load();
    while (!command.compare_exchange_weak(old, (old + 2u) & ~1u)) {}
}

void Engine::setTempo(int bpm) noexcept {
    tempo.store(std::clamp(bpm, Clock::minBpm, Clock::maxBpm));
}

void Engine::setGain(int db) noexcept {
    level.store(std::pow(10.f, std::clamp(db, minGain, maxGain) / 20.f));
}

void Engine::prepare(int sampleRate) noexcept {
    stop();
    rate = std::clamp(sampleRate, 8000, 768000);
    clock.prepare(rate);
    for (size_t i = 0; i < voices.size(); ++i) {
        voices[i].prepare(rate, bass[i].synth.read());
        kits[i].prepare(rate);
    }
    resetTracks();
    lastSample = restartTail = 0;
    tailFrames = 0;
    phase = 0;
    increment = 440.0 / rate;
    rampLength = (rate + 100) / 200;
    remaining = 0;
    amplitude = target = delta = 0;
    currentStep.store(0);
    heldPeak.store(0);
}

void Engine::render(float* const* outputs, int channels, int frames) noexcept {
    const auto request = command.load();
    const bool running = (request & 1u) != 0;
    if (generation != (request >> 1)) {
        generation = request >> 1;
        clock.stop();
    }
    std::array<float, 4> targets{};
    for (size_t i = 0; i < tracks.size(); ++i)
        targets[i] = tracks[i].muted.load() ? 0.f : 1.f;
    const float monitorMix = float(testTone.load());
    if (running && clock.frame() == 0) {
        resetTracks();
        restartTail = lastSample;
        tailFrames = lastSample == 0 ? 0 : rampLength;
        blend = monitorMix;
        phase = 0;
    }
    if (running)
        clock.play();
    for (size_t i = 0; i < voices.size(); ++i)
        voices[i].setPatch(bass[i].synth.read());
    clock.setTempo(tempo.load());
    const float next = running && !muted.load() ? level.load() : 0.f;
    if (next != target) {
        target = next;
        remaining = rampLength;
        delta = (target - amplitude) / rampLength;
    }

    float peakValue = 0;
    for (int i = 0; i < frames; ++i) {
        if (clock.tick())
            advanceTracks();
        for (size_t j = 0; j < voices.size(); ++j) {
            auto& step = active[j];
            if (running && step.enabled && !step.slide && clock.pastGate(step.gate)) {
                voices[j].release();
                step.enabled = false;
            }
        }
        if (remaining > 0)
            amplitude = --remaining == 0 ? target : amplitude + delta;
        float value = 0;
        if (running || amplitude > 0) {
            const float stepSize = 1.f / rampLength;
            blend += std::clamp(monitorMix - blend, -stepSize, stepSize);
            for (size_t j = 0; j < gains.size(); ++j)
                gains[j] += std::clamp(targets[j] - gains[j], -stepSize, stepSize);
            float mix = 0;
            for (size_t j = 0; j < voices.size(); ++j) {
                mix += voices[j].next() * gains[j];
                mix += kits[j].next() * gains[j + 2] * 0.85f;
            }
            const float sine = blend > 0 ? float(std::sin(phase * 2 * std::numbers::pi)) : 0.f;
            phase += increment;
            if (phase >= 1.0)
                phase -= 1.0;
            value = amplitude * std::lerp(std::tanh(mix), sine, blend);
            if (tailFrames > 0)
                value = std::lerp(value, restartTail, float(--tailFrames) / rampLength);
        } else {
            tailFrames = 0;
        }
        lastSample = value;
        peakValue = std::max(peakValue, std::abs(value));
        for (int ch = 0; ch < channels; ++ch)
            if (outputs[ch] != nullptr)
                outputs[ch][i] = value;
    }
    if (!running)
        for (auto& track : tracks)
            track.position.store(0);
    currentStep.store(clock.step());
    // Only the UI can change this between load and CAS, and only to zero.
    float held = heldPeak.load();
    if (peakValue > held && !heldPeak.compare_exchange_strong(held, peakValue))
        heldPeak.store(peakValue);
}
}
