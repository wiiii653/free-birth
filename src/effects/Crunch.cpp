#include "Crunch.h"
#include <cmath>
#include <numbers>

namespace fb::fx {
namespace {
// 3 dB amplitude ratio. The 15 stepped magnitudes and 14 inner decision
// thresholds are 3 dB apart, with the largest level at full scale.
constexpr double stepRatio = 0.70794578438413791029;
constexpr double thresholdRatio = 0.84139514164519513;
constexpr int steppedLevels = 15;

constexpr std::array<float, steppedLevels> makeLevels() noexcept {
    std::array<float, steppedLevels> result{};
    double value = 1.0;
    for (int i = 0; i < steppedLevels; ++i) {
        result[size_t(i)] = float(value);
        value *= stepRatio;
    }
    return result;
}

constexpr std::array<float, steppedLevels - 1> makeThresholds() noexcept {
    std::array<float, steppedLevels - 1> result{};
    double value = thresholdRatio;
    for (int i = 0; i < steppedLevels - 1; ++i) {
        result[size_t(i)] = float(value);
        value *= stepRatio;
    }
    return result;
}

constexpr auto steppedMagnitudes = makeLevels();
constexpr auto steppedThresholds = makeThresholds();

float flushDenormal(float value) noexcept {
    return std::abs(value) < 1.e-20f ? 0.f : value;
}

float quantise(float value, int mode) noexcept {
    value = std::clamp(value, -1.f, 1.f);
    if (value == 0.f) return 0.f;
    if (mode == 0) {
        const int level = std::clamp(int(std::lround(value * 127.f)), -127, 127);
        return level == 0 ? 0.f : float(level) / 127.f;
    }
    if (mode == 1) {
        const int level = std::clamp(int(std::lround(value * 7.f)), -7, 7);
        return level == 0 ? 0.f : float(level) / 7.f;
    }
    const float magnitude = std::abs(value);
    const float sign = value < 0.f ? -1.f : 1.f;
    constexpr float zeroThreshold = 0.5f * steppedMagnitudes[size_t(steppedLevels - 1)];
    if (magnitude < zeroThreshold) return 0.f;
    for (int i = 0; i < steppedLevels - 1; ++i)
        if (magnitude >= steppedThresholds[size_t(i)])
            return sign * steppedMagnitudes[size_t(i)];
    return sign * steppedMagnitudes[size_t(steppedLevels - 1)];
}

float gainFromDb(int db) noexcept {
    return db == 0 ? 1.f : std::pow(10.f, float(db) / 20.f);
}

void smooth(float& value, float goal, float speed) noexcept {
    const float delta = goal - value;
    value = std::abs(delta) < 1.e-5f ? goal : value + speed * delta;
}
}

double Crunch::stepFor(int rateIndex) const noexcept {
    if (rateIndex <= 0) return 1.0;
    const int chosen = rateTable[size_t(std::clamp(rateIndex, 1, int(rateTable.size()) - 1))];
    if (chosen >= deviceRate) return 1.0;
    return double(deviceRate) / double(chosen);
}

void Crunch::clearSignal() noexcept {
    primed = false;
    modeFull = true;
    remaining = 1;
    previous = held = 0;
    lowpass = lowShelf = highShelf = 0;
}

void Crunch::clearIdle() noexcept {
    clearSignal();
    currentPush = targetPush;
    currentLow = targetLow;
    currentHigh = targetHigh;
    currentFilter = targetFilter;
    currentMix = 0;
}

void Crunch::prepare(int sampleRate) noexcept {
    deviceRate = std::clamp(sampleRate, 8000, 768000);
    const float hz = float(deviceRate);
    speed = 1.f - std::exp(-1000.f / (smoothingMs * hz));
    const auto coefficient = [hz](float corner) noexcept {
        const float cut = std::min(corner, hz * 0.45f);
        return 1.f - std::exp(-2.f * std::numbers::pi_v<float> * cut / hz);
    };
    filterCoeff = coefficient(outputFilterCorner);
    lowCoeff = coefficient(lowShelfCorner);
    highCoeff = coefficient(highShelfCorner);
    const Settings defaults;
    targetLevelSteps = defaults.values[size_t(levelSteps)];
    targetRateIndex = defaults.values[size_t(rate)];
    targetPush = gainFromDb(defaults.values[size_t(push)]);
    targetLow = gainFromDb(defaults.values[size_t(low)]);
    targetHigh = gainFromDb(defaults.values[size_t(high)]);
    targetFilter = float(defaults.values[size_t(filter)]);
    targetMix = float(defaults.values[size_t(mix)]) * 0.01f;
    currentPush = targetPush;
    currentLow = targetLow;
    currentHigh = targetHigh;
    currentFilter = targetFilter;
    currentMix = targetMix;
    clearSignal();
    resetPending = true;
}

void Crunch::reset() noexcept {
    clearSignal();
    resetPending = true;
}

void Crunch::block(const Settings& settings) noexcept {
    targetLevelSteps = std::clamp(settings.values[size_t(levelSteps)], 0, 2);
    targetRateIndex = std::clamp(settings.values[size_t(rate)], 0,
                                 int(rateTable.size()) - 1);
    targetPush = gainFromDb(std::clamp(settings.values[size_t(push)], 0, 24));
    targetLow = gainFromDb(std::clamp(settings.values[size_t(low)], -12, 12));
    targetHigh = gainFromDb(std::clamp(settings.values[size_t(high)], -12, 12));
    targetFilter = float(std::clamp(settings.values[size_t(filter)], 0, 1));
    targetMix = float(std::clamp(settings.values[size_t(mix)], 0, 100)) * 0.01f;
    if (resetPending) {
        resetPending = false;
        currentPush = targetPush;
        currentLow = targetLow;
        currentHigh = targetHigh;
        currentFilter = targetFilter;
        currentMix = targetMix;
        clearSignal();
    } else if (targetMix == 0.f && currentMix == 0.f) {
        clearIdle();
    }
}

float Crunch::process(float source) noexcept {
    if (targetMix == 0.f && currentMix == 0.f) {
        clearIdle();
        return source;
    }
    smooth(currentMix, targetMix, speed);
    if (targetMix == 0.f && currentMix == 0.f) {
        clearIdle();
        return source;
    }
    smooth(currentPush, targetPush, speed);
    smooth(currentLow, targetLow, speed);
    smooth(currentHigh, targetHigh, speed);
    smooth(currentFilter, targetFilter, speed);

    const float driven = std::clamp(source * currentPush, -1.f, 1.f);
    const double wantedStep = stepFor(targetRateIndex);
    float wet = held;
    if (modeFull) {
        held = quantise(driven, targetLevelSteps);
        previous = driven;
        remaining = wantedStep;
        modeFull = wantedStep <= 1.0;
        primed = true;
        wet = held;
    } else if (!primed) {
        held = quantise(driven, targetLevelSteps);
        previous = driven;
        remaining = wantedStep;
        modeFull = wantedStep <= 1.0;
        primed = true;
        wet = held;
    } else if (remaining > 1.0 + 1.e-12) {
        wet = held;
        remaining -= 1.0;
        previous = driven;
    } else {
        const double fraction = std::min(remaining, 1.0);
        const float atLatch = std::lerp(previous, driven, float(fraction));
        const float next = quantise(atLatch, targetLevelSteps);
        wet = fraction >= 1.0 - 1.e-12
                  ? held
                  : float(fraction) * held + (1.f - float(fraction)) * next;
        held = next;
        previous = driven;
        modeFull = wantedStep <= 1.0;
        remaining = wantedStep <= 1.0 ? 1.0 : wantedStep - 1.0 + fraction;
    }

    float postFilter = wet;
    if (currentFilter > 0.f || targetFilter > 0.f) {
        lowpass = flushDenormal(lowpass + filterCoeff * (wet - lowpass));
        postFilter = std::lerp(wet, lowpass, currentFilter);
    } else {
        lowpass = 0;
    }
    lowShelf = flushDenormal(lowShelf + lowCoeff * (postFilter - lowShelf));
    highShelf = flushDenormal(highShelf + highCoeff * (postFilter - highShelf));
    const float toned = postFilter + (currentLow - 1.f) * lowShelf
                        + (currentHigh - 1.f) * (postFilter - highShelf);
    const float out = std::lerp(source, toned, currentMix);
    return out == 0.f ? 0.f : out;
}
}
