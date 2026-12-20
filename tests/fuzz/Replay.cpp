#include "Support.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <stdexcept>
#include <string>
#include <vector>

int fuzzProject(const std::uint8_t* data, size_t count);
int fuzzKit(const std::uint8_t* data, size_t count);
int fuzzWav(const std::uint8_t* data, size_t count);
int fuzzMidi(const std::uint8_t* data, size_t count);
int fuzzRouting(const std::uint8_t* data, size_t count);

namespace {
using Target = int (*)(const std::uint8_t*, size_t);

std::vector<fbfuzz::fs::path> corpusFiles(const fbfuzz::fs::path& directory, bool projectsOnly) {
    std::vector<fbfuzz::fs::path> files;
    for (const auto& entry : fbfuzz::fs::directory_iterator(directory)) {
        if (!entry.is_regular_file()) continue;
        const auto extension = entry.path().extension().string();
        if (projectsOnly && extension != ".fbproj" && extension != ".expected") continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    return files;
}

void replayFile(Target target, const fbfuzz::fs::path& file, const char* name) {
    const auto bytes = fbfuzz::readFile(file);
    try {
        target(bytes.data(), bytes.size());
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string("fuzz replay failed for ") + name + " on "
                                 + file.filename().string() + ": " + error.what());
    }
}

void replayTarget(Target target, const char* name, const std::vector<fbfuzz::fs::path>& directories,
                  bool projectsOnly = false) {
    int ran = 0;
    for (const auto& directory : directories) {
        REQUIRE(fbfuzz::fs::is_directory(directory));
        for (const auto& file : corpusFiles(directory, projectsOnly)) {
            CAPTURE(name);
            CAPTURE(file.string());
            replayFile(target, file, name);
            ++ran;
        }
    }
    REQUIRE(ran > 0);
}
}

TEST_CASE("committed fuzz corpus and fixture projects replay cleanly") {
    const fbfuzz::fs::path corpus = NATTERJACK_FUZZ_CORPUS_DIR;
    replayTarget(fuzzProject, "project",
                 {corpus / "project", fbfuzz::fs::path(NATTERJACK_FIXTURE_DIR)}, true);
    replayTarget(fuzzKit, "kit", {corpus / "kit"});
    replayTarget(fuzzWav, "wav",
                 {corpus / "wav", fbfuzz::fs::path(NATTERJACK_FIXTURE_DIR) / "FreeBirth Samples"});
    replayTarget(fuzzMidi, "midi", {corpus / "midi"});
    replayTarget(fuzzRouting, "routing", {corpus / "routing"});
}
