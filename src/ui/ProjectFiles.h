#pragma once
#include "project/Project.h"
#include "export/Wave.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>

namespace fb {
class RecoveryStore final {
public:
    enum class OpenResult { none, recovered, locked, failed };
    explicit RecoveryStore(std::filesystem::path folder, std::string lockName);
    ~RecoveryStore();
    RecoveryStore(const RecoveryStore&) = delete;
    RecoveryStore& operator=(const RecoveryStore&) = delete;
    OpenResult open(std::optional<Project>& loaded);
    void discard();
    // Returns true once for a new write failure so the coordinator can warn.
    bool checkpoint(const Project& state, bool dirty);
    bool owns() const { return locked; }
    const std::filesystem::path& path() const { return recoveryFile; }
    const std::filesystem::path& folder() const { return folderPath; }
private:
    std::filesystem::path folderPath, recoveryFile;
    std::string lockName;
    std::unique_ptr<juce::InterProcessLock> recoveryLock;
    std::optional<Project> previousCopy;
    bool locked = false, warned = false;
};

class ExportWorker final {
public:
    ExportWorker() = default;
    ~ExportWorker();
    ExportWorker(const ExportWorker&) = delete;
    ExportWorker& operator=(const ExportWorker&) = delete;
    bool start(Wave options, std::filesystem::path file, bool stems, Project state);
    bool running() const { return worker.joinable(); }
    bool complete() const { return finished.load(); }
    void cancel() { cancelFlag.store(true); }
    bool joinIfComplete();
    int progress() const { return progressValue.load(); }
    std::string errorMessage() const { return errorText; }
private:
    std::thread worker;
    std::atomic<int> progressValue{0};
    std::atomic<bool> finished{false}, cancelFlag{false};
    std::string errorText;
};
}
