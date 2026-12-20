#include "Support.h"
#include "JsonMutator.h"
#include "midi/Presets.h"
#include <optional>

using namespace fb::midi;
namespace fs = std::filesystem;

namespace {
struct Workspace {
    fs::path root = fbfuzz::privateDirectory("routing");
    fs::path input = root / "input.fbroutes";
    fs::path saved = root / "saved.fbroutes";
    ~Workspace() { fbfuzz::removeTree(root); }
};

Workspace& workspace() {
    static Workspace value;
    return value;
}
}

int fuzzRouting(const std::uint8_t* data, size_t count) {
    auto& space = workspace();
    fbfuzz::writeFile(space.input, data, count);
    std::optional<Presets> loaded;
    try {
        loaded.emplace(loadPresets(space.input));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
        return 0;
    }
    fbfuzz::writeFile(space.saved, data, count);
    savePresets(space.saved, *loaded, *loaded);
    const auto again = loadPresets(space.saved);
    if (!(again == *loaded))
        fbfuzz::fail("routing presets change when saved and loaded again.");
    fbfuzz::removeDocument(space.saved);

    std::optional<PresetImport> same;
    try {
        same.emplace(previewPresets(space.input, *loaded));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
    }
    if (same) {
        if (!same->additions.empty() || same->skipped != int(loaded->size()) || same->renamed != 0
            || same->included.any())
            fbfuzz::fail("previewing a library against itself did not skip every row.");
    }
    std::optional<PresetImport> empty;
    try {
        empty.emplace(previewPresets(space.input, {}));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
    }
    if (empty) {
        if (!(empty->additions == *loaded) || empty->skipped != 0 || empty->renamed != 0
            || empty->included.count() != loaded->size())
            fbfuzz::fail("previewing into an empty library did not add every row.");
    }
    if (!loaded->empty()) {
        Presets conflict = *loaded;
        conflict[0].tracks ^= 1u;
        std::optional<PresetImport> renamed;
        try {
            renamed.emplace(previewPresets(space.input, conflict));
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const std::length_error&) {
            throw;
        } catch (const std::exception&) {
        }
        if (renamed) {
            if (renamed->skipped + int(renamed->additions.size()) != int(loaded->size())
                || renamed->renamed != int(renamed->additions.size()))
                fbfuzz::fail("previewing against conflicting names lost or failed to rename rows.");
            for (const auto& row : renamed->additions)
                for (const auto& local : conflict)
                    if (row.name == local.name)
                        fbfuzz::fail("preview reused a conflicting name.");
        }
    }
    return 0;
}

#ifdef NATTERJACK_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzRouting(data, count);
}
#endif
