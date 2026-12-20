#pragma once
#include <filesystem>

namespace fb {
inline constexpr const char* settingsFolder = "Natterjack";
inline constexpr const char* oldSettingsFolder = "FreeBirth";

// Copy favorites, MIDI routing presets and the recovery copy saved under the
// product's earlier name, once, before anything reads the new folder. The old
// folder is left as it was. Returns true if a copy was made.
bool adoptOldSettings(const std::filesystem::path& applicationData);
}
