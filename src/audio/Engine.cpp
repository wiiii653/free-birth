#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb {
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
    voice.prepare(rate, synth.read());
    active = {};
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
    const auto patch = synth.read();
    const float monitorMix = float(testTone.load());
    if (running && clock.frame() == 0) {
        voice.prepare(rate, patch);
        restartTail = lastSample;
        tailFrames = lastSample == 0 ? 0 : rampLength;
        blend = monitorMix;
        phase = 0;
    }
    if (running)
        clock.play();
    voice.setPatch(patch);
    clock.setTempo(tempo.load());
    const float next = running && !muted.load() ? level.load() : 0.f;
    if (next != target) {
        target = next;
        remaining = rampLength;
        delta = (target - amplitude) / rampLength;
    }

    float peakValue = 0;
    for (int i = 0; i < frames; ++i) {
        if (clock.tick()) {
            active = pattern.get(clock.step());
            voice.trigger(active);
        }
        if (running && active.enabled && !active.slide && clock.pastGate(active.gate)) {
            voice.release();
            active.enabled = false;
        }
        if (remaining > 0)
            amplitude = --remaining == 0 ? target : amplitude + delta;
        float value = 0;
        if (running || amplitude > 0) {
            const float stepSize = 1.f / rampLength;
            blend += std::clamp(monitorMix - blend, -stepSize, stepSize);
            const float acidSample = voice.next();
            const float sine = blend > 0 ? float(std::sin(phase * 2 * std::numbers::pi)) : 0.f;
            phase += increment;
            if (phase >= 1.0)
                phase -= 1.0;
            value = amplitude * std::lerp(acidSample, sine, blend);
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
    currentStep.store(clock.step());
    // Only the UI can change this between load and CAS, and only to zero.
    float held = heldPeak.load();
    if (peakValue > held && !heldPeak.compare_exchange_strong(held, peakValue))
        heldPeak.store(peakValue);
}
}
