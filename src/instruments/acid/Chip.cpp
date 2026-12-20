#include "Chip.h"
#include <cmath>

namespace fb::chip {
namespace {
constexpr double eps = 1e-12;

double squareLevel(int wave, bool high) noexcept {
    const double duty = wave == 0 ? 0.5 : wave == 1 ? 0.25 : 0.125;
    // Remove the pulse's DC mean while keeping amplitude +/-1.
    const double offset = 1.0 - 2.0 * duty;
    return (high ? 1.0 : -1.0) + offset;
}
}

void Oscillator::select(int wave) noexcept {
    kind = std::clamp(wave, 0, 7);
    phase = 0.0;
    pending = 0.0;
    rising = false;
    switch (kind) {
        case 0: level = squareLevel(0, true); break;
        case 1: level = squareLevel(1, true); break;
        case 2: level = squareLevel(2, true); break;
        case 3: reg.reset(4); level = reg.bit() ? 1.0 : -1.0; break;
        case 4: reg.reset(5); level = reg.bit() ? 1.0 : -1.0; break;
        case 5: reg.reset(17); level = reg.bit() ? 1.0 : -1.0; break;
        case 6: level = buzzLevel(0); break;
        default: level = buzzLevel(0); break;
    }
}

double Oscillator::next(int wave, double increment) noexcept {
    if (kind != wave) select(wave);
    const double bound = increment;
    if (!(bound > 0.0) || !std::isfinite(bound)) {
        const double result = level + pending;
        pending = 0.0;
        return result;
    }
    const double u0 = phase;
    const double uEnd = u0 + bound;
    double out = level + pending;
    double carry = 0.0;
    int events = 0;
    auto addEvent = [&](double position, double newLevel) noexcept {
        const double b = std::clamp(position, 0.0, 1.0);
        const double jump = newLevel - level;
        const double before = 1.0 - b;
        out += 0.5 * jump * before * before;
        carry -= 0.5 * jump * b * b;
        level = newLevel;
    };

    if (kind <= 2) {
        const double duty = kind == 0 ? 0.5 : kind == 1 ? 0.25 : 0.125;
        const double high = squareLevel(kind, true);
        const double low = squareLevel(kind, false);
        double wrap = std::floor(u0) + 1.0;
        double dutyEdge = duty + std::floor(u0 - duty);
        if (dutyEdge <= u0 + eps) dutyEdge += 1.0;
        bool saturated = false;
        while (events < maxEventsPerFrame) {
            const bool isWrap = wrap <= dutyEdge;
            const double edge = isWrap ? wrap : dutyEdge;
            if (edge > uEnd + eps) break;
            const double b = (edge - u0) / bound;
            addEvent(b, isWrap ? high : low);
            if (isWrap) wrap += 1.0; else dutyEdge += 1.0;
            ++events;
        }
        if (events >= maxEventsPerFrame && std::min(wrap, dutyEdge) <= uEnd + eps) saturated = true;
        if (saturated) {
            const double endPhase = uEnd - std::floor(uEnd);
            level = endPhase < duty - eps ? high : endPhase > duty + eps ? low
                  : std::nextafter(duty, 1.0) <= endPhase ? low : high;
            // After a boundary at the exact end of the interval the new level holds.
            if (std::abs(endPhase - duty) <= eps) level = low;
        }
    } else if (kind >= 3 && kind <= 5) {
        long long total = static_cast<long long>(std::floor(uEnd + eps) - std::floor(u0));
        if (total < 0) total = 0;
        double edge = std::floor(u0) + 1.0;
        while (events < maxEventsPerFrame && events < total) {
            const double b = (edge - u0) / bound;
            reg.step();
            addEvent(b, reg.bit() ? 1.0 : -1.0);
            edge += 1.0;
            ++events;
        }
        if (events < total) {
            const unsigned remaining = static_cast<unsigned>((total - events) % reg.period());
            reg.advanceStride(remaining);
            level = reg.bit() ? 1.0 : -1.0;
        }
    } else {
        const double step = 1.0 / 32.0;
        long long index = static_cast<long long>(std::floor(u0 * 32.0));
        while (static_cast<double>(index) * step <= u0 + eps) ++index;
        const long long last = static_cast<long long>(std::floor(uEnd * 32.0 + eps));
        while (events < maxEventsPerFrame && index <= last) {
            const double edge = static_cast<double>(index) * step;
            const double b = (edge - u0) / bound;
            const long long cycle = index / 32;
            const int k = int(index - cycle * 32);
            if (kind == 7 && k == 0) rising = !rising;
            const double newLevel = kind == 6 ? buzzLevel(k)
                                             : rising ? buzzLevel(31 - k) : buzzLevel(k);
            addEvent(b, newLevel);
            ++index;
            ++events;
        }
        if (events >= maxEventsPerFrame && index <= last) {
            const long long wraps = static_cast<long long>(std::floor(uEnd)) -
                                    static_cast<long long>(std::floor(u0));
            if (kind == 7 && (wraps & 1)) rising = !rising;
            const double endPhase = uEnd - std::floor(uEnd);
            int k = int(std::floor(endPhase * 32.0 + eps));
            k = std::clamp(k, 0, 31);
            level = kind == 6 ? buzzLevel(k) : rising ? buzzLevel(31 - k) : buzzLevel(k);
        }
    }
    phase = uEnd - std::floor(uEnd);
    pending = carry;
    return out;
}
}
