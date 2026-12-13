#pragma once
#include "Output.h"
#include <array>
#include <bitset>
#include <filesystem>
#include <string>
#include <vector>

namespace fb::midi {
// Message thread only. No port, transport, clock or input mapping in this state.
struct RoutePreset {
    std::string name;
    std::array<int,4> channels{};
    unsigned tracks{};
    int offsetMs{};
    bool operator==(const RoutePreset&) const = default;
    static RoutePreset capture(std::string name, const Routing&, unsigned selection);
    void recall(Routing&, unsigned& selection) const;
};

using Presets = std::vector<RoutePreset>;
inline constexpr size_t presetLimit = 32;
Presets loadPresets(const std::filesystem::path& file);
// Caller serializes writers. Refuse to replace an unreadable or stale library.
void savePresets(const std::filesystem::path& file, const Presets& expected, const Presets& next);

// The preview fixes names and file order before selection. Import never recalls a route.
struct PresetImport {
    Presets additions;
    std::bitset<presetLimit> included;
    int skipped{}, renamed{};
    void selectAll(bool);
    Presets mergedWith(const Presets& local) const;
};
PresetImport previewPresets(const std::filesystem::path& file, const Presets& local);
// For replacement pass the snapshot read before showing the confirmation.
void exportPresets(const std::filesystem::path& file, const Presets&, const Presets* previous = nullptr);
}
