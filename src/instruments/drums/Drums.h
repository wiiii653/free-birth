#pragma once
#include "sequencer/Pattern.h"
#include "Sample.h"
#include <cstdint>
#include <array>
#include <vector>

namespace fb::drums {
enum class Kit { round, punch };
enum Row { kick, snare, clap, closed, open, lowTom, midTom, highTom, rim, metal, cymbal, claves, maracas, rows };
struct Sound {
    const char* name;
    int pitch, decay, level; // Hz, ms to -60 dB, percent
};
using Samples = std::array<Sample, rows>;
Samples factory(int style);
struct Lane {
    Pattern pattern;
    Tone tone() const noexcept;
    void setTone(Tone) noexcept;
private:
    std::atomic<int> pitch{0}, decay{100}, level{80}, trim{0}, reverse{0};
};

class Machine {
public:
    explicit Machine(Kit);
    static constexpr int laneCount(Kit type) { return type == Kit::round ? rows : cymbal + 1; }
    int size() const noexcept { return laneCount(kit); }
    bool sampled(int i) const noexcept;
    const Sound& sound(int i) const noexcept;
    std::array<Lane, rows> lanes;
    const Samples& custom() const { return current; } // message thread
    void assign(const Samples& kitSamples) { current = kitSamples; inbox.publish(current); }
    void block() noexcept;
    void prepare(int sampleRate) noexcept;
    void reset() noexcept { voices = {}; group = {}; }
    void trigger(int step, int slot = 0, unsigned seed = 0, std::uint64_t edge = 0) noexcept;
    void rest() noexcept { group = {}; }
    void playHits(const std::array<Step, rows>& steps, unsigned mask) noexcept;
    void repeat(int slice) noexcept;
    float next() noexcept;
    int sampleFrames(int i) const noexcept { return voices[i].id ? voices[i].left : 0; }
    bool active(int i) const noexcept { return i >= 0 && i < size() && voices[i].left > 0; }

private:
    struct Voice {
        Reader reader;
        std::uint64_t id = 0;
        int age = 0, left = 0, fade = 0;
        double phase = 0, increment = 0, sweep = 0, sweepFall = 0;
        double envelope = 0, fall = 0, cursor = 0, speed = 0;
        float previous = 0, tail = 0, noiseState = 0;
        std::uint32_t seed = 1;
    };
    void choke(int row) noexcept;
    void hit(int row, Step) noexcept;
    double synth(int row, Voice&) noexcept;
    std::array<Step, rows> group{};
    Kit kit;
    Samples current;
    Exchange<Samples> inbox;
    int rate = 48000, fadeLength = 48;
    std::array<Voice, rows> voices{};
    std::array<std::vector<float>, rows> samples;
};
}
