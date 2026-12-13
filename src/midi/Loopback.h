#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>

namespace fb::midi {
// One writer per input. The UI polls progress but only reads the timestamps
// after the final release store. A finished capture stays frozen. See ADR 022.
class ClockReturn {
public:
    using Time = std::int64_t;
    static constexpr int pulses = 96;
    static constexpr int interrupted = -1;
    struct Result {
        double medianMs{}, jitterMs{};
        std::array<double,pulses> gapsMs{};
    };

    void receive(unsigned status, Time now) noexcept {
        const int n = count.load(std::memory_order_relaxed);
        if (n < 0 || n == pulses) return;
        if (!started) {
            if (status == 0xfa) {
                started = true;
                start = now;
            }
            return;
        }
        if (status == 0xfa || status == 0xfb || status == 0xfc) {
            count.store(interrupted,std::memory_order_release);
        } else if (status == 0xf8) {
            times[n] = now;
            count.store(n+1,std::memory_order_release);
        }
    }

    int progress() const { return count.load(std::memory_order_acquire); }

    static std::optional<Result> compare(const ClockReturn& a, const ClockReturn& b, int bpm) {
        if (a.progress() != pulses || b.progress() != pulses || bpm <= 0) return {};
        Result r;
        const double period = 60000.0 / (24*bpm);
        for (int i = 0; i < pulses; ++i) {
            // A missing or duplicated pulse shifts every following pair.
            for (auto* capture : {&a,&b}) {
                const auto previous = i ? capture->times[i-1] : capture->start;
                const double span = (capture->times[i]-previous)/1000.0;
                if (span < 0 || std::abs(span-(i ? period : 0)) >= period*0.5) return {};
            }
            r.gapsMs[i] = (b.times[i]-a.times[i])/1000.0;
        }
        auto sorted = r.gapsMs;
        std::sort(sorted.begin(),sorted.end());
        r.medianMs = (sorted[47]+sorted[48])/2;
        for (auto& value : sorted) value = std::abs(value-r.medianMs);
        std::sort(sorted.begin(),sorted.end());
        r.jitterMs = sorted[91]; // nearest rank, ceil(0.95 * 96)
        return r;
    }
private:
    std::array<Time,pulses> times{};
    Time start{};
    bool started{};
    std::atomic<int> count{};
};
}
