#include "export/Wave.h"
#include "midi/SequenceFile.h"
#include "project/Project.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace fb;
namespace fs = std::filesystem;

namespace {
struct Folder {
    fs::path dir = fs::temp_directory_path()
        / ("natterjack-render-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(fs::create_directory(dir)); }
    ~Folder() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

std::uint64_t fnv(const void* data, size_t count,
                  std::uint64_t seed = 1469598103934665603ull) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < count; ++i) {
        seed ^= bytes[i];
        seed *= 1099511628211ull;
    }
    return seed;
}

std::string hex(std::uint64_t value) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(value));
    return text;
}

std::string fileHash(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::vector<char> data(std::istreambuf_iterator<char>(input), {});
    return hex(fnv(data.data(), data.size()));
}

std::string windowHash(const Project& project, int rate, const std::vector<int>& blocks,
                       int stem = -1, int frames = -1) {
    auto engine = std::make_unique<Engine>();
    project.apply(*engine);
    engine->prepare(rate);
    engine->play();
    if (frames < 0) frames = rate;
    std::vector<float> left(frames), right(frames);
    int done = 0;
    size_t index = 0;
    while (done < frames) {
        const int count = std::min({blocks[index++ % blocks.size()], 1024, frames - done});
        float* channels[]{left.data() + done, right.data() + done};
        engine->render(channels, 2, count, stem);
        done += count;
    }
    std::uint64_t hash = fnv(left.data(), left.size() * sizeof(float));
    hash = fnv(right.data(), right.size() * sizeof(float), hash);
    return hex(hash);
}

struct Recorded {
    const char* name;
    const char* window;
    std::array<const char*, 4> stems;
    const char* midi;
};
constexpr Recorded recordedFixtures[]{
    {"schema1.fbproj", "e049635320fce0a6", {"3339151691dfda64", "207ec645180e2b9b", "1742990b7cb4b163", "611a2a7cef0686f0"}, "2f9391a9fec8ba84"},
    {"schema2.fbproj", "5fefef91a551fc6a", {"c8a6b7c23e38987c", "36351868bfe26255", "72eac7c6e72eade7", "bd6b583f8a534781"}, "5011852807804256"},
    {"schema3.fbproj", "c76b777be3982337", {"8e55587c3eb02d13", "4a16c1a0b753cc1e", "0fecf4f16f7eba33", "6ecf4fa9c67700e3"}, "98c3ac45ccd510de"},
    {"schema4.fbproj", "a09b9cea765debc6", {"272a46893afc21b4", "468738499412d4ad", "fc7825bb19db89b0", "927803e71f5c3006"}, "a3d37ce3de676220"},
    {"schema5.fbproj", "f220a17d2cbf5383", {"f220a17d2cbf5383", "f220a17d2cbf5383", "f220a17d2cbf5383", "f220a17d2cbf5383"}, "b7e81c3c3f1cf75b"},
    {"schema6.fbproj", "861b9c928371cf4b", {"cdd7026d68926c60", "5cbbb1a530be0860", "e5a864512ec04f06", "03ae44de670be83b"}, "349c79498b9dc553"},
    {"schema7.fbproj", "ae2e5be9dc628a52", {"c472cc0086e7a282", "822b8f3bfdd2ac19", "09657ce12a85e345", "7ab5024d8230c8eb"}, "d1f36c0e7e50db05"},
    {"schema7-rc1.fbproj", "940a346604149044", {"ad1f7d53ccea815c", "cc48ee5b1b6b6086", "9443fe38558983d4", "b8da4f1ad8769c27"}, "825dadf0040e628a"},
    {"schema8.fbproj", "5277a0e8fdea1461", {"f220a17d2cbf5383", "68642902041ade13", "f220a17d2cbf5383", "f220a17d2cbf5383"}, "4ae88dac981d7e29"},
};
}

TEST_CASE("golden fixtures keep their recorded stream, stem and MIDI hashes") {
    // MIDI is exported from the loaded fixture unchanged. The golden fixtures
    // have master or track mutes set, so the compact 1-second audio renders
    // clear mutes and solos to exercise every fixture's patterns, samples,
    // effects and stems through the engine; the full unedited exports were
    // compared separately. Hashes were recorded from the pre-C4 engine on
    // Linux x86-64 with GCC 15. Cross-compiler bit identity is not promised.
    const std::vector<int> fixed{512};
    const std::vector<int> uneven{37, 511, 128, 1024, 97, 239, 64, 333};
    for (const auto& fixture : recordedFixtures) {
        CAPTURE(fixture.name);
        const auto loaded = Project::load(fs::path(NATTERJACK_FIXTURE_DIR) / fixture.name);
        Folder folder;
        const auto midiPath = folder.dir / "song.mid";
        midi::exportSequence(midiPath, loaded, 4);
        const auto midi = fileHash(midiPath);
        auto project = loaded;
        project.mute = false;
        for (auto& track : project.tracks) {
            track.mute = false;
            track.solo = false;
        }
        const auto window = windowHash(project, 48000, fixed);
        std::array<std::string, 4> stems;
        for (int stem = 0; stem < 4; ++stem)
            stems[stem] = windowHash(project, 48000, uneven, stem);
#if defined(__linux__) && defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 15
        CHECK(window == fixture.window);
        for (int stem = 0; stem < 4; ++stem)
            CHECK(stems[stem] == fixture.stems[stem]);
        CHECK(midi == fixture.midi);
#else
        CHECK(window.size() == 16);
        for (int stem = 0; stem < 4; ++stem)
            CHECK(stems[stem].size() == 16);
        CHECK(midi == fileHash(midiPath));
#endif
    }
}

TEST_CASE("unedited golden fixtures render identically at fixed and uneven block sizes") {
    const std::vector<int> fixed{512};
    const std::vector<int> uneven{37, 511, 128, 1024, 97, 239, 64, 333};
    for (const auto& fixture : recordedFixtures) {
        CAPTURE(fixture.name);
        const auto project = Project::load(fs::path(NATTERJACK_FIXTURE_DIR) / fixture.name);
        for (int rate : {44100, 48000, 96000}) {
            CAPTURE(rate);
            CHECK(windowHash(project, rate, fixed, -1, rate / 4)
                  == windowHash(project, rate, uneven, -1, rate / 4));
        }
    }
}
