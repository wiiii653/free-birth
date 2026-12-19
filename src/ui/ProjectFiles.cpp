#include "ProjectFiles.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <stdexcept>

namespace fb {
RecoveryStore::RecoveryStore(std::filesystem::path folder, std::string name)
    : folderPath(std::move(folder)), lockName(std::move(name)) {}

RecoveryStore::~RecoveryStore() {
    if (locked && recoveryLock) recoveryLock->exit();
}

RecoveryStore::OpenResult RecoveryStore::open(std::optional<Project>& loaded) {
    if (!owns()) {
        if (!recoveryLock) recoveryLock = std::make_unique<juce::InterProcessLock>(lockName);
        locked = recoveryLock->enter(0);
        if (!locked) return OpenResult::locked;
    }
    recoveryFile = folderPath / "Recovery.fbproj";
    if (recoveryCandidates(folderPath).empty()) return OpenResult::none;
    try {
        loaded = loadRecovery(folderPath);
        if (loaded) return OpenResult::recovered;
    } catch (const std::exception&) {}
    if (recoveryLock) recoveryLock->exit();
    locked = false;
    recoveryFile.clear();
    return OpenResult::failed;
}

void RecoveryStore::discard() {
    previousCopy.reset();
    if (recoveryFile.empty()) return;
    clearRecovery(recoveryFile.parent_path());
}

bool RecoveryStore::checkpoint(const Project& state, bool dirty) {
    if (recoveryFile.empty()) return false;
    if (!dirty) {
        if (previousCopy) discard();
        return false;
    }
    if (previousCopy && state == *previousCopy) return false;
    try {
        std::error_code ec;
        std::filesystem::create_directories(recoveryFile.parent_path(), ec);
        if (ec) throw std::runtime_error("Cannot create the recovery directory.");
        state.save(recoveryFile);
        previousCopy = state;
        warned = false;
    } catch (const std::exception&) {
        if (warned) return false;
        warned = true;
        return true;
    }
    return false;
}

ExportWorker::~ExportWorker() {
    cancelFlag.store(true);
    if (worker.joinable()) worker.join();
}

bool ExportWorker::start(Wave options, std::filesystem::path file, bool stems, Project state) {
    if (worker.joinable()) return false;
    progressValue.store(0);
    finished.store(false);
    cancelFlag.store(false);
    errorText.clear();
    worker = std::thread([this, options, file = std::move(file), stems, state = std::move(state)] {
        try {
            juce::ScopedNoDenormals denormals;
            const bool ok = stems ? options.stems(state, file, &cancelFlag, &progressValue)
                                  : options.render(state, file, &cancelFlag, &progressValue);
            if (!ok) errorText = "Cancelled";
        } catch (const std::exception& e) {
            errorText = e.what();
        }
        finished.store(true);
    });
    return true;
}

bool ExportWorker::joinIfComplete() {
    if (!worker.joinable() || !finished.load()) return false;
    worker.join();
    return true;
}
}
