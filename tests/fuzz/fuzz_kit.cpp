#include "Support.h"
#include "JsonMutator.h"
#include "project/Project.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
struct KitStats {
    struct Counts {
        std::uint64_t found = 0, missing = 0, unassigned = 0;
    };
    bool enabled = std::getenv("FB_FUZZ_STATS") != nullptr;
    std::array<Counts, 2> rows{}; // 13-row kit, then 11-row kit.

    ~KitStats() {
        if (!enabled) return;
        std::fprintf(stderr, "FB_FUZZ_KIT_STATS rows found missing unassigned\n");
        for (int index = 0; index < 2; ++index) {
            const auto& c = rows[size_t(index)];
            std::fprintf(stderr, "FB_FUZZ_KIT_STATS %d %llu %llu %llu\n",
                         index == 0 ? 13 : 11,
                         static_cast<unsigned long long>(c.found),
                         static_cast<unsigned long long>(c.missing),
                         static_cast<unsigned long long>(c.unassigned));
        }
    }

    void record(int rowCount, const DrumPreset& preset) {
        if (!enabled) return;
        bool assigned = false, missing = false;
        for (const auto& sample : preset.samples) {
            if (!sample.assigned()) continue;
            assigned = true;
            if (sample.missing()) missing = true;
        }
        auto& c = rows[rowCount == 13 ? 0 : 1];
        if (missing) ++c.missing;
        else if (assigned) ++c.found;
        else ++c.unassigned;
    }
};

struct Workspace {
    fs::path root = fbfuzz::privateDirectory("kit");
    fs::path input = root / "input.fbkit";
    fs::path saved = root / "saved.fbkit";
    Workspace() { fbfuzz::installFixtureSamples(root); }
    ~Workspace() { fbfuzz::removeTree(root); }
};

Workspace& workspace() {
    static Workspace value;
    return value;
}

bool hasMissingSample(const DrumPreset& preset) {
    for (const auto& sample : preset.samples)
        if (sample.missing()) return true;
    return false;
}
}

int fuzzKit(const std::uint8_t* data, size_t count) {
    static KitStats stats;
    auto& space = workspace();
    fbfuzz::writeFile(space.input, data, count);
    for (const int rows : {13, 11}) {
        std::optional<DrumPreset> loaded;
        try {
            loaded.emplace(DrumPreset::load(space.input, rows));
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const std::length_error&) {
            throw;
        } catch (const std::exception&) {
            continue;
        }
        if (int(loaded->tones.size()) != rows)
            fbfuzz::fail("kit row count differs from the requested layout.");
        for (const auto& tone : loaded->tones)
            if (tone.pitch < -12 || tone.pitch > 12 || tone.decay < 20 || tone.decay > 200
                || tone.level < 0 || tone.level > 100 || tone.trim < 0 || tone.trim > 90)
                fbfuzz::fail("kit tone is out of range.");
        if (hasMissingSample(*loaded)) {
            stats.record(rows, *loaded);
            return 0;
        }
        fbfuzz::removeDocument(space.saved);
        loaded->save(space.saved);
        const auto again = DrumPreset::load(space.saved, rows);
        fbfuzz::removeDocument(space.saved);
        if (!(*loaded == again))
            fbfuzz::fail("kit changes when saved and loaded again.");
        stats.record(rows, *loaded);
        return 0;
    }
    return 0;
}

#ifdef NATTERJACK_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzKit(data, count);
}
#endif
