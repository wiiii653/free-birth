#include "Settings.h"
#include <chrono>
#include <string>

namespace fb {
bool adoptOldSettings(const std::filesystem::path& applicationData) {
    namespace fs = std::filesystem;
    std::error_code error;
    const auto target = applicationData / settingsFolder;
    const auto old = fs::canonical(applicationData / oldSettingsFolder, error);
    if (error || !fs::is_directory(old, error)) return false;
    if (fs::exists(fs::symlink_status(target, error))) return false;
    // Copy beside the target and rename, so a failure or a second instance
    // never leaves a partial folder that looks complete.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto partial = applicationData / (std::string(settingsFolder) + ".copy-" + std::to_string(stamp));
    fs::copy(old, partial, fs::copy_options::recursive, error);
    if (!error) fs::rename(partial, target, error);
    if (!error) return true;
    std::error_code ignored;
    fs::remove_all(partial, ignored);
    return false;
}
}
