#pragma once
#include "audio/Engine.h"
#include <filesystem>
#include <array>
#include <optional>
#include <vector>
#include <string>

namespace fb {
// Collected samples live beside a project or kit. Files saved under the
// product's earlier name keep them in the old folder, which is only read.
inline constexpr const char* samplesFolder = "Natterjack Samples";
inline constexpr const char* oldSamplesFolder = "FreeBirth Samples";

struct Bank {
    int length = 16;
    std::vector<Pattern::Steps> lanes;
    bool operator==(const Bank&) const = default;
};

struct Channel {
    int voicing = Poly::mono;
    int selected = 0, gain = 0, pan = 0, resolution = 0, delaySend = 0, reverbSend = 0;
    fx::Crunch::Settings crunch;
    bool mute = false, solo = false;
    std::array<Bank, Pattern::slots> banks;
    bool operator==(const Channel&) const = default;
};

struct DrumPreset {
    std::vector<drums::Tone> tones;
    drums::Samples samples;
    bool operator==(const DrumPreset&) const = default;
    static DrumPreset capture(const drums::Machine&);
    void apply(drums::Machine&) const;
    static DrumPreset load(const std::filesystem::path&, int rows);
    void save(const std::filesystem::path&) const;
};

struct Project {
    int tempo = Engine::defaultTempo, master = Engine::defaultGain;
    bool mute = false;
    int swing = 50, seed = 338;
    fx::Settings effects;
    Song song;
    midi::Mapping mapping;
    std::array<acid::Patch, 2> synths{};
    std::array<chip::Settings, 2> chips{};
    std::array<std::vector<drums::Tone>, 2> kits;
    std::array<drums::Samples, 2> samples;
    bool missing() const;
    std::array<Channel, 4> tracks;
    bool operator==(const Project&) const = default;

    static Project capture(const Engine&);
    void apply(Engine&) const; // Suspended engine only
    static Project load(const std::filesystem::path&);
    void save(const std::filesystem::path&) const;
};

void loadLaunchBanks(Engine&);
void preset(Engine&, int track, int index);

// Plain Save destination for a document currently stored at current. A legacy
// .rbnext document saves to its sibling .fbproj without touching the old file.
// Throws if that sibling already exists; other paths are returned unchanged.
std::filesystem::path projectSavePath(const std::filesystem::path& current);
// Recovery checkpoints in priority order: Recovery.fbproj, its .bak backup,
// then the legacy Recovery.rbnext and its .bak backup.
std::vector<std::filesystem::path> recoveryCandidates(const std::filesystem::path& directory);
// Load the first readable recovery checkpoint, or nullopt if none loads.
std::optional<Project> loadRecovery(const std::filesystem::path& directory);
// Remove the current and legacy recovery checkpoint and backup files.
void clearRecovery(const std::filesystem::path& directory);
}
