#include "Support.h"
#include "ProjectMutator.h"
#include "audio/Engine.h"
#include "project/Project.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
int inputSchema(const std::uint8_t* data, size_t count) {
    static constexpr char key[] = "\"schemaVersion\"";
    if (count < sizeof(key)) return 0;
    const auto* begin = reinterpret_cast<const char*>(data);
    const auto* end = begin + count;
    const auto* at = std::search(begin, end, key, key + sizeof(key) - 1);
    if (at == end) return 0;
    const auto* p = at + sizeof(key) - 1;
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    if (p == end || *p != ':') return 0;
    ++p;
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    if (p == end || *p < '0' || *p > '9') return 0;
    unsigned value = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        value = value * 10u + unsigned(*p - '0');
        if (value > 9) return 0;
        ++p;
    }
    return int(value);
}

struct ProjectStats {
    bool enabled = std::getenv("FB_FUZZ_STATS") != nullptr;
    int origin = 0;
    std::array<std::array<std::uint64_t, 2>, 10> counts{};
    std::uint64_t unknown = 0;
    ProjectStats() {
        // run.sh starts one project process per original schema and records
        // every input under that fixture schema. Without it, classify by the
        // input document's schemaVersion field.
        if (const char* value = std::getenv("FB_FUZZ_SCHEMA")) {
            const int parsed = std::atoi(value);
            if (parsed >= 1 && parsed <= 9) origin = parsed;
        }
    }
    ~ProjectStats() {
        if (!enabled) return;
        std::fprintf(stderr, "FB_FUZZ_STATS schema accepted rejected\n");
        for (int schema = 1; schema <= 9; ++schema)
            std::fprintf(stderr, "FB_FUZZ_STATS %d %llu %llu\n", schema,
                         static_cast<unsigned long long>(counts[size_t(schema)][0]),
                         static_cast<unsigned long long>(counts[size_t(schema)][1]));
        std::fprintf(stderr, "FB_FUZZ_STATS unknown %llu\n",
                     static_cast<unsigned long long>(unknown));
    }
    void record(int schema, bool accepted) {
        if (!enabled) return;
        if (origin) schema = origin;
        if (schema < 1 || schema > 9) {
            ++unknown;
            return;
        }
        ++counts[size_t(schema)][accepted ? 0 : 1];
    }
};

struct Workspace {
    fs::path root = fbfuzz::privateDirectory("project");
    fs::path input = root / "input.fbproj";
    fs::path saved = root / "saved.fbproj";
    std::unique_ptr<Engine> engine;
    Workspace() { fbfuzz::installFixtureSamples(root); }
    ~Workspace() { fbfuzz::removeTree(root); }
};

Workspace& workspace() {
    static Workspace value;
    return value;
}

void renderProject(const Project& project, Engine& engine) {
    project.apply(engine);
    engine.prepare(48000);
    engine.play();
    constexpr int frames = 128;
    std::array<float, frames> left{}, right{};
    float* outputs[]{left.data(), right.data()};
    for (int block = 0; block < 4; ++block) {
        const auto micros = std::uint64_t(block + 1) * frames * 1000000ull / 48000ull;
        engine.render(outputs, 2, frames, -1, micros);
        for (int i = 0; i < frames; ++i)
            if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                fbfuzz::fail("project render produced a non-finite sample.");
    }
    engine.stop();
}
}

int fuzzProject(const std::uint8_t* data, size_t count) {
    static ProjectStats stats;
    auto& space = workspace();
    fbfuzz::writeFile(space.input, data, count);
    const int schema = stats.enabled && !stats.origin ? inputSchema(data, count) : 0;
    std::optional<Project> loaded;
    try {
        loaded.emplace(Project::load(space.input));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
        stats.record(schema, false);
        return 0;
    }
    stats.record(schema, true);
    fbfuzz::removeDocument(space.saved);
    loaded->save(space.saved);
    const auto firstBytes = fbfuzz::readFile(space.saved);
    const auto reloaded = Project::load(space.saved);
    if (!(*loaded == reloaded))
        fbfuzz::fail("project changes when saved and loaded again.");
    fbfuzz::removeDocument(space.saved);
    reloaded.save(space.saved);
    const auto secondBytes = fbfuzz::readFile(space.saved);
    if (firstBytes != secondBytes)
        fbfuzz::fail("saving a loaded project twice gives different bytes.");
    fbfuzz::removeDocument(space.saved);
    // Rendering is expensive under sanitizers, so exercise one eighth of accepted
    // inputs deterministically from their own bytes.
    if ((fbfuzz::hashBytes(data, count) & 7u) == 0) {
        if (!space.engine) space.engine = std::make_unique<Engine>();
        renderProject(reloaded, *space.engine);
    }
    return 0;
}

#ifdef NATTERJACK_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzProject(data, count);
}
#endif
