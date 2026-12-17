#include "Support.h"
#include "JsonMutator.h"
#include "project/Project.h"
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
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
        if (hasMissingSample(*loaded))
            return 0;
        fbfuzz::removeDocument(space.saved);
        loaded->save(space.saved);
        const auto again = DrumPreset::load(space.saved, rows);
        fbfuzz::removeDocument(space.saved);
        if (!(*loaded == again))
            fbfuzz::fail("kit changes when saved and loaded again.");
        return 0;
    }
    return 0;
}

#ifdef FREEBIRTH_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzKit(data, count);
}
#endif
