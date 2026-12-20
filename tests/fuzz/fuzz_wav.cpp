#include "Support.h"
#include "instruments/drums/Sample.h"
#include <algorithm>
#include <cmath>
#include <optional>

using namespace fb;
namespace fs = std::filesystem;

namespace {
struct Workspace {
    fs::path root = fbfuzz::privateDirectory("wav");
    fs::path input = root / "input.wav";
    ~Workspace() { fbfuzz::removeTree(root); }
};

Workspace& workspace() {
    static Workspace value;
    return value;
}

void checkPlayback(const drums::Sample& sample, int rate, drums::Tone tone) {
    const auto& audio = *sample.audio;
    drums::Reader reader;
    reader.start(sample, tone, rate);
    const int frames = int(audio.pcm.size());
    if (reader.first < 0 || reader.first >= frames || reader.last <= reader.first
        || reader.last >= frames)
        fbfuzz::fail("WAV reader bounds are outside the decoded data.");
    const int steps = std::min(reader.length, 64);
    for (int i = 0; i < steps; ++i) {
        if (!std::isfinite(reader.next(audio)))
            fbfuzz::fail("WAV reader produced a non-finite sample.");
    }
    if (reader.length > 0) reader.age = std::max(0, reader.length - 1);
    for (int i = 0; i < 2; ++i) {
        if (!std::isfinite(reader.next(audio)))
            fbfuzz::fail("WAV reader produced a non-finite tail sample.");
    }
}
}

int fuzzWav(const std::uint8_t* data, size_t count) {
    auto& space = workspace();
    fbfuzz::writeFile(space.input, data, count);
    std::optional<drums::Sample> loaded;
    try {
        loaded.emplace(drums::Sample::load(space.input));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::length_error&) {
        throw;
    } catch (const std::exception&) {
        return 0;
    }
    if (!loaded->audio)
        fbfuzz::fail("loaded WAV has no audio.");
    const auto& audio = *loaded->audio;
    if (audio.rate < 8000 || audio.rate > 192000)
        fbfuzz::fail("WAV rate is outside 8-192 kHz.");
    if (audio.pcm.size() < 2 || audio.pcm.size() > 960000
        || audio.pcm.size() > size_t(10 * audio.rate))
        fbfuzz::fail("WAV frame count is outside its documented limit.");
    float peak = 0;
    for (const float sample : audio.pcm) {
        if (!std::isfinite(sample) || std::abs(sample) > 1)
            fbfuzz::fail("WAV sample is non-finite or out of range.");
        peak = std::max(peak, std::abs(sample));
    }
    if (!std::isfinite(audio.peak) || audio.peak < 0 || audio.peak > 1 || audio.peak != peak)
        fbfuzz::fail("WAV peak differs from its decoded frames.");
    if (loaded->id == 0)
        fbfuzz::fail("loaded WAV has a zero content id.");
    constexpr drums::Tone tones[]{
        {-12, 20, 0, 0, false},
        {12, 20, 100, 90, true},
        {-12, 200, 100, 0, true},
        {12, 200, 0, 90, false},
    };
    for (const int rate : {44100, 192000})
        for (const auto& tone : tones)
            checkPlayback(*loaded, rate, tone);
    return 0;
}

#ifdef NATTERJACK_FUZZ
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, size_t count) {
    return fuzzWav(data, count);
}
#endif
