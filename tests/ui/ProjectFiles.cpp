#include "TestSupport.h"
#include "ui/ProjectFiles.h"
#include <chrono>
#include <fstream>
#include <thread>

using namespace fb;
using namespace fb::test;

namespace {
Project sampleProject(Engine& engine) {
    auto p = Project::capture(engine);
    p.tempo = 140;
    p.master = -18;
    return p;
}
}

TEST_CASE("RecoveryStore checkpoints, discards and locks a private folder") {
    auto engine = std::make_unique<Engine>();
    TempDir folder("recovery");
    {
        RecoveryStore store(folder.path, "Natterjack-Test-" + folder.path.filename().string());
        std::optional<Project> loaded;
        CHECK(store.open(loaded) == RecoveryStore::OpenResult::none);
        CHECK(store.owns());
        CHECK(store.path().filename() == "Recovery.fbproj");
        auto state = sampleProject(*engine);
        CHECK(store.checkpoint(state, false) == false);
        CHECK(std::filesystem::exists(store.path()) == false);
        CHECK(store.checkpoint(state, true) == false);
        CHECK(std::filesystem::exists(store.path()));
        // Same dirty state does not rewrite; a changed state writes a backup.
        CHECK(store.checkpoint(state, true) == false);
        CHECK(std::filesystem::exists(store.path().string() + ".bak") == false);
        state.tempo = 150;
        CHECK(store.checkpoint(state, true) == false);
        store.discard();
        CHECK(store.owns());
        CHECK(std::filesystem::exists(store.path()) == false);
    }
    {
        RecoveryStore store(folder.path, "Natterjack-Test-" + folder.path.filename().string());
        std::optional<Project> loaded;
        CHECK(store.open(loaded) == RecoveryStore::OpenResult::none);
        auto state = sampleProject(*engine);
        state.tempo = 155;
        CHECK(store.checkpoint(state, true) == false);
    }
    {
        RecoveryStore store(folder.path, "Natterjack-Test-" + folder.path.filename().string());
        std::optional<Project> loaded;
        CHECK(store.open(loaded) == RecoveryStore::OpenResult::recovered);
        REQUIRE(loaded.has_value());
        CHECK(loaded->tempo == 155);
        store.discard();
    }
    {
        std::filesystem::create_directories(folder.path);
        std::ofstream(folder.path / "Recovery.fbproj") << "not a project";
        RecoveryStore store(folder.path, "Natterjack-Test-" + folder.path.filename().string());
        std::optional<Project> loaded;
        CHECK(store.open(loaded) == RecoveryStore::OpenResult::failed);
        CHECK(store.owns() == false);
        std::filesystem::remove(folder.path / "Recovery.fbproj");
        RecoveryStore again(folder.path, "Natterjack-Test-" + folder.path.filename().string());
        CHECK(again.open(loaded) == RecoveryStore::OpenResult::none);
    }
}

TEST_CASE("ExportWorker renders, joins and cancels without a device") {
    TempDir folder("export");
    auto engine = std::make_unique<Engine>();
    loadLaunchBanks(*engine);
    auto state = Project::capture(*engine);
    state.tempo = 180;
    ExportWorker worker;
    Wave options;
    options.rate = 44100;
    options.bits = 16;
    options.bars = 1;
    CHECK(worker.start(options, folder.path / "one.wav", false, state));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
    while (!worker.complete() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    REQUIRE(worker.complete());
    CHECK(worker.joinIfComplete());
    CHECK(worker.running() == false);
    CHECK(worker.errorMessage().empty());
    CHECK(std::filesystem::file_size(folder.path / "one.wav") > 44);
    CHECK(worker.joinIfComplete() == false);

    Wave longOptions;
    longOptions.rate = 96000;
    longOptions.bits = 32;
    longOptions.bars = 128;
    CHECK(worker.start(longOptions, folder.path / "cancel.wav", false, state));
    worker.cancel();
    const auto cancelDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!worker.complete() && std::chrono::steady_clock::now() < cancelDeadline)
        std::this_thread::yield();
    REQUIRE(worker.complete());
    CHECK(worker.joinIfComplete());
    CHECK(worker.errorMessage() == "Cancelled");
    CHECK(std::filesystem::exists(folder.path / "cancel.wav") == false);
}
