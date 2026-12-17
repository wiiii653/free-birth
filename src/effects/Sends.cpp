#include "Sends.h"
#include <algorithm>
#include <cmath>

namespace fb::fx {
namespace {
constexpr float quietLevel = 3.16227766e-5f; // -90 dBFS
}

void Sends::prepare(int sampleRate) noexcept {
    rate = std::clamp(sampleRate, 8000, 768000);
    speed = 1 - std::exp(-200.f / rate);
    quietLimit = (std::int64_t(rate) * 3) / 2;
    feedbackKnob = ranges[feedback].initial;
    decayKnob = ranges[decay].initial;
    feedbackPoint = decayPoint = manual;
    interval = 1;
    delayEffect.setInterval(interval);
    delayEffect.restart();
    reverbEffect.prepare(rate);
    reverbEffect.reset();
    currentFeedback = targetFeedback = 0;
    currentDecay = targetDecay = 0;
    delayCurrent.fill(0);
    delayTarget.fill(0);
    reverbCurrent.fill(0);
    reverbTarget.fill(0);
    delayActive = reverbActive = false;
    delayQuiet = reverbQuiet = 0;
}

void Sends::block(const Controls& controls, const std::array<int, tracks>& delayLevels,
                  const std::array<int, tracks>& reverbLevels, int bpm) noexcept {
    feedbackKnob = controls.values[feedback].load();
    decayKnob = controls.values[decay].load();
    interval = float(double(rate) * 15 * std::clamp(controls.division.load(), 1, 4)
                     / std::clamp(bpm, Clock::minBpm, Clock::maxBpm));
    delayEffect.setInterval(interval);
    update();
    bool delayWanted = false, reverbWanted = false;
    for (int i = 0; i < tracks; ++i) {
        delayTarget[i] = float(std::clamp(delayLevels[i], 0, 100)) * 0.01f;
        reverbTarget[i] = float(std::clamp(reverbLevels[i], 0, 100)) * 0.01f;
        delayWanted |= delayTarget[i] > 0;
        reverbWanted |= reverbTarget[i] > 0;
    }
    if (!delayActive) currentFeedback = targetFeedback;
    if (!reverbActive) currentDecay = targetDecay;
    if (delayWanted && !delayActive) {
        delayActive = true;
        delayQuiet = 0;
        delayEffect.restart();
    }
    if (reverbWanted && !reverbActive) {
        reverbActive = true;
        reverbQuiet = 0;
        reverbEffect.reset();
    }
}

void Sends::edge(const Controls& controls, int step, bool first) noexcept {
    feedbackPoint = controls.lanes[feedback][step].load();
    decayPoint = controls.lanes[decay][step].load();
    update();
    if (first) {
        delayEffect.restart();
        reverbEffect.reset();
        currentFeedback = targetFeedback;
        currentDecay = targetDecay;
        delayCurrent = delayTarget;
        reverbCurrent = reverbTarget;
        delayQuiet = reverbQuiet = 0;
        bool delayWanted = false, reverbWanted = false;
        for (int i = 0; i < tracks; ++i) {
            delayWanted |= delayTarget[i] > 0;
            reverbWanted |= reverbTarget[i] > 0;
        }
        delayActive = delayWanted;
        reverbActive = reverbWanted;
    } else {
        if (!delayActive) currentFeedback = targetFeedback;
        if (!reverbActive) currentDecay = targetDecay;
    }
}

void Sends::update() noexcept {
    const int f = std::clamp(feedbackPoint == manual ? feedbackKnob : feedbackPoint,
                             ranges[feedback].low, ranges[feedback].high);
    targetFeedback = f * 0.01f;
    const int d = std::clamp(decayPoint == manual ? decayKnob : decayPoint,
                             ranges[decay].low, ranges[decay].high);
    targetDecay = d * 0.01f;
}

bool Sends::process(const std::array<Stereo, tracks>& post, Stereo& output) noexcept {
    const bool hasDelay = delayActive;
    const bool hasReverb = reverbActive;
    if (!hasDelay && !hasReverb) return false;
    auto smooth = [this](float& x, float goal) {
        const float delta = goal - x;
        x = std::abs(delta) < 1.e-5f ? goal : x + speed * delta;
    };
    Stereo delayOut{}, reverbOut{};
    if (hasDelay) {
        Stereo input{};
        bool levelsZero = true;
        for (int i = 0; i < tracks; ++i) {
            smooth(delayCurrent[i], delayTarget[i]);
            levelsZero &= delayCurrent[i] == 0.f && delayTarget[i] == 0.f;
            for (int side = 0; side < 2; ++side)
                input[side] += post[i][side] * delayCurrent[i];
        }
        smooth(currentFeedback, targetFeedback);
        delayOut = delayEffect.process(input, currentFeedback, true);
        const float level = std::max(std::abs(delayOut[0]), std::abs(delayOut[1]));
        if (levelsZero && level < quietLevel) {
            if (++delayQuiet > quietLimit) {
                delayActive = false;
                delayQuiet = 0;
                delayEffect.restart();
            }
        } else {
            delayQuiet = 0;
        }
    }
    if (hasReverb) {
        Stereo input{};
        bool levelsZero = true;
        for (int i = 0; i < tracks; ++i) {
            smooth(reverbCurrent[i], reverbTarget[i]);
            levelsZero &= reverbCurrent[i] == 0.f && reverbTarget[i] == 0.f;
            for (int side = 0; side < 2; ++side)
                input[side] += post[i][side] * reverbCurrent[i];
        }
        smooth(currentDecay, targetDecay);
        reverbOut = reverbEffect.process(input, currentDecay, true);
        const float level = std::max(std::abs(reverbOut[0]), std::abs(reverbOut[1]));
        if (levelsZero && level < quietLevel) {
            if (++reverbQuiet > quietLimit) {
                reverbActive = false;
                reverbQuiet = 0;
                reverbEffect.reset();
            }
        } else {
            reverbQuiet = 0;
        }
    }
    if (hasDelay && hasReverb) {
        output[0] = delayOut[0] + reverbOut[0];
        output[1] = delayOut[1] + reverbOut[1];
    } else if (hasDelay) {
        output = delayOut;
    } else {
        output = reverbOut;
    }
    return true;
}
}
