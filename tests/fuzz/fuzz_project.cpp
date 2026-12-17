#include "Support.h"
#include "JsonMutator.h"
#include "audio/Engine.h"
#include "project/Project.h"
#include <array>
#include <cmath>
#include <memory>
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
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
    auto& space = workspace();
    fbfuzz::writeFile(space.input, data, count);
    std::optional<Project> loaded;
    try {
        loaded.emplace(Project::load(space.input));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
        return 0;
    }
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

#ifdef FREEBIRTH_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzProject(data, count);
}
#endif
