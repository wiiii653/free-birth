#pragma once
#include "audio/Engine.h"
#include <filesystem>
#include <string>

namespace fb {
struct Bank {
    int length = 16;
    std::vector<Pattern::Steps> lanes;
    bool operator==(const Bank&) const = default;
};

struct Channel {
    int selected = 0, gain = 0, pan = 0, resolution = 0;
    bool mute = false, solo = false;
    std::array<Bank, Pattern::slots> banks;
    bool operator==(const Channel&) const = default;
};

struct Project {
    int tempo = Engine::defaultTempo, master = Engine::defaultGain;
    bool mute = false;
    int swing = 50, seed = 338;
    fx::Settings effects;
    Song song;
    midi::Mapping mapping;
    std::array<acid::Patch, 2> synths{};
    std::array<std::vector<drums::Tone>, 2> kits;
    std::array<Channel, 4> tracks;
    bool operator==(const Project&) const = default;

    static Project capture(const Engine&);
    void apply(Engine&) const; // Suspended engine only
    static Project load(const std::filesystem::path&);
    void save(const std::filesystem::path&) const;
};

void loadLaunchBanks(Engine&);
void preset(Engine&, int track, int index);
}
