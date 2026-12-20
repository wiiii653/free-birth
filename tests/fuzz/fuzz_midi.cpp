#include "Support.h"
#include "midi/SequenceFile.h"
#include "project/Project.h"
#include <algorithm>
#include <array>
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
struct Workspace {
    fs::path root = fbfuzz::privateDirectory("midi");
    fs::path input = root / "input.mid";
    fs::path exported = root / "exported.mid";
    ~Workspace() { fbfuzz::removeTree(root); }
};

Workspace& workspace() {
    static Workspace value;
    return value;
}

bool legalStep(const Step& step) {
    return step.note >= Pattern::minNote && step.note <= Pattern::maxNote
        && step.velocity >= 1 && step.velocity <= 127
        && step.gate >= 1 && step.gate <= 100
        && step.probability >= 0 && step.probability <= 100
        && step.ratchets >= 1 && step.ratchets <= 4
        && step.lockA >= -1 && step.lockA <= 100 && step.lockB >= -1 && step.lockB <= 100
        && step.lockC >= -1 && step.lockC <= 100 && step.lockD >= -1 && step.lockD <= 100
        && step.lockE >= -1 && step.lockE <= 100
        && step.shift >= -12 && step.shift <= 12;
}
}

int fuzzMidi(const std::uint8_t* data, size_t count) {
    auto byte = [&](size_t index) -> unsigned {
        return index < count ? data[index] : 0u;
    };
    const int track = int(byte(0) % 4u);
    const int channel = int(byte(1) % 17u);
    const int firstBar = 1 + int(byte(2) % 128u);
    const int length = 1 + int(byte(3) % 64u);
    const int resolution = int(byte(4) % 4u);
    const int swing = 50 + int(byte(5) % 26u);
    const int quantize = int(byte(6) % 101u);
    const bool polyphonic = (byte(7) & 1u) != 0;
    auto& space = workspace();
    const size_t offset = count < 8 ? count : 8;
    fbfuzz::writeFile(space.input, data + offset, count - offset);
    std::optional<midi::Part> loaded;
    try {
        loaded.emplace(midi::importPart(space.input, track, channel, firstBar, length, resolution,
                                        swing, quantize, polyphonic));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
        return 0;
    }
    const auto& part = *loaded;
    if (part.bank.length != length)
        fbfuzz::fail("MIDI import did not keep the requested pattern length.");
    const int rows = track < 2 ? (polyphonic ? Poly::count : 1)
        : drums::Machine::laneCount(track == 2 ? drums::Kit::round : drums::Kit::punch);
    if (int(part.bank.lanes.size()) != rows)
        fbfuzz::fail("MIDI import returned the wrong lane count.");
    if (part.hits <= 0 || part.collisions < 0)
        fbfuzz::fail("MIDI import counters are invalid.");
    for (const auto& lane : part.bank.lanes)
        for (const auto& step : lane)
            if (!legalStep(step))
                fbfuzz::fail("MIDI import produced an illegal step.");

    Project project;
    project.swing = swing;
    auto& trackState = project.tracks[track];
    trackState.voicing = track < 2 ? (polyphonic ? Poly::poly : Poly::mono) : 0;
    trackState.resolution = resolution;
    trackState.selected = 0;
    trackState.banks[0] = part.bank;
    const int span = Groove::period(resolution);
    const int bars = std::max(1, (length * span + 16 * Clock::ticks - 1) / (16 * Clock::ticks));
    fbfuzz::removeDocument(space.exported);
    midi::exportSequence(space.exported, project, bars);
    const auto again = midi::importPart(space.exported, track, midi::channels[track], 1, length,
                                        resolution, swing, 0, polyphonic);
    fbfuzz::removeDocument(space.exported);
    if (again.hits <= 0)
        fbfuzz::fail("MIDI export and reimport lost every note.");
    return 0;
}

#ifdef NATTERJACK_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzMidi(data, count);
}
#endif
